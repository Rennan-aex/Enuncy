#include "fake_source.hpp"
#include "protocol.hpp"
#include "shortcuts.hpp"

#include <cstdio>
#include <filesystem>
#include <map>

using namespace enuncy;
using namespace enuncy::ipc;
#define CHECK(expr) do { if (!(expr)) { \
    std::fprintf(stderr, "falha na linha %d: %s\n", __LINE__, #expr); return __LINE__; } } while (false)

namespace enuncy {
std::wstring fixture;
HANDLE observed{};
int launches{};
void observe(HANDLE process) {
    ++launches;
    if (observed) CloseHandle(observed);
    DuplicateHandle(GetCurrentProcess(), process, GetCurrentProcess(), &observed, 0, FALSE,
                    DUPLICATE_SAME_ACCESS);
}
void before_payload() {}
}

namespace {
constexpr std::size_t frame = Pcm{}.size();
const Task speech{1, 1, 1, 10, 20, Engine::speech};

bool exited() { return observed && WaitForSingleObject(observed, 0) == WAIT_OBJECT_0; }

// A amostra i vale i módulo 32768.
Audio pattern(std::size_t samples) {
    std::vector<std::int16_t> audio(samples);
    for (std::size_t i = 0; i < samples; ++i) audio[i] = static_cast<std::int16_t>(i % 32768);
    return std::make_shared<const std::vector<std::int16_t>>(std::move(audio));
}

std::string accented() {
    std::string text = "a";
    for (int i = 0; i < 4096; ++i) text += "\xC3\xA9";
    return text;
}

// Auxiliar defeituoso, executado em outro processo.
int faulty(const std::wstring& mode) {
    const auto in = GetStdHandle(STD_INPUT_HANDLE), out = GetStdHandle(STD_OUTPUT_HANDLE);
    Header h{};
    CHECK(read_bytes(in, &h, sizeof h) && h.kind == Kind::start && !h.size);
    const Task task{h.id, h.draft, h.revision, h.begin, h.end, Engine::speech};
    if (mode == L"old") {
        auto reply = header(Kind::ready, task);
        reply.protocol = 1;
        CHECK(write_bytes(out, &reply, sizeof reply));
        Sleep(30000);
    }
    CHECK(send(out, Kind::ready, task));
    if (mode == L"stalled") Sleep(30000);
    std::string body;
    do {
        CHECK(read_bytes(in, &h, sizeof h) && h.matches(task));
        body.resize(h.size);
        CHECK(!h.size || read_bytes(in, body.data(), static_cast<DWORD>(h.size)));
        if (mode == L"middle" && h.kind == Kind::block) return 1;
    } while (h.kind == Kind::block);
    CHECK(h.kind == Kind::task);
    if (mode == L"silent") Sleep(30000);
    if (mode == L"preview") {
        CHECK(send(out, Kind::partial, task, "um", 0) && send(out, Kind::partial, task, "dois", 0));
        Sleep(30000);
    }

    std::string text = accented();
    if (mode == L"utf8") text.back() = 'x';
    if (mode == L"largest") text.assign(text_limit, 'x');
    if (mode == L"oversized") text.assign(text_limit + 1, 'x');
    auto sum = totals(text, part_bytes);
    if (mode == L"digest") ++sum.digest;
    if (mode == L"count") ++sum.count;
    CHECK(send(out, Kind::result, task, bytes_of(sum)));
    if (mode == L"oversized" || mode == L"count") Sleep(30000);
    auto part = [&](Id i, Id number) {
        return send(out, Kind::part, task, std::string_view(text).substr(i * part_bytes, part_bytes), number);
    };
    for (Id i = 0; i < sum.count; ++i) {
        if (i + 1 == sum.count) {
            if (mode == L"incomplete") return 1;
            if (mode == L"truncated") {
                const auto cut = header(Kind::part, task, 25);
                CHECK(write_bytes(out, &cut, sizeof cut) && write_bytes(out, "1234567890", 10));
                return 1;
            }
            if (mode == L"excess") {
                CHECK(send(out, Kind::part, task, std::string(part_bytes, 'x'), i));
                Sleep(30000);
            }
        }
        CHECK(part(i, mode == L"repeat" && i == 1 ? 0 : i));
    }
    if (mode == L"before") return 1;
    CHECK(read_bytes(in, &h, sizeof h) && h.matches(task) && h.kind == Kind::receipt);
    body.resize(h.size);
    CHECK(read_bytes(in, body.data(), static_cast<DWORD>(h.size)) && read_totals(body) == sum);
    if (mode == L"after") return 1;
    CHECK(send(out, Kind::shutdown, task));
    // Um segundo recibo faria este processo sair com erro.
    Sleep(50);
    DWORD available{};
    return PeekNamedPipe(in, nullptr, 0, nullptr, &available, nullptr) && available ? 1 : 0;
}

// Percorre fila e sessão até a fala terminar.
std::optional<Scheduler::Completion> finish(Scheduler& scheduler, Session& session, const Audio& audio) {
    scheduler.sync(session, audio);
    while (scheduler.busy()) {
        if (auto done = scheduler.poll(session, audio)) return done;
        Sleep(1);
    }
    return {};
}

int bulk() {
    const auto audio = pattern(segment_limit);
    CHECK(audio->size() == 30000 * frame);
    auto started = GetTickCount64();
    auto result = run_worker(speech, "", {}, 35000, audio);
    std::printf("30000 quadros %llu ms\n", GetTickCount64() - started);
    CHECK(result.failure == Failure::none && result.text == "teste " && result.preview == "teste");
    CHECK(exited());
    // Este auxiliar compara cada amostra antes de responder.
    fixture = L"exact";
    result = run_worker(speech, "", {}, 35000, audio);
    CHECK(result.failure == Failure::none && result.text == accented() && result.text.size() == 8193);
    CHECK(exited());
    // Último bloco e último quadro parciais.
    for (std::size_t samples : {std::size_t{1}, frame * 6 - 1, frame * 6, frame * 6 + 17}) {
        result = run_worker(speech, "", {}, 5000, pattern(samples));
        CHECK(result.failure == Failure::none && result.text == accented() && exited());
    }
    // Áudio alterado é recusado pelo mesmo auxiliar.
    CHECK(run_worker(speech, "", {}, 5000,
        std::make_shared<const std::vector<std::int16_t>>(10, std::int16_t{7})).failure == Failure::engine);
    CHECK(exited());
    return 0;
}

// Conversa diretamente com o auxiliar real, sem o cliente.
struct Peer {
    HANDLE in{}, out{}, process{};
    Peer() {
        wchar_t path[32768];
        GetModuleFileNameW(nullptr, path, 32768);
        auto exe = L"\"" + (std::filesystem::path(path).parent_path() / L"enuncy_speech.exe").wstring() + L"\"";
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
        hang_up();
        CloseHandle(out);
        if (process) {
            if (WaitForSingleObject(process, 0) != WAIT_OBJECT_0) TerminateProcess(process, 99);
            CloseHandle(process);
        }
    }
    void hang_up() {
        if (in) CloseHandle(in);
        in = nullptr;
    }
    bool say(Kind kind, std::string_view body = {}, std::optional<Id> number = {}) {
        return send(in, kind, speech, body, number);
    }
    // Ignora prévias. Tipo zero indica canal fechado.
    Kind hear(std::string* body = nullptr) {
        for (;;) {
            Header h{};
            if (!read_bytes(out, &h, sizeof h) || !h.matches(speech)) return Kind{};
            std::string data(h.size, '\0');
            if (h.size && !read_bytes(out, data.data(), static_cast<DWORD>(h.size))) return Kind{};
            if (h.kind == Kind::partial) continue;
            if (body) *body = std::move(data);
            return h.kind;
        }
    }
    bool open() { return process && say(Kind::start) && hear() == Kind::ready; }
    bool left(DWORD expected) {
        DWORD code{};
        return hear() == Kind{} && WaitForSingleObject(process, 3000) == WAIT_OBJECT_0 &&
            GetExitCodeProcess(process, &code) && code == expected;
    }
    bool refused() { return hear() == Kind::error && left(1); }
};

int helper() {
    const std::string block(block_bytes, 'b');
    auto one = totals(block, block_bytes);
    {
        Peer p; // Percurso correto, com recibo único.
        std::string body;
        CHECK(p.open() && p.say(Kind::block, block, 0) && p.say(Kind::task, bytes_of(one)));
        CHECK(p.hear(&body) == Kind::result);
        const auto text = read_totals(body);
        CHECK(text && *text == totals("teste ", part_bytes));
        CHECK(p.hear(&body) == Kind::part && numbered(body, 0) == "teste ");
        // Continua vivo até o recibo.
        CHECK(WaitForSingleObject(p.process, 50) == WAIT_TIMEOUT);
        CHECK(p.say(Kind::receipt, bytes_of(*text)) && p.hear() == Kind::shutdown && p.left(0));
    }
    {
        Peer p; // Recibo de outro texto.
        CHECK(p.open() && p.say(Kind::task, bytes_of(Totals{})));
        CHECK(p.hear() == Kind::result && p.hear() == Kind::part);
        CHECK(p.say(Kind::receipt, bytes_of(one)) && p.refused());
    }
    {
        Peer p; // Versão antiga.
        auto old = header(Kind::start, speech);
        old.protocol = 1;
        CHECK(write_bytes(p.in, &old, sizeof old) && p.refused());
    }
    {
        Peer p; // Repetido.
        CHECK(p.open() && p.say(Kind::block, block, 0) && p.say(Kind::block, block, 0) && p.refused());
    }
    {
        Peer p; // Salto.
        CHECK(p.open() && p.say(Kind::block, block, 1) && p.refused());
    }
    {
        Peer p; // Meia amostra.
        CHECK(p.open() && p.say(Kind::block, "abc", 0) && p.refused());
    }
    {
        Peer p; // Continuação após bloco parcial.
        CHECK(p.open() && p.say(Kind::block, "ab", 0) && p.say(Kind::block, block, 1) && p.refused());
    }
    {
        Peer p; // Bloco maior que seis quadros, ainda dentro da mensagem.
        CHECK(p.open() && p.say(Kind::block, std::string(block_bytes + 2, 'b'), 0) && p.refused());
    }
    {
        Peer p; // Mensagem acima de 4.096 bytes.
        const auto large = header(Kind::block, speech, limit + 1);
        CHECK(p.open() && write_bytes(p.in, &large, sizeof large) && p.refused());
        Message message;
        CHECK(message.build(Kind::block, speech, std::string(part_bytes, 'x'), 0));
        CHECK(!message.build(Kind::block, speech, std::string(part_bytes + 1, 'x'), 0));
    }
    {
        Peer p; // Totais divergentes.
        ++one.digest;
        CHECK(p.open() && p.say(Kind::block, block, 0) && p.say(Kind::task, bytes_of(one)) && p.refused());
    }
    {
        Peer p; // Truncado.
        const auto cut = header(Kind::block, speech, limit);
        CHECK(p.open() && write_bytes(p.in, &cut, sizeof cut) && write_bytes(p.in, "1234", 4));
        p.hang_up();
        CHECK(p.refused());
    }
    {
        Peer p; // Cancelamento entre blocos.
        CHECK(p.open() && p.say(Kind::block, block, 0) && p.say(Kind::cancel));
        CHECK(p.hear() == Kind::shutdown && p.left(0));
    }
    return 0;
}

int limits() {
    static_assert(CaptureLimits{}.samples == 30000 * frame && segment_limit == 9'600'000);
    // O host recusa antes de criar processo.
    CHECK(run_worker(speech, "", {}, 5000, pattern(segment_limit + frame)).failure == Failure::protocol);
    CHECK(run_worker(speech, "", {}, 5000, pattern(segment_limit + 1)).failure == Failure::protocol);
    CHECK(!launches);
    // O auxiliar também recusa um quadro além do limite.
    Peer p;
    CHECK(p.open());
    const std::string block(block_bytes, 'b');
    for (Id i = 0; i < 5000; ++i) CHECK(p.say(Kind::block, block, i));
    CHECK(p.say(Kind::block, std::string(sizeof(Pcm), 'b'), 5000) && p.refused());
    // Texto no limite exato e um byte além.
    fixture = L"largest";
    auto result = run_worker(speech, "", {}, 5000, pattern(frame));
    CHECK(result.failure == Failure::none && result.text == std::string(text_limit, 'x') && exited());
    fixture = L"oversized";
    result = run_worker(speech, "", {}, 5000, pattern(frame));
    CHECK(result.failure == Failure::protocol && result.text.empty() && exited());
    return 0;
}

int stalled() {
    fixture = L"stalled";
    const auto audio = pattern(segment_limit);
    auto before = GetTickCount64();
    auto result = run_worker(speech, "", {}, 300, audio);
    auto elapsed = GetTickCount64() - before;
    std::printf("prazo em escrita %llu ms\n", elapsed);
    CHECK(result.failure == Failure::timeout && exited() && elapsed >= 280 && elapsed < 3000);
    std::stop_source stop;
    std::jthread later([&] {
        Sleep(200);
        stop.request_stop();
    });
    before = GetTickCount64();
    result = run_worker(speech, "", stop.get_token(), 30000, audio);
    elapsed = GetTickCount64() - before;
    std::printf("cancelamento em escrita %llu ms\n", elapsed);
    CHECK(result.failure == Failure::cancelled && exited() && elapsed < 3000);
    return 0;
}

// Falha antes de validar o texto. Nada entra no rascunho e a repetição entra uma vez.
int fault(const std::wstring& mode) {
    const std::map<std::wstring, Failure> expected{
        {L"old", Failure::protocol}, {L"repeat", Failure::protocol}, {L"excess", Failure::protocol},
        {L"count", Failure::protocol}, {L"digest", Failure::protocol}, {L"utf8", Failure::protocol},
        {L"preview", Failure::protocol}, {L"truncated", Failure::disconnected},
        {L"middle", Failure::disconnected}, {L"incomplete", Failure::disconnected}};
    CHECK(expected.contains(mode));
    // Maior que o pipe, para cobrir a morte durante o envio.
    const auto audio = pattern(frame * 3000);
    Session session(false);
    session.focus_changed(7);
    session.start(10);
    session.frame(true);
    session.pause(20);
    const auto first = *session.current().task;
    CHECK(!session.confirm(21));
    Scheduler scheduler;
    fixture = mode;
    auto done = finish(scheduler, session, audio);
    CHECK(done && done->response.failure == expected.at(mode) && !done->saved && !done->intent);
    CHECK(done->response.text.empty() && exited() && launches == 1);
    CHECK(session.current().original.empty() && !session.current().task);

    fixture = L"exact";
    CHECK(session.retry(10, 20) && !session.retry(10, 20) && session.current().task->id != first.id);
    CHECK(!session.complete(first, "atrasado") && session.current().original.empty());
    done = finish(scheduler, session, audio);
    CHECK(done && done->response.failure == Failure::none && done->saved && exited() && launches == 2);
    CHECK(session.current().original == accented() && session.current().editable == accented());
    // Só o teste ainda guarda a cópia.
    done.reset();
    CHECK(audio.use_count() == 1);
    return 0;
}

// O texto já foi validado. A queda do auxiliar não autoriza repetir o trecho.
int receipt() {
    const auto audio = pattern(frame);
    for (const wchar_t* mode : {L"single", L"before", L"after"}) {
        const bool healthy = mode == std::wstring_view(L"single");
        fixture = mode;
        Session session(false);
        Scheduler scheduler;
        session.focus_changed(7);
        session.start(10);
        session.frame(true);
        session.pause(20);
        const auto task = *session.current().task;
        auto done = finish(scheduler, session, audio);
        CHECK(done && done->saved && exited());
        CHECK(done->response.failure == (healthy ? Failure::none : Failure::shutdown));
        CHECK(session.current().original == accented());
        CHECK(!session.complete(task, accented()) && session.current().original == accented());
        CHECK(!scheduler.busy());
    }
    CHECK(launches == 3);
    return 0;
}

BOOL WINAPI bind_key(HWND, int, UINT, UINT) { return TRUE; }
BOOL WINAPI release_key(HWND, int) { return TRUE; }

// Atalhos e processos reais com fonte falsa.
struct Rig {
    FakeDevice device;
    Shortcuts input{{bind_key, release_key}, [] { return Memory{4096, 2048}; }};
    Id now = 100;

    explicit Rig(CaptureLimits limits = {}) {
        input.use_source(device.factory(), limits);
        input.use_workers(false);
        input.enable(nullptr, {});
    }
    void press(Action action) { input.execute(action, 42, now += 10); }
    bool settle(std::wstring_view text) {
        const auto end = GetTickCount64() + 8000;
        while (GetTickCount64() < end) {
            input.poll(42);
            if (!input.busy() && text == input.status()) return true;
            Sleep(1);
        }
        std::fwprintf(stderr, L"estado: %d\n", int(input.busy()));
        return false;
    }
    bool speak(Action action) {
        press(action);
        device.feed(10);
        const auto end = GetTickCount64() + 5000;
        while (GetTickCount64() < end) {
            input.poll(42);
            if (device.drained() && input.capture()->view().samples >= 1280) return true;
            Sleep(1);
        }
        return false;
    }
};
constexpr auto waiting = L"Transcrição interrompida — repita ou descarte o trecho";

int recover() {
    Rig rig;
    auto& input = rig.input;
    CHECK(rig.speak(Action::start));
    // A falha revoga a confirmação e conserva o áudio.
    fixture = L"middle";
    rig.press(Action::confirm);
    CHECK(rig.settle(waiting) && input.retained() && exited() && !input.confirmations());
    // Confirmar não omite o trecho nem repete sozinho.
    rig.press(Action::confirm);
    CHECK(input.retained() && !input.busy() && launches == 1 && !input.confirmations());
    // Repetir não reabre a fonte. Uma segunda falha ainda conserva a cópia.
    rig.press(Action::pause);
    CHECK(rig.settle(waiting) && input.retained() && launches == 2 && rig.device.attempts == 1);
    fixture.clear();
    rig.press(Action::pause);
    CHECK(!input.retained() && rig.settle(L"Pausa") && !input.retained() && exited());
    CHECK(launches == 3 && rig.device.attempts == 1 && !input.confirmations());

    // Descartar mantém o texto anterior, que pode ser confirmado uma vez.
    CHECK(rig.speak(Action::pause));
    fixture = L"digest";
    rig.press(Action::pause);
    CHECK(rig.settle(waiting));
    input.discard();
    CHECK(!input.retained() && rig.settle(L"Pausa"));
    rig.press(Action::confirm);
    CHECK(rig.settle(L"Repouso") && input.confirmations() == 1);

    // Texto salvo antes da queda libera o áudio. Mouse 4 abre um novo trecho.
    CHECK(rig.speak(Action::start));
    fixture = L"after";
    rig.press(Action::pause);
    CHECK(rig.settle(L"Falha no auxiliar — retome ou cancele") && !input.retained());
    fixture.clear();
    CHECK(rig.speak(Action::pause) && rig.device.attempts == 4);
    rig.press(Action::cancel);
    CHECK(rig.settle(L"Repouso") && !input.retained());

    // Suspender durante a transcrição conserva o áudio para uma nova ação.
    CHECK(rig.speak(Action::start));
    fixture = L"silent";
    const int before = launches;
    rig.press(Action::pause);
    const auto end = GetTickCount64() + 5000;
    while (launches == before && GetTickCount64() < end) {
        input.poll(42);
        Sleep(1);
    }
    CHECK(launches == before + 1);
    input.suspend();
    CHECK(rig.settle(L"Atalhos suspensos") && exited());
    input.wake();
    CHECK(rig.settle(waiting) && input.retained());
    fixture.clear();
    rig.press(Action::pause);
    rig.press(Action::confirm);
    CHECK(rig.settle(L"Repouso") && input.confirmations() == 2 && !input.retained());

    // Esc descarta o áudio retido.
    CHECK(rig.speak(Action::start));
    fixture = L"middle";
    rig.press(Action::pause);
    CHECK(rig.settle(waiting));
    rig.press(Action::cancel);
    CHECK(rig.settle(L"Repouso") && !input.retained() && input.confirmations() == 2);
    CHECK(rig.device.closed() && !rig.device.violations && exited());
    return 0;
}

int pause() {
    // Dez quadros por trecho para não gerar dez minutos de áudio.
    constexpr CaptureLimits small{3000, std::chrono::milliseconds(5000), 10 * frame};
    {
        FakeDevice device;
        Capture capture(device.factory(), small);
        capture.start();
        device.feed(30);
        const auto end = GetTickCount64() + 5000;
        while (capture.poll().state != CaptureState::done && GetTickCount64() < end) Sleep(1);
        CHECK(capture.view().state == CaptureState::done && capture.view().limited);
        CHECK(capture.view().samples == 10 * frame && device.closes == 1);
        const auto audio = capture.take();
        CHECK(audio && audio->size() == 10 * frame && !capture.take());
    }
    Rig rig(small);
    rig.press(Action::start);
    rig.device.feed(30);
    CHECK(rig.settle(L"Limite de dez minutos — confira e retome"));
    CHECK(rig.input.capture()->view().samples == 10 * frame && rig.device.closes == 1);
    CHECK(launches == 1 && exited() && !rig.input.confirmations() && !rig.input.retained());
    // O trecho seguinte começa vazio, sem o aviso anterior.
    {
        std::lock_guard lock(rig.device.mutex);
        rig.device.packets.clear();
    }
    CHECK(rig.speak(Action::pause));
    rig.press(Action::pause);
    CHECK(rig.settle(L"Pausa") && launches == 2);
    rig.press(Action::confirm);
    CHECK(rig.settle(L"Repouso") && rig.input.confirmations() == 1);
    return 0;
}
} // namespace

int wmain(int argc, wchar_t** argv) {
    CHECK(argc >= 2);
    const std::wstring mode = argv[1];
    if (argc == 3 && mode == L"--fixture") return faulty(argv[2]);
    int result = 1;
    if (mode == L"bulk") result = bulk();
    else if (mode == L"helper") result = helper();
    else if (mode == L"limits") result = limits();
    else if (mode == L"stalled") result = stalled();
    else if (mode == L"receipt") result = receipt();
    else if (mode == L"recover") result = recover();
    else if (mode == L"pause") result = pause();
    else result = fault(mode);
    if (observed) CloseHandle(observed);
    return result;
}
