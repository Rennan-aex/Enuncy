#include "computer.hpp"

#include <windows.h>
#include <dxgi1_2.h>
#include <wrl/client.h>
#include <string>
#include <vector>

namespace enuncy {
Lack judge(const Computer& computer) {
    if (!computer.avx2) return Lack::processor;
    if (!computer.nvidia) return Lack::card;
    return computer.driver && *computer.driver < oldest_driver ? Lack::driver : Lack::none;
}

std::optional<std::size_t> speech_card(std::span<const Adapter> all) {
    std::optional<std::size_t> best;
    for (std::size_t i = 0; i < all.size(); ++i) {
        if (all[i].software) continue;
        const bool nvidia = all[i].vendor == nvidia_vendor;
        if (!best || (nvidia && (all[*best].vendor != nvidia_vendor || all[i].bytes > all[*best].bytes))) best = i;
    }
    return best;
}

// Vazio se a versão não pôde ser lida. Zero se o arquivo não existe.
static std::optional<unsigned> cuda_driver() {
    wchar_t system[MAX_PATH]{};
    const auto size = GetSystemDirectoryW(system, MAX_PATH);
    if (!size || size >= MAX_PATH) return {};
    const auto file = std::wstring(system) + L"\\nvcuda.dll";
    if (GetFileAttributesW(file.c_str()) == INVALID_FILE_ATTRIBUTES) return GetLastError() == ERROR_FILE_NOT_FOUND ? std::optional(0u) : std::nullopt;
    DWORD unused{};
    std::vector<unsigned char> bytes(GetFileVersionInfoSizeW(file.c_str(), &unused));
    VS_FIXEDFILEINFO* info{};
    UINT length{};
    if (bytes.empty() || !GetFileVersionInfoW(file.c_str(), 0, static_cast<DWORD>(bytes.size()), bytes.data()) ||
        !VerQueryValueW(bytes.data(), L"\\", reinterpret_cast<void**>(&info), &length) || length < sizeof(*info)) return {};
    return driver_number(HIWORD(info->dwFileVersionLS), LOWORD(info->dwFileVersionLS));
}

Computer this_computer() {
    Computer computer;
    computer.avx2 = IsProcessorFeaturePresent(PF_AVX2_INSTRUCTIONS_AVAILABLE);
    Microsoft::WRL::ComPtr<IDXGIFactory1> factory;
    if (FAILED(CreateDXGIFactory1(IID_PPV_ARGS(&factory)))) return computer;
    computer.nvidia = false;
    Microsoft::WRL::ComPtr<IDXGIAdapter1> adapter;
    for (UINT i = 0; !computer.nvidia; ++i) {
        const auto found = factory->EnumAdapters1(i, &adapter);
        if (found == DXGI_ERROR_NOT_FOUND) break;
        DXGI_ADAPTER_DESC1 desc{};
        // Uma lista lida pela metade não prova que a placa falta.
        if (FAILED(found) || FAILED(adapter->GetDesc1(&desc))) return Computer{computer.avx2};
        computer.nvidia = desc.VendorId == nvidia_vendor && !(desc.Flags & DXGI_ADAPTER_FLAG_SOFTWARE);
    }
    if (computer.nvidia) computer.driver = cuda_driver();
    return computer;
}
} // namespace enuncy
