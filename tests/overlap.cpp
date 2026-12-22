// Retomada, falhas e recuperação com o Turbo real, só em bancada autorizada. Voz sintética, sem microfone.
#include "clips.hpp"
#include "local.hpp"
#include "metrics.hpp"
#include "shortcuts.hpp"

#include <algorithm>
#include <cstdio>

using namespace enuncy;
using namespace measure;
#define CHECK(expr) do { if (!(expr)) { \
    std::printf("falha na linha %d: %s\n", __LINE__, #expr); return false; } } while (false)

namespace {
struct Child {
    HANDLE process;
    HANDLE mapping;
    Trace* trace;
    Clock::time_point born;
};
std::mutex watch;
std::vector<Child> children;
Sampler* sampler = nullptr;
// Processos criados com outro motor ainda vivo.
int together = 0;
HANDLE next_mapping;
Trace* next_trace;

// O auxiliar abre a medição pelo nome. Cada processo recebe a sua.
void arm(std::size_t index) {
    const auto name = L"Local\\Enuncy.Overlap." + std::to_wstring(GetCurrentProcessId()) + L"." + std::to_wstring(index);
    next_mapping = CreateFileMappingW(INVALID_HANDLE_VALUE, nullptr, PAGE_READWRITE, 0, sizeof(Trace), name.c_str());
    next_trace = static_cast<Trace*>(MapViewOfFile(next_mapping, FILE_MAP_WRITE, 0, 0, sizeof(Trace)));
    SetEnvironmentVariableW(trace_variable, name.c_str());
}
bool alive(const Child& child) { return WaitForSingleObject(child.process, 0) == WAIT_TIMEOUT; }
} // namespace

namespace enuncy {
std::wstring fixture;
void observe(HANDLE process) {
    HANDLE copy{};
    DuplicateHandle(GetCurrentProcess(), process, GetCurrentProcess(), &copy, 0, FALSE, DUPLICATE_SAME_ACCESS);
    std::lock_guard lock(watch);
    together += static_cast<int>(std::count_if(children.begin(), children.end(), alive));
    children.push_back({copy, next_mapping, next_trace, Clock::now()});
    if (sampler) sampler->watch(process);
    // O filho já herdou o nome anterior.
    arm(children.size());
}
void before_payload() {}
}

namespace {
constexpr Id mib = 1024 * 1024;
std::filesystem::path engine;

std::size_t made() {
    std::lock_guard lock(watch);
    return children.size();
}
Child child(std::size_t index) {
    std::lock_guard lock(watch);
    return children[index];
}
bool exited() {
    std::lock_guard lock(watch);
    return std::none_of(children.begin(), children.end(), alive);
}
std::optional<Clock::time_point> at(std::size_t index, volatile LONG64 Trace::* field) {
    if (index >= made()) return {};
    const auto value = InterlockedCompareExchange64(&(child(index).trace->*field), 0, 0);
    return value ? std::optional(Clock::time_point(Clock::duration(value))) : std::nullopt;
}
double ms(Clock::duration time) { return std::chrono::duration<double, std::milli>(time).count(); }

template<class Check>
bool until(Check check, Id limit_ms = 20000) {
    const auto end = GetTickCount64() + limit_ms;
    while (!check()) {
        if (GetTickCount64() > end) return false;
        Sleep(1);
    }
    return true;
}

// Trechos cortados das três falas sintéticas de C9.2.
struct Clip {
    std::size_t samples = 0;
    std::vector<float> audio;
    Audio pcm;
    std::string expected;
};
std::map<std::string, Clip> clips;
void cut(const std::filesystem::path& folder, const char* name, const char* file, double from_s, double to_s) {
    auto pcm = load_pcm(folder / (std::string(file) + ".pcm"));
    const auto begin = (std::min)(pcm.size(), std::size_t(from_s * sample_rate));
    const auto end = to_s ? (std::min)(pcm.size(), std::size_t(to_s * sample_rate)) : pcm.size();
    std::vector<std::int16_t> part(pcm.begin() + begin, pcm.begin() + end);
    auto& clip = clips[name];
    clip.samples = part.size();
    clip.audio = upsample(part);
    clip.pcm = std::make_shared<const std::vector<std::int16_t>>(std::move(part));
}

std::map<std::string, std::vector<Timing>> table;
void note(const std::string& step, std::optional<double> value, bool failed = false) { table[step].push_back({value, failed}); }

BOOL WINAPI bind_key(HWND, int, UINT, UINT) { return TRUE; }
BOOL WINAPI release_key(HWND, int) { return TRUE; }

struct Received {
    Clock::time_point at;
    Clock::duration queue;
    Response response;
};

// Os atalhos, a sessão, a fila e o auxiliar do programa, com a configuração do modo local.
struct Bench {
    const Clip* playing = nullptr;
    int speed = 1, opened = 0;
    std::atomic<bool> played = false;
    std::vector<Received> received;
    Shortcuts input{{bind_key, release_key}, available_memory, local_setup(engine, L"whisper_measured.exe")};
    Bench() {
        input.use_source([this] {
            ++opened;
            return std::make_unique<Player>(playing->audio, played, speed);
        });
        input.use_workers(false, true);
        input.use_preview(true);
        input.enable(nullptr, {});
        input.observe([this](const Scheduler::Completion& done) { received.push_back({Clock::now(), done.queue, done.response}); });
    }
    void press(Action action) { input.execute(action, 42, GetTickCount64()); }
    bool wait(std::function<bool()> check, Id limit_ms = 20000) {
        return until([&] { input.poll(42); return check(); }, limit_ms);
    }
    bool recording() { return input.capture()->view().state == CaptureState::recording; }
    // Inicia ou retoma e espera a fala inteira chegar ao host.
    bool speak(Action action, const char* name, int faster = 1) {
        playing = &clips.at(name);
        speed = faster;
        played = false;
        const int before = opened;
        press(action);
        return wait([&] {
            return opened == before + 1 && played && recording() &&
                input.capture()->view().samples + 640 >= playing->samples;
        }, playing->samples / 16 + 10000);
    }
    bool pause() {
        const auto total = playing->samples;
        press(Action::pause);
        // Nenhuma amostra perdida entre a fonte e o trecho.
        return wait([&] { return !input.capture()->active(); }) && input.capture()->view().samples == total;
    }
    void rest(int time_ms) {
        const auto end = Clock::now() + std::chrono::milliseconds(time_ms);
        wait([&] { return Clock::now() >= end; });
    }
    bool settle() { return wait([&] { return !input.busy(); }, 90000); }
};

// O mesmo caminho, com um trecho isolado.
bool references(std::initializer_list<const char*> names) {
    for (const auto name : names) {
        auto& clip = clips.at(name);
        if (!clip.expected.empty()) continue;
        Bench bench;
        CHECK(bench.speak(Action::start, name) && bench.pause() && bench.settle());
        clip.expected = bench.input.draft().original;
        std::printf("referência %s: %.2f s, %zu bytes de texto\n", name, clip.samples / 16000., clip.expected.size());
        CHECK(!clip.expected.empty() && bench.received.size() == 1 && until(exited));
    }
    return true;
}
std::string joined(std::initializer_list<const char*> names) {
    std::string text;
    for (const auto name : names) text += clips.at(name).expected;
    return text;
}

// Retomar 50 ms após a pausa, com o motor ainda carregando.
bool loading(int) {
    const auto first = made();
    Bench bench;
    CHECK(bench.speak(Action::start, "breve"));
    CHECK(bench.pause());
    bench.rest(50);
    CHECK(!at(first, &Trace::load_end));
    CHECK(bench.speak(Action::pause, "cotidiano") && bench.pause());
    const auto paused = Clock::now();
    CHECK(bench.settle() && bench.received.size() == 2);
    CHECK(bench.input.draft().original == joined({"breve", "cotidiano"}) && made() == first + 2);
    note("carga em curso: pausa ao bruto do segundo", ms(bench.received[1].at - paused));
    return true;
}

// Retomar 50 ms após a pausa de uma fala de 94,5 s, com a inferência em curso, e falar pouco.
bool inferring(int) {
    const auto first = made();
    Bench bench;
    CHECK(bench.speak(Action::start, "longo") && bench.pause());
    bench.rest(50);
    CHECK(at(first, &Trace::load_end) && !at(first, &Trace::run_end));
    CHECK(bench.speak(Action::pause, "minimo") && bench.pause());
    const auto paused = Clock::now();
    CHECK(bench.settle() && bench.received.size() == 2);
    CHECK(bench.input.draft().original == joined({"longo", "minimo"}) && made() == first + 2);
    const auto begin = at(first + 1, &Trace::load_begin), end = at(first + 1, &Trace::load_end);
    CHECK(begin && end);
    note("curto após longo: fila do segundo", ms(bench.received[1].queue));
    note("curto após longo: carga do segundo", ms(*end - *begin));
    note("curto após longo: pausa ao bruto do segundo", ms(bench.received[1].at - paused));
    return true;
}

// Três trechos pendentes, contando o que está no motor. O quarto só entra depois de o primeiro sair.
bool queue(int) {
    const auto first = made();
    Bench bench;
    // Fala adiantada, para a fila encher enquanto a longa ainda é transcrita.
    CHECK(bench.speak(Action::start, "longo", 10) && bench.pause());
    for (int i = 0; i < 2; ++i) CHECK(bench.speak(Action::pause, "minimo", 4) && bench.pause());
    bench.rest(1);
    CHECK(bench.received.empty() && made() == first + 1);
    CHECK(std::wstring_view(bench.input.status()) == L"Processando — aguarde para retomar");
    bench.press(Action::pause);
    bench.rest(20);
    CHECK(bench.opened == 3 && !bench.input.capture()->active());
    CHECK(bench.wait([&] { return bench.received.size() == 1; }));
    CHECK(bench.speak(Action::pause, "breve") && bench.pause());
    CHECK(bench.settle() && bench.received.size() == 4 && made() == first + 4 && bench.opened == 4);
    CHECK(bench.input.draft().original == joined({"longo", "minimo", "minimo", "breve"}));
    note("fila cheia: espera do terceiro", ms(bench.received[2].queue));
    return true;
}

// A fala longa mantém os dois trechos pendentes durante os toques.
bool confirmation(int) {
    Bench bench;
    CHECK(bench.speak(Action::start, "longo", 10) && bench.pause());
    CHECK(bench.speak(Action::pause, "minimo") && bench.pause());
    CHECK(bench.received.empty());
    for (int i = 0; i < 10; ++i) bench.press(Action::confirm);
    CHECK(!bench.input.confirmations());
    CHECK(bench.settle() && bench.received.size() == 2 && bench.input.confirmations() == 1);
    CHECK(bench.received[0].response.text + bench.received[1].response.text == joined({"longo", "minimo"}));
    for (int i = 0; i < 10; ++i) bench.press(Action::confirm);
    bench.rest(100);
    CHECK(bench.input.confirmations() == 1);
    return true;
}

// A edição só existe no núcleo. Mesma sessão, fila e auxiliar, sem os atalhos.
bool edition(int) {
    Resources resources(available_memory, local_setup(engine, L"whisper_measured.exe"));
    Scheduler scheduler([&](Task task, const std::string& text, std::stop_token stop, unsigned timeout, const Audio& audio) {
        return resources.run(task, text, stop, timeout, audio);
    });
    Session session(false);
    session.focus_changed(42);
    session.start(100);
    session.frame(true);
    CHECK(session.pause(200));
    scheduler.sync(session, clips.at("breve").pcm);
    session.resume(300);
    session.frame(true);
    CHECK(session.pause(400));
    scheduler.sync(session, clips.at("minimo").pcm);
    int done = 0;
    session.edit("texto editado ");
    CHECK(until([&] { done += scheduler.poll(session).has_value(); return done == 2; }, 60000));
    CHECK(session.current().editable == "texto editado " && session.current().phase == Phase::editing);
    // Aqui o áudio segue em lote, por isso só se exige texto dos dois trechos, na ordem.
    const auto& segments = session.current().segments;
    CHECK(segments.size() == 2 && !segments[0].text.empty() && !segments[1].text.empty());
    CHECK(session.current().original == segments[0].text + segments[1].text);
    return true;
}

// Esc na carga, na prévia e na inferência.
bool cancellation(int) {
    for (const auto moment : {"carga", "prévia", "inferência"}) {
        const std::string_view name(moment);
        const auto index = made();
        Bench bench;
        if (name == "carga") {
            bench.playing = &clips.at("cotidiano");
            bench.press(Action::start);
            CHECK(bench.wait([&] { return at(index, &Trace::load_begin).has_value(); }));
            bench.rest(300);
            CHECK(!at(index, &Trace::load_end));
        } else if (name == "prévia") {
            bench.playing = &clips.at("cotidiano");
            bench.press(Action::start);
            CHECK(bench.wait([&] { return !bench.input.preview().text().empty(); }));
            // A janela seguinte sai dois segundos depois da anterior.
            const auto seen = bench.input.capture()->view().samples;
            CHECK(bench.wait([&] { return bench.input.capture()->view().samples / 32000 > seen / 32000; }));
        } else {
            CHECK(bench.speak(Action::start, "longo", 10) && bench.pause());
            CHECK(bench.wait([&] { return at(index, &Trace::run_begin).has_value(); }));
            bench.rest(200);
            CHECK(!at(index, &Trace::run_end));
        }
        const auto begin = Clock::now();
        bench.press(Action::cancel);
        CHECK(until(exited, 5000));
        note("Esc na " + std::string(name) + ": até o auxiliar sair", ms(Clock::now() - begin));
        CHECK(bench.settle() && !bench.input.confirmations() && bench.input.draft().original.empty());
        CHECK(!bench.input.retained() && bench.input.transcript().empty() && made() == index + 1);
    }
    return true;
}

// Auxiliar encerrado e suspensão simulada. O áudio fica, e a repetição mantém a ordem.
bool failures(int) {
    for (const auto moment : {"carga", "inferência", "suspensão"}) {
        const std::string_view name(moment);
        const auto index = made();
        const auto first = name == "carga" ? "breve" : "longo";
        Bench bench;
        CHECK(bench.speak(Action::start, first, name == "carga" ? 1 : 10) && bench.pause());
        if (name != "carga") {
            CHECK(bench.wait([&] { return at(index, &Trace::run_begin).has_value(); }));
            bench.rest(200);
        }
        CHECK(!at(index, name == "carga" ? &Trace::load_end : &Trace::run_end));
        if (name == "suspensão") {
            bench.input.suspend();
            CHECK(until(exited, 5000));
            bench.input.wake();
        } else {
            TerminateProcess(child(index).process, 9);
        }
        CHECK(bench.settle() && bench.input.retained() && bench.input.draft().original.empty());
        CHECK(std::wstring_view(bench.input.status()) == L"Transcrição interrompida — repita ou descarte o trecho");
        const auto opened = bench.opened;
        const auto begin = Clock::now();
        bench.press(Action::pause);
        CHECK(bench.settle() && !bench.input.retained() && bench.opened == opened);
        note("repetição após falha na " + std::string(name), ms(Clock::now() - begin));
        CHECK(bench.input.draft().original == joined({first}) && made() == index + 2);
    }
    // Dois trechos pendentes na suspensão voltam na ordem da fala.
    Bench bench;
    CHECK(bench.speak(Action::start, "longo", 10) && bench.pause());
    CHECK(bench.speak(Action::pause, "minimo") && bench.pause() && bench.received.empty());
    bench.input.suspend();
    bench.input.wake();
    CHECK(bench.settle() && bench.input.retained());
    bench.press(Action::pause);
    CHECK(bench.settle() && bench.opened == 2 && bench.input.draft().original == joined({"longo", "minimo"}));
    return true;
}

// Dez pausas e retomadas seguidas, sem esperar o texto anterior.
bool cycles(int) {
    std::this_thread::sleep_for(std::chrono::seconds(2));
    const auto base = sampler->samples().back();
    const auto first = made();
    std::string expected;
    {
        Bench bench;
        for (int i = 0; i < 10; ++i) {
            const auto name = i % 2 ? "minimo" : "breve";
            // Com a fila cheia, a pessoa espera para retomar.
            if (i) CHECK(bench.wait([&] {
                return std::wstring_view(bench.input.status()) != L"Processando — aguarde para retomar"; }, 60000));
            if (i) bench.rest(50);
            CHECK(bench.speak(i ? Action::pause : Action::start, name) && bench.pause());
            expected += clips.at(name).expected;
        }
        CHECK(bench.settle() && bench.received.size() == 10 && bench.input.draft().original == expected);
        CHECK(made() == first + 10);
        bench.press(Action::confirm);
        CHECK(bench.input.confirmations() == 1 && until(exited));
    }
    std::this_thread::sleep_for(std::chrono::seconds(30));
    const auto after = sampler->samples().back();
    const auto self = GetCurrentProcessId();
    const auto before_host = base.processes.at(self).resident, after_host = after.processes.at(self).resident;
    const auto verdict = judge_return(before_host, after_host, 256 * mib, true);
    const auto system = judge_return(base.system.dedicated, after.system.dedicated, 256 * mib, true);
    std::printf("dez ciclos: host %.1f para %.1f MiB, %s. VRAM do sistema %.1f para %.1f MiB, %s\n",
        double(before_host.value_or(0)) / mib, double(after_host.value_or(0)) / mib, name(verdict),
        double(base.system.dedicated.value_or(0)) / mib, double(after.system.dedicated.value_or(0)) / mib, name(system));
    CHECK(verdict == Verdict::approved && system == Verdict::approved);
    return true;
}

bool repeat(const char* name, bool (*scenario)(int), int times) {
    int passed = 0;
    for (int i = 0; i < times; ++i) {
        const auto free = available_memory();
        if (!free.ram || !free.vram || *free.ram < 5120 || *free.vram < 4096) {
            std::printf("interrompido: %llu MiB de RAM e %llu MiB de VRAM livres\n", free.ram.value_or(0), free.vram.value_or(0));
            break;
        }
        passed += scenario(i);
        if (!until(exited)) std::printf("processo restante\n");
        std::fflush(stdout);
    }
    std::printf("%s: %d de %d\n", name, passed, times);
    std::fflush(stdout);
    return passed == times;
}
} // namespace

int wmain(int argc, wchar_t** argv) {
    if (argc != 4) return 2;
    engine = argv[1];
    const std::filesystem::path folder = argv[2];
    const std::wstring_view group = argv[3];
    SetThreadExecutionState(ES_CONTINUOUS | ES_SYSTEM_REQUIRED);
    // Restos de outra bancada não valem aqui.
    for (const auto name : {L"ENUNCY_ENGINE_DIR", L"ENUNCY_MODEL", L"ENUNCY_VAD"}) SetEnvironmentVariableW(name, nullptr);
    cut(folder, "minimo", "cotidiano", 0, 0.8);
    cut(folder, "breve", "cotidiano", 0, 1.3);
    cut(folder, "cotidiano", "cotidiano", 0, 0);
    cut(folder, "longo", "longo", 0, 0);
    if (std::any_of(clips.begin(), clips.end(), [](const auto& c) { return !c.second.samples; })) return 1;
    arm(0);
    Sampler sampling;
    sampler = &sampling;
    sampling.watch(GetCurrentProcess());
    bool ok = references({"minimo", "breve"});
    if (group == L"quick") ok = ok && references({"cotidiano"}) && repeat("carga em curso", loading, 1);
    else if (group == L"resume") {
        ok = ok && references({"cotidiano"}) && repeat("carga em curso", loading, 3) && repeat("edição", edition, 3);
    } else if (group == L"confirm") ok = ok && references({"longo"}) && repeat("confirmação", confirmation, 3);
    else if (group == L"long") ok = ok && references({"longo"}) && repeat("curto após longo", inferring, 3);
    else if (group == L"queue") ok = ok && references({"longo"}) && repeat("fila cheia", queue, 3);
    else if (group == L"cancel") ok = ok && repeat("Esc", cancellation, 3);
    else if (group == L"failures") ok = ok && references({"longo"}) && repeat("falhas", failures, 3);
    else if (group == L"cycles") ok = ok && repeat("dez ciclos", cycles, 1);
    else return 2;
    ok = until(exited) && ok;
    for (const auto& [step, times] : table) {
        const auto s = summarize(times);
        std::printf("%-48s n %zu, falhas %zu, mediana %.0f, máximo %.0f ms\n", step.c_str(), s.n, s.failures,
                    s.median.value_or(-1), s.max.value_or(-1));
    }
    Id ram = ~Id{0}, vram = ~Id{0}, dedicated = 0, shared = 0;
    for (const auto& sample : sampling.samples()) {
        if (sample.ram_free) ram = (std::min)(ram, *sample.ram_free);
        if (sample.vram_free) vram = (std::min)(vram, *sample.vram_free);
        for (const auto& [pid, usage] : sample.processes) {
            dedicated = (std::max)(dedicated, usage.dedicated.value_or(0));
            shared = (std::max)(shared, usage.shared.value_or(0));
        }
    }
    std::printf("processos %zu, simultâneos %d, mínimo livre %llu MiB de RAM e %llu MiB de VRAM, pico por processo %llu dedicada "
                "e %llu compartilhada\n%s\n", made(), together, ram / mib, vram / mib, dedicated / mib, shared / mib,
                ok && !together ? "aprovado" : "reprovado");
    sampler = nullptr;
    return ok && !together ? 0 : 1;
}
