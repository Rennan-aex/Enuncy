// A cena que a janela mostra, montada da sessão real, sem janela. Fonte falsa e motor falso.
#include "fake_source.hpp"
#include "scene.hpp"

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <exception>
#include <map>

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
    Id fed = 0, first = 0;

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
    // A fala ao vivo começa sempre do volume mínimo. Quando o volume saía da hora do relógio, às vezes ela começava perto do máximo,
    // e o detector fictício entende o pico desse salto como um pedido para falhar.
    template<class Check> bool wait(Check check, Id limit_ms = 20000) {
        return until([&] {
            for (const auto tick = GetTickCount64(); live && fed + 10 <= tick; fed = fed ? fed + 10 : (first = tick)) device.feed(1, {.1f + .0005f * static_cast<float>((fed - first) / 10 % 1490)});
            input.poll(42);
            look(); return check();
        }, limit_ms) || stuck();
    }
    // Sem isto, um prazo vencido no CI não diz em que estado o ditado parou.
    bool stuck() {
        const auto at = input.situation();
        std::fprintf(stderr, "parado: humor %d, cartão \"%ls\", falha %d, captura %d, ocupado %d\n", static_cast<int>(scene.mood),
            scene.card ? scene.card->title.c_str() : L"", static_cast<int>(at.failure), static_cast<int>(at.capture), input.busy());
        return false;
    }
    bool speak(Action action, int packets) {
        for (int i = 0; i < packets; ++i) device.feed(1, {.1f + .0005f * static_cast<float>(i % 1490)});
        press(action);
        // Nove minutos de áudio de uma vez levam de 9 a 18 s em Debug, conforme o computador. O tempo não é medido aqui.
        return wait([&] { return device.drained() && input.capture()->view().samples >= std::uint64_t(packets - 4) * 160; }, packets > 10000 ? 50000 : 20000);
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

// O destino responde o que o teste mandar.
struct Script : Target {
    std::map<Step, Barrier> says;
    bool intact = true, seen = true, hold = false;
    int written = 0;
    std::optional<Reply> ready;
    void ask(Step step, Order order) override {
        Reply reply{order.number, step, says[step]};
        reply.intact = (step == Step::write || step == Step::undo || step == Step::send) && reply.barrier != Barrier::none && intact;
        if (step == Step::write && !reply.intact) ++written;
        if (step == Step::verify && seen) reply.found = order.text;
        ready = std::move(reply);
    }
    void end(Id) override { ready.reset(); }
    bool known = false;
    bool undoable(Id) const override { return known; }
    void forget() override { known = false; }
    std::optional<Reply> take() override { return hold ? std::nullopt : std::exchange(ready, std::nullopt); }
};

// O que a janela diz antes, durante e depois de entregar o texto.
int delivery() {
    Script target;
    Shortcuts input({bind_key, release_key}, roomy);
    Composer composer;
    Aim aim{L"Bloco de Notas", true, true};
    std::vector<std::pair<Id, Barrier>> declined;
    composer.place = [&](Id) { return aim; };
    input.use_drafts(true);
    input.use_target(target);
    input.declined = [&](Id serial, Barrier barrier) { declined.push_back({serial, barrier}); };
    input.enable(nullptr, {});
    Id now = 100;
    Scene scene;
    const auto look = [&] {
        // Como no programa: a escolha segue o que se sabe do destino.
        scene = composer.compose(input);
        input.deliver(scene.act);
        return scene = composer.compose(input);
    };
    const auto press = [&](Action action) { input.execute(action, 42, now = (std::max)(now + 1, Id(GetTickCount64()))); look(); };
    const auto settle = [&] { for (int i = 0; i < 20; ++i) { input.poll(42); look(); } };
    const auto begin = [&](std::wstring_view text) {
        press(Action::start);
        press(Action::pause);
        const bool put = input.replace({0, input.draft().document.text().size()}, text, false);
        look();
        return put;
    };

    // Antes. Só o que já se sabe muda a dica e o botão.
    CHECK(begin(L"uma frase") && scene.mood == Mood::paused && scene.act == Act::insert && !scene.warning);
    for (const auto& [barrier, hint] : {std::pair{Barrier::secret, L"Campo de senha. Vai copiar"}, {Barrier::elevated, L"Administrador. Vai copiar"},
                                        {Barrier::unsupported, L"Campo não reconhecido. Vai copiar"}, {Barrier::changed, L"O destino mudou. Vai copiar"},
                                        {Barrier::closed, L"O destino mudou. Vai copiar"}}) {
        aim.barrier = barrier;
        CHECK(look().act == Act::copy && scene.warning && scene.hint == hint);
        // Sem a consulta terminada, nada se sabe ainda.
        aim.checked = false;
        CHECK(look().act == Act::insert && !scene.warning);
        aim.checked = true;
    }
    aim.barrier = Barrier::unsupported;
    aim.dozing = true;
    CHECK(look().act == Act::copy && scene.warning && scene.hint == L"Clique fora e volte ao campo");
    aim.dozing = false;
    // Uma demora passa. Ela não troca inserir por copiar.
    aim.barrier = Barrier::unresponsive;
    CHECK(look().act == Act::insert && !scene.warning);
    aim.barrier = Barrier::none;
    aim.terminal = true;
    CHECK(look().act == Act::insert);
    CHECK(input.replace({3, 4}, L"\n", false));
    CHECK(look().act == Act::copy && scene.hint == L"Tem quebra de linha. Vai copiar");
    aim.terminal = false;
    CHECK(look().act == Act::insert && input.replace({3, 4}, L" ", false));

    // Cada recusa vira um cartão, e o texto continua inteiro e editável.
    struct Case { Barrier barrier; const wchar_t* title; Command command; };
    for (const auto& c : {Case{Barrier::closed, L"A janela de destino mudou", Command::copy}, {Barrier::changed, L"A janela de destino mudou", Command::copy},
                          {Barrier::secret, L"Campo de senha", Command::copy}, {Barrier::elevated, L"Programa aberto como administrador", Command::copy},
                          {Barrier::unsupported, L"Campo não reconhecido", Command::copy}, {Barrier::unresponsive, L"O Bloco de Notas não respondeu", Command::confirm},
                          {Barrier::behind, L"O destino não veio para a frente", Command::confirm}, {Barrier::held, L"Uma tecla ficou presa", Command::confirm},
                          {Barrier::breaks, L"Quebra de linha no terminal", Command::copy}, {Barrier::clipboard, L"Inserir apagaria o que você copiou", Command::copy}})
        // Na conferência ou na hora de escrever, sem nada escrito, dá no mesmo.
        for (const auto step : {Step::check, Step::write}) {
            target.says = {{step, c.barrier}};
            target.hold = true;
            press(Action::confirm);
            CHECK(scene.mood == Mood::delivering && scene.hint == L"Esc cancela" && !scene.editable && !scene.card);
            target.hold = false;
            settle();
            CHECK(scene.mood == Mood::error && scene.refused && scene.card && scene.card->title == c.title && scene.card->command == c.command);
            CHECK(scene.text == L"uma frase" && scene.editable && !target.written && !input.confirmations() && declined.back().second == c.barrier);
            // Mudar o texto tira o cartão.
            CHECK(input.replace({0, 0}, L"x", false) && !look().card && scene.mood == Mood::paused && input.replace({0, 1}, L"", false));
        }
    CHECK(declined.size() == 20);
    // Copiar também pode falhar. O cartão não oferece o que acabou de falhar.
    aim.barrier = Barrier::secret;
    look();
    target.says = {{Step::write, Barrier::clipboard}};
    target.hold = true;
    press(Action::confirm);
    CHECK(scene.mood == Mood::delivering && scene.act == Act::copy);
    target.hold = false;
    settle();
    CHECK(scene.card && scene.card->title == L"Não foi possível copiar" && scene.card->command == Command::confirm);
    aim.barrier = Barrier::none;
    target.says.clear();

    // Durante, nada muda o rascunho. Esc desiste antes de escrever, sem cartão.
    target.hold = true;
    press(Action::confirm);
    const auto version = input.generation();
    press(Action::confirm);
    press(Action::pause);
    CHECK(!input.replace({0, 0}, L"x", true) && !input.undo() && !input.redo());
    input.add_draft(7);
    input.drop_draft(input.draft().serial);
    CHECK(input.drafts().size() == 1 && input.generation() == version && look().mood == Mood::delivering);
    press(Action::cancel);
    CHECK(scene.mood == Mood::paused && !scene.card && scene.text == L"uma frase" && !target.written);
    // Suspender o computador antes de escrever também mantém o texto.
    press(Action::confirm);
    input.suspend();
    target.hold = false;
    settle();
    CHECK(!target.written && !input.confirmations() && !input.delivering());
    input.enable(nullptr, {});
    input.open_drafts();
    look();
    CHECK(input.draft().document.text() == L"uma frase");

    // Depois. Os três resultados, e a cópia.
    press(Action::confirm);
    settle();
    CHECK(target.written == 1 && input.confirmations() == 1 && scene.rest && scene.note && scene.note->glyph == Glyph::check);
    CHECK(scene.note->title == L"Inserido no Bloco de Notas" && scene.note->detail == L"2 palavras" && scene.note->button.empty() && !scene.note->attention);
    // Reaberto, avisa que já entrou e pede para inserir de novo.
    CHECK(input.reopen() && look().again && scene.warning && scene.hint == L"Já inserido antes");
    target.seen = false;
    press(Action::confirm);
    settle();
    CHECK(target.written == 2 && scene.note && scene.note->glyph == Glyph::eye && scene.note->title == L"Não conferido no Bloco de Notas");
    CHECK(scene.note->attention && scene.note->button == L"Reabrir" && !scene.note->brief.empty());
    CHECK(input.reopen() && look().again && scene.hint == L"Pode já estar no destino");
    // Uma falha no meio da escrita nunca é recusa.
    target.says = {{Step::write, Barrier::unresponsive}};
    target.intact = false;
    press(Action::confirm);
    settle();
    CHECK(target.written == 3 && scene.rest && scene.note && scene.note->attention && input.confirmations() == 3);
    target = {};
    // Um texto que vira anexo é avisado antes, e o aviso depois diz isso.
    aim.longest = 5;
    target.seen = false;
    CHECK(begin(L"longo demais") && scene.hint == L"Longo. Pode virar anexo" && scene.act == Act::insert);
    press(Action::confirm);
    settle();
    CHECK(scene.note && scene.note->title == L"Pode ter virado anexo no Bloco de Notas");
    target.seen = true;
    aim = {L"Bloco de Notas", true, true, Barrier::secret};
    CHECK(begin(L"outra") && scene.act == Act::copy);
    press(Action::confirm);
    settle();
    CHECK(scene.note && scene.note->title == L"Copiado, não inserido" && scene.note->button == L"Reabrir" && !scene.note->attention);
    // O aviso não passa para o ditado seguinte.
    aim.barrier = Barrier::none;
    CHECK(begin(L"nova") && !scene.note && !scene.again && !input.conclusion());
    press(Action::cancel);
    CHECK(scene.rest && !scene.note && scene.farewell == L"Ditado cancelado");

    // Desfazer aparece só quando o trecho pode ser conferido, e devolve o ditado como rascunho.
    const auto put = [&] {
        target.says.clear();
        target.intact = true;
        if (!begin(L"uma frase")) return false;
        target.known = true;
        // Um ditado novo esquece o lugar do anterior. Este ainda vai ser inserido.
        press(Action::confirm);
        settle();
        return scene.rest && scene.note && scene.note->title == L"Inserido no Bloco de Notas" && scene.note->button == L"Desfazer" && scene.note->command == Command::withdraw && input.undoable();
    };
    const auto count = [&] { return target.written; };
    CHECK(put() && !input.withdraw(input.closed() + 1));
    int before = count();
    target.hold = true;
    CHECK(input.withdraw(input.closed()) && look().mood == Mood::delivering && scene.act == Act::undo && !scene.editable && scene.text == L"uma frase");
    // Esc não interrompe pela metade, e pedir de novo não faz nada.
    press(Action::cancel);
    CHECK(scene.mood == Mood::delivering && !input.withdraw(input.closed()) && !input.undoable());
    target.hold = false;
    settle();
    CHECK(scene.mood == Mood::paused && scene.editable && scene.text == L"uma frase" && !scene.card && !scene.again && !scene.warning && count() == before && !input.closed());
    press(Action::cancel);
    // Cada motivo é explicado, e o texto continua no rascunho.
    for (const auto& [barrier, part] : {std::pair{Barrier::edited, L"mudou ou saiu do lugar"}, {Barrier::closed, L"foi fechado"}, {Barrier::changed, L"não está mais no mesmo campo"},
                                        {Barrier::secret, L"não está mais no mesmo campo"}, {Barrier::unresponsive, L"não respondeu"}, {Barrier::behind, L"não veio para a frente"},
                                        {Barrier::held, L"tecla ficou presa"}, {Barrier::unsupported, L"não deixou conferir"}}) {
        CHECK(put());
        const auto told = declined.size();
        target.says = {{Step::undo, barrier}};
        CHECK(input.withdraw(input.closed()));
        settle();
        CHECK(scene.mood == Mood::error && scene.refused && scene.tried == Act::undo && scene.card && scene.card->title == L"Não deu para desfazer" && scene.card->command == Command::copy);
        CHECK(scene.card->body.find(part) != std::wstring::npos && scene.card->body.find(L"Nada foi apagado") != std::wstring::npos);
        CHECK(scene.editable && scene.text == L"uma frase" && declined.size() == told);
        CHECK(input.replace({0, 0}, L"x", false) && !look().card);
        press(Action::cancel);
    }
    CHECK(put());
    target.says = {{Step::undo, Barrier::unresponsive}};
    target.intact = false;
    CHECK(input.withdraw(input.closed()));
    settle();
    CHECK(scene.card && scene.card->title == L"Desfazer não conferido" && scene.text == L"uma frase" && scene.again);
    press(Action::cancel);
    // Esquecer o último ditado, ou começar outro, esquece também o lugar dele.
    CHECK(put());
    input.forget_closed();
    CHECK(!target.known && !input.undoable() && !input.withdraw(input.closed()));
    target.known = true;
    CHECK(put() && begin(L"outra") && !target.known && !input.undoable() && !input.withdraw(input.closed()));

    // Continuar em outro destino.
    press(Action::cancel);
    target.says.clear();
    bool strayed = false;
    composer.strayed = [&] { return strayed; };
    CHECK(begin(L"uma frase") && !scene.movable);
    strayed = true;
    CHECK(look().movable && scene.hint == L"Destino: Bloco de Notas");
    strayed = false;
    for (const auto barrier : {Barrier::changed, Barrier::closed, Barrier::unsupported}) {
        aim.barrier = barrier;
        CHECK(look().movable);
    }
    for (const auto barrier : {Barrier::none, Barrier::secret, Barrier::elevated, Barrier::unresponsive}) {
        aim.barrier = barrier;
        CHECK(!look().movable);
    }
    aim.barrier = Barrier::none;
    const auto serial = input.draft().serial;
    CHECK(input.draft().destination != 77 && input.move(77) && input.draft().destination == 77 && input.draft().serial == serial && look().text == L"uma frase");
    target.hold = true;
    input.execute(Action::confirm, 77, now += 1000);
    CHECK(input.delivering() && !input.move(78));
    target.hold = false;
    settle();
    return 0;
}

// A escolha da pessoa para o programa, contra o que já se sabe do destino.
int profiles() {
    Script target;
    Shortcuts input({bind_key, release_key}, roomy);
    Composer composer;
    Aim aim{L"Bloco de Notas", true, true};
    composer.place = [&](Id) { return aim; };
    bool strayed = false;
    composer.strayed = [&] { return strayed; };
    input.use_drafts(true);
    input.use_target(target);
    input.enable(nullptr, {});
    Id now = 100;
    Scene scene;
    const auto look = [&] {
        scene = composer.compose(input);
        input.deliver(scene.act, aim.wanted == Act::copy);
        return scene = composer.compose(input);
    };
    const auto press = [&](Action action) { input.execute(action, 42, now = (std::max)(now + 1, Id(GetTickCount64()))); look(); };
    const auto settle = [&] { for (int i = 0; i < 20; ++i) { input.poll(42); look(); } };
    const auto begin = [&](std::wstring_view text) {
        press(Action::start);
        press(Action::pause);
        const bool put = input.replace({0, input.draft().document.text().size()}, text, false);
        look();
        return put;
    };
    // Inserir por escolha não tira nenhuma proteção.
    for (const auto barrier : {Barrier::closed, Barrier::changed, Barrier::secret, Barrier::elevated, Barrier::unsupported})
        CHECK(planned({.checked = true, .barrier = barrier}, L"a") == Act::copy && planned({.barrier = barrier}, L"a") == Act::insert);
    CHECK(planned({.checked = true, .terminal = true}, L"a\nb") == Act::copy && planned({.checked = true, .terminal = true}, L"a") == Act::insert);
    // Copiar vale em qualquer caso, até antes da primeira consulta.
    for (const auto barrier : {Barrier::none, Barrier::changed, Barrier::unresponsive}) CHECK(planned({.barrier = barrier, .wanted = Act::copy}, L"a") == Act::copy);

    CHECK(begin(L"uma frase") && scene.act == Act::insert && scene.hint == L"Edite à vontade ou volte a falar");
    aim.wanted = aim.kept = Act::copy;
    look();
    CHECK(scene.act == Act::copy && scene.hint == L"Só copia. Não insere" && !scene.warning && !scene.movable);
    // Quem só vai copiar não precisa saber o que impediria inserir.
    for (const auto barrier : {Barrier::closed, Barrier::changed, Barrier::secret, Barrier::elevated, Barrier::unsupported}) {
        aim.barrier = barrier;
        look();
        CHECK(scene.act == Act::copy && scene.hint == L"Só copia. Não insere" && !scene.warning && !scene.movable);
    }
    aim.barrier = Barrier::none;
    aim.longest = 3;
    look();
    CHECK(!scene.warning && scene.hint == L"Só copia. Não insere");
    // Em outra janela, o atalho continua exigindo a troca de destino.
    strayed = true;
    look();
    CHECK(scene.movable && scene.hint == L"Destino: Bloco de Notas");
    strayed = false;
    // Gravando, a dica já diz.
    press(Action::pause);
    CHECK(scene.mood == Mood::recording && scene.hint == L"Mouse 4 pausa. Mouse 5 copia" && !scene.warning);
    press(Action::pause);
    press(Action::confirm);
    settle();
    CHECK(scene.rest && scene.note && scene.note->title == L"Copiado" && scene.note->button.empty() && !scene.note->attention && scene.note->detail.ends_with(L". Cole com Ctrl + V"));
    // O mesmo resultado, sem ter sido escolha, continua dizendo que não inseriu.
    aim = Aim{L"Bloco de Notas", true, true, Barrier::secret};
    CHECK(begin(L"uma frase") && scene.act == Act::copy && scene.warning);
    press(Action::confirm);
    settle();
    CHECK(scene.note && scene.note->title == L"Copiado, não inserido" && scene.note->button == L"Reabrir");
    // A nota é da entrega que terminou, e não da escolha feita depois.
    aim.wanted = aim.kept = Act::copy;
    CHECK(look().note->title == L"Copiado, não inserido");

    // Nem quando ela muda com a cópia a caminho.
    aim = Aim{L"Bloco de Notas", true, true, Barrier::secret};
    CHECK(begin(L"uma frase") && scene.act == Act::copy);
    target.hold = true;
    press(Action::confirm);
    CHECK(input.confirming());
    input.deliver(Act::copy, true);
    target.hold = false;
    for (int i = 0; i < 20; ++i) input.poll(42);
    CHECK(!input.confirming() && composer.compose(input).note->title == L"Copiado, não inserido");

    // Uma recusa explica o que foi tentado, mesmo que a ação de agora seja outra.
    aim = Aim{L"Bloco de Notas", true, true};
    target.says = {{Step::check, Barrier::clipboard}};
    CHECK(begin(L"uma frase"));
    press(Action::confirm);
    settle();
    CHECK(scene.refused && scene.card->title == L"Inserir apagaria o que você copiou");
    aim.wanted = aim.kept = Act::copy;
    CHECK(look().card->title == L"Inserir apagaria o que você copiou" && scene.act == Act::copy);
    input.excuse();
    CHECK(!look().card && scene.hint == L"Só copia. Não insere");
    press(Action::cancel);
    target.says.clear();

    // Depois de confirmar, trocar a ação não muda a entrega em curso.
    aim.wanted = aim.kept = Act::insert;
    CHECK(begin(L"uma frase") && !input.confirming());
    target.hold = true;
    press(Action::confirm);
    CHECK(input.confirming() && input.delivering());
    input.deliver(Act::copy, true);
    CHECK(composer.compose(input).act == Act::insert);
    target.hold = false;
    for (int i = 0; i < 20; ++i) input.poll(42);
    CHECK(composer.compose(input).note->title == L"Inserido no Bloco de Notas" && !input.confirming());
    // Desfazer não é uma escolha, e copiar por padrão não o impede.
    CHECK(begin(L"outra frase") && scene.act == Act::insert);
    target.known = true;
    press(Action::confirm);
    settle();
    aim.wanted = aim.kept = Act::copy;
    look();
    CHECK(input.undoable() && input.withdraw(input.closed()));
    settle();
    CHECK(scene.mood == Mood::paused && !scene.card && scene.text == L"outra frase" && scene.act == Act::copy);
    return 0;
}

// O envio na tela: só aparece quando vale ali, diz a tecla, e a nota não promete que a mensagem chegou.
int sending() {
    const auto send = [](SendKey key = SendKey::enter) { return Wish{Act::send, key}; };
    const auto aim_at = [&](const wchar_t* program, Site site) {
        Aim aim{L"Navegador", true, true};
        aim.program = program;
        aim.site = std::move(site);
        aim.wanted = aim.kept = send();
        return aim;
    };
    const Site known{L"exemplo.com", false}, vague{{}, true};
    CHECK(planned(aim_at(L"chrome", known), L"a") == Act::send && planned(aim_at(L"slack", {}), L"a") == Act::send && planned(aim_at(L"slack", known), L"a") == Act::send);
    CHECK(planned(aim_at(L"chrome", {}), L"a") == Act::insert && planned(aim_at(L"chrome", vague), L"a") == Act::insert && planned(aim_at(L"slack", vague), L"a") == Act::insert);
    // Repetir, antes da primeira consulta ou em um terminal, nunca envia.
    auto aim = aim_at(L"chrome", known);
    CHECK(planned(aim, L"a", true) == Act::insert);
    aim.checked = false;
    CHECK(planned(aim, L"a") == Act::insert);
    aim.checked = aim.terminal = true;
    CHECK(planned(aim, L"a") == Act::insert && planned(aim, L"a\nb") == Act::copy && unsendable(aim) == std::wstring(L"Este programa não deixa conferir o texto"));
    aim.terminal = false;
    aim.barrier = Barrier::secret;
    CHECK(planned(aim, L"a") == Act::copy && !unsendable(aim));
    CHECK(unsendable(aim_at(L"chrome", {})) == std::wstring(L"O site não foi identificado") && unsendable(aim_at(L"slack", vague)) && !unsendable(aim_at(L"slack", {})));
    CHECK(place_of(aim) == L"exemplo.com" && place_of(aim_at(L"chrome", vague)) == L"Navegador");

    Script target;
    Shortcuts input({bind_key, release_key}, roomy);
    Composer composer;
    aim = aim_at(L"chrome", known);
    composer.place = [&](Id) { return aim; };
    input.use_drafts(true);
    input.use_target(target);
    input.enable(nullptr, {});
    Id now = 100;
    Scene scene;
    auto hold = Barrier::none;
    const auto look = [&] {
        scene = composer.compose(input);
        input.deliver(scene.act, false, {aim.wanted.key, aim.site.name, hold});
        return scene = composer.compose(input);
    };
    const auto press = [&](Action action) { input.execute(action, 42, now = (std::max)(now + 1, Id(GetTickCount64()))); look(); };
    const auto settle = [&] { for (int i = 0; i < 20; ++i) { input.poll(42); look(); } };
    const auto begin = [&](std::wstring_view text) {
        press(Action::start);
        press(Action::pause);
        const bool put = input.replace({0, input.draft().document.text().size()}, text, false);
        look();
        return put;
    };
    CHECK(begin(L"uma frase") && scene.act == Act::send && scene.hint == L"Insere e aperta Enter" && !scene.warning);
    aim.wanted = aim.kept = send(SendKey::ctrl_enter);
    CHECK(look().hint == L"Insere e aperta Ctrl + Enter");
    aim.wanted = aim.kept = send(SendKey::alt_enter);
    CHECK(look().hint == L"Insere e aperta Alt + Enter");
    aim.longest = 3;
    CHECK(look().hint == L"Texto longo. Pode não enviar" && scene.warning && scene.act == Act::send);
    aim.longest = 0;
    // A escolha é enviar e o campo não deixa. A dica avisa antes, e o botão já é o de inserir.
    aim.site = vague;
    CHECK(look().act == Act::insert && scene.warning && scene.hint == L"Site não identificado. Não vai enviar");
    aim.site = known;
    aim.terminal = true;
    CHECK(look().act == Act::insert && scene.warning && scene.hint == L"Terminal. Não vai enviar");
    aim.terminal = false;
    press(Action::pause);
    CHECK(scene.mood == Mood::recording && scene.hint == L"Mouse 5 insere e envia" && scene.act == Act::send);
    press(Action::pause);
    const auto deliver = [&](std::string_view what = {}) {
        (void)what;
        press(Action::confirm);
        settle();
    };
    const auto note = [&](Glyph glyph, const wchar_t* title, const wchar_t* detail, const wchar_t* brief, bool attention) {
        const auto& n = scene.note;
        const bool ok = scene.rest && n && n->glyph == glyph && n->title == title && n->detail == detail && n->brief == brief && n->button.empty() && n->attention == attention;
        if (!ok && n) std::fprintf(stderr, "nota: %ls | %ls | %ls\n", n->title.c_str(), n->detail.c_str(), n->brief.c_str());
        return ok;
    };
    CHECK(input.replace({0, input.draft().document.text().size()}, L"uma frase", false));
    look();
    deliver();
    CHECK(note(Glyph::plane, L"Inserido e Alt + Enter enviado", L"2 palavras no exemplo.com. Confira se a mensagem saiu", L"Inserido e enviado", false));
    // Reaberto, o mesmo texto só pode ser inserido de novo.
    CHECK(input.reopen() && look().act == Act::insert && scene.again && scene.hint == L"Já inserido antes");
    press(Action::cancel);
    aim.wanted = aim.kept = send();
    for (const auto& [step, barrier, detail] : {std::tuple{Step::recheck, Barrier::changed, L"O campo mudou antes do Enter. Envie você"}, {Step::recheck, Barrier::list, L"Há uma lista de sugestões aberta. Envie você"},
            {Step::recheck, Barrier::site, L"Não deu para confirmar o site. Envie você"}, {Step::recheck, Barrier::edited, L"O texto no campo mudou. Envie você"}, {Step::recheck, Barrier::held, L"Houve uma tecla ou um clique. Envie você"},
            {Step::recheck, Barrier::closed, L"O programa foi fechado antes do envio"}, {Step::recheck, Barrier::unresponsive, L"O programa não respondeu a tempo. Envie você"},
            {Step::recheck, Barrier::unsupported, L"O programa não deixou conferir o campo. Envie você"}, {Step::send, Barrier::changed, L"O campo mudou antes do Enter. Envie você"}}) {
        CHECK(begin(L"uma frase"));
        target.says = {{step, barrier}};
        target.intact = true;
        deliver();
        CHECK(note(Glyph::warn, L"Inserido, mas não enviado", detail, L"Inserido, não enviado", true));
        target.says.clear();
    }
    // Confirmado sem ter visto a ação, só insere.
    CHECK(begin(L"uma frase"));
    hold = Barrier::unseen;
    look();
    deliver();
    CHECK(note(Glyph::warn, L"Inserido, mas não enviado", L"A ação mudou logo antes do Mouse 5. Envie você", L"Inserido, não enviado", true));
    hold = Barrier::none;
    // A tecla saiu e ninguém respondeu.
    CHECK(begin(L"uma frase"));
    target.says = {{Step::send, Barrier::unresponsive}};
    target.intact = false;
    deliver();
    CHECK(note(Glyph::eye, L"Enter sem confirmação", L"O texto entrou. Olhe o exemplo.com antes de enviar de novo", L"Envio sem confirmação", true));
    target.says.clear();
    // Sem conferir, nada foi enviado, e a nota diz.
    CHECK(begin(L"uma frase"));
    target.seen = false;
    deliver();
    CHECK(scene.note && scene.note->title.starts_with(L"Não conferido") && scene.note->detail == L"O texto pode ter entrado. Nada foi enviado" && scene.note->button == L"Reabrir");
    return 0;
}
} // namespace

int main(int argc, char** argv) {
    // Um erro não pode abrir uma caixa de diálogo e prender o teste.
    _set_abort_behavior(0, _WRITE_ABORT_MSG | _CALL_REPORTFAULT);
    std::set_terminate([] { try { throw; } catch (const std::exception& e) { std::fprintf(stderr, "exceção: %s\n", e.what()); } catch (...) {} std::_Exit(3); });
    if (argc != 2) return 1;
    const std::string_view scenario = argv[1];
    return scenario == "words" ? words() : scenario == "places" ? places() : scenario == "flow" ? flow() : scenario == "errors" ? errors() : scenario == "limit" ? limit() : scenario == "delivery" ? delivery() : scenario == "profiles" ? profiles() : scenario == "sending" ? sending() : 1;
}
