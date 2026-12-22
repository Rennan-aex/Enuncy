// Ocupa a VRAM e a GPU a pedido da bancada. Só para ensaio autorizado, porque o vídeo pode engasgar.
// Sai sozinho pelo prazo, pela saída da bancada ou se faltar RAM. Sair devolve toda a memória.
#include "occupier.hpp"

#include <d3d11.h>
#include <d3dcompiler.h>
#include <dxgi.h>
#include <wrl/client.h>

#include <chrono>
#include <cstring>
#include <cwchar>
#include <vector>

using Microsoft::WRL::ComPtr;
using Clock = std::chrono::steady_clock;

namespace {
constexpr UINT mib = 1024 * 1024;
// Folga acima dos 2.048 MiB exigidos pelo plano.
constexpr DWORDLONG ram_guard = 2304ull * mib;

constexpr char shader[] = R"(
cbuffer Work : register(b0) { uint rounds; uint3 unused; };
RWStructuredBuffer<uint> result : register(u0);
[numthreads(64, 1, 1)] void main(uint3 id : SV_DispatchThreadID) {
    uint x = id.x | 1;
    [loop] for (uint i = 0; i < rounds; ++i) x = (x * 1664525 + 1013904223) ^ (x >> 7);
    result[id.x & 4095] = x;
})";

struct Card {
    ComPtr<ID3D11Device> device;
    ComPtr<ID3D11DeviceContext> context;
    ComPtr<ID3D11ComputeShader> program;
    ComPtr<ID3D11Buffer> work, output, scratch;
    ComPtr<ID3D11UnorderedAccessView> view;
    ComPtr<ID3D11Query> done;
    std::vector<ComPtr<ID3D11Buffer>> blocks;
    UINT rounds = 32;

    // A mesma placa consultada pelo programa.
    bool open() {
        ComPtr<IDXGIFactory1> factory;
        if (FAILED(CreateDXGIFactory1(IID_PPV_ARGS(&factory)))) return false;
        ComPtr<IDXGIAdapter1> adapter;
        for (UINT i = 0;; ++i) {
            if (FAILED(factory->EnumAdapters1(i, &adapter))) return false;
            DXGI_ADAPTER_DESC1 desc{};
            if (SUCCEEDED(adapter->GetDesc1(&desc)) && !(desc.Flags & DXGI_ADAPTER_FLAG_SOFTWARE)) break;
        }
        const auto level = D3D_FEATURE_LEVEL_11_0;
        if (FAILED(D3D11CreateDevice(adapter.Get(), D3D_DRIVER_TYPE_UNKNOWN, nullptr, 0, &level, 1, D3D11_SDK_VERSION,
                                     &device, nullptr, &context))) return false;
        ComPtr<ID3DBlob> code;
        if (FAILED(D3DCompile(shader, sizeof shader - 1, nullptr, nullptr, nullptr, "main", "cs_5_0", 0, 0, &code, nullptr)) ||
            FAILED(device->CreateComputeShader(code->GetBufferPointer(), code->GetBufferSize(), nullptr, &program))) return false;
        const D3D11_BUFFER_DESC constants{16, D3D11_USAGE_DEFAULT, D3D11_BIND_CONSTANT_BUFFER};
        const D3D11_BUFFER_DESC results{4096 * 4, D3D11_USAGE_DEFAULT, D3D11_BIND_UNORDERED_ACCESS, 0,
                                        D3D11_RESOURCE_MISC_BUFFER_STRUCTURED, 4};
        const D3D11_BUFFER_DESC tiny{256, D3D11_USAGE_DEFAULT, D3D11_BIND_VERTEX_BUFFER};
        const D3D11_QUERY_DESC event{D3D11_QUERY_EVENT};
        if (FAILED(device->CreateBuffer(&constants, nullptr, &work)) || FAILED(device->CreateBuffer(&results, nullptr, &output)) ||
            FAILED(device->CreateBuffer(&tiny, nullptr, &scratch)) ||
            FAILED(device->CreateUnorderedAccessView(output.Get(), nullptr, &view)) ||
            FAILED(device->CreateQuery(&event, &done))) return false;
        context->CSSetShader(program.Get(), nullptr, 0);
        context->CSSetConstantBuffers(0, 1, work.GetAddressOf());
        context->CSSetUnorderedAccessViews(0, 1, view.GetAddressOf(), nullptr);
        return true;
    }
    // Falso se a placa sumir ou não responder em dez segundos.
    bool finish() {
        context->End(done.Get());
        context->Flush();
        const auto end = Clock::now() + std::chrono::seconds(10);
        for (;;) {
            const auto state = context->GetData(done.Get(), nullptr, 0, 0);
            if (state == S_OK) return true;
            if (FAILED(state) || Clock::now() > end) return false;
            SwitchToThread();
        }
    }
    // Um cálculo curto, para não acionar a proteção de travamento do driver.
    bool compute(LONG& slice_us) {
        const UINT values[4]{rounds};
        context->UpdateSubresource(work.Get(), 0, nullptr, values, 0, 0);
        const auto begin = Clock::now();
        context->Dispatch(4096, 1, 1);
        if (!finish()) return false;
        const auto us = std::chrono::duration_cast<std::chrono::microseconds>(Clock::now() - begin).count();
        slice_us = LONG(us);
        if (us < 4000 && rounds < (1u << 20)) rounds *= 2;
        else if (us > 100000 && rounds > 32) rounds /= 2;
        return true;
    }
    bool add() {
        static const std::vector<unsigned char> content(occupier_step * mib, 1);
        const D3D11_BUFFER_DESC desc{occupier_step * mib, D3D11_USAGE_DEFAULT, D3D11_BIND_VERTEX_BUFFER};
        const D3D11_SUBRESOURCE_DATA data{content.data()};
        ComPtr<ID3D11Buffer> block;
        if (FAILED(device->CreateBuffer(&desc, &data, &block))) return false;
        blocks.push_back(std::move(block));
        // Limita as cópias temporárias em RAM.
        return blocks.size() % 8 || finish();
    }
    // Usar cada bloco pede ao Windows que o mantenha na placa, como faria um jogo.
    bool touch() {
        const D3D11_BOX box{0, 0, 0, 256, 1, 1};
        for (const auto& block : blocks) context->CopySubresourceRegion(scratch.Get(), 0, 0, 0, 0, block.Get(), 0, &box);
        return finish();
    }
};

bool enough_ram() {
    MEMORYSTATUSEX status{sizeof status};
    return GlobalMemoryStatusEx(&status) && status.ullAvailPhys >= ram_guard;
}

int run(Occupancy& orders, HANDLE bench, int seconds) {
    const auto end = Clock::now() + std::chrono::seconds(seconds);
    Card card;
    if (!card.open()) return occupier_device;
    InterlockedExchange(&orders.ready, 1);
    auto touched = Clock::now();
    while (Clock::now() < end && WaitForSingleObject(bench, 0) == WAIT_TIMEOUT) {
        if (!enough_ram()) return occupier_memory;
        const auto target = std::size_t(max(0, orders.target)) / occupier_step;
        bool busy = false;
        if (card.blocks.size() > target) {
            card.blocks.resize(target);
            if (!card.finish()) return occupier_device;
        }
        // Em passos de até 128 MiB, com a RAM conferida entre eles.
        for (int i = 0; i < 8 && card.blocks.size() < target; ++i, busy = true)
            if (!card.add()) return occupier_device;
        if (card.blocks.size() == target && busy && !card.touch()) return occupier_device;
        InterlockedExchange(&orders.held, LONG(card.blocks.size()) * occupier_step);
        if (orders.compute) {
            LONG slice = 0;
            if (!card.compute(slice)) return occupier_device;
            InterlockedExchange(&orders.slice, slice);
            InterlockedIncrement(&orders.dispatches);
            busy = true;
        }
        if (Clock::now() - touched > std::chrono::milliseconds(100)) {
            if (!card.touch()) return occupier_device;
            touched = Clock::now();
        }
        if (!busy) Sleep(5);
    }
    return occupier_done;
}
} // namespace

// Argumentos: nome da memória compartilhada, PID da bancada e prazo em segundos, até dez minutos.
int wmain(int argc, wchar_t** argv) {
    if (argc != 4) return occupier_usage;
    const auto pid = std::wcstoul(argv[2], nullptr, 10);
    const auto seconds = std::wcstol(argv[3], nullptr, 10);
    if (!pid || seconds < 1 || seconds > 600) return occupier_usage;
    const auto bench = OpenProcess(SYNCHRONIZE, FALSE, pid);
    const auto mapping = OpenFileMappingW(FILE_MAP_WRITE, FALSE, argv[1]);
    const auto orders = mapping ? static_cast<Occupancy*>(MapViewOfFile(mapping, FILE_MAP_WRITE, 0, 0, sizeof(Occupancy))) : nullptr;
    if (!bench || !orders) return occupier_usage;
    return run(*orders, bench, int(seconds));
}
