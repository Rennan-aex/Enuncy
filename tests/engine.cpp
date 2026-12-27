#include "engine.hpp"
#include "fake_source.hpp"
#include "protocol.hpp"
#include "shortcuts.hpp"

#include <cstdio>
#include <stdexcept>

using namespace enuncy;
using namespace enuncy::ipc;
#define CHECK(expr) do { if (!(expr)) { \
    std::fprintf(stderr, "falha na linha %d: %s\n", __LINE__, #expr); return __LINE__; } } while (false)

namespace enuncy {
std::wstring fixture;
// O auxiliar preparado nasce em outra thread.
std::mutex watch;
std::vector<HANDLE> children;
void observe(HANDLE process) {
    HANDLE copy{};
    DuplicateHandle(GetCurrentProcess(), process, GetCurrentProcess(), &copy, 0, FALSE, DUPLICATE_SAME_ACCESS);
    std::lock_guard lock(watch);
    children.push_back(copy);
}
void before_payload() {}
}

// O executável de teste não carrega motor.
EngineSetup enuncy::make_engine() { return {}; }

namespace {
constexpr std::size_t frame = Pcm{}.size();
const Task speech{1, 1, 1, 10, 20, Engine::speech};

std::size_t launches() {
    std::lock_guard lock(watch);
    return children.size();
}
bool alive(std::size_t index) {
    std::lock_guard lock(watch);
    return index < children.size() && WaitForSingleObject(children[index], 0) == WAIT_TIMEOUT;
}
bool exited() {
    std::lock_guard lock(watch);
    for (const auto child : children)
        if (WaitForSingleObject(child, 0) != WAIT_OBJECT_0) return false;
    return true;
}

template<class Check>
bool until(Check check, Id limit_ms = 8000) {
    const auto end = GetTickCount64() + limit_ms;
    while (!check()) {
        if (GetTickCount64() > end) return false;
        Sleep(1);
    }
    return true;
}
// O auxiliar pode avisar o teste antes de o host contar o processo dele.
bool launched(std::size_t count) { return until([&] { return launches() >= count; }) && launches() == count; }

// Eventos compartilhados com o motor falso.
struct Signals {
    std::wstring prefix = L"Local\\Enuncy.Engine." + std::to_wstring(GetCurrentProcessId()) + L".";
    HANDLE loading = make(L"loading"), gate = make(L"gate"), loaded = make(L"loaded"),
           running = make(L"running"), freed = make(L"freed");
    Signals() { SetEnvironmentVariableW(L"ENUNCY_EVENTS", prefix.c_str()); }
    HANDLE make(const wchar_t* name) { return CreateEventW(nullptr, TRUE, FALSE, (prefix + name).c_str()); }
    void reset() { for (auto handle : {loading, gate, loaded, running, freed}) ResetEvent(handle); }
};
bool set(HANDLE event, DWORD wait = 0) { return WaitForSingleObject(event, wait) == WAIT_OBJECT_0; }

void use(const wchar_t* mode) {
    fixture = L"engine";
    SetEnvironmentVariableW(L"ENUNCY_ENGINE", mode);
}

// Fundo baixo e variado, com voz opcional entre os quadros 20 e 30.
Audio sound(bool voiced, std::size_t samples = 100 * frame) {
    std::vector<std::int16_t> audio(samples);
    for (std::size_t i = 0; i < samples; ++i) audio[i] = static_cast<std::int16_t>(i % 499);
    if (voiced) for (auto i = 20 * frame; i < 30 * frame; ++i) audio[i] = 8000;
    return std::make_shared<const std::vector<std::int16_t>>(std::move(audio));
}

// O que o motor falso responde se recebeu o áudio inteiro.
std::string heard(const Audio& audio, Interval voice) {
    const auto sum = totals({reinterpret_cast<const char*>(audio->data()), audio->size() * 2}, block_bytes);
    return std::to_string(sum.bytes) + " " + std::to_string(sum.digest) +
        " [" + std::to_string(voice.begin) + "," + std::to_string(voice.end) + ")";
}
constexpr Interval margin_voice{5 * frame, 45 * frame};

BOOL WINAPI bind_key(HWND, int, UINT, UINT) { return TRUE; }
BOOL WINAPI release_key(HWND, int) { return TRUE; }
std::atomic<Id> free_ram = 4096;

// Atalhos, captura falsa e processos reais com carga antecipada, como no modo com microfone.
struct Rig {
    FakeDevice device;
    Shortcuts input{{bind_key, release_key}, [] { return Memory{free_ram.load(), 2048}; }};
    Id now = 100;

    Rig() {
        input.use_source(device.factory());
        input.use_workers(false, true);
        input.enable(nullptr, {});
    }
    void press(Action action) { input.execute(action, 42, now += 10); }
    bool status(std::wstring_view text) const { return text == input.status(); }
    bool settle(std::wstring_view text) {
        return until([&] { input.poll(42); return !input.busy() && status(text); });
    }
    bool speak(Action action, float level = 0.5f) {
        press(action);
        device.feed(20, {level});
        return until([&] {
            input.poll(42);
            return device.drained() && input.capture()->view().samples >= 2880;
        });
    }
};
constexpr auto nothing = L"Nenhuma fala detectada — retome ou cancele";
constexpr auto interrupted = L"Transcrição interrompida — repita ou descarte o trecho";

// A carga começa e termina durante a gravação, no mesmo processo que transcreve.
int parallel() {
    Signals signals;
    use(L"late");
    Rig rig;
    CHECK(!launches());
    CHECK(rig.speak(Action::start) && set(signals.loading, 5000));
    CHECK(rig.status(L"Gravando") && launched(1) && !set(signals.loaded));
    SetEvent(signals.gate);
    CHECK(set(signals.loaded, 5000) && rig.status(L"Gravando") && !set(signals.running));
    rig.press(Action::pause);
    CHECK(rig.settle(L"Pausa") && launches() == 1 && exited());
    CHECK(set(signals.running) && set(signals.freed) && !rig.input.retained() && !rig.input.omitted());
    // Cada retomada prepara outro processo.
    signals.reset();
    use(L"");
    CHECK(rig.speak(Action::pause) && set(signals.loaded, 5000) && launched(2));
    rig.press(Action::confirm);
    CHECK(rig.settle(L"Repouso") && rig.input.confirmations() == 1 && launches() == 2 && exited());
    CHECK(rig.device.closed() && !rig.device.violations);
    return 0;
}

// O motor termina de carregar bem depois da pausa.
int late() {
    Signals signals;
    use(L"late");
    {
        Rig rig;
        CHECK(rig.speak(Action::start));
        for (int i = 0; i < 10; ++i) rig.press(Action::confirm);
        CHECK(until([&] { rig.input.poll(42); return rig.status(L"Processando"); }));
        Sleep(200);
        rig.input.poll(42);
        CHECK(rig.status(L"Processando") && !set(signals.running) && !rig.input.confirmations());
        SetEvent(signals.gate);
        CHECK(rig.settle(L"Repouso") && rig.input.confirmations() == 1 && launches() == 1 && exited());
    }
    // Dez minutos entregues enquanto a carga ainda espera chegam inteiros ao motor.
    signals.reset();
    const auto audio = sound(true, segment_limit);
    Transcriber ready;
    CHECK(ready.launch() && set(signals.loading, 5000));
    std::jthread open([&] { Sleep(500); SetEvent(signals.gate); });
    auto result = ready.run(speech, {}, 20000, audio);
    CHECK(result.failure == Failure::none && result.text == heard(audio, margin_voice) && exited());
    CHECK(!ready);
    // Sem fim da carga, o prazo encerra o processo.
    signals.reset();
    use(L"late");
    open.join();
    ResetEvent(signals.gate);
    result = run_worker(speech, "", {}, 300, sound(true));
    CHECK(result.failure == Failure::timeout && result.text.empty() && exited());
    return 0;
}

std::optional<Scheduler::Completion> finish(Scheduler& scheduler, Session& session, const Audio& audio) {
    scheduler.sync(session, audio);
    while (scheduler.busy()) {
        if (auto done = scheduler.poll(session, audio)) return done;
        Sleep(1);
    }
    return {};
}

struct Fault { const wchar_t* mode; Failure failure; };
constexpr Fault faults[]{
    {L"missing", Failure::missing}, {L"memory", Failure::memory}, {L"load_alloc", Failure::memory},
    {L"run_memory", Failure::memory}, {L"device", Failure::device}, {L"load_throw", Failure::engine},
    {L"run_throw", Failure::engine}, {L"blank", Failure::engine}, {L"utf8", Failure::protocol},
    {L"large", Failure::protocol}, {L"die", Failure::disconnected}};

// Cada falha preserva original e edição. A repetição entra uma vez.
int failures() {
    const auto audio = sound(true);
    const auto text = heard(audio, margin_voice);
    for (const auto& [mode, failure] : faults) {
        Session session(false);
        Scheduler scheduler;
        session.focus_changed(7);
        session.start(10);
        session.frame(true);
        session.pause(20);
        use(L"");
        auto done = finish(scheduler, session, audio);
        CHECK(done && done->saved && session.current().original == text);
        session.edit("editado ");
        session.resume(30);
        session.frame(true);
        CHECK(!session.confirm(40));
        use(mode);
        done = finish(scheduler, session, audio);
        if (!done || done->response.failure != failure) std::fprintf(stderr, "modo %ls\n", mode);
        CHECK(done && done->response.failure == failure && done->response.text.empty());
        CHECK(!done->saved && !done->intent && !done->response.silent && exited());
        CHECK(session.current().original == text && session.current().editable == "editado ");
        use(L"");
        CHECK(session.retry(30, 40));
        done = finish(scheduler, session, audio);
        CHECK(done && done->saved && exited());
        CHECK(session.current().original == text + text && session.current().editable == "editado " + text);
    }
    return 0;
}

// Pelos atalhos, a falha retém o áudio, explica o motivo e não reabre a fonte.
int messages() {
    Rig rig;
    auto& input = rig.input;
    int opened = 0;
    const std::pair<const wchar_t*, const wchar_t*> cases[]{
        {L"missing", L"Motor de fala ausente — repita ou descarte o trecho"},
        {L"memory", L"Motor de fala sem memória — repita ou descarte o trecho"},
        {L"device", L"Placa de vídeo indisponível — repita ou descarte o trecho"},
        {L"blank", interrupted}, {L"die", interrupted}};
    for (const auto& [mode, text] : cases) {
        use(mode);
        const auto before = launches();
        CHECK(rig.speak(opened++ ? Action::pause : Action::start));
        rig.press(Action::confirm);
        CHECK(rig.settle(text) && input.retained() && !input.omitted() && !input.confirmations());
        CHECK(launches() == before + 1 && exited());
        rig.press(Action::confirm);
        CHECK(input.retained() && !input.busy());
        use(L"");
        rig.press(Action::pause);
        CHECK(rig.settle(L"Pausa") && !input.retained() && rig.device.attempts == opened);
        CHECK(launches() == before + 2 && exited());
    }
    rig.press(Action::confirm);
    CHECK(rig.settle(L"Repouso") && input.confirmations() == 1);
    return 0;
}

// O texto validado não depende da saída do motor.
int release() {
    // Aqui vale o prazo do produto.
    release_ms = 3000;
    Signals signals;
    use(L"linger");
    const auto audio = sound(true);
    const auto before = GetTickCount64();
    const auto result = run_worker(speech, "", {}, 60000, audio);
    const auto elapsed = GetTickCount64() - before;
    std::printf("saída forçada %llu ms\n", elapsed);
    CHECK(result.failure == Failure::shutdown && result.text == heard(audio, margin_voice));
    CHECK(set(signals.freed) && exited() && elapsed < 10000);
    return 0;
}

// Nenhum auxiliar preparado sobrevive a uma captura sem transcrição. Os comandos não esperam.
int discard() {
    Signals signals;
    use(L"late");
    Rig rig;
    auto& input = rig.input;
    const auto prepared = [&](Action action) {
        signals.reset();
        return rig.speak(action) && set(signals.loading, 5000);
    };
    const auto gone = [&](std::size_t count) { return launched(count) && until(exited); };
    CHECK(prepared(Action::start) && launched(1) && alive(0));
    auto before = GetTickCount64();
    rig.press(Action::cancel);
    CHECK(GetTickCount64() - before < 500 && rig.settle(L"Repouso") && gone(1));

    CHECK(prepared(Action::start));
    rig.device.removal = CaptureError::lost;
    CHECK(rig.settle(L"Microfone desconectado — retome ou cancele") && gone(2));
    rig.device.removal = CaptureError::none;

    CHECK(prepared(Action::pause));
    input.suspend();
    CHECK(rig.settle(L"Atalhos suspensos") && gone(3));
    input.wake();

    // Pausa sem nenhuma amostra.
    signals.reset();
    rig.press(Action::pause);
    CHECK(set(signals.loading, 5000));
    rig.press(Action::pause);
    CHECK(rig.settle(L"Pausa") && gone(4));

    // Cancelar durante a transcrição que ainda espera a carga.
    CHECK(prepared(Action::pause));
    rig.press(Action::pause);
    CHECK(until([&] { input.poll(42); return rig.status(L"Processando"); }));
    rig.press(Action::cancel);
    CHECK(rig.settle(L"Repouso") && gone(5) && !input.retained());

    // Trocas rápidas deixam no máximo o último processo.
    for (int i = 0; i < 5; ++i) {
        rig.press(Action::start);
        rig.press(Action::cancel);
    }
    use(L"");
    before = launches();
    CHECK(rig.settle(L"Repouso") && until(exited));
    CHECK(rig.speak(Action::start));
    rig.press(Action::confirm);
    CHECK(rig.settle(L"Repouso") && input.confirmations() == 1 && until(exited));

    CHECK(rig.speak(Action::start));
    input.disable();
    CHECK(until([&] { return !input.busy() && exited(); }));
    CHECK(rig.device.closed() && !rig.device.violations);
    return 0;
}

// Sem margem, nada é criado durante a captura e a pausa consulta de novo.
int margin_check() {
    use(L"");
    Rig rig;
    free_ram = 2063;
    CHECK(rig.speak(Action::start));
    rig.press(Action::pause);
    CHECK(rig.settle(L"Sem margem de memória — repita ou descarte o trecho"));
    CHECK(!launches() && rig.input.retained());
    free_ram = 2064;
    rig.press(Action::pause);
    CHECK(rig.settle(L"Pausa") && launches() == 1 && rig.device.attempts == 1 && exited());
    // O auxiliar já preparado dispensa a segunda consulta.
    Signals signals;
    CHECK(rig.speak(Action::pause) && set(signals.loaded, 5000));
    free_ram = 0;
    rig.press(Action::confirm);
    CHECK(rig.settle(L"Repouso") && rig.input.confirmations() == 1 && launches() == 2 && exited());
    return 0;
}

// O detector erra e considera silêncio um trecho falado.
int omitted() {
    // Pelo processo, dispensar o detector entrega o trecho inteiro ao motor.
    use(L"");
    const auto quiet = sound(false);
    auto whole = speech;
    whole.whole = true;
    auto result = run_worker(speech, "", {}, 5000, quiet);
    CHECK(result.failure == Failure::none && result.silent && result.text.empty());
    result = run_worker(whole, "", {}, 5000, quiet);
    CHECK(result.failure == Failure::none && !result.silent && result.text == heard(quiet, {0, quiet->size()}));
    // Sem texto do motor, continua silêncio. Com voz detectada, seria falha.
    use(L"blank");
    result = run_worker(whole, "", {}, 5000, quiet);
    CHECK(result.failure == Failure::none && result.silent && result.text.empty());
    CHECK(run_worker(whole, "", {}, 5000).failure == Failure::engine && exited());

    Rig rig;
    auto& input = rig.input;
    use(L"");
    CHECK(rig.speak(Action::start, 0.01f));
    rig.press(Action::confirm);
    CHECK(rig.settle(nothing) && input.omitted() && !input.retained() && !input.confirmations());
    const auto base = launches();
    // A recuperação que falha volta a reter, e a repetição ainda dispensa o detector.
    use(L"memory");
    input.recover();
    CHECK(!input.omitted() && rig.settle(L"Motor de fala sem memória — repita ou descarte o trecho"));
    CHECK(input.retained() && launches() == base + 1);
    use(L"blank");
    rig.press(Action::pause);
    CHECK(rig.settle(nothing) && input.omitted());
    use(L"");
    input.recover();
    CHECK(rig.settle(L"Pausa") && !input.omitted() && !input.retained());
    CHECK(rig.device.attempts == 1 && launches() == base + 3 && !input.confirmations());
    // Sem trecho omitido, o pedido não faz nada.
    input.recover();
    CHECK(!input.busy() && launches() == base + 3);
    rig.press(Action::confirm);
    CHECK(rig.settle(L"Repouso") && input.confirmations() == 1);

    // Suspender conserva. Descartar, retomar, confirmar e cancelar liberam.
    CHECK(rig.speak(Action::start, 0));
    rig.press(Action::pause);
    CHECK(rig.settle(nothing) && input.omitted());
    input.suspend();
    input.recover();
    CHECK(input.omitted() && !input.busy());
    input.wake();
    CHECK(input.omitted());
    input.discard();
    CHECK(!input.omitted() && rig.settle(L"Pausa"));
    CHECK(rig.speak(Action::pause, 0));
    rig.press(Action::pause);
    CHECK(rig.settle(nothing) && input.omitted());
    CHECK(rig.speak(Action::pause) && !input.omitted());
    rig.press(Action::pause);
    CHECK(rig.settle(L"Pausa"));
    CHECK(rig.speak(Action::pause, 0));
    rig.press(Action::pause);
    CHECK(rig.settle(nothing) && input.omitted());
    rig.press(Action::confirm);
    CHECK(rig.settle(L"Repouso") && input.confirmations() == 2 && !input.omitted());
    CHECK(rig.speak(Action::start, 0));
    rig.press(Action::pause);
    CHECK(rig.settle(nothing) && input.omitted());
    rig.press(Action::cancel);
    CHECK(rig.settle(L"Repouso") && !input.omitted() && until(exited));

    // Um detector que sempre falha também pode ser dispensado.
    CHECK(rig.speak(Action::start, 1));
    rig.press(Action::pause);
    CHECK(rig.settle(L"Falha na detecção de fala — repita ou descarte o trecho"));
    CHECK(input.retained() && input.recoverable() && !input.omitted());
    input.recover();
    CHECK(rig.settle(L"Pausa") && !input.retained() && !input.recoverable());
    rig.press(Action::confirm);
    CHECK(rig.settle(L"Repouso") && input.confirmations() == 3 && until(exited));
    return 0;
}

struct Stub final : SpeechEngine {
    std::function<Loaded()> on_load;
    std::function<Transcript()> on_run;
    Loaded load() override { return on_load(); }
    Transcript transcribe(std::span<const std::int16_t>, std::span<const Interval>) override { return on_run(); }
};

// Regras do módulo, sem processo.
int module() {
    const auto loaded = [](Device wanted, std::function<Loaded()> action) {
        auto stub = std::make_unique<Stub>();
        stub->on_load = std::move(action);
        return load({std::move(stub), wanted});
    };
    using enum EngineStatus;
    for (auto wanted : {Device::cpu, Device::gpu})
        for (auto actual : {Device::cpu, Device::gpu})
            CHECK(loaded(wanted, [=] { return Loaded{ready, actual}; }) ==
                  (wanted == actual ? ready : device));
    for (auto status : {missing, memory, failed})
        CHECK(loaded(Device::gpu, [=] { return Loaded{status, Device::cpu}; }) == status);
    CHECK(loaded(Device::gpu, []() -> Loaded { throw std::bad_alloc(); }) == memory);
    CHECK(loaded(Device::gpu, []() -> Loaded { throw 1; }) == failed);

    const auto run = [](std::function<Transcript()> action) {
        Stub stub;
        stub.on_run = std::move(action);
        return transcribe(stub, {}, {});
    };
    CHECK(run([] { return Transcript{ready, "texto"}; }).text == "texto");
    // Texto parcial de uma falha não é aproveitado.
    const auto partial = run([] { return Transcript{memory, "parcial"}; });
    CHECK(partial.status == memory && partial.text.empty());
    CHECK(run([]() -> Transcript { throw std::bad_alloc(); }).status == memory);
    CHECK(run([]() -> Transcript { throw std::runtime_error("x"); }).status == failed);

    // Carga fria de até 40 s, mais 5 s e um quinto da duração.
    static_assert(speech_timeout(0) == 45000 && speech_timeout(sample_rate) == 45200);
    static_assert(speech_timeout(segment_limit) == 165000);
    unsigned given = 0;
    Scheduler scheduler([&](Task, const std::string&, std::stop_token, unsigned timeout, const Audio&) {
        given = timeout;
        return Response{Failure::none, "texto"};
    });
    Session session(false);
    session.focus_changed(7);
    session.start(10);
    session.frame(true);
    session.pause(20);
    CHECK(finish(scheduler, session, sound(true)) && given == speech_timeout(100 * frame));
    return 0;
}

// Auxiliar defeituoso, executado em outro processo.
int faulty(const std::wstring& mode) {
    const auto in = GetStdHandle(STD_INPUT_HANDLE), out = GetStdHandle(STD_OUTPUT_HANDLE);
    Header h{};
    CHECK(read_bytes(in, &h, sizeof h) && h.kind == Kind::start);
    const Task task{h.id, h.draft, h.revision, h.begin, h.end, Engine::speech};
    CHECK(send(out, Kind::ready, task));
    std::string body;
    do {
        CHECK(read_bytes(in, &h, sizeof h) && h.matches(task));
        body.resize(h.size);
        CHECK(!h.size || read_bytes(in, body.data(), static_cast<DWORD>(h.size)));
    } while (h.kind == Kind::block);
    if (mode == L"bare") send(out, Kind::refused, task);
    else if (mode == L"long") send(out, Kind::refused, task, "motivo comprido");
    else send(out, Kind::refused, task, bytes_of(mode == L"ready" ? EngineStatus::ready : EngineStatus{99}));
    Sleep(30000);
    return 1;
}

int protocol() {
    for (const wchar_t* mode : {L"bare", L"long", L"ready", L"unknown"}) {
        fixture = mode;
        const auto result = run_worker(speech, "", {}, 5000, sound(true));
        CHECK(result.failure == Failure::protocol && result.text.empty() && exited());
    }
    // Um auxiliar preparado atende um só trecho.
    use(L"");
    Transcriber ready;
    CHECK(!ready && ready.run(speech, {}, 5000, sound(true)).failure == Failure::protocol);
    CHECK(ready.launch() && ready.run(speech, {}, 5000, sound(true)).failure == Failure::none && !ready);
    CHECK(ready.run(speech, {}, 5000, sound(true)).failure == Failure::protocol && exited());
    return 0;
}
} // namespace

int wmain(int argc, wchar_t** argv) {
    CHECK(argc >= 2);
    const std::wstring mode = argv[1];
    if (argc == 3 && mode == L"--fixture") return faulty(argv[2]);
    int result = 1;
    if (mode == L"parallel") result = parallel();
    else if (mode == L"late") result = late();
    else if (mode == L"failures") result = failures();
    else if (mode == L"messages") result = messages();
    else if (mode == L"release") result = release();
    else if (mode == L"discard") result = discard();
    else if (mode == L"margin") result = margin_check();
    else if (mode == L"omitted") result = omitted();
    else if (mode == L"module") result = module();
    else if (mode == L"protocol") result = protocol();
    for (const auto child : children) CloseHandle(child);
    return result;
}
