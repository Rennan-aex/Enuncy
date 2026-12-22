#include "fake_source.hpp"
#include "protocol.hpp"
#include "shortcuts.hpp"

#include <algorithm>
#include <cstdio>
#include <filesystem>

using namespace enuncy;
using namespace enuncy::ipc;
#define CHECK(expr) do { if (!(expr)) { \
    std::fprintf(stderr, "falha na linha %d: %s\n", __LINE__, #expr); return __LINE__; } } while (false)

namespace enuncy {
std::wstring fixture;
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

namespace {
constexpr std::size_t frame = Pcm{}.size();
constexpr PreviewKey first{1, 3, 100, 1};

std::size_t launches() {
    std::lock_guard lock(watch);
    return children.size();
}
bool exited() {
    std::lock_guard lock(watch);
    return std::all_of(children.begin(), children.end(),
        [](HANDLE child) { return WaitForSingleObject(child, 0) == WAIT_OBJECT_0; });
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

// O semáforo conta as prévias iniciadas pelo motor falso.
struct Signals {
    std::wstring prefix = L"Local\\Enuncy.Preview." + std::to_wstring(GetCurrentProcessId()) + L".";
    HANDLE loaded = CreateEventW(nullptr, TRUE, FALSE, (prefix + L"loaded").c_str());
    HANDLE gate = CreateEventW(nullptr, TRUE, FALSE, (prefix + L"gate").c_str());
    HANDLE previews = CreateSemaphoreW(nullptr, 0, 1000, (prefix + L"previews").c_str());
    Signals() { SetEnvironmentVariableW(L"ENUNCY_EVENTS", prefix.c_str()); }
    bool ready() { return WaitForSingleObject(loaded, 5000) == WAIT_OBJECT_0; }
    bool started() { return WaitForSingleObject(previews, 5000) == WAIT_OBJECT_0; }
    int count() {
        int total = 0;
        while (WaitForSingleObject(previews, 0) == WAIT_OBJECT_0) ++total;
        return total;
    }
    void reset() {
        ResetEvent(loaded);
        ResetEvent(gate);
        count();
    }
};

void use(const wchar_t* preview, const wchar_t* engine = L"") {
    fixture = L"engine";
    SetEnvironmentVariableW(L"ENUNCY_ENGINE", engine);
    SetEnvironmentVariableW(L"ENUNCY_PREVIEW", preview);
}

// Voz em todo o trecho, diferente em cada janela.
Audio sound(std::size_t samples) {
    std::vector<std::int16_t> audio(samples);
    for (std::size_t i = 0; i < samples; ++i) audio[i] = static_cast<std::int16_t>(2000 + i % 9973);
    return std::make_shared<const std::vector<std::int16_t>>(std::move(audio));
}
Audio slice(const Audio& audio, std::size_t begin, std::size_t end) {
    return std::make_shared<const std::vector<std::int16_t>>(audio->begin() + begin, audio->begin() + end);
}
std::string digest(const Audio& audio) {
    const auto sum = totals({reinterpret_cast<const char*>(audio->data()), audio->size() * 2}, block_bytes);
    return std::to_string(sum.bytes) + " " + std::to_string(sum.digest);
}
// O bruto esperado, sem nenhum contexto de prévia.
std::string heard(const Audio& audio) { return digest(audio) + " [0," + std::to_string(audio->size()) + ")"; }

BOOL WINAPI bind_key(HWND, int, UINT, UINT) { return TRUE; }
BOOL WINAPI release_key(HWND, int) { return TRUE; }
constexpr auto roomy = [] { return Memory{4096, 2048}; };

// Atalhos, captura falsa e processos reais.
struct Rig {
    FakeDevice device;
    Shortcuts input{{bind_key, release_key}, roomy};
    Id now = 100;
    int fed = 0;
    std::vector<Id> shown;
    std::vector<std::string> texts;
    bool regressed = false;

    explicit Rig(bool previews) {
        input.use_source(device.factory());
        input.use_workers(false, true);
        input.use_preview(previews);
        input.enable(nullptr, {});
    }
    void press(Action action) { input.execute(action, 42, now += 10); }
    void poll() {
        input.poll(42);
        const auto& preview = input.preview();
        if (preview.text().empty()) return;
        const auto last = shown.empty() ? 0 : shown.back();
        if (preview.sequence() < last) regressed = true;
        if (preview.sequence() == last) return;
        shown.push_back(preview.sequence());
        texts.push_back(preview.text());
    }
    bool settle(std::wstring_view text) {
        return until([&] { poll(); return !input.busy() && text == input.status(); });
    }
    // Níveis que se repetem só depois de 14,9 s, sempre dentro da faixa de voz.
    void packet() { device.feed(1, {0.1f + 0.0005f * static_cast<float>(fed++ % 1490)}); }
    bool arrived() {
        return until([&] {
            poll();
            return device.drained() && input.capture()->view().samples + frame * 2 >= std::uint64_t(fed) * 160;
        });
    }
    // Entrega o áudio de uma vez.
    bool speak(Action action, int packets) {
        press(action);
        fed = 0;
        for (int i = 0; i < packets; ++i) packet();
        return arrived();
    }
    // Entrega 10 ms de áudio a cada 10 ms.
    bool live(Action action, int packets) {
        press(action);
        fed = 0;
        const auto start = GetTickCount64();
        while (fed < packets) {
            while (fed < packets && Id(fed) * 10 <= GetTickCount64() - start) packet();
            poll();
            Sleep(5);
        }
        return arrived();
    }
};

// Regras de cadência, identidade e ordem, sem processo.
int rules() {
    Preview board;
    CHECK(!board.due(preview_step) && !board.accept({first, "a"}) && !board.active());
    board.begin(1, 3, 100);
    CHECK(!board.due(preview_step - 1) && board.due(preview_step) == preview_step && !board.due(preview_step + 1));
    CHECK((board.key() == PreviewKey{1, 3, 100, 1}));
    // Uma consulta atrasada pede só a janela mais recente.
    CHECK(board.due(5 * preview_step + 7) == 5 * preview_step && board.key().sequence == 5);
    // Respostas invertidas nunca voltam no tempo.
    CHECK(board.accept({{1, 3, 100, 3}, "terceira"}) && board.text() == "terceira");
    CHECK(!board.accept({{1, 3, 100, 2}, "segunda"}) && !board.accept({{1, 3, 100, 3}, "de novo"}));
    CHECK(!board.accept({{1, 3, 100, 6}, "não pedida"}) && !board.accept({{2, 3, 100, 4}, "rascunho"}));
    CHECK(!board.accept({{1, 2, 100, 4}, "versão"}) && !board.accept({{1, 3, 90, 4}, "trecho"}));
    CHECK(board.text() == "terceira" && board.sequence() == 3);
    // Substitui por inteiro, mesmo por um texto menor.
    CHECK(board.accept({{1, 3, 100, 5}, "fim"}) && board.text() == "fim");
    board.fail();
    CHECK(board.failed() && board.text().empty() && !board.due(9 * preview_step));
    CHECK(!board.accept({{1, 3, 100, 5}, "tarde"}));
    board.end();
    CHECK(!board.active() && !board.failed() && !board.accept({first, "a"}));

    // Cem pedidos sem consumidor deixam só o último. A pausa esvazia a fila.
    PreviewFeed feed;
    const auto audio = sound(frame);
    for (Id i = 1; i <= 100; ++i) feed.offer({{1, 3, 100, i}, audio});
    CHECK(audio.use_count() == 2 && !feed.take());
    feed.settle();
    CHECK(audio.use_count() == 1 && !feed.dropped());
    feed.offer({first, audio});
    CHECK(audio.use_count() == 1);
    Transcriber none;
    CHECK(!PreviewFeed{}.serve(none));
    return 0;
}

// Doze segundos em tempo real com motor de 500 ms.
int live() {
    Signals signals;
    use(L"500");
    Rig rig(true);
    CHECK(rig.live(Action::start, 1200));
    std::printf("prévias exibidas %zu, iniciadas %d\n", rig.shown.size(), signals.count());
    CHECK(rig.shown.size() >= 2 && !rig.regressed && rig.input.draft().original.empty());
    // Cada janela tem no máximo seis segundos e substitui a anterior.
    for (std::size_t i = 0; i < rig.shown.size(); ++i) {
        const auto bytes = (std::min<Id>)(rig.shown[i] * preview_step, preview_window) * 2;
        CHECK(rig.texts[i].starts_with(std::to_string(bytes) + " "));
        CHECK(!i || rig.texts[i] != rig.texts[i - 1]);
    }
    rig.press(Action::pause);
    CHECK(!rig.input.preview().active() && rig.input.preview().text().empty());
    CHECK(rig.settle(L"Pausa") && launches() == 1 && exited());
    // Doze segundos inteiros no bruto, sem texto de prévia.
    CHECK(rig.input.draft().original.starts_with("384000 ") && rig.input.draft().original.ends_with(" [0,192000)"));
    CHECK(!rig.input.confirmations() && !rig.device.violations);
    return 0;
}

// O mesmo trecho com motor de cinco segundos. A espera nunca passa de uma janela.
int slow() {
    Signals signals;
    use(L"5000");
    Rig rig(true);
    CHECK(rig.live(Action::start, 1200));
    const auto started = signals.count();
    std::printf("prévias exibidas %zu, iniciadas %d\n", rig.shown.size(), started);
    // Doze segundos comportam no máximo três inferências de cinco.
    CHECK(started >= 1 && started <= 3 && !rig.shown.empty() && rig.shown.size() <= 2 && !rig.regressed);
    // Depois da primeira, pula as janelas vencidas.
    CHECK(rig.shown.size() < 2 || rig.shown[1] >= rig.shown[0] + 2);
    const auto before = GetTickCount64();
    rig.press(Action::pause);
    CHECK(rig.settle(L"Pausa") && GetTickCount64() - before < 3000 && launches() == 1 && exited());
    // Aos doze segundos, uma terceira pode começar pouco antes da pausa.
    CHECK(started + signals.count() <= 3 && rig.input.draft().original.starts_with("384000 "));
    return 0;
}

// Uma retomada editada, sempre com as mesmas amostras.
struct Outcome { std::string original, editable; bool safe = true; int replies = 0; };
Outcome dictate(bool previews) {
    Outcome outcome;
    Resources resources(roomy);
    Session session(false);
    Scheduler scheduler([&](Task task, const std::string& input, std::stop_token stop, unsigned timeout,
                            const Audio& audio) { return resources.run(task, input, stop, timeout, audio); });
    session.focus_changed(7);
    session.start(10);
    for (int part = 0; part < 2; ++part) {
        const Id begin = part ? 30 : 10;
        if (part) {
            session.edit("editado ");
            session.resume(begin);
        }
        const auto before = session.current();
        const auto audio = sound((part ? 9 : 7) * sample_rate + 17);
        resources.prepare(previews);
        Preview board;
        board.begin(session.draft(), session.current().version, begin);
        for (std::size_t mark = preview_step; previews && mark <= audio->size(); mark += preview_step) {
            const auto end = *board.due(mark);
            const auto window = slice(audio, end > preview_window ? end - preview_window : 0, end);
            // Repete enquanto o motor carrega, sem mudar a janela.
            outcome.safe &= until([&] {
                resources.offer({board.key(), window});
                Sleep(20);
                auto reply = resources.reply();
                return reply && board.accept(std::move(*reply));
            });
            outcome.safe &= board.text() == digest(window);
            ++outcome.replies;
            // Uma prévia exibida não toca no rascunho.
            outcome.safe &= session.current().original == before.original &&
                session.current().editable == before.editable && !session.current().task;
        }
        session.frame(true);
        resources.settle();
        session.pause(begin + 10);
        scheduler.sync(session, audio);
        std::optional<Scheduler::Completion> done;
        outcome.safe &= until([&] { done = scheduler.poll(session, audio); return done.has_value(); }) && done->saved;
        outcome.safe &= done && done->response.text == heard(audio);
    }
    outcome.original = session.current().original;
    outcome.editable = session.current().editable;
    return outcome;
}

int same() {
    use(L"0");
    const auto direct = dictate(false), preview = dictate(true);
    CHECK(direct.safe && preview.safe && !direct.replies && preview.replies == 7);
    CHECK(direct.original == preview.original && direct.editable == preview.editable);
    CHECK(preview.editable.starts_with("editado ") && launches() == 4 && exited());
    // O mesmo pelos atalhos, com pausa no meio de uma prévia.
    Signals signals;
    std::string raw[2];
    for (const bool previews : {false, true}) {
        use(L"5000");
        signals.reset();
        Rig rig(previews);
        CHECK(rig.speak(Action::start, 50) && signals.ready());
        for (int i = 50; i < 700; ++i) rig.packet();
        CHECK(rig.arrived() && (!previews || signals.started()));
        rig.press(Action::pause);
        CHECK(rig.settle(L"Pausa"));
        raw[previews] = rig.input.draft().original;
    }
    CHECK(!raw[0].empty() && raw[0] == raw[1] && exited());
    // Sem limpar o contexto, o motor falso contaminaria o bruto. Falha na limpeza retém o áudio.
    use(L"dirty");
    signals.reset();
    Rig rig(true);
    CHECK(rig.speak(Action::start, 50) && signals.ready());
    for (int i = 50; i < 250; ++i) rig.packet();
    CHECK(rig.arrived() && signals.started());
    rig.press(Action::pause);
    CHECK(rig.settle(L"Transcrição interrompida — repita ou descarte o trecho") && rig.input.retained());
    CHECK(rig.input.draft().original.empty());
    rig.press(Action::pause);
    CHECK(rig.settle(L"Pausa") && rig.input.draft().original.ends_with(")") && exited());
    return 0;
}

// Tempo da pausa ao bruto, com uma prévia em andamento ou sem prévia.
int interrupt() {
    Signals signals;
    const auto measure = [&](const wchar_t* mode, bool previews) -> std::optional<Id> {
        std::vector<Id> times;
        for (int i = 0; i < 7; ++i) {
            use(mode);
            signals.reset();
            Rig rig(previews);
            if (!rig.speak(Action::start, 50) || !signals.ready()) return {};
            // A carga termina no auxiliar logo após o sinal.
            Sleep(50);
            for (int j = 50; j < 250; ++j) rig.packet();
            if (!rig.arrived() || (previews && !signals.started())) return {};
            const auto before = std::chrono::steady_clock::now();
            const auto elapsed = [&] {
                return static_cast<Id>(std::chrono::duration_cast<std::chrono::milliseconds>(
                    std::chrono::steady_clock::now() - before).count());
            };
            rig.press(Action::pause);
            // O comando não espera pelo auxiliar.
            if (elapsed() > 200 || !rig.settle(L"Pausa")) return {};
            times.push_back(elapsed());
        }
        std::sort(times.begin(), times.end());
        std::printf("%ls %s: mediana %llu ms, máximo %llu ms\n", mode, previews ? "com prévia" : "direto",
                    times[3], times[6]);
        return times[3];
    };
    const auto direct = measure(L"500", false), brief = measure(L"500", true), lengthy = measure(L"5000", true);
    CHECK(direct && brief && lengthy && launches() == 21 && exited());
    CHECK(*brief <= *direct + 250 && *lengthy <= *direct + 250);

    // Cancelar, suspender e sair não esperam pela inferência nem deixam processo.
    use(L"deaf");
    Rig rig(true);
    for (int i = 0; i < 3; ++i) {
        signals.reset();
        CHECK(rig.speak(Action::start, 50) && signals.ready());
        Sleep(50);
        for (int j = 50; j < 250; ++j) rig.packet();
        CHECK(rig.arrived() && signals.started());
        const auto before = GetTickCount64();
        if (i == 0) rig.press(Action::cancel);
        if (i == 1) {
            rig.input.suspend();
            rig.input.wake();
            rig.press(Action::cancel);
        }
        if (i == 2) rig.input.disable();
        CHECK(GetTickCount64() - before < 500 && until(exited, 900) && !rig.input.preview().active());
        CHECK(until([&] { rig.poll(); return !rig.input.busy(); }) && launches() == std::size_t(22 + i));
    }
    return 0;
}

// Um motor que ignora a interrupção perde o processo. Outro entrega o bruto.
int deaf() {
    Signals signals;
    use(L"deaf");
    Rig rig(true);
    CHECK(rig.speak(Action::start, 50) && signals.ready());
    Sleep(50);
    for (int j = 50; j < 250; ++j) rig.packet();
    CHECK(rig.arrived() && signals.started());
    const auto before = GetTickCount64();
    rig.press(Action::confirm);
    CHECK(rig.settle(L"Repouso"));
    const auto elapsed = GetTickCount64() - before;
    std::printf("motor surdo %llu ms\n", elapsed);
    CHECK(rig.input.confirmations() == 1 && launches() == 2 && exited() && elapsed >= 900 && elapsed < 4000);
    return 0;
}

// A falha da prévia troca o processo ainda durante a fala e não chega ao bruto.
int swap(const wchar_t* mode, bool external) {
    static Signals signals;
    if (external) fixture = mode;
    else use(mode);
    signals.reset();
    const auto before = launches();
    Rig rig(true);
    CHECK(rig.speak(Action::start, 50) && until([&] { return launches() == before + 1; }));
    CHECK(external || signals.ready());
    Sleep(50);
    // O substituto do auxiliar defeituoso usa o motor falso. A troca precede a primeira janela.
    if (external) use(L"0");
    ResetEvent(signals.loaded);
    for (int j = 50; j < 250; ++j) rig.packet();
    CHECK(rig.arrived());
    CHECK(until([&] { rig.poll(); return rig.input.preview().failed(); }));
    CHECK(rig.input.preview().text().empty() && std::wstring_view(rig.input.status()) == L"Gravando");
    CHECK(until([&] { return launches() == before + 2; }) && signals.ready());
    // Sem novas prévias neste trecho.
    signals.count();
    for (int j = 250; j < 500; ++j) rig.packet();
    CHECK(rig.arrived());
    Sleep(50);
    CHECK(!signals.count() && rig.shown.empty());
    rig.press(Action::pause);
    CHECK(rig.settle(L"Pausa") && launches() == before + 2 && exited());
    CHECK(rig.input.draft().original.starts_with("160000 ") && rig.input.draft().original.ends_with(")"));
    return 0;
}

int faults() {
    for (const wchar_t* mode : {L"die", L"throw", L"memory", L"utf8", L"large"})
        if (const auto line = swap(mode, false)) {
            std::fprintf(stderr, "modo %ls\n", mode);
            return line;
        }
    return 0;
}

// Auxiliar que devolve a resposta de outra janela, executado em outro processo.
int faulty(const std::wstring& mode) {
    const auto in = GetStdHandle(STD_INPUT_HANDLE), out = GetStdHandle(STD_OUTPUT_HANDLE);
    std::string body;
    for (;;) {
        Header h{};
        CHECK(read_bytes(in, &h, sizeof h));
        body.resize(h.size);
        CHECK(!h.size || read_bytes(in, body.data(), static_cast<DWORD>(h.size)));
        if (h.kind != Kind::preview) continue;
        Task task{h.id, h.draft, h.revision, h.begin, h.end, Engine::speech};
        if (mode == L"sequence") ++task.id;
        if (mode == L"version") ++task.version;
        if (mode == L"segment") ++task.begin_ms;
        CHECK(send(out, mode == L"kind" ? Kind::partial : Kind::glimpse, task, "de outra janela"));
    }
}

int inverted() {
    for (const wchar_t* mode : {L"sequence", L"version", L"segment", L"kind"})
        if (const auto line = swap(mode, true)) {
            std::fprintf(stderr, "modo %ls\n", mode);
            return line;
        }
    return 0;
}

// Conversa diretamente com o auxiliar, sem o cliente.
struct Peer {
    HANDLE in{}, out{}, process{};
    Task task{1, 1, 3, 100, 100, Engine::speech};
    Peer() {
        wchar_t path[32768];
        GetModuleFileNameW(nullptr, path, 32768);
        auto exe = L"\"" + (std::filesystem::path(path).parent_path() / L"speech_engine.exe").wstring() + L"\"";
        SECURITY_ATTRIBUTES sa{sizeof(sa), nullptr, TRUE};
        HANDLE reader{}, writer{};
        CreatePipe(&reader, &in, &sa, 262144);
        CreatePipe(&out, &writer, &sa, 65536);
        SetHandleInformation(in, HANDLE_FLAG_INHERIT, 0);
        SetHandleInformation(out, HANDLE_FLAG_INHERIT, 0);
        STARTUPINFOW startup{};
        startup.cb = sizeof startup;
        startup.dwFlags = STARTF_USESTDHANDLES;
        startup.hStdInput = reader;
        startup.hStdOutput = startup.hStdError = writer;
        PROCESS_INFORMATION pi{};
        if (CreateProcessW(nullptr, exe.data(), nullptr, nullptr, TRUE, CREATE_NO_WINDOW,
                           nullptr, nullptr, &startup, &pi)) {
            CloseHandle(pi.hThread);
            process = pi.hProcess;
        }
        CloseHandle(reader);
        CloseHandle(writer);
    }
    ~Peer() {
        CloseHandle(in);
        CloseHandle(out);
        if (process) {
            if (WaitForSingleObject(process, 3000) != WAIT_OBJECT_0) TerminateProcess(process, 99);
            CloseHandle(process);
        }
    }
    bool say(Kind kind, std::string_view body = {}, std::optional<Id> number = {}) {
        return send(in, kind, task, body, number);
    }
    Kind hear(std::string* body = nullptr) {
        Header h{};
        if (!read_bytes(out, &h, sizeof h) || !h.matches(task)) return Kind{};
        std::string data(h.size, '\0');
        if (h.size && !read_bytes(out, data.data(), static_cast<DWORD>(h.size))) return Kind{};
        if (body) *body = std::move(data);
        return h.kind;
    }
    bool refused() {
        DWORD code{};
        return hear() == Kind::error && WaitForSingleObject(process, 3000) == WAIT_OBJECT_0 &&
            GetExitCodeProcess(process, &code) && code == 1;
    }
};

int protocol() {
    Signals signals;
    use(L"0");
    const auto audio = sound(3 * block_bytes / 2);
    const std::string_view pcm{reinterpret_cast<const char*>(audio->data()), audio->size() * 2};
    const auto block = pcm.substr(0, block_bytes);
    const auto one = totals(block, block_bytes);
    {
        Peer p; // Interrupção atrasada, segunda janela e transcrição limpa no mesmo processo.
        std::string body;
        CHECK(signals.ready());
        Sleep(50);
        CHECK(p.say(Kind::window, block, 0) && p.say(Kind::preview, bytes_of(one)));
        CHECK(p.hear(&body) == Kind::glimpse && body == std::to_string(one.bytes) + " " + std::to_string(one.digest));
        CHECK(p.say(Kind::cancel));
        ++p.task.id;
        CHECK(p.say(Kind::window, block, 0) && p.say(Kind::preview, bytes_of(one)) && p.hear() == Kind::glimpse);
        CHECK(p.say(Kind::start) && p.hear() == Kind::ready);
        CHECK(p.say(Kind::block, block, 0) && p.say(Kind::task, bytes_of(one)));
        CHECK(p.hear(&body) == Kind::result);
        const auto sum = read_totals(body);
        CHECK(sum && p.hear(&body) == Kind::part && body.substr(sizeof(Id)) == heard(slice(audio, 0, block.size() / 2)));
        CHECK(p.say(Kind::receipt, bytes_of(*sum)) && p.hear() == Kind::shutdown);
    }
    {
        Peer p; // Salto.
        CHECK(p.say(Kind::window, block, 1) && p.refused());
    }
    {
        Peer p; // Troca de identidade no meio da janela.
        CHECK(p.say(Kind::window, block, 0));
        ++p.task.id;
        CHECK(p.say(Kind::window, block, 1));
        --p.task.id;
        CHECK(p.refused());
    }
    {
        Peer p; // Totais divergentes.
        auto wrong = one;
        ++wrong.digest;
        CHECK(p.say(Kind::window, block, 0) && p.say(Kind::preview, bytes_of(wrong)) && p.refused());
    }
    {
        Peer p; // Um bloco além de seis segundos.
        for (Id i = 0; i <= window_limit / block_bytes; ++i) CHECK(p.say(Kind::window, block, i));
        CHECK(p.refused());
    }
    {
        Peer p; // Transcrição sem fim da janela.
        CHECK(p.say(Kind::window, block, 0) && p.say(Kind::start) && p.refused());
    }

    // O cliente recusa janelas inválidas e atende várias em ordem.
    Transcriber speech;
    std::string text;
    CHECK(speech.preview({first, audio}, {}, {}, text) == Failure::protocol && !launches());
    signals.reset();
    CHECK(speech.launch() && signals.ready());
    Sleep(50);
    CHECK(speech.preview({first, sound(6 * sample_rate + 1)}, {}, {}, text) == Failure::protocol);
    CHECK(speech.preview({first, {}}, {}, {}, text) == Failure::protocol);
    for (Id i = 1; i <= 3; ++i) {
        const auto window = sound(i * preview_step);
        CHECK(speech.preview({{1, 3, 100, i}, window}, {}, {}, text) == Failure::none && text == digest(window));
    }
    // Uma janela sem voz não produz texto nem chama o motor.
    signals.count();
    const auto quiet = std::make_shared<const std::vector<std::int16_t>>(preview_step, std::int16_t{5});
    CHECK(speech.preview({{1, 3, 100, 4}, quiet}, {}, {}, text) == Failure::none && text.empty() && !signals.count());
    const Task task{1, 1, 3, 100, 200, Engine::speech};
    CHECK(speech.run(task, {}, 5000, audio).text == heard(audio) && exited());
    // Durante a carga, a resposta vem vazia sem esperar o motor.
    use(L"0", L"late");
    CHECK(speech.launch());
    const auto before = GetTickCount64();
    CHECK(speech.preview({first, audio}, {}, {}, text) == Failure::none && text.empty());
    CHECK(GetTickCount64() - before < 1000);
    SetEvent(signals.gate);
    CHECK(speech.run(task, {}, 5000, audio).text == heard(audio) && exited());
    return 0;
}

// Sem prévia, nenhuma janela chega ao auxiliar. A troca vale no trecho seguinte.
int direct() {
    Signals signals;
    use(L"0");
    Rig rig(false);
    CHECK(rig.speak(Action::start, 50) && signals.ready());
    Sleep(50);
    for (int j = 50; j < 650; ++j) rig.packet();
    CHECK(rig.arrived());
    rig.input.use_preview(true);
    for (int j = 650; j < 900; ++j) rig.packet();
    CHECK(rig.arrived());
    Sleep(100);
    CHECK(!signals.count() && rig.shown.empty() && !rig.input.preview().active());
    rig.press(Action::pause);
    CHECK(rig.settle(L"Pausa") && launches() == 1);
    signals.reset();
    CHECK(rig.speak(Action::pause, 50) && signals.ready());
    Sleep(50);
    for (int j = 50; j < 250; ++j) rig.packet();
    CHECK(rig.arrived() && until([&] { rig.poll(); return !rig.shown.empty(); }));
    // Falha da prévia por falta do motor aparece só na pausa, como em C6.
    rig.press(Action::pause);
    CHECK(rig.settle(L"Pausa") && launches() == 2);
    use(L"0", L"missing");
    signals.reset();
    CHECK(rig.speak(Action::pause, 50) && signals.ready());
    Sleep(50);
    for (int j = 50; j < 250; ++j) rig.packet();
    CHECK(rig.arrived() && !rig.input.preview().failed());
    rig.press(Action::pause);
    CHECK(rig.settle(L"Motor de fala ausente — repita ou descarte o trecho") && !signals.count());
    CHECK(rig.input.retained() && launches() == 3 && exited());
    return 0;
}
} // namespace

int wmain(int argc, wchar_t** argv) {
    CHECK(argc >= 2);
    const std::wstring mode = argv[1];
    if (argc == 3 && mode == L"--fixture") return faulty(argv[2]);
    int result = 1;
    if (mode == L"rules") result = rules();
    else if (mode == L"live") result = live();
    else if (mode == L"slow") result = slow();
    else if (mode == L"inverted") result = inverted();
    else if (mode == L"same") result = same();
    else if (mode == L"interrupt") result = interrupt();
    else if (mode == L"deaf") result = deaf();
    else if (mode == L"faults") result = faults();
    else if (mode == L"protocol") result = protocol();
    else if (mode == L"direct") result = direct();
    for (const auto child : children) CloseHandle(child);
    return result;
}
