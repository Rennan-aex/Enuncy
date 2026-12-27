#include "fake_source.hpp"
#include "shortcuts.hpp"

#include <algorithm>
#include <cstdio>
#include <semaphore>

using namespace enuncy;
#define CHECK(expr) do { if (!(expr)) { \
    std::fprintf(stderr, "falha na linha %d: %s\n", __LINE__, #expr); return __LINE__; } } while (false)

namespace enuncy {
std::wstring fixture;
std::mutex watch;
std::vector<HANDLE> children;
// Um auxiliar de fala criado com outro ainda vivo indicaria dois motores na memória.
std::atomic<int> overlaps = 0;
void observe(HANDLE process) {
    HANDLE copy{};
    DuplicateHandle(GetCurrentProcess(), process, GetCurrentProcess(), &copy, 0, FALSE, DUPLICATE_SAME_ACCESS);
    std::lock_guard lock(watch);
    for (const auto child : children)
        if (WaitForSingleObject(child, 0) == WAIT_TIMEOUT) ++overlaps;
    children.push_back(copy);
}
void before_payload() {}
}

namespace {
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

// Sessão com relógio falso.
struct Clock {
    Session s;
    Id now = 1000;
    explicit Clock(bool review = false, bool require_pause = false) : s(require_pause, review) {
        s.focus_changed(7);
    }
    void speak(Id length = 300) {
        s.frame(true);
        now += length;
    }
    Task pause() {
        s.pause(now);
        return *s.current().task;
    }
    void resume(Id after = 50) { s.resume(now += after); }
    // Dois trechos pendentes. O segundo começa 50 ms depois da pausa do primeiro.
    std::pair<Task, Task> two() {
        s.start(now);
        speak();
        const auto first = pause();
        resume();
        speak();
        return {first, pause()};
    }
};

// Retomada após 50 ms com os finais nas duas ordens.
int order() {
    for (const bool inverted : {false, true}) {
        Clock c;
        auto& s = c.s;
        const auto [first, second] = c.two();
        CHECK(second.begin_ms == first.end_ms + 50 && first.id != second.id && first.version != second.version);
        CHECK(s.expects(first) && s.expects(second) && s.current().phase == Phase::paused);
        CHECK(!s.complete(inverted ? second : first, inverted ? "dois " : "um "));
        CHECK(s.current().original == (inverted ? "dois " : "um ") && s.current().phase == Phase::paused);
        CHECK(!s.complete(inverted ? first : second, inverted ? "um " : "dois "));
        CHECK(s.current().original == "um dois " && s.current().editable == "um dois ");
        CHECK(!s.current().task && s.current().phase == Phase::editing);
        // Retorno repetido, com identidade trocada ou intervalo alheio não entra.
        auto swapped = first;
        swapped.id = second.id;
        CHECK(!s.complete(first, "x") && !s.complete(second, "x") && !s.complete(swapped, "x"));
        CHECK(s.current().original == "um dois " && s.confirm(c.now)->text == "um dois ");
    }
    // O primeiro final chega durante a gravação do segundo trecho.
    Clock c(true);
    auto& s = c.s;
    s.start(c.now);
    c.speak();
    const auto first = c.pause();
    c.resume();
    CHECK(s.current().phase == Phase::dictating && s.expects(first));
    s.frame(true);
    CHECK(!s.complete(first, "um "));
    CHECK(s.current().phase == Phase::dictating && s.current().original == "um " && !s.current().task);
    c.now += 300;
    const auto second = c.pause();
    CHECK(second.end_ms == c.now && !s.complete(second, "dois "));
    // Só o trecho mais recente é revisado, depois de todos os textos.
    CHECK(s.current().phase == Phase::reviewing && s.current().task->begin_ms == second.begin_ms);
    CHECK(s.latest(1) == "dois ");

    // Com finais invertidos, a revisão espera o primeiro e continua sendo a do segundo.
    Clock d(true);
    const auto [one, two] = d.two();
    CHECK(!d.s.confirm(d.now) && !d.s.complete(two, "dois ") && d.s.current().phase == Phase::pending);
    CHECK(d.s.complete(one, "um ")->text == "um dois ");
    Clock f(true);
    const auto [before, after] = f.two();
    CHECK(!f.s.complete(after, "dois ") && !f.s.complete(before, "um ") && f.s.current().phase == Phase::reviewing);
    const auto review = *f.s.current().task;
    CHECK(review.engine == Engine::review && review.begin_ms == after.begin_ms && f.s.latest(1) == "dois");
    CHECK(!f.s.complete(review, "Dois.") && f.s.current().suggestion == "Dois." && f.s.confirm(f.now)->text == "um dois ");

    // Três trechos na ordem 3, 1, 2.
    Clock e;
    const auto [x, y] = e.two();
    e.resume();
    e.speak();
    const auto z = e.pause();
    CHECK(!e.s.complete(z, "3") && !e.s.complete(x, "1") && !e.s.complete(y, "2"));
    CHECK(e.s.current().original == "123" && e.s.current().editable == "123");
    return 0;
}

// Editar durante a espera. O retorno vale só para o original.
int edit() {
    Clock c(true);
    auto& s = c.s;
    const auto [first, second] = c.two();
    CHECK(!s.confirm(c.now) && s.current().phase == Phase::pending);
    s.edit("manual ");
    CHECK(s.current().phase == Phase::editing && s.expects(first) && s.expects(second));
    CHECK(!s.complete(second, "dois ") && !s.complete(first, "um "));
    CHECK(s.current().original == "um dois " && s.current().editable == "manual ");
    CHECK(s.current().phase == Phase::editing && !s.current().task && s.current().suggestion.empty());
    // Falar depois da edição acrescenta ao texto editado.
    c.resume();
    c.speak();
    const auto third = c.pause();
    CHECK(!s.complete(third, "tres "));
    CHECK(s.current().original == "um dois tres " && s.current().editable == "manual tres ");

    // Mouse 5 depois da edição espera os trechos uma vez e usa o texto editado.
    Clock d;
    const auto [one, two] = d.two();
    d.s.edit("manual");
    CHECK(!d.s.confirm(d.now) && !d.s.confirm(d.now) && d.s.current().phase == Phase::pending);
    CHECK(!d.s.complete(one, "um "));
    const auto intent = d.s.complete(two, "dois ");
    CHECK(intent && intent->text == "manual" && !d.s.confirm(d.now));

    // Falha após a edição. A repetição pedida volta nos dois textos, na ordem da fala.
    Clock e;
    const auto [x, y] = e.two();
    e.s.edit("manual ");
    CHECK(!e.s.complete(x, std::nullopt) && !e.s.complete(y, "dois "));
    CHECK(e.s.retry(x.begin_ms, x.end_ms) && !e.s.expects(x) && !e.s.complete(x, "tarde"));
    CHECK(!e.s.complete(*e.s.current().task, "um "));
    CHECK(e.s.current().original == "um dois " && e.s.current().editable == "manual um ");
    return 0;
}

// Troca de rascunho com trechos pendentes e revisão obsoleta.
int drafts() {
    Clock c(true);
    auto& s = c.s;
    const auto [first, second] = c.two();
    CHECK(!s.confirm(c.now) && s.select(2));
    s.focus_changed(8);
    s.start(c.now);
    c.speak();
    const auto other = c.pause();
    CHECK(other.draft == 2 && !s.confirm(c.now));
    // Finais do outro rascunho não confirmam nem mudam este.
    CHECK(!s.complete(second, "dois ") && !s.complete(first, "um "));
    CHECK(s.current().original.empty() && s.current().phase == Phase::pending && s.expects(other));
    auto wrong = other;
    wrong.draft = 1;
    CHECK(!s.complete(wrong, "x"));
    const auto intent = s.complete(other, "outro");
    CHECK(intent && intent->draft == 2 && intent->destination == 8 && intent->text == "outro");
    CHECK(s.select(1) && s.current().original == "um dois " && s.current().phase == Phase::reviewing);

    // Retomar torna a revisão obsoleta sem afetar os textos.
    const auto review = *s.current().task;
    s.focus_changed(7);
    c.resume();
    CHECK(!s.expects(review) && !s.complete(review, "obsoleta"));
    CHECK(!s.select(2));
    c.speak();
    const auto third = c.pause();
    CHECK(!s.complete(review, "obsoleta") && s.current().suggestion.empty() && s.expects(third));
    CHECK(!s.confirm(c.now) && !s.complete(review, "obsoleta") && s.current().phase == Phase::pending);
    CHECK(s.complete(third, "tres ")->text == "um dois tres ");
    return 0;
}

// Uma intenção no destino estável. Zero nas demais situações.
int intent() {
    enum Case { stable, required, silence, silent_first, error, error_first, focus, focus_back, esc, voiceless, seen };
    for (const auto mode : {stable, required, silence, silent_first, error, error_first, focus, focus_back,
                            esc, voiceless, seen}) {
        for (const bool early : {false, true}) {
            Clock c(false, mode == required);
            auto& s = c.s;
            int intents = 0;
            const auto confirm = [&] { for (int i = 0; i < 10; ++i) intents += s.confirm(c.now).has_value(); };
            const auto done = [&](Task task, std::optional<std::string> text) {
                intents += s.complete(task, std::move(text)).has_value();
            };
            s.start(c.now);
            c.speak();
            const auto first = c.pause();
            c.resume();
            const auto lost = mode == silent_first || mode == seen ? std::optional<std::string>{""} : std::nullopt;
            const bool fails = mode == silent_first || mode == error_first || mode == seen;
            // early entrega o primeiro final ainda durante a gravação do segundo trecho.
            if (early) done(first, fails ? lost : "um ");
            if (mode == seen) {
                // A pessoa pausa, vê o aviso e retoma. O aviso não vale mais.
                c.speak();
                const auto middle = c.pause();
                if (!early) done(first, lost);
                done(middle, "meio ");
                c.resume();
            }
            if (mode != voiceless) c.speak();
            // Sem áudio no trecho, vale a regra de C3. O primeiro comando só o encerra.
            if (mode == voiceless) intents += s.confirm(c.now).has_value();
            else confirm();
            if (mode == required) {
                CHECK(s.current().phase == Phase::dictating && !intents);
                break;
            }
            CHECK(!intents);
            if (mode == focus || mode == focus_back) s.focus_changed(9);
            if (mode == focus_back) s.focus_changed(7);
            if (mode == esc) s.cancel();
            const auto second = s.current().task;
            if (!early && mode != seen) done(first, fails ? lost : "um ");
            if (mode != voiceless && mode != esc) {
                CHECK(second && second->id != first.id);
                done(*second, mode == silence ? std::optional<std::string>{" "} :
                     mode == error ? std::nullopt : std::optional<std::string>{"dois "});
            }
            const int expected = mode == stable || mode == seen;
            if (intents != expected) std::fprintf(stderr, "caso %d, cedo %d\n", int(mode), int(early));
            CHECK(intents == expected);
            if (mode == esc) CHECK(s.current().phase == Phase::cancelled && !s.confirm(c.now));
            if (mode == focus) CHECK(!s.confirm(c.now));
            // O texto aproveitado continua disponível. Só uma nova confirmação o usa.
            if (!expected && mode != esc) {
                CHECK(!s.current().task && !s.current().editable.empty());
                s.focus_changed(7);
                confirm();
                CHECK(intents == 1);
            }
        }
    }
    return 0;
}

// Barreira na fila de fala. A retomada não espera e cada tarefa leva o próprio áudio.
int queue() {
    std::counting_semaphore<8> gate{0};
    std::mutex mutex;
    std::vector<std::pair<Id, std::size_t>> heard;
    std::atomic<int> entered = 0, stopped = 0;
    Scheduler q([&](Task task, const std::string&, std::stop_token stop, unsigned, const Audio& audio) {
        {
            std::lock_guard lock(mutex);
            heard.emplace_back(task.begin_ms, audio ? audio->size() : 0);
        }
        ++entered;
        gate.acquire();
        if (stop.stop_requested()) ++stopped;
        return Response{Failure::none, std::to_string(audio->size()) + " "};
    });
    const auto pcm = [](std::size_t size) { return std::make_shared<const std::vector<std::int16_t>>(size); };
    Clock c;
    auto& s = c.s;
    s.start(c.now);
    c.speak();
    const auto first = c.pause();
    q.sync(s, pcm(1));
    CHECK(until([&] { return entered == 1; }) && q.speaking());
    c.resume();
    q.sync(s);
    c.speak();
    const auto second = c.pause();
    const auto audio = pcm(2);
    q.sync(s, audio);
    q.sync(s, audio);
    CHECK(!s.confirm(c.now) && !q.poll(s, audio) && entered == 1);
    int intents = 0;
    const auto drain = [&] {
        return until([&] {
            if (auto done = q.poll(s, audio)) intents += done->intent.has_value();
            return !q.busy();
        });
    };
    gate.release(2);
    CHECK(drain() && intents == 1 && !stopped && !q.speaking());
    CHECK(heard.size() == 2 && heard[0] == std::make_pair(first.begin_ms, std::size_t{1}) &&
          heard[1] == std::make_pair(second.begin_ms, std::size_t{2}));

    // Esc interrompe o que executa, retira o que espera e recusa os retornos.
    s.start(c.now);
    c.speak();
    c.pause();
    q.sync(s, pcm(3));
    CHECK(until([&] { return entered == 3; }));
    c.resume();
    c.speak();
    c.pause();
    q.sync(s, audio);
    s.confirm(c.now);
    s.cancel();
    q.sync(s);
    CHECK(!q.speaking() && q.busy());
    gate.release(2);
    CHECK(drain() && intents == 1 && stopped == 1 && entered == 3 && s.current().original.empty());
    return 0;
}

BOOL WINAPI bind_key(HWND, int, UINT, UINT) { return TRUE; }
BOOL WINAPI release_key(HWND, int) { return TRUE; }

// Eventos compartilhados com o motor falso.
struct Signals {
    std::wstring prefix = L"Local\\Enuncy.Resume." + std::to_wstring(GetCurrentProcessId()) + L".";
    HANDLE loading = make(L"loading"), gate = make(L"gate"), loaded = make(L"loaded");
    Signals() { SetEnvironmentVariableW(L"ENUNCY_EVENTS", prefix.c_str()); }
    HANDLE make(const wchar_t* name) { return CreateEventW(nullptr, TRUE, FALSE, (prefix + name).c_str()); }
    // O próximo motor para na carga até release.
    void hold() {
        ResetEvent(loading);
        ResetEvent(gate);
        SetEnvironmentVariableW(L"ENUNCY_ENGINE", L"late");
    }
    bool held() { return WaitForSingleObject(loading, 5000) == WAIT_OBJECT_0; }
    void release(const wchar_t* next = L"") {
        SetEnvironmentVariableW(L"ENUNCY_ENGINE", next);
        SetEvent(gate);
    }
};

// Atalhos, captura falsa, relógio falso e processos reais, como no modo com microfone.
struct Rig {
    Signals signals;
    FakeDevice device;
    Shortcuts input{{bind_key, release_key}, [] { return Memory{4096, 2048}; }};
    Id focus = 42, now = 1000;

    explicit Rig(bool require_pause = false, CaptureLimits limits = {}) {
        fixture = L"engine";
        SetEnvironmentVariableW(L"ENUNCY_ENGINE", L"");
        SetEnvironmentVariableW(L"ENUNCY_PREVIEW", L"");
        input.use_source(device.factory(), limits);
        input.use_workers(false, true);
        input.use_preview(true);
        Settings settings;
        settings.require_pause = require_pause;
        input.enable(nullptr, settings);
    }
    void press(Action action, Id after = 50) { input.execute(action, focus, now += after); }
    void ten() { for (int i = 0; i < 10; ++i) press(Action::confirm, 1); }
    bool status(std::wstring_view text) const { return text == input.status(); }
    bool wait(std::wstring_view text) { return until([&] { input.poll(focus); return status(text); }); }
    bool settle(std::wstring_view text) {
        return until([&] { input.poll(focus); return !input.busy() && status(text); });
    }
    // Recebe pacotes de 10 ms já com a fonte aberta. A duração identifica o trecho no texto.
    bool hear(int packets, float level = 0.5f) {
        device.feed(packets, {level});
        return until([&] {
            input.poll(focus);
            return device.drained() && input.capture()->view().samples + 640 >= std::uint64_t(packets) * 160;
        });
    }
    bool speak(Action action, int packets, float level = 0.5f) {
        press(action);
        return hear(packets, level);
    }
    // Posição do trecho no texto, pela quantidade de bytes que o motor recebeu.
    static std::size_t at(const std::string& text, int packets) {
        return text.find(std::to_string(packets * 320) + " ");
    }
    bool ordered(int first, int second) const {
        const auto& text = input.draft().original;
        return at(text, first) == 0 && at(text, second) != std::string::npos && at(text, second) > 0 &&
            text == input.draft().editable;
    }
    bool clean() { return until(exited) && device.closed() && !device.violations && !overlaps; }
};

// Retomar enquanto a fonte anterior ainda fecha.
int drain() {
    Rig rig;
    auto& device = rig.device;
    auto& input = rig.input;
    CHECK(rig.speak(Action::start, 20));
    device.hold_close = true;
    rig.press(Action::pause);
    rig.press(Action::pause);
    for (int i = 0; i < 20; ++i) { input.poll(42); Sleep(1); }
    CHECK(rig.status(L"Retomando microfone") && input.resuming() && device.attempts == 1);
    device.hold_close = false;
    CHECK(rig.wait(L"Gravando") && !input.resuming() && device.opens == 2 && device.closes == 1);
    CHECK(rig.hear(30));
    rig.press(Action::pause);
    CHECK(rig.settle(L"Pausa") && rig.ordered(20, 30));

    // Mouse 4 outra vez desiste da retomada. Nada abre.
    CHECK(rig.speak(Action::pause, 40));
    device.hold_close = true;
    for (int i = 0; i < 3; ++i) rig.press(Action::pause);
    CHECK(rig.status(L"Finalizando captura") && !input.resuming());
    device.hold_close = false;
    CHECK(rig.settle(L"Pausa") && device.attempts == 3 && Rig::at(input.draft().original, 40) > 0);

    // Mouse 5 também desiste, sem confirmar. O seguinte confirma uma vez.
    CHECK(rig.speak(Action::pause, 50));
    device.hold_close = true;
    rig.press(Action::pause);
    rig.press(Action::pause);
    rig.press(Action::confirm);
    CHECK(rig.status(L"Finalizando captura") && !input.resuming());
    rig.ten();
    // Depois de confirmar, Mouse 4 não reabre o microfone.
    rig.press(Action::pause);
    CHECK(!input.resuming());
    device.hold_close = false;
    CHECK(rig.settle(L"Repouso") && input.confirmations() == 1 && device.attempts == 4);

    // Esc e falha da fonte durante a drenagem desfazem a retomada.
    CHECK(rig.speak(Action::start, 20));
    device.hold_close = true;
    rig.press(Action::pause);
    rig.press(Action::pause);
    rig.press(Action::cancel);
    device.hold_close = false;
    CHECK(rig.settle(L"Repouso") && device.attempts == 5);
    CHECK(rig.speak(Action::start, 20));
    device.hold_close = true;
    rig.press(Action::pause);
    rig.press(Action::pause);
    input.suspend();
    device.hold_close = false;
    CHECK(rig.settle(L"Atalhos suspensos") && !input.resuming() && device.attempts == 6);
    input.wake();
    rig.press(Action::cancel);
    CHECK(rig.settle(L"Repouso") && input.confirmations() == 1 && rig.clean());
    return 0;
}

// Retomar enquanto o trecho anterior transcreve. Um motor por vez e textos na ordem da fala.
int overlap() {
    Rig rig;
    auto& input = rig.input;
    rig.signals.hold();
    CHECK(rig.speak(Action::start, 20) && rig.signals.held());
    rig.press(Action::pause);
    CHECK(rig.wait(L"Processando"));
    CHECK(rig.speak(Action::pause, 210) && rig.status(L"Gravando") && rig.device.opens == 2);
    // O segundo auxiliar espera. A prévia deste trecho começa depois dele.
    CHECK(until([] { return launches() == 1; }) && input.draft().original.empty() && !input.preview().active());
    ResetEvent(rig.signals.loaded);
    rig.signals.release();
    CHECK(until([&] { input.poll(42); return launches() == 2; }));
    // Uma janela pedida durante a carga volta vazia. A seguinte traz o texto.
    int packets = 210;
    for (int i = 0; i < 5 && input.preview().text().empty(); ++i) {
        rig.device.feed(200);
        packets += 200;
        until([&] { input.poll(42); return !input.preview().text().empty(); }, 1000);
    }
    CHECK(!input.preview().text().empty() && until([&] { input.poll(42); return rig.device.drained(); }));
    CHECK(rig.status(L"Gravando") && until([] { return launches() == 2; }) && Rig::at(input.draft().original, 20) == 0);
    const auto first = input.draft().original;
    rig.press(Action::pause);
    CHECK(input.preview().text().empty() && rig.settle(L"Pausa") && rig.ordered(20, packets));
    CHECK(input.draft().original.starts_with(first) && until([] { return launches() == 2; }));

    // Pausar de novo antes do primeiro final. O segundo parte sem auxiliar preparado.
    rig.signals.hold();
    CHECK(rig.speak(Action::pause, 40) && rig.signals.held());
    rig.press(Action::pause);
    CHECK(rig.wait(L"Processando") && rig.speak(Action::pause, 50));
    rig.press(Action::pause);
    CHECK(rig.wait(L"Processando") && until([] { return launches() == 3; }));
    rig.signals.release();
    CHECK(rig.settle(L"Pausa") && until([] { return launches() == 4; }));
    const auto& text = input.draft().original;
    CHECK(Rig::at(text, 40) != std::string::npos && Rig::at(text, 40) < Rig::at(text, 50));
    CHECK(!input.confirmations() && rig.clean());
    return 0;
}

// Mouse 5 dez vezes durante a gravação, a drenagem e o processamento.
int repeat() {
    Rig rig;
    auto& input = rig.input;
    rig.signals.hold();
    CHECK(rig.speak(Action::start, 20) && rig.signals.held());
    rig.press(Action::pause);
    CHECK(rig.wait(L"Processando") && rig.speak(Action::pause, 30));
    rig.ten();
    CHECK(rig.status(L"Finalizando captura") && rig.wait(L"Processando"));
    rig.ten();
    // Mouse 4 não reabre o microfone com a confirmação pendente.
    rig.press(Action::pause);
    CHECK(rig.status(L"Processando") && rig.device.attempts == 2 && !input.confirmations());
    rig.signals.release();
    CHECK(rig.settle(L"Repouso") && input.confirmations() == 1);
    rig.ten();
    CHECK(input.confirmations() == 1 && !input.busy() && rig.clean());
    return 0;
}

// Situações com zero intenções. O texto continua disponível, exceto após Esc.
int refuse() {
    {
        Rig rig(true);
        rig.signals.hold();
        CHECK(rig.speak(Action::start, 20) && rig.signals.held());
        rig.press(Action::pause);
        CHECK(rig.wait(L"Processando") && rig.speak(Action::pause, 30));
        rig.ten();
        CHECK(rig.status(L"Gravando") && !rig.device.closed());
        // Uma retomada pedida durante a drenagem também conta como gravação.
        rig.device.hold_close = true;
        rig.press(Action::pause);
        rig.press(Action::pause);
        rig.ten();
        CHECK(rig.input.resuming());
        rig.device.hold_close = false;
        rig.signals.release();
        CHECK(rig.wait(L"Gravando") && rig.hear(40));
        rig.ten();
        CHECK(rig.status(L"Gravando") && !rig.input.confirmations());
        rig.press(Action::pause);
        rig.ten();
        CHECK(rig.settle(L"Repouso") && rig.input.confirmations() == 1 && rig.clean());
    }
    Rig rig;
    auto& input = rig.input;
    // Perder o foco e voltar durante a drenagem exige outra confirmação.
    CHECK(rig.speak(Action::start, 20));
    rig.device.hold_close = true;
    rig.ten();
    input.poll(43);
    input.poll(42);
    rig.device.hold_close = false;
    CHECK(rig.settle(L"Pausa") && !input.confirmations());
    // O mesmo durante o processamento.
    rig.signals.hold();
    CHECK(rig.speak(Action::pause, 30) && rig.signals.held());
    rig.ten();
    CHECK(rig.wait(L"Processando"));
    input.poll(43);
    input.poll(42);
    rig.signals.release();
    CHECK(rig.settle(L"Pausa") && !input.confirmations() && rig.ordered(20, 30));
    // Silêncio no primeiro de dois trechos, conhecido durante a gravação do segundo.
    CHECK(rig.speak(Action::pause, 40, 0));
    rig.press(Action::pause);
    rig.press(Action::pause);
    CHECK(rig.wait(L"Gravando — confira o trecho anterior") && rig.hear(50));
    rig.ten();
    CHECK(rig.wait(L"Nenhuma fala detectada em um trecho — processando"));
    rig.ten();
    CHECK(rig.settle(L"Nenhuma fala detectada — retome ou cancele") && !input.confirmations() && input.omitted());
    // Transcrever o trecho omitido o coloca antes do seguinte.
    input.recover();
    CHECK(rig.settle(L"Pausa") && !input.omitted());
    const auto& text = input.draft().original;
    CHECK(Rig::at(text, 40) != std::string::npos && Rig::at(text, 40) < Rig::at(text, 50));
    // Esc durante a confirmação de dois trechos pendentes.
    rig.signals.hold();
    CHECK(rig.speak(Action::pause, 60) && rig.signals.held());
    rig.press(Action::pause);
    CHECK(rig.wait(L"Processando") && rig.speak(Action::pause, 70));
    rig.ten();
    CHECK(rig.wait(L"Processando"));
    rig.press(Action::cancel);
    rig.ten();
    rig.signals.release();
    CHECK(rig.settle(L"Repouso") && !input.confirmations() && !input.retained() && rig.clean());
    return 0;
}

// Falhas em trechos sobrepostos. Nada é enviado e a repetição respeita a ordem.
int recover() {
    constexpr auto interrupted = L"Transcrição interrompida — repita ou descarte o trecho";
    constexpr auto missing = L"Motor de fala ausente — repita ou descarte o trecho";
    Rig rig;
    auto& input = rig.input;
    // O primeiro falha enquanto o segundo grava. O indicador continua mostrando a gravação.
    SetEnvironmentVariableW(L"ENUNCY_ENGINE", L"missing");
    CHECK(rig.speak(Action::start, 20));
    rig.press(Action::pause);
    rig.press(Action::pause);
    CHECK(rig.wait(L"Gravando — confira o trecho anterior") && input.retained() && !input.recoverable());
    // O auxiliar do segundo pode nascer antes ou depois desta troca. O primeiro falhou nos dois casos.
    SetEnvironmentVariableW(L"ENUNCY_ENGINE", L"");
    CHECK(rig.hear(30));
    rig.ten();
    CHECK(until([&] { input.poll(42); return !input.busy(); }) && input.retained() && !input.confirmations());
    rig.ten();
    CHECK(!input.confirmations() && !input.busy() && rig.status(missing));
    const auto opened = rig.device.attempts.load();
    rig.press(Action::pause);
    CHECK(rig.settle(L"Pausa") && !input.retained() && rig.device.attempts == opened && rig.ordered(20, 30));
    CHECK(!input.confirmations());

    // Suspender com dois trechos pendentes conserva os dois, que repetem juntos.
    rig.signals.hold();
    CHECK(rig.speak(Action::pause, 40) && rig.signals.held());
    rig.press(Action::pause);
    CHECK(rig.wait(L"Processando") && rig.speak(Action::pause, 50));
    rig.ten();
    CHECK(rig.wait(L"Processando"));
    input.suspend();
    rig.signals.release();
    CHECK(rig.settle(L"Atalhos suspensos"));
    input.wake();
    CHECK(rig.status(interrupted) && input.retained());
    rig.press(Action::pause);
    CHECK(rig.settle(L"Pausa") && !input.retained() && !input.confirmations());
    const auto& text = input.draft().original;
    CHECK(Rig::at(text, 30) < Rig::at(text, 40) && Rig::at(text, 40) < Rig::at(text, 50) &&
          Rig::at(text, 50) != std::string::npos);

    // Perder o microfone no segundo trecho não interrompe a transcrição do primeiro.
    rig.signals.hold();
    CHECK(rig.speak(Action::pause, 60) && rig.signals.held());
    rig.press(Action::pause);
    CHECK(rig.wait(L"Processando") && rig.speak(Action::pause, 70));
    rig.device.removal = CaptureError::lost;
    CHECK(rig.wait(L"Microfone desconectado — retome ou cancele"));
    rig.device.removal = CaptureError::none;
    rig.signals.release();
    CHECK(rig.settle(L"Microfone desconectado — retome ou cancele") && !input.confirmations());
    CHECK(Rig::at(text, 60) != std::string::npos && Rig::at(text, 70) == std::string::npos);
    rig.press(Action::confirm);
    CHECK(rig.settle(L"Repouso") && input.confirmations() == 1 && rig.clean());
    return 0;
}

// Limite de trechos na fila e pausa automática durante a drenagem.
int limit() {
    {
        Rig rig;
        auto& input = rig.input;
        rig.signals.hold();
        CHECK(rig.speak(Action::start, 20) && rig.signals.held());
        rig.press(Action::pause);
        for (int packets : {30, 40}) {
            CHECK(rig.wait(L"Processando") && rig.speak(Action::pause, packets));
            rig.press(Action::pause);
        }
        // Com o terceiro ainda drenando, outra retomada já é recusada.
        rig.press(Action::pause);
        CHECK(!input.resuming() && rig.wait(L"Processando — aguarde para retomar"));
        rig.press(Action::pause);
        CHECK(rig.device.attempts == 3 && until([] { return launches() == 1; }));
        rig.signals.release();
        CHECK(rig.settle(L"Pausa") && rig.speak(Action::pause, 50));
        rig.press(Action::confirm);
        CHECK(rig.settle(L"Repouso") && input.confirmations() == 1 && rig.device.attempts == 4 && rig.clean());
    }
    // A pausa automática pode coincidir com Mouse 4. Ele não reabre o microfone.
    Rig rig(false, {3000, std::chrono::milliseconds(5000), 3200});
    rig.press(Action::start);
    rig.device.hold_close = true;
    rig.device.feed(30);
    CHECK(rig.wait(L"Finalizando captura"));
    rig.press(Action::pause);
    CHECK(!rig.input.resuming());
    rig.device.hold_close = false;
    CHECK(rig.settle(L"Limite de dez minutos — confira e retome") && rig.device.attempts == 1 && rig.clean());
    return 0;
}
} // namespace

int wmain(int argc, wchar_t** argv) {
    CHECK(argc == 2);
    const std::wstring_view mode = argv[1];
    int result = 1;
    if (mode == L"order") result = order();
    else if (mode == L"edit") result = edit();
    else if (mode == L"drafts") result = drafts();
    else if (mode == L"intent") result = intent();
    else if (mode == L"queue") result = queue();
    else if (mode == L"drain") result = drain();
    else if (mode == L"overlap") result = overlap();
    else if (mode == L"repeat") result = repeat();
    else if (mode == L"refuse") result = refuse();
    else if (mode == L"recover") result = recover();
    else if (mode == L"limit") result = limit();
    for (const auto child : children) CloseHandle(child);
    return result;
}
