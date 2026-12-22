#include "detection.hpp"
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
constexpr std::size_t frame = Pcm{}.size(), frames = 100;
const Task speech{1, 1, 1, 10, 20, Engine::speech};
using Voices = std::vector<Interval>;

bool exited() { return observed && WaitForSingleObject(observed, 0) == WAIT_OBJECT_0; }

// Intervalos em quadros convertidos para amostras.
Voices in_frames(Voices voices) {
    for (auto& v : voices) v = {v.begin * frame, v.end * frame};
    return voices;
}

// Valores baixos e variados no fundo, para perceber qualquer corte, e 8.000 na voz.
Audio sound(const Voices& voices, std::size_t samples = frames * frame) {
    std::vector<std::int16_t> audio(samples);
    for (std::size_t i = 0; i < samples; ++i) audio[i] = static_cast<std::int16_t>(i % 499);
    for (const auto& v : in_frames(voices))
        for (auto i = v.begin; i < (std::min)(v.end, samples); ++i)
            audio[i] = static_cast<std::int16_t>(8000 + i % 499);
    return std::make_shared<const std::vector<std::int16_t>>(std::move(audio));
}

Audio broken() {
    auto audio = *sound({{20, 30}});
    audio[50 * frame] = 32000;
    return std::make_shared<const std::vector<std::int16_t>>(std::move(audio));
}

// O que o motor de teste responde ao receber o áudio inteiro.
std::string heard(const Audio& audio, const Voices& samples) {
    const auto sum = totals({reinterpret_cast<const char*>(audio->data()), audio->size() * 2}, block_bytes);
    auto text = std::to_string(sum.bytes) + " " + std::to_string(sum.digest);
    for (const auto& v : samples)
        text += " [" + std::to_string(v.begin) + "," + std::to_string(v.end) + ")";
    return text;
}

Detection simulate(const Voices& voices, std::size_t samples = frames * frame) {
    const std::vector<std::int16_t> audio(samples);
    return detect(audio, [&](auto) { return std::optional(voices); });
}

int merge() {
    static_assert(voice_margin == 15 * frame);
    auto result = simulate(in_frames({{20, 30}, {50, 60}}));
    CHECK(result.voice == Voice::present && result.intervals == in_frames({{5, 75}}));
    // Margens que se tocam unem. Um quadro a mais separa.
    CHECK(simulate(in_frames({{20, 21}, {51, 52}})).intervals == in_frames({{5, 67}}));
    CHECK(simulate(in_frames({{20, 21}, {52, 53}})).intervals == in_frames({{5, 36}, {37, 68}}));
    return 0;
}

int edges() {
    CHECK(simulate(in_frames({{0, 1}})).intervals == in_frames({{0, 16}}));
    CHECK(simulate(in_frames({{99, 100}})).intervals == in_frames({{84, 100}}));
    CHECK(simulate(in_frames({{0, 1}, {99, 100}})).intervals == in_frames({{0, 16}, {84, 100}}));
    CHECK(simulate(in_frames({{0, 100}})).intervals == in_frames({{0, 100}}));
    // Último quadro com 17 amostras.
    CHECK(simulate({{99 * frame, 99 * frame + 17}}, 99 * frame + 17).intervals ==
          (Voices{{84 * frame, 99 * frame + 17}}));
    return 0;
}

int silence() {
    const auto result = simulate({});
    CHECK(result.voice == Voice::absent && result.intervals.empty());
    CHECK(simulate({}, 0).voice == Voice::absent);
    return 0;
}

int invalid() {
    const std::vector<std::int16_t> audio(frames * frame);
    const auto failed = [&](const Detector& detector) {
        const auto result = detect(audio, detector);
        return result.voice == Voice::failed && result.intervals.empty();
    };
    CHECK(failed([](auto) { return std::nullopt; }));
    CHECK(failed([](auto) -> std::optional<Voices> { throw std::runtime_error("detector"); }));
    CHECK(failed({}));
    // Vazio, invertido, além do fim, fora de ordem e sobreposto.
    for (const Voices& voices : {Voices{{5, 5}}, Voices{{6, 5}}, Voices{{0, audio.size() + 1}},
                                 Voices{{50, 60}, {10, 20}}, Voices{{10, 20}, {19, 30}}})
        CHECK(failed([&](auto) { return std::optional(voices); }));
    return 0;
}

// Compara com uma marcação amostra a amostra em todos os padrões de 12 posições.
int sweep() {
    constexpr std::size_t size = 12;
    const std::vector<std::int16_t> audio(size);
    for (unsigned mask = 0; mask < 1u << size; ++mask) {
        for (std::size_t margin : {0, 1, 2, 5, 20}) {
            Voices voices;
            std::array<int, size> expected{}, actual{};
            for (std::size_t i = 0; i < size; ++i) {
                if (!(mask >> i & 1)) continue;
                if (!voices.empty() && voices.back().end == i) ++voices.back().end;
                else voices.push_back({i, i + 1});
                for (std::size_t j = 0; j < size; ++j)
                    if (j + margin >= i && j <= i + margin) expected[j] = 1;
            }
            const auto result = detect(audio, [&](auto) { return std::optional(voices); }, margin);
            for (const auto& v : result.intervals)
                for (auto i = v.begin; i < v.end; ++i) ++actual[i];
            // Contagem dois indicaria duplicação e zero, corte.
            CHECK(actual == expected && (result.voice == Voice::present) == (mask != 0));
        }
    }
    return 0;
}

// Processo real com detector falso. O motor confirma ter recebido o áudio inteiro.
int helper() {
    fixture = L"detect";
    struct Case { Voices voices, expected; };
    for (const auto& c : {Case{{{20, 30}, {50, 60}}, {{5, 75}}}, Case{{{0, 1}}, {{0, 16}}},
                          Case{{{99, 100}}, {{84, 100}}}, Case{{{0, 1}, {99, 100}}, {{0, 16}, {84, 100}}}}) {
        const auto audio = sound(c.voices);
        const auto result = run_worker(speech, "", {}, 5000, audio);
        CHECK(result.failure == Failure::none && !result.silent && exited());
        CHECK(result.text == heard(audio, in_frames(c.expected)));
    }
    auto result = run_worker(speech, "", {}, 5000, sound({}));
    CHECK(result.failure == Failure::none && result.silent && result.text.empty() &&
          result.preview.empty() && exited());
    result = run_worker(speech, "", {}, 5000, broken());
    CHECK(result.failure == Failure::detector && !result.silent && result.text.empty() && exited());
    // Dez minutos de silêncio, inclusive com prévias fictícias, terminam sem texto.
    result = run_worker(speech, "", {}, 35000, sound({}, segment_limit));
    CHECK(result.failure == Failure::none && result.silent && result.text.empty() &&
          result.preview.empty() && exited());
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
    CHECK(h.kind == Kind::task);
    if (mode == L"reason") {
        CHECK(send(out, Kind::undetected, task, "x"));
        Sleep(30000);
    }
    auto sum = *read_totals(body);
    if (mode == L"short") --sum.count;
    CHECK(mode == L"bare" ? send(out, Kind::silence, task) : send(out, Kind::silence, task, bytes_of(sum)));
    if (mode != L"dead") Sleep(30000);
    return 1;
}

int fault() {
    // Silêncio sem os totais do áudio enviado não é aceito.
    for (const wchar_t* mode : {L"short", L"bare", L"reason"}) {
        fixture = mode;
        const auto result = run_worker(speech, "", {}, 5000, sound({}));
        CHECK(result.failure == Failure::protocol && !result.silent && result.text.empty() && exited());
    }
    // Sem áudio enviado não há silêncio a declarar.
    fixture = L"empty";
    CHECK(run_worker(speech, "", {}, 5000).failure == Failure::protocol && exited());
    // A queda após a decisão é informada sem perder a decisão.
    fixture = L"dead";
    const auto result = run_worker(speech, "", {}, 5000, sound({}));
    CHECK(result.failure == Failure::shutdown && result.silent && result.text.empty() && exited());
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

// Confirmação pendente com silêncio e com falha. Nenhuma produz intenção.
int verdict() {
    fixture = L"detect";
    for (const bool review : {false, true}) {
        for (const bool silent : {true, false}) {
            const auto audio = silent ? sound({}) : broken();
            Session session(false, review);
            Scheduler scheduler;
            session.focus_changed(7);
            session.start(10);
            session.frame(true);
            CHECK(!session.confirm(20) && session.current().phase == Phase::pending);
            auto done = finish(scheduler, session, audio);
            CHECK(done && done->response.silent == silent && done->saved == silent && !done->intent);
            CHECK(done->response.failure == (silent ? Failure::none : Failure::detector));
            CHECK(session.current().phase == Phase::editing && !session.current().task && !scheduler.busy());
            CHECK(session.current().original.empty() && session.current().editable.empty());
            session.focus_changed(7);
            CHECK(!session.confirm(30));
        }
    }
    return 0;
}

// Silêncio em um trecho posterior preserva texto e edição anteriores.
int drafts() {
    fixture = L"detect";
    const auto voiced = sound({{20, 30}, {50, 60}});
    const auto text = heard(voiced, in_frames({{5, 75}}));
    Session session(false);
    Scheduler scheduler;
    session.focus_changed(7);
    session.start(10);
    session.frame(true);
    session.pause(20);
    auto done = finish(scheduler, session, voiced);
    CHECK(done && done->saved && session.current().original == text);
    session.edit("editado");
    session.resume(30);
    session.frame(true);
    CHECK(!session.confirm(40));
    done = finish(scheduler, session, sound({}));
    CHECK(done && done->saved && done->response.silent && !done->intent);
    CHECK(session.current().original == text && session.current().editable == "editado");
    // Só uma nova confirmação explícita usa o texto anterior.
    const auto intent = session.confirm(50);
    CHECK(intent && intent->text == "editado" && !session.confirm(51));
    return 0;
}

BOOL WINAPI bind_key(HWND, int, UINT, UINT) { return TRUE; }
BOOL WINAPI release_key(HWND, int) { return TRUE; }

// Atalhos, captura e processos reais com fonte falsa.
int capture() {
    FakeDevice device;
    Shortcuts input{{bind_key, release_key}, [] { return Memory{4096, 2048}; }};
    input.use_source(device.factory());
    input.use_workers(false);
    input.enable(nullptr, {});
    Id now = 100;
    const auto press = [&](Action action) { input.execute(action, 42, now += 10); };
    const auto until = [&](auto ready) {
        const auto end = GetTickCount64() + 8000;
        while (GetTickCount64() < end) {
            input.poll(42);
            if (ready()) return true;
            Sleep(1);
        }
        return false;
    };
    const auto settle = [&](std::wstring_view text) {
        return until([&] { return !input.busy() && text == input.status(); });
    };
    const auto speak = [&](Action action, float level) {
        press(action);
        device.feed(100, {level});
        return until([&] { return device.drained() && input.capture()->view().samples >= 15000; });
    };
    constexpr auto nothing = L"Nenhuma fala detectada — retome ou cancele";
    fixture = L"detect";

    // Um segundo de silêncio não pausa, não confirma e não chama o auxiliar.
    CHECK(speak(Action::start, 0));
    for (int i = 0; i < 100; ++i) {
        input.poll(42);
        Sleep(1);
    }
    CHECK(input.status() == std::wstring_view(L"Gravando") && !launches && !input.confirmations());
    // Confirmar durante a gravação revela o silêncio e não confirma nada.
    press(Action::confirm);
    CHECK(settle(nothing) && launches == 1 && !input.retained() && !input.confirmations());
    press(Action::confirm);
    CHECK(settle(nothing) && !input.confirmations() && launches == 1);

    // Na falha do detector o áudio fica retido e o aviso é outro.
    CHECK(speak(Action::pause, 1));
    press(Action::confirm);
    CHECK(settle(L"Falha na detecção de fala — repita ou descarte o trecho") && input.retained());
    press(Action::confirm);
    CHECK(input.retained() && launches == 2 && !input.confirmations());
    // A repetição usa o mesmo áudio, sem reabrir a fonte.
    fixture.clear();
    press(Action::pause);
    CHECK(settle(L"Pausa") && !input.retained() && launches == 3 && device.attempts == 2);

    // Silêncio após um trecho com texto exige nova confirmação explícita.
    fixture = L"detect";
    CHECK(speak(Action::pause, 0));
    press(Action::confirm);
    CHECK(settle(nothing) && !input.confirmations());
    press(Action::confirm);
    CHECK(settle(L"Repouso") && input.confirmations() == 1);

    // Voz detectada e confirmada uma vez. O aviso anterior não persiste.
    CHECK(speak(Action::start, 0.5f));
    press(Action::confirm);
    CHECK(settle(L"Repouso") && input.confirmations() == 2 && launches == 5);
    CHECK(device.closed() && !device.violations && exited());
    return 0;
}
} // namespace

int wmain(int argc, wchar_t** argv) {
    CHECK(argc >= 2);
    const std::wstring mode = argv[1];
    if (argc == 3 && mode == L"--fixture") return faulty(argv[2]);
    int result = 1;
    if (mode == L"merge") result = merge();
    else if (mode == L"edges") result = edges();
    else if (mode == L"silence") result = silence();
    else if (mode == L"invalid") result = invalid();
    else if (mode == L"sweep") result = sweep();
    else if (mode == L"helper") result = helper();
    else if (mode == L"fault") result = fault();
    else if (mode == L"verdict") result = verdict();
    else if (mode == L"drafts") result = drafts();
    else if (mode == L"capture") result = capture();
    if (observed) CloseHandle(observed);
    return result;
}
