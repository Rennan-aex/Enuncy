// Turbo real com a placa disputada por um ocupante próprio. Só em bancada autorizada, porque o vídeo pode engasgar.
// Voz sintética, sem microfone.
#include "bench.hpp"
#include "occupier.hpp"

#include <array>

namespace {
// Folga exigida antes de criar o auxiliar.
constexpr Id needed = vram_floor + *turbo_profile.speech.vram;
// Memória compartilhada normal do driver, medida em C9.3.
constexpr Id shared_normal = 76;
int migrated = 0, texts = 0, refusals = 0;

std::optional<Id> free_vram() { return available_memory().vram; }

class Occupier {
    HANDLE mapping_{}, job_{};
    PROCESS_INFORMATION process_{};
    Occupancy* orders_{};
    Id start_ = 0;
public:
    Occupier() {
        static int count = 0;
        start_ = free_vram().value_or(0);
        const auto name = L"Local\\Enuncy.Occupier." + std::to_wstring(GetCurrentProcessId()) + L"." + std::to_wstring(count++);
        mapping_ = CreateFileMappingW(INVALID_HANDLE_VALUE, nullptr, PAGE_READWRITE, 0, sizeof(Occupancy), name.c_str());
        orders_ = static_cast<Occupancy*>(MapViewOfFile(mapping_, FILE_MAP_WRITE, 0, 0, sizeof(Occupancy)));
        wchar_t path[32768]{};
        GetModuleFileNameW(nullptr, path, 32768);
        const auto executable = std::filesystem::path(path).replace_filename(L"gpu_occupier.exe").wstring();
        auto command = L"\"" + executable + L"\" " + name + L" " + std::to_wstring(GetCurrentProcessId()) + L" 420";
        // Encerrar a bancada encerra o ocupante, mesmo que ele não responda.
        job_ = CreateJobObjectW(nullptr, nullptr);
        JOBOBJECT_EXTENDED_LIMIT_INFORMATION limits{};
        limits.BasicLimitInformation.LimitFlags = JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE;
        SetInformationJobObject(job_, JobObjectExtendedLimitInformation, &limits, sizeof limits);
        STARTUPINFOW startup{sizeof startup};
        if (!CreateProcessW(executable.c_str(), command.data(), nullptr, nullptr, FALSE, CREATE_NO_WINDOW | CREATE_SUSPENDED,
                            nullptr, nullptr, &startup, &process_)) return;
        if (!AssignProcessToJobObject(job_, process_.hProcess)) {
            TerminateProcess(process_.hProcess, 1);
            return;
        }
        sampler->watch(process_.hProcess);
        ResumeThread(process_.hThread);
    }
    Occupier(const Occupier&) = delete;
    ~Occupier() {
        CloseHandle(job_);
        if (process_.hProcess) WaitForSingleObject(process_.hProcess, 10000);
        CloseHandle(process_.hThread);
        CloseHandle(process_.hProcess);
        UnmapViewOfFile(orders_);
        CloseHandle(mapping_);
        // O próximo caso parte da placa livre.
        until([&] { Sleep(50); return free_vram().value_or(0) + 128 >= start_; }, 10000);
    }
    // O ocupante precisa durar até o texto, ou o caso não testou nada.
    bool lasted() const {
        if (running()) return true;
        DWORD code = 0;
        GetExitCodeProcess(process_.hProcess, &code);
        std::printf("  o ocupante saiu antes do texto, código %lu\n", code);
        return false;
    }
    bool running() const { return process_.hProcess && WaitForSingleObject(process_.hProcess, 0) == WAIT_TIMEOUT; }
    bool ready() const { return until([&] { return !running() || orders_->ready; }, 15000) && running(); }
    void compute(bool on) { InterlockedExchange(&orders_->compute, on); }
    LONG dispatches() const { return orders_->dispatches; }
    LONG slice() const { return orders_->slice; }
    DWORD pid() const { return process_.dwProcessId; }
    // Deixa livre entre least e most, em duas leituras seguidas. O resto do sistema oscila.
    bool leave(Id least, Id most, Id limit_ms = 15000) {
        int steady = 0;
        const auto middle = LONG64(least + most) / 2;
        return until([&] {
            if (!running()) return true;
            const auto free = free_vram();
            if (!free) return false;
            if (*free >= least && *free <= most) {
                Sleep(40);
                return ++steady == 2;
            }
            steady = 0;
            const auto held = LONG64(orders_->held);
            const auto target = (std::max)(LONG64{0}, held + (LONG64(*free) - middle) / occupier_step * occupier_step);
            InterlockedExchange(&orders_->target, LONG(target));
            until([&] { return !running() || orders_->held == LONG(target); }, 10000);
            Sleep(60);
            return false;
        }, limit_ms) && running();
    }
    // Ocupa em um só passo, sem esperar o contador estabilizar.
    bool fill(Id least) {
        const auto free = free_vram();
        if (!free) return false;
        const auto target = LONG(orders_->held + (*free > least ? (*free - least) / occupier_step * occupier_step : 0));
        InterlockedExchange(&orders_->target, target);
        return until([&] { return !running() || orders_->held == target; }, 15000) && running();
    }
    bool release() {
        InterlockedExchange(&orders_->target, 0);
        return until([&] { return !running() || !orders_->held; }, 10000) &&
            until([&] { Sleep(50); return free_vram().value_or(0) + 128 >= start_; }, 10000);
    }
};

// Tudo que o programa leu ao decidir.
std::mutex probes_lock;
std::vector<Memory> probes;
Memory recorded() {
    const auto memory = available_memory();
    std::lock_guard lock(probes_lock);
    probes.push_back(memory);
    return memory;
}
void forget() {
    std::lock_guard lock(probes_lock);
    probes.clear();
}
// Falso se alguma leitura ficou fora do intervalo pretendido.
bool within(Id least, Id most) {
    std::lock_guard lock(probes_lock);
    return !probes.empty() && std::all_of(probes.begin(), probes.end(),
        [&](const Memory& m) { return m.vram && *m.vram >= least && *m.vram <= most; });
}

// Só para o auxiliar criado por esta bancada. Fixa o instante da ocupação.
bool freeze(HANDLE process, bool stop) {
    using Call = LONG(NTAPI*)(HANDLE);
    const auto call = reinterpret_cast<Call>(reinterpret_cast<void*>(
        GetProcAddress(GetModuleHandleW(L"ntdll.dll"), stop ? "NtSuspendProcess" : "NtResumeProcess")));
    return call && call(process) >= 0;
}

int faster(const char* name) { return std::string_view(name) == "longo" ? 10 : 1; }
std::string label(const char* condition, const char* name, const char* metric) {
    return std::string(condition) + ", " + name + ": " + metric;
}

// Pico de memória compartilhada dos auxiliares criados a partir de first.
void migration(const char* condition, const char* name, std::size_t first) {
    Id shared = 0, dedicated = 0;
    bool seen = false;
    for (const auto& sample : sampler->samples())
        for (auto i = first; i < made(); ++i)
            if (const auto it = sample.processes.find(GetProcessId(child(i).process)); it != sample.processes.end()) {
                seen |= it->second.shared.has_value();
                shared = (std::max)(shared, it->second.shared.value_or(0));
                dedicated = (std::max)(dedicated, it->second.dedicated.value_or(0));
            }
    const bool moved = shared > (shared_normal + 1) * mib;
    migrated += moved;
    std::printf("  %s, %s: dedicada %llu, compartilhada %llu MiB%s\n", condition, name, dedicated / mib, shared / mib,
        !seen ? ", sem leitura" : moved ? ", migração, folga reprovada" : "");
}

// Texto correto, ou recusa com áudio retido e recuperado depois de liberar a placa, sem reabrir a fonte.
bool resolved(const char* condition, const char* name, Bench& bench, Occupier& occupier, std::size_t first,
              Clock::time_point paused) {
    CHECK(bench.settle(240000) && !bench.received.empty());
    const auto& expected = clips.at(name).expected;
    const auto failure = bench.received.back().response.failure;
    migration(condition, name, first);
    const auto left = available_memory();
    std::printf("  livres ao fim: %llu MiB de RAM e %llu MiB de VRAM\n", left.ram.value_or(0), left.vram.value_or(0));
    CHECK(occupier.lasted());
    if (failure == Failure::none) {
        ++texts;
        note(label(condition, name, "pausa ao bruto"), ms(bench.received.back().at - paused));
        CHECK(!bench.input.retained() && bench.input.draft().original == expected);
        return true;
    }
    ++refusals;
    std::printf("  %s, %s: recusado, motivo %d\n", condition, name, int(failure));
    CHECK(bench.input.retained() && bench.input.draft().original.empty() && !bench.input.confirmations());
    CHECK(until(exited) && occupier.release());
    const auto opened = bench.opened;
    const auto begin = Clock::now();
    bench.press(Action::pause);
    CHECK(bench.settle() && !bench.input.retained() && bench.opened == opened);
    CHECK(bench.input.draft().original == expected);
    note(label(condition, name, "repetição após liberar"), ms(Clock::now() - begin));
    return true;
}

bool speaking(const char* condition, const char* name, bool compute) {
    const auto first = made();
    std::optional<Occupier> occupier;
    if (compute) {
        occupier.emplace();
        CHECK(occupier->ready());
        occupier->compute(true);
        CHECK(until([&] { return occupier->dispatches() > 50 || !occupier->running(); }) && occupier->running());
    }
    Bench bench;
    std::optional<Clock::time_point> shown;
    const auto before = occupier ? occupier->dispatches() : 0;
    const auto begin = Clock::now();
    // A primeira prévia é observada pelo mesmo laço que consulta o host.
    bench.playing = &clips.at(name);
    bench.press(Action::start);
    CHECK(bench.wait([&] {
        if (!shown && !bench.input.preview().text().empty()) shown = Clock::now();
        return bench.played && bench.recording() && bench.input.capture()->view().samples + 640 >= bench.playing->samples;
    }, bench.playing->samples / 16 + 10000));
    CHECK(bench.pause());
    const auto paused = Clock::now();
    CHECK(bench.settle(240000) && bench.received.size() == 1);
    CHECK(bench.received[0].response.failure == Failure::none);
    CHECK(bench.input.draft().original == clips.at(name).expected && made() == first + 1);
    const auto load = at(first, &Trace::load_begin), loaded = at(first, &Trace::load_end);
    CHECK(load && loaded);
    note(label(condition, name, "carga"), ms(*loaded - *load));
    note(label(condition, name, "primeira prévia"), shown ? std::optional(ms(*shown - begin)) : std::nullopt);
    note(label(condition, name, "pausa ao bruto"), ms(bench.received[0].at - paused));
    migration(condition, name, first);
    if (occupier) {
        CHECK(occupier->running() && occupier->dispatches() > before);
        std::vector<Timing> use;
        for (const auto& sample : sampler->samples())
            if (const auto it = sample.processes.find(occupier->pid()); it != sample.processes.end() && it->second.gpu)
                use.push_back({*it->second.gpu});
        std::printf("  ocupante: %ld cálculos, %.1f ms cada com a placa livre, GPU mediana %.0f%%\n", occupier->dispatches() - before,
            occupier->slice() / 1000., summarize(use).median.value_or(-1));
    }
    return true;
}

// No limite, aceita. Se o sistema mexer na folga no meio, a tentativa não vale e é refeita.
bool limit(const char* name) {
    for (int attempt = 0; attempt < 5; ++attempt) {
        const auto first = made();
        Occupier occupier;
        CHECK(occupier.ready() && occupier.leave(needed, needed + 48));
        forget();
        Bench bench(recorded);
        CHECK(bench.speak(Action::start, name, faster(name)) && bench.pause());
        const auto paused = Clock::now();
        if (!within(needed, needed + 96)) {
            std::printf("  a folga oscilou, tentativa refeita\n");
            bench.press(Action::cancel);
            CHECK(bench.settle() && until(exited));
            continue;
        }
        CHECK(made() == first + 1);
        CHECK(resolved("no limite", name, bench, occupier, first, paused));
        // Aceito pela folga, então o texto é obrigatório.
        CHECK(bench.received.size() == 1);
        return true;
    }
    std::printf("folga instável em cinco tentativas\n");
    return false;
}
bool below(const char* name) {
    for (int attempt = 0; attempt < 5; ++attempt) {
        const auto first = made();
        Occupier occupier;
        CHECK(occupier.ready() && occupier.leave(needed - 80, needed - 32));
        forget();
        Bench bench(recorded);
        CHECK(bench.speak(Action::start, name, faster(name)) && bench.pause() && bench.settle());
        if (!within(needed - 160, needed - 1)) {
            std::printf("  a folga oscilou, tentativa refeita\n");
            bench.press(Action::cancel);
            CHECK(bench.settle() && until(exited));
            continue;
        }
        CHECK(made() == first && bench.received.size() == 1);
        CHECK(bench.received[0].response.failure == Failure::resources);
        CHECK(std::wstring_view(bench.input.status()) == L"Sem margem de memória — repita ou descarte o trecho");
        return resolved("abaixo do limite", name, bench, occupier, first, Clock::now());
    }
    std::printf("folga instável em cinco tentativas\n");
    return false;
}

// O auxiliar fica parado enquanto o ocupante enche a placa. Na inferência, a memória dele já está reservada.
constexpr Id crowded = 256;
// O auxiliar pede cerca de 1.900 MiB. Faltar mais que isso leva o ocupante a consumir a RAM de segurança.
constexpr Id short_load = 1024;
bool loading(const char* name) {
    const auto first = made();
    Occupier occupier;
    CHECK(occupier.ready());
    std::atomic<int> filled = 0;
    {
        std::lock_guard lock(watch);
        born = [&](HANDLE process) {
            // A consulta já aprovou a carga.
            const bool stopped = freeze(process, true);
            const bool full = occupier.fill(short_load);
            filled = stopped && full && freeze(process, false) ? 1 : -1;
        };
    }
    Bench bench;
    const bool spoken = bench.speak(Action::start, name, faster(name)) && bench.wait([&] { return filled != 0; }, 30000);
    {
        std::lock_guard lock(watch);
        born = {};
    }
    CHECK(spoken && filled == 1 && bench.pause());
    return resolved("antes da carga", name, bench, occupier, first, Clock::now());
}
bool inferring(const char* name) {
    const auto first = made();
    Occupier occupier;
    CHECK(occupier.ready());
    Bench bench;
    CHECK(bench.speak(Action::start, name, faster(name)) && bench.pause());
    const auto paused = Clock::now();
    CHECK(bench.wait([&] { return at(first, &Trace::run_begin).has_value(); }));
    const auto process = child(first).process;
    CHECK(freeze(process, true));
    const bool early = !at(first, &Trace::run_end);
    const bool full = occupier.fill(crowded);
    const auto resumed = freeze(process, false);
    CHECK(early && full && resumed);
    return resolved("durante a inferência", name, bench, occupier, first, paused);
}

bool each(const char* condition, const std::function<bool(const char*)>& scenario, int times) {
    int passed = 0, total = 0;
    for (const auto name : {"curto", "cotidiano", "longo"})
        for (int i = 0; i < times; ++i) {
            ++total;
            const auto free = available_memory();
            if (!free.ram || !free.vram || *free.ram < 5120 || *free.vram < 4096) {
                std::printf("interrompido: %llu MiB de RAM e %llu MiB de VRAM livres\n", free.ram.value_or(0), free.vram.value_or(0));
                continue;
            }
            passed += scenario(name);
            if (!until(exited)) std::printf("processo restante\n");
            std::fflush(stdout);
        }
    std::printf("%s: %d de %d\n", condition, passed, total);
    std::fflush(stdout);
    return passed == total;
}
} // namespace

int wmain(int argc, wchar_t** argv) {
    if (argc != 4) return 2;
    const std::wstring_view group = argv[3];
    const std::array<std::wstring_view, 7> groups{L"probe", L"free", L"compute", L"limit", L"below", L"load", L"infer"};
    if (std::find(groups.begin(), groups.end(), group) == groups.end()) return 2;
    engine = argv[1];
    const std::filesystem::path folder = argv[2];
    SetThreadExecutionState(ES_CONTINUOUS | ES_SYSTEM_REQUIRED);
    for (const auto name : {L"ENUNCY_ENGINE_DIR", L"ENUNCY_MODEL", L"ENUNCY_VAD"}) SetEnvironmentVariableW(name, nullptr);
    for (const auto name : {"curto", "cotidiano", "longo"}) cut(folder, name, name, 0, 0);
    if (std::any_of(clips.begin(), clips.end(), [](const auto& c) { return !c.second.samples; })) return 1;
    arm(0);
    Sampler sampling;
    sampler = &sampling;
    sampling.watch(GetCurrentProcess());
    // Referências com a placa livre.
    bool ok = references({"curto", "cotidiano", "longo"}, 10);
    if (group == L"probe")
        ok = ok && loading("curto") && loading("cotidiano") && inferring("curto") && speaking("cálculo", "curto", true);
    else if (group == L"free") ok = ok && each("placa livre", [](const char* n) { return speaking("livre", n, false); }, 1);
    else if (group == L"compute") ok = ok && each("cálculo contínuo", [](const char* n) { return speaking("cálculo", n, true); }, 3);
    else if (group == L"limit") ok = ok && each("no limite", limit, 3);
    else if (group == L"below") ok = ok && each("abaixo do limite", below, 3);
    else if (group == L"load") ok = ok && each("ocupada antes da carga", loading, 3);
    else ok = ok && each("ocupada durante a inferência", inferring, 3);
    ok = until(exited) && ok;
    std::printf("textos %d, recusas %d, partidas com migração %d\n", texts, refusals, migrated);
    report(sampling, ok);
    sampler = nullptr;
    return ok && !together ? 0 : 1;
}
