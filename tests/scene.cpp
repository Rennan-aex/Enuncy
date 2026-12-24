// A cena que a janela mostra, montada da sessão real, sem janela. Fonte falsa e motor falso.
#include "fake_source.hpp"
#include "scene.hpp"

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <exception>

using namespace enuncy;
#define CHECK(expr) do { if (!(expr)) { \
    std::fprintf(stderr, "falha na linha %d: %s\n", __LINE__, #expr); return __LINE__; } } while (false)

namespace enuncy {
std::wstring fixture;
void observe(HANDLE) {}
void before_payload() {}
}

namespace {
template<class Check>
bool until(Check check, Id limit_ms = 20000) {
    const auto end = GetTickCount64() + limit_ms;
    while (!check()) {
        if (GetTickCount64() > end) return false;
        Sleep(1);
    }
    return true;
}
void use(const wchar_t* preview, const wchar_t* engine = L"") {
    fixture = L"engine";
    SetEnvironmentVariableW(L"ENUNCY_ENGINE", engine);
    SetEnvironmentVariableW(L"ENUNCY_PREVIEW", preview);
}
BOOL WINAPI bind_key(HWND, int, UINT, UINT) { return TRUE; }
BOOL WINAPI refuse_key(HWND, int, UINT, UINT) { return FALSE; }
BOOL WINAPI release_key(HWND, int) { return TRUE; }
constexpr auto roomy = [] { return Memory{4096, 2048}; };

struct Rig {
    FakeDevice device;
    Shortcuts input;
    Composer composer;
    Scene scene;
    Id now = 100;
    // Depois do áudio de uma vez, a fala segue em tempo real para a fonte não parecer parada.
    bool live = false;
    Id fed = 0;

    explicit Rig(bool previews, bool keys = true) : input({keys ? bind_key : refuse_key, release_key}, roomy) {
        input.use_source(device.factory());
        input.use_workers(false, true);
        input.use_preview(previews);
        input.enable(nullptr, {});
    }
    const Scene& look() { return scene = composer.compose(input); }
    void press(Action action) {
        // O relógio da sessão acompanha o áudio, que aqui chega mais depressa.
        now += 10 + (input.capture() ? input.capture()->view().samples / 16 : 0);
        input.execute(action, 42, now);
        look();
    }
    template<class Check> bool wait(Check check) {
        return until([&] {
            for (const auto tick = GetTickCount64(); live && fed + 10 <= tick; fed = fed ? fed + 10 : tick) device.feed(1, {.1f + .0005f * static_cast<float>(fed / 10 % 1490)});
            input.poll(42);
            look(); return check();
        });
    }
    bool speak(Action action, int packets) {
        for (int i = 0; i < packets; ++i) device.feed(1, {.1f + .0005f * static_cast<float>(i % 1490)});
        press(action);
        return wait([&] { return device.drained() && input.capture()->view().samples >= std::uint64_t(packets - 4) * 160; });
    }
    std::wstring shown(std::size_t i = 0) const {
        return i < scene.provisional.size() ? scene.text.substr(scene.provisional[i].begin, scene.provisional[i].end - scene.provisional[i].begin) : L"";
    }
};

// A prévia só cobre os últimos segundos. O começo que já apareceu continua na tela.
int words() {
    CHECK(count_words(L"") == 0 && count_words(L"  uma  frase\ncurta ") == 3);
    CHECK(stitch(L"", L" Vi a planta ") == L"Vi a planta");
    CHECK(stitch(L"Vi a planta", L"") == L"Vi a planta");
    CHECK(stitch(L"Vi a planta da", L"Vi a planta da cozinha") == L"Vi a planta da cozinha");
    // Pontuação e maiúsculas podem mudar entre uma prévia e outra.
    CHECK(stitch(L"Oi, Marina. Vi a planta da cozinha", L"vi a planta da cozinha, ontem à noite") == L"Oi, Marina. vi a planta da cozinha, ontem à noite");
    // Um trecho repetido na fala junta na ocorrência mais recente.
    CHECK(stitch(L"a casa verde e a casa azul", L"a casa azul e a praça") == L"a casa verde e a casa azul e a praça");
    // Sem trecho em comum, a falta aparece. Uma palavra solta em comum não basta.
    CHECK(stitch(L"primeira parte da fala", L"outro assunto agora") == L"primeira parte da fala … outro assunto agora");
    CHECK(stitch(L"o pedreiro disse que a janela", L"depois a tinta secou bem") == L"o pedreiro disse que a janela … depois a tinta secou bem");
    // Uma sequência maior antiga perde para uma igual mais nova.
    CHECK(stitch(L"um dois três quatro um dois", L"um dois cinco") == L"um dois três quatro um dois cinco");
    return 0;
}

// Posições da tela e do rascunho com uma prévia no meio, e o que se copia.
int places() {
    Scene scene;
    // Rascunho "um tres", com a prévia " dois" na posição 2 e " fim" no final.
    scene.text = L"um dois tres fim";
    scene.insets = {{{2, 7}, 2}, {{12, 16}, 7}};
    CHECK(to_document(scene, {0, 2}) == (Range{0, 2}) && to_document(scene, {4, 5}) == (Range{2, 2}));
    CHECK(to_document(scene, {7, 12}) == (Range{2, 7}) && to_document(scene, {13, 16}) == (Range{7, 7}) && to_document(scene, {0, 16}) == (Range{0, 7}));
    CHECK(to_scene(scene.insets, {0, 1}) == (Range{0, 1}) && to_scene(scene.insets, {2, 2}) == (Range{7, 7}) && to_scene(scene.insets, {7, 7}) == (Range{16, 16}));
    CHECK(to_scene(scene.insets, {0, 7}) == (Range{0, 12}) && to_scene(scene.insets, {3, 7}) == (Range{8, 12}));
    for (std::size_t begin = 0; begin <= 7; ++begin)
        for (auto end = begin; end <= 7; ++end) CHECK(to_document(scene, to_scene(scene.insets, {begin, end})) == (Range{begin, end}));
    CHECK(excerpt(scene, {0, 16}) == L"um tres" && excerpt(scene, {3, 6}).empty() && excerpt(scene, {1, 9}) == L"m t" && excerpt(scene, {8, 12}) == L"tres");

    // No rascunho de verdade, a seleção acompanha a prévia e a edição vale também durante a gravação.
    use(L"0");
    SetEnvironmentVariableW(L"ENUNCY_RUN_MS", L"0");
    Rig rig(true);
    CHECK(rig.speak(Action::start, 100));
    CHECK(rig.scene.editable && !rig.scene.tools[1] && !rig.scene.tools[3]);
    rig.press(Action::pause);
    CHECK(rig.wait([&] { return !rig.input.busy() && rig.input.draft().phase != Phase::dictating; }));
    CHECK(rig.input.replace({0, rig.input.draft().document.text().size()}, L"um tres", false) && rig.input.select({3, 3}));
    rig.look();
    CHECK(rig.scene.text == L"um tres" && rig.scene.selection == (Range{3, 3}) && rig.scene.tools[1] && !rig.scene.tools[2] && rig.scene.tools[3]);
    for (int i = 0; i < 500; ++i) rig.device.feed(1, {.1f + .0005f * static_cast<float>(i)});
    rig.live = true;
    rig.press(Action::pause);
    CHECK(rig.wait([&] { return rig.scene.mood == Mood::recording && rig.scene.provisional.size() == 1; }));
    CHECK(rig.scene.text.starts_with(L"um ") && rig.scene.text.ends_with(L" tres") && excerpt(rig.scene, {0, rig.scene.text.size()}) == L"um tres");
    CHECK(rig.scene.editable && rig.scene.tools[1] && rig.scene.tools[3]);
    // Mover o cursor durante a fala não muda o lugar da prévia.
    CHECK(rig.input.select({0, 0}));
    rig.look();
    CHECK(rig.scene.text.starts_with(L"um ") && rig.scene.selection == (Range{0, 0}));
    // Escrever antes, no lugar e depois da prévia conserva a gravação, a prévia e o texto.
    const auto glimpse = rig.scene.text.substr(rig.scene.provisional[0].begin, rig.scene.provisional[0].end - rig.scene.provisional[0].begin);
    CHECK(rig.input.replace({0, 0}, L"<", true) && rig.input.replace({4, 4}, L"=", true) && rig.input.replace({9, 9}, L">", true));
    rig.look();
    CHECK(rig.scene.mood == Mood::recording && rig.scene.provisional.size() == 1 && rig.scene.text.starts_with(L"<um " + glimpse) && rig.scene.text.ends_with(L" =tres>"));
    // Só a prévia veio da fala.
    CHECK(rig.scene.spoken == rig.scene.provisional);
    const auto sequence = rig.scene.provisional[0].end;
    CHECK(rig.wait([&] { return rig.scene.provisional.size() == 1 && rig.scene.provisional[0].end != sequence; }) && rig.input.draft().document.text() == L"<um =tres>");
    rig.press(Action::cancel);
    CHECK(rig.scene.rest && !rig.device.violations);
    return 0;
}

int flow() {
    use(L"0");
    SetEnvironmentVariableW(L"ENUNCY_RUN_MS", L"400");
    Rig rig(true);
    CHECK(rig.look().rest && rig.scene.text.empty() && !rig.scene.card);
    rig.device.hold_open = true;
    rig.press(Action::start);
    CHECK(rig.scene.mood == Mood::opening && !rig.scene.rest && rig.scene.dictation == 1 && !rig.scene.level);
    CHECK(opening_scene().mood == Mood::opening && opening_scene().hint == rig.scene.hint);
    rig.device.hold_open = false;
    for (int i = 0; i < 500; ++i) rig.device.feed(1, {.1f + .0005f * static_cast<float>(i)});
    rig.live = true;
    CHECK(rig.wait([&] { return rig.scene.mood == Mood::recording && rig.scene.level > 0; }));
    CHECK(rig.wait([&] { return rig.scene.provisional.size() == 1 && rig.scene.seconds >= 4; }));
    CHECK(rig.scene.level <= 1 && !rig.scene.left);
    const auto glimpse = rig.shown();
    CHECK(!glimpse.empty() && rig.scene.text == glimpse && rig.input.draft().original.empty());

    // A prévia continua à vista enquanto a transcrição não chega, e some quando chega.
    rig.live = false;
    rig.press(Action::pause);
    CHECK(rig.scene.mood == Mood::transcribing && rig.shown().starts_with(glimpse) && !rig.scene.level);
    // Com a fonte já fechada e o motor trabalhando, o lugar reservado ainda mostra a prévia.
    CHECK(rig.wait([&] { return !rig.input.situation().stopping; }));
    CHECK(rig.scene.mood == Mood::transcribing && rig.shown().starts_with(glimpse));
    CHECK(rig.wait([&] { return rig.scene.mood == Mood::paused; }));
    const auto direct = widen(rig.input.draft().editable);
    CHECK(rig.scene.provisional.empty() && rig.scene.text == direct && !direct.empty() && rig.scene.seconds >= 4);

    // Retomar soma o tempo e põe a prévia depois do que já existe.
    CHECK(rig.speak(Action::pause, 400));
    rig.live = true;
    rig.fed = 0;
    CHECK(rig.wait([&] { return rig.scene.provisional.size() == 1; }));
    CHECK(rig.scene.text.starts_with(direct) && rig.scene.provisional[0].begin >= direct.size() && rig.scene.dictation == 1 && rig.scene.seconds >= 8);
    rig.live = false;
    rig.press(Action::confirm);
    std::optional<Scene> farewell;
    CHECK(rig.wait([&] { if (rig.scene.mood == Mood::done) farewell = rig.scene; return rig.scene.rest; }));
    // A despedida mostra o texto confirmado uma vez só.
    CHECK(farewell && farewell->text.starts_with(direct) && farewell->text.size() > direct.size() + 5 && farewell->fleeting && farewell->provisional.empty());
    CHECK(rig.look().rest && rig.scene.text.empty() && rig.input.confirmations() == 1 && rig.input.take_confirmed().empty());

    CHECK(rig.speak(Action::start, 100) && rig.scene.dictation == 2 && rig.scene.seconds < 4);
    rig.press(Action::cancel);
    CHECK(rig.scene.rest && rig.scene.text.empty() && !rig.device.violations);
    return 0;
}

int errors() {
    use(L"");
    Rig rig(false);
    for (const auto& [error, title] : {std::pair{CaptureError::denied, L"Microfone sem permissão"}, {CaptureError::missing, L"Microfone não encontrado"},
                                       {CaptureError::unsupported, L"Formato do microfone recusado"}}) {
        rig.device.refusal = error;
        rig.press(Action::start);
        CHECK(rig.wait([&] { return rig.scene.mood == Mood::error; }));
        // Sem texto, nada diz que há texto guardado.
        CHECK(rig.scene.card && rig.scene.card->title == title && rig.scene.card->command == Command::retry);
        CHECK(rig.scene.card->body.find(L"guardado") == std::wstring::npos && rig.scene.hint.find(L"guardado") == std::wstring::npos);
        rig.press(Action::cancel);
        CHECK(rig.scene.rest);
    }
    rig.device.refusal = CaptureError::none;
    CHECK(rig.speak(Action::start, 200));
    rig.press(Action::pause);
    CHECK(rig.wait([&] { return rig.scene.mood == Mood::paused; }));
    const auto kept = rig.scene.text;
    // O dispositivo some no meio da fala. O trecho aberto se perde, e o cartão diz isso.
    CHECK(rig.speak(Action::pause, 200));
    rig.device.removal = CaptureError::lost;
    CHECK(rig.wait([&] { return rig.scene.mood == Mood::error; }));
    CHECK(rig.scene.text == kept && rig.scene.card->body.find(L"se perdeu") != std::wstring::npos && rig.scene.card->body.find(L"guardado") != std::wstring::npos);
    rig.device.removal = CaptureError::none;

    // Uma falha do motor retém o áudio, e a cena diz quanto falta.
    use(L"", L"run_throw");
    CHECK(rig.speak(Action::pause, 300));
    rig.press(Action::pause);
    CHECK(rig.wait([&] { return rig.scene.mood == Mood::error && !rig.input.busy(); }));
    CHECK(rig.input.retained() && rig.scene.card->title == L"Um trecho não foi transcrito" && rig.scene.card->button == L"Repetir trecho");
    CHECK(rig.scene.card->body.find(L"segundo") != std::wstring::npos && rig.scene.text == kept);
    use(L"");
    rig.press(Action::pause);
    CHECK(rig.wait([&] { return rig.scene.mood == Mood::paused; }) && rig.scene.text.size() > kept.size() && !rig.scene.card);

    Rig refused(false, false);
    // Os atalhos são pedidos no primeiro ditado.
    refused.press(Action::start);
    CHECK(refused.scene.mood == Mood::error && !refused.scene.rest && refused.scene.fleeting && refused.scene.card->command == Command::none);
    return 0;
}

// Os últimos trinta segundos de dez minutos.
int limit() {
    use(L"");
    Rig rig(false);
    CHECK(rig.speak(Action::start, 56900) && rig.scene.mood == Mood::recording && !rig.scene.left);
    for (int i = 0; i < 750; ++i) rig.device.feed(1, {.3f});
    CHECK(rig.wait([&] { return rig.scene.left && *rig.scene.left <= 24; }));
    CHECK(*rig.scene.left >= 23 && rig.scene.seconds >= 575 && rig.scene.seconds <= 577);
    for (int i = 0; i < 2600; ++i) rig.device.feed(1, {.3f});
    CHECK(rig.wait([&] { return rig.scene.mood == Mood::paused; }) && !rig.scene.left && rig.scene.hint.starts_with(L"Limite de dez minutos"));
    return 0;
}
} // namespace

int main(int argc, char** argv) {
    // Um erro não pode abrir uma caixa de diálogo e prender o teste.
    _set_abort_behavior(0, _WRITE_ABORT_MSG | _CALL_REPORTFAULT);
    std::set_terminate([] { try { throw; } catch (const std::exception& e) { std::fprintf(stderr, "exceção: %s\n", e.what()); } catch (...) {} std::_Exit(3); });
    if (argc != 2) return 1;
    const std::string_view scenario = argv[1];
    return scenario == "words" ? words() : scenario == "places" ? places() : scenario == "flow" ? flow() : scenario == "errors" ? errors() : scenario == "limit" ? limit() : 1;
}
