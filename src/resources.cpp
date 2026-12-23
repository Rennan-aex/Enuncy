#include "resources.hpp"
#include <dxgi1_2.h>
#include <wrl/client.h>
#include <pdh.h>
#include <pdhmsg.h>
#include <algorithm>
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

Margin margin(Memory available, std::optional<Id> ram_mib, std::optional<Id> vram_mib) {
    const auto state = [](std::optional<Id> free, std::optional<Id> need, Id floor) {
        if (!free || !need) return Margin::unknown;
        return *free >= floor && *free - floor >= *need ? Margin::sufficient : Margin::insufficient;
    };
    const auto ram = state(available.ram, ram_mib, ram_floor);
    const auto vram = state(available.vram, vram_mib, vram_floor);
    if (ram == Margin::insufficient || vram == Margin::insufficient) return Margin::insufficient;
    return ram == vram ? ram : Margin::unknown;
}

Estimate operator+(const Estimate& a, const Estimate& b) {
    const auto sum = [](std::optional<Id> x, std::optional<Id> y) -> std::optional<Id> {
        if (!x || !y) return {};
        return *x + (std::min)(*y, ~Id{0} - *x);
    };
    return {sum(a.ram, b.ram), sum(a.vram, b.vram)};
}

static bool fits(Memory free, const Estimate& need) {
    // Um motor em CPU não depende do contador de GPU. Os demais ficam indeterminados sem ele.
    if (need.vram == Id{0} && !free.vram) free.vram = vram_floor;
    return margin(free, need.ram, need.vram) == Margin::sufficient;
}

Resources::Claim Resources::claim(const Estimate& need) {
    // Consulta e promessa são uma só operação. Duas cargas não contam com a mesma folga.
    std::lock_guard lock(claims_mutex_);
    if (!fits(probe_(), claimed_ + need)) return {};
    Claim result(new Estimate(need), [this](Estimate* e) {
        std::lock_guard guard(claims_mutex_);
        *claimed_.ram -= *e->ram;
        *claimed_.vram -= *e->vram;
        delete e;
    });
    claimed_ = claimed_ + need;
    return result;
}

Resources::Claim Resources::admit(const Estimate& need) {
    if (auto ready = claim(need)) return ready;
    {
        // Espera uma revisão válida terminar. A obsoleta já foi interrompida pela fila.
        std::lock_guard lock(reviewer_mutex_);
        reviewer_.release();
    }
    return claim(need);
}

void Resources::prepare(bool previews) {
    discard();
    std::lock_guard lock(mutex_);
    try {
        if (previews) feed_ = std::make_shared<PreviewFeed>();
        prepared_ = std::async(std::launch::async, [this, feed = feed_, before = closing_] {
            // O anterior libera a memória antes da consulta.
            if (before.valid()) before.wait();
            Prepared ready;
            if (feed) ready.claim = admit(profile_.speech + profile_.preview);
            const bool previewing = ready.claim != nullptr;
            // Sem folga para a prévia, a fala segue no modo direto.
            if (!previewing) ready.claim = feed ? claim(profile_.speech) : admit(profile_.speech);
            // Sem margem ou sem processo, a pausa tenta de novo e informa o motivo.
            if (ready.claim) ready.speech.launch(setup_.helper);
            if (!feed) return ready;
            if (!previewing) {
                feed->refuse();
            } else if (ready.speech && !feed->serve(ready.speech)) {
                // A falha da prévia não chega à transcrição. Outro processo assume, sem novas prévias.
                ready.speech = {};
                ready.claim.reset();
                if (!feed->dropped() && (ready.claim = claim(profile_.speech))) ready.speech.launch(setup_.helper);
            }
            return ready;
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
            [prepared = std::move(prepared_), before = closing_]() mutable {
                if (before.valid()) before.wait();
                // Não encadeia os descartes anteriores.
                before = {};
                prepared.get();
            }).share();
    } catch (const std::system_error&) {
        // Sem thread disponível, o encerramento ocorre aqui.
    }
}

Response Resources::run(Task task, const std::string& text, std::stop_token stop, unsigned timeout,
                        const Audio& audio) {
    if (stop.stop_requested()) return {Failure::cancelled};
    if (task.engine == Engine::review) {
        std::lock_guard lock(reviewer_mutex_);
        Claim loading;
        // Um arquivo ausente dispensa a revisão sem abrir processo.
        if (!reviewer_.pid() && setup_.review.present && !setup_.review.present()) return {Failure::missing};
        // Depois da primeira tarefa, o residente já aparece na consulta.
        if (!reviewer_.pid() && !(loading = claim(profile_.review))) return {Failure::resources};
        return reviewer_.run(task, text, stop, timeout, setup_.review.helper);
    }
    std::future<Prepared> prepared;
    std::shared_future<void> closing;
    {
        std::lock_guard lock(mutex_);
        prepared = std::move(prepared_);
        closing = closing_;
        if (feed_) feed_->settle();
    }
    // O auxiliar preparado já ocupa a memória que a consulta mediria.
    if (prepared.valid())
        if (auto ready = prepared.get(); ready.speech) return ready.speech.run(task, stop, timeout, audio);
    // Um auxiliar descartado ainda pode ocupar a memória.
    if (closing.valid()) closing.wait();
    const auto held = admit(profile_.speech);
    if (!held) return {Failure::resources};
    Transcriber speech;
    if (!speech.launch(setup_.helper)) return {Failure::launch};
    return speech.run(task, stop, timeout, audio);
}

bool Resources::maintain(Id now, int seconds, bool busy) {
    if (releasing_.valid()) {
        if (releasing_.wait_for(std::chrono::seconds(0)) != std::future_status::ready) return true;
        releasing_.get();
    }
    std::unique_lock lock(reviewer_mutex_, std::defer_lock);
    // Uma carga de fala ainda pode estar dispensando o revisor.
    if (!busy && !lock.try_lock()) return true;
    const bool loaded = !busy && reviewer_.pid();
    if (idle_.release(now, seconds, busy, loaded)) {
        try {
            releasing_ = std::async(std::launch::async, [this] {
                std::lock_guard guard(reviewer_mutex_);
                return reviewer_.release();
            });
            return true;
        } catch (const std::system_error&) {
            // Sem thread disponível, a liberação ocorre aqui.
            reviewer_.release();
            return false;
        }
    }
    return loaded && seconds > 0;
}
} // namespace enuncy
