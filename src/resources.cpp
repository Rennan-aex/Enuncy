#include "resources.hpp"
#include <dxgi1_2.h>
#include <wrl/client.h>
#include <pdh.h>
#include <pdhmsg.h>
#include <psapi.h>
#include <tlhelp32.h>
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

// A placa que o motor usaria: quanta memória própria tem, e quanta está em uso.
static std::optional<Burden::Part> video() {
    Microsoft::WRL::ComPtr<IDXGIFactory1> factory;
    if (FAILED(CreateDXGIFactory1(IID_PPV_ARGS(&factory)))) return {};
    std::vector<DXGI_ADAPTER_DESC1> descs;
    std::vector<Adapter> cards;
    Microsoft::WRL::ComPtr<IDXGIAdapter1> adapter;
    for (UINT i = 0; SUCCEEDED(factory->EnumAdapters1(i, &adapter)); ++i) {
        DXGI_ADAPTER_DESC1 desc{};
        if (FAILED(adapter->GetDesc1(&desc))) continue;
        descs.push_back(desc);
        cards.push_back({desc.VendorId, (desc.Flags & DXGI_ADAPTER_FLAG_SOFTWARE) != 0, desc.DedicatedVideoMemory});
    }
    const auto chosen = speech_card(cards);
    if (!chosen) return {};
    const auto& desc = descs[*chosen];
    wchar_t prefix[64]{};
    swprintf_s(prefix, L"luid_0x%08x_0x%08x_", unsigned(desc.AdapterLuid.HighPart),
               unsigned(desc.AdapterLuid.LowPart));
    const auto used = usage(L"\\GPU Adapter Memory(*)\\Dedicated Usage", prefix);
    if (!used || *used > desc.DedicatedVideoMemory) return {};
    return Burden::Part{desc.DedicatedVideoMemory / mib, *used / mib};
}

Memory available_memory() {
    Memory result;
    MEMORYSTATUSEX status{};
    status.dwLength = sizeof status;
    if (GlobalMemoryStatusEx(&status)) result.ram = status.ullAvailPhys / mib;
    if (const auto card = video()) result.vram = card->total - card->used;
    return result;
}

Burden current_burden() {
    Burden result;
    // O próprio programa e os auxiliares que ele abriu.
    std::vector<DWORD> ours{GetCurrentProcessId()};
    if (const auto all = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0); all != INVALID_HANDLE_VALUE) {
        PROCESSENTRY32W entry{sizeof(entry)};
        for (bool more = Process32FirstW(all, &entry); more; more = Process32NextW(all, &entry))
            if (entry.th32ParentProcessID == ours.front()) ours.push_back(entry.th32ProcessID);
        CloseHandle(all);
    }
    MEMORYSTATUSEX status{};
    status.dwLength = sizeof status;
    if (GlobalMemoryStatusEx(&status)) {
        Burden::Part part{status.ullTotalPhys / mib, (status.ullTotalPhys - status.ullAvailPhys) / mib};
        Id bytes = 0;
        for (const auto pid : ours) {
            const auto process = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid);
            PROCESS_MEMORY_COUNTERS memory{sizeof(memory)};
            if (process && GetProcessMemoryInfo(process, &memory, sizeof(memory))) bytes += memory.WorkingSetSize;
            if (process) CloseHandle(process);
        }
        part.ours = (std::min)(bytes / mib, part.used);
        result.ram = part;
    }
    if (auto card = video()) {
        for (const auto pid : ours) card->ours += dedicated_usage(pid).value_or(0);
        card->ours = (std::min)(card->ours, card->used);
        result.vram = card;
    }
    return result;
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
        resident_ = false;
    }
    return claim(need);
}

Lack Resources::measure() {
    {
        // Uma carga em curso já passou por aqui, e a consulta contaria a memória dela como ocupada.
        std::lock_guard lock(claims_mutex_);
        if (*claimed_.ram || *claimed_.vram) return Lack::none;
    }
    auto free = probe_();
    // O revisor sai para dar lugar à fala.
    if (resident_) {
        if (free.ram) *free.ram += profile_.review.ram.value_or(0);
        if (free.vram) *free.vram += profile_.review.vram.value_or(0);
    }
    const auto& need = profile_.speech;
    if (fits(free, need)) return Lack::none;
    if (!fits({free.ram, vram_floor}, {need.ram, 0})) return Lack::ram;
    return free.vram ? Lack::vram : Lack::unread;
}

void Resources::inspect(std::function<void()> ended) {
    if (!setup_.computer || inspected_.valid()) return;
    std::promise<Lack> promise;
    inspected_ = promise.get_future().share();
    const auto look = [this] {
        auto lack = judge(setup_.computer());
        if (!lasting(lack)) {
            lack = measure();
            short_ = lack != Lack::none;
        }
        return lack;
    };
    try {
        inspector_ = std::jthread([look, promise = std::move(promise), ended = std::move(ended)]() mutable {
            promise.set_value(look());
            // Só depois de o resultado valer, para quem recebe o aviso já o encontrar.
            if (ended) ended();
        });
    } catch (const std::system_error&) {
        // Sem thread disponível, a conferência ocorre aqui.
        std::promise<Lack> here;
        here.set_value(look());
        inspected_ = here.get_future().share();
    }
}

std::optional<Lack> Resources::found() const {
    if (!setup_.computer) return Lack::none;
    if (!inspected_.valid() || inspected_.wait_for(std::chrono::seconds(0)) != std::future_status::ready) return {};
    return inspected_.get();
}

Lack Resources::lack() {
    if (!inspected_.valid()) return Lack::none;
    if (const auto first = inspected_.get(); lasting(first)) return first;
    if (!short_) return Lack::none;
    const auto now = measure();
    short_ = now != Lack::none;
    return now;
}

void Resources::prepare(bool previews) {
    const auto helper = located(setup_.helper, setup_.folder);
    std::lock_guard lock(mutex_);
    // O que a pessoa mandou carregar já serve, se for do mesmo tipo e da mesma pasta.
    const bool serves = kept_ && prepared_.valid() && *state_ != Held::failed && (feed_ != nullptr) == previews &&
        (!setup_.folder || (helper && helper->arguments[1] == prepared_folder_));
    kept_ = false;
    if (serves) return;
    drop();
    start(previews);
}

void Resources::load(bool previews) {
    std::lock_guard lock(mutex_);
    failed_ = false;
    drop();
    start(previews);
    kept_ = asked_ = prepared_.valid();
    failed_ = !kept_;
}

void Resources::keep(bool previews) {
    std::lock_guard lock(mutex_);
    if (kept_) return;
    drop();
    start(previews);
    kept_ = prepared_.valid();
    asked_ = false;
}

Resources::Held Resources::held() {
    std::lock_guard lock(mutex_);
    if (!kept_) return Held::none;
    const Held now = *state_;
    if (now != Held::failed) return now;
    drop();
    kept_ = false;
    failed_ = asked_;
    return Held::none;
}

void Resources::start(bool previews) {
    state_ = std::make_shared<std::atomic<Held>>(Held::starting);
    const auto chosen = located(setup_.helper, setup_.folder);
    prepared_folder_ = chosen && setup_.folder ? chosen->arguments[1] : std::wstring{};
    try {
        if (previews) feed_ = std::make_shared<PreviewFeed>();
        prepared_ = std::async(std::launch::async, [this, feed = feed_, before = closing_, state = state_, chosen] {
            // O anterior libera a memória antes da consulta.
            if (before.valid()) before.wait();
            Prepared ready;
            if (feed) ready.claim = admit(profile_.speech + profile_.preview);
            const bool previewing = ready.claim != nullptr;
            // Sem folga para a prévia, a fala segue no modo direto.
            if (!previewing) ready.claim = feed ? claim(profile_.speech) : admit(profile_.speech);
            // Sem margem ou sem processo, a pausa tenta de novo e informa o motivo.
            if (!ready.claim) short_ = true;
            if (ready.claim && chosen) ready.speech.launch(*chosen);
            *state = ready.speech ? Held::ready : Held::failed;
            if (!feed) return ready;
            if (!previewing) {
                feed->refuse();
            } else if (ready.speech && !feed->serve(ready.speech)) {
                // A falha da prévia não chega à transcrição. Outro processo assume, sem novas prévias.
                ready.speech = {};
                ready.claim.reset();
                if (!feed->dropped() && (ready.claim = claim(profile_.speech))) ready.speech.launch(*chosen);
                if (!ready.speech) *state = Held::failed;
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
    if (!kept_) drop();
}

void Resources::drop() {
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
        const auto helper = located(setup_.review.helper, setup_.review.folder);
        // Sem pasta aceita, nem o residente continua valendo.
        if (!helper) return {Failure::missing};
        // O residente é de outra pasta.
        if (setup_.review.folder && reviewer_.pid() && reviewer_folder_ != helper->arguments[1]) reviewer_.release();
        // Um arquivo ausente dispensa a revisão sem abrir processo.
        if (!reviewer_.pid() && setup_.review.present && !setup_.review.present()) return {Failure::missing};
        // Depois da primeira tarefa, o residente já aparece na consulta.
        if (!reviewer_.pid() && !(loading = claim(profile_.review))) return {Failure::resources};
        if (setup_.review.folder) reviewer_folder_ = helper->arguments[1];
        auto response = reviewer_.run(task, text, stop, timeout, *helper);
        resident_ = reviewer_.pid() != 0;
        return response;
    }
    // Só o que deu certo faz valer a pena deixar outro pronto.
    const auto served = [&](Response response) {
        if (response.failure == Failure::none) spent_ = true;
        return response;
    };
    std::future<Prepared> prepared;
    std::shared_future<void> closing;
    {
        std::lock_guard lock(mutex_);
        prepared = std::move(prepared_);
        kept_ = false;
        closing = closing_;
        if (feed_) feed_->settle();
    }
    // O auxiliar preparado já ocupa a memória que a consulta mediria.
    if (prepared.valid())
        if (auto ready = prepared.get(); ready.speech) return served(ready.speech.run(task, stop, timeout, audio));
    // Um auxiliar descartado ainda pode ocupar a memória.
    if (closing.valid()) closing.wait();
    const auto helper = located(setup_.helper, setup_.folder);
    if (!helper) return {Failure::missing};
    const auto held = admit(profile_.speech);
    if (!held) {
        short_ = true;
        return {Failure::resources};
    }
    Transcriber speech;
    if (!speech.launch(*helper)) return {Failure::launch};
    return served(speech.run(task, stop, timeout, audio));
}

// Fora da thread do host. Uma revisão em curso segura a liberação até terminar.
bool Resources::dismiss() {
    try {
        releasing_ = std::async(std::launch::async, [this] {
            std::lock_guard guard(reviewer_mutex_);
            resident_ = false;
            return reviewer_.release();
        });
        return true;
    } catch (const std::system_error&) {
        // Sem thread disponível, a liberação ocorre aqui.
        reviewer_.release();
        resident_ = false;
        return false;
    }
}

bool Resources::maintain(Id now, int seconds, bool busy, bool keep_reviewer) {
    if (releasing_.valid()) {
        if (releasing_.wait_for(std::chrono::seconds(0)) != std::future_status::ready) return true;
        releasing_.get();
    }
    std::unique_lock lock(reviewer_mutex_, std::defer_lock);
    // Uma carga de fala ainda pode estar dispensando o revisor.
    if (!busy && !lock.try_lock()) return true;
    const auto held = this->held();
    if (!busy) resident_ = reviewer_.pid() != 0;
    if (!busy && resident_ && !keep_reviewer) return dismiss();
    const bool loaded = !busy && (resident_ || held != Held::none);
    // Um pedido da pessoa não some na mesma hora, mesmo com "liberar logo".
    if (held != Held::none && asked_ && seconds >= 0) seconds = (std::max)(seconds, 60);
    if (idle_.release(now, seconds, busy, loaded)) {
        {
            std::lock_guard guard(mutex_);
            if (kept_) drop();
            kept_ = false;
        }
        return dismiss();
    }
    return (loaded && seconds > 0) || held == Held::starting;
}
} // namespace enuncy
