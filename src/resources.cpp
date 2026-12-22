#include "resources.hpp"
#include <dxgi1_2.h>
#include <wrl/client.h>
#include <pdh.h>
#include <pdhmsg.h>
#include <vector>

namespace enuncy {
namespace {
constexpr Id mib = 1024 * 1024;

struct Query {
    PDH_HQUERY handle{};
    ~Query() { if (handle) PdhCloseQuery(handle); }
};

std::optional<Id> usage(const wchar_t* path, const std::wstring& prefix) {
    Query query;
    PDH_HCOUNTER counter{};
    if (PdhOpenQueryW(nullptr, 0, &query.handle) ||
        PdhAddEnglishCounterW(query.handle, path, 0, &counter) ||
        PdhCollectQueryData(query.handle)) return {};
    DWORD bytes{}, count{};
    if (PdhGetFormattedCounterArrayW(counter, PDH_FMT_LARGE, &bytes, &count, nullptr)
        != PDH_MORE_DATA) return {};
    std::vector<unsigned char> buffer(bytes);
    auto items = reinterpret_cast<PDH_FMT_COUNTERVALUE_ITEM_W*>(buffer.data());
    if (PdhGetFormattedCounterArrayW(counter, PDH_FMT_LARGE, &bytes, &count, items)) return {};
    std::optional<Id> total;
    for (DWORD i = 0; i < count; ++i) {
        if (_wcsnicmp(items[i].szName, prefix.c_str(), prefix.size()) != 0) continue;
        auto value = items[i].FmtValue;
        if (value.CStatus > PDH_CSTATUS_NEW_DATA || value.largeValue < 0) return {};
        total = total.value_or(0) + value.largeValue;
    }
    return total;
}
}

std::optional<Id> dedicated_usage(unsigned long pid) {
    auto bytes = usage(L"\\GPU Process Memory(*)\\Dedicated Usage", L"pid_" + std::to_wstring(pid) + L"_");
    if (!bytes) return {};
    return *bytes / mib;
}

Memory available_memory() {
    Memory result;
    MEMORYSTATUSEX status{};
    status.dwLength = sizeof status;
    if (GlobalMemoryStatusEx(&status)) result.ram = status.ullAvailPhys / mib;
    Microsoft::WRL::ComPtr<IDXGIFactory1> factory;
    if (FAILED(CreateDXGIFactory1(IID_PPV_ARGS(&factory)))) return result;
    for (UINT i = 0;; ++i) {
        Microsoft::WRL::ComPtr<IDXGIAdapter1> adapter;
        if (FAILED(factory->EnumAdapters1(i, &adapter))) return result;
        DXGI_ADAPTER_DESC1 desc{};
        if (FAILED(adapter->GetDesc1(&desc)) || (desc.Flags & DXGI_ADAPTER_FLAG_SOFTWARE)) continue;
        wchar_t prefix[64]{};
        swprintf_s(prefix, L"luid_0x%08x_0x%08x_", unsigned(desc.AdapterLuid.HighPart),
                   unsigned(desc.AdapterLuid.LowPart));
        auto used = usage(L"\\GPU Adapter Memory(*)\\Dedicated Usage", prefix);
        if (used && *used <= desc.DedicatedVideoMemory)
            result.vram = (desc.DedicatedVideoMemory - *used) / mib;
        return result;
    }
}

Margin margin(Memory available, Id ram_mib, Id vram_mib) {
    if (!available.ram || !available.vram) return Margin::unknown;
    if (*available.ram < ram_mib || *available.ram - ram_mib < 2048 ||
        *available.vram < vram_mib || *available.vram - vram_mib < 1024)
        return Margin::insufficient;
    return Margin::sufficient;
}

// Simulador CPU. A falta de contador de GPU não impede o teste sem pesos.
static bool fits(Memory free) {
    constexpr Id ram = 16;
    return free.ram && *free.ram >= 2048 + ram && margin(free, ram, 0) != Margin::insufficient;
}

void Resources::prepare(bool previews) {
    discard();
    std::lock_guard lock(mutex_);
    try {
        if (previews) feed_ = std::make_shared<PreviewFeed>();
        prepared_ = std::async(std::launch::async, [probe = probe_, feed = feed_, before = std::move(closing_)] {
            // O anterior libera a memória antes da consulta.
            if (before.valid()) before.wait();
            Transcriber speech;
            // Sem margem ou sem processo, a pausa tenta de novo e informa o motivo.
            if (fits(probe())) speech.launch();
            // A falha da prévia não chega à transcrição. Outro processo assume, sem novas prévias.
            if (feed && speech && !feed->serve(speech)) {
                speech = {};
                if (!feed->dropped() && fits(probe())) speech.launch();
            }
            return speech;
        });
    } catch (const std::system_error&) {
        // Sem thread disponível, o auxiliar parte na pausa.
    }
}

void Resources::offer(PreviewWindow window) {
    std::lock_guard lock(mutex_);
    if (feed_) feed_->offer(std::move(window));
}

std::optional<PreviewReply> Resources::reply() {
    std::lock_guard lock(mutex_);
    return feed_ ? feed_->take() : std::nullopt;
}

bool Resources::preview_failed() {
    std::lock_guard lock(mutex_);
    return feed_ && feed_->failed();
}

void Resources::settle() {
    std::lock_guard lock(mutex_);
    if (feed_) feed_->settle();
}

void Resources::discard() {
    std::lock_guard lock(mutex_);
    // Vale também para o auxiliar que a fila de fala já retirou.
    if (feed_) feed_->drop();
    feed_.reset();
    if (!prepared_.valid()) return;
    try {
        closing_ = std::async(std::launch::async,
            [prepared = std::move(prepared_), before = std::move(closing_)]() mutable {
                if (before.valid()) before.wait();
                prepared.get();
            });
    } catch (const std::system_error&) {
        // Sem thread disponível, o encerramento ocorre aqui.
    }
}

Response Resources::run(Task task, const std::string& text, std::stop_token stop, unsigned timeout,
                        const Audio& audio) {
    if (stop.stop_requested()) return {Failure::cancelled};
    if (task.engine == Engine::speech) {
        std::future<Transcriber> prepared;
        {
            std::lock_guard lock(mutex_);
            prepared = std::move(prepared_);
            if (feed_) feed_->settle();
        }
        // O auxiliar preparado já ocupa a memória que a consulta mediria.
        if (prepared.valid())
            if (auto speech = prepared.get()) return speech.run(task, stop, timeout, audio);
    }
    if (task.engine == Engine::speech || !reviewer_.pid()) {
        if (!fits(probe_())) return {Failure::resources};
    }
    if (task.engine == Engine::speech) return run_worker(task, text, stop, timeout, audio);
    return reviewer_.run(task, text, stop, timeout);
}

bool Resources::maintain(Id now, int seconds, bool busy) {
    if (releasing_.valid()) {
        if (releasing_.wait_for(std::chrono::seconds(0)) != std::future_status::ready) return true;
        releasing_.get();
    }
    const bool loaded = !busy && reviewer_.pid();
    if (idle_.release(now, seconds, busy, loaded)) {
        try {
            releasing_ = std::async(std::launch::async,
                [old = std::move(reviewer_)]() mutable { return old.release(); });
            return true;
        } catch (const std::system_error&) {
            // Sem thread disponível, o destrutor fecha o job privado.
            return false;
        }
    }
    return loaded && seconds > 0;
}
} // namespace enuncy
