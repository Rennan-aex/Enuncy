// Editar, retomar e copiar na janela do produto, em uma área de trabalho própria e com texto fictício.
// A área de transferência também é própria do teste. A da pessoa nunca é lida nem alterada.
#include "clipboard.hpp"
#include "desk.hpp"
#include "patient.hpp"

#include <atomic>
#include <functional>
#include <map>
#include <mutex>
#include <random>
#include <string_view>
#include <thread>

using namespace enuncy;
using desk::Desk;
using desk::pump;
#define CHECK(expr) do { if (!(expr)) { \
    std::printf("falha na linha %d: %s\n", __LINE__, #expr); return false; } } while (false)

namespace enuncy {
std::wstring fixture;
void observe(HANDLE) {}
void before_payload() {}
}

namespace {
void engine(const wchar_t* mode, const wchar_t* delay = L"0") {
    fixture = L"engine";
    SetEnvironmentVariableW(L"ENUNCY_ENGINE", mode);
    SetEnvironmentVariableW(L"ENUNCY_RUN_MS", delay);
}
HWND other(int width = 200) {
    return CreateWindowExW(0, L"EDIT", L"", WS_POPUP | WS_VISIBLE, 0, 0, width, 40, nullptr, nullptr, nullptr, nullptr);
}

// Digitar, apagar, quebrar linha, desfazer e refazer só pelo teclado.
bool keys() {
    const auto map = LoadKeyboardLayoutW(L"00010416", KLF_ACTIVATE | KLF_NOTELLSHELL);
    CHECK(map);
    ActivateKeyboardLayout(map, 0);
    Desk d;
    CHECK(d.ready && d.begin(L"um dois"));
    d.editor.enter();
    d.key(VK_END, false, true);
    CHECK(d.at() == (Range{7, 7}));
    for (const WORD code : {WORD{VK_SPACE}, WORD{'T'}, WORD{'R'}}) d.key(code);
    // Acento por tecla morta do ABNT2.
    d.key(VK_OEM_7, true);
    CHECK(d.kept() == L"um dois tr");
    d.key('E');
    d.key('S');
    CHECK(d.kept() == L"um dois três" && d.shown() == d.kept() && d.at() == (Range{12, 12}));
    d.key(VK_RETURN);
    d.letters(L"\xD83D\xDE00");
    CHECK(d.kept() == L"um dois três\n\xD83D\xDE00" && d.shown() == d.kept());
    d.key(VK_BACK);
    d.key(VK_BACK);
    CHECK(d.kept() == L"um dois três");
    d.key(VK_BACK, false, true);
    CHECK(d.kept() == L"um dois ");
    d.key(VK_HOME, false, true);
    d.key(VK_DELETE);
    CHECK(d.kept() == L"m dois " && d.at() == (Range{0, 0}));
    // Um caractere igual ao vizinho entra onde está o cursor.
    d.key('M');
    CHECK(d.kept() == L"mm dois " && d.at() == (Range{1, 1}));

    // Só o histórico do núcleo. Cada passo volta e o texto da tela acompanha.
    std::vector<std::wstring> back{d.kept()};
    while (d.input.draft().document.can_undo()) {
        d.key('Z', false, true);
        CHECK(d.shown() == d.kept() && d.kept() != back.back());
        back.push_back(d.kept());
        CHECK(back.size() < 30);
    }
    CHECK(d.kept().empty());
    // As letras de uma palavra saem juntas.
    CHECK(std::find(back.begin(), back.end(), L"um dois ") != back.end() && std::find(back.begin(), back.end(), L"um dois t") == back.end());
    for (std::size_t i = back.size() - 1; i--;) {
        i % 2 ? d.key('Y', false, true) : d.key('Z', true, true);
        CHECK(d.kept() == back[i] && d.shown() == back[i]);
    }

    // Tecla sobre a seleção, selecionar tudo e atalhos de formatação recusados.
    d.key('A', false, true);
    CHECK(d.at() == (Range{0, d.kept().size()}));
    const auto before = d.kept();
    for (const WORD code : {WORD{'B'}, WORD{'I'}, WORD{'U'}, WORD{'E'}, WORD{'1'}, WORD{'L'}}) d.key(code, false, true);
    CHECK(d.kept() == before && d.shown() == before);
    d.key('X');
    CHECK(d.kept() == L"x" && d.shown() == L"x");

    // Durante a gravação o texto aceita as mesmas teclas, e a gravação continua.
    d.press(Action::pause);
    CHECK(d.input.draft().phase == Phase::dictating);
    d.letters(L"abc");
    d.key(VK_BACK);
    d.key(VK_RETURN);
    CHECK(d.kept() == L"xab\n" && d.shown() == d.kept());
    d.key('Z', false, true);
    CHECK(d.kept() == L"xab" && d.shown() == L"xab" && d.input.draft().phase == Phase::dictating);
    d.key(VK_HOME);
    CHECK(d.at() == (Range{0, 0}));
    d.press(Action::cancel);
    CHECK(d.shown().empty() && !IsWindowVisible(d.editor.window()));
    return true;
}

// Texto que chega durante a digitação não move o cursor nem altera o que foi digitado.
bool arrive() {
    engine(L"spoken", L"250");
    Desk d(true);
    CHECK(d.ready && d.begin(L"inicio meio fim"));
    d.editor.enter();
    // O ditado entra depois de "inicio ", e a pessoa digita no fim.
    d.select(7, 7);
    CHECK(d.speak(Action::pause));
    d.press(Action::pause);
    CHECK(d.wait([&] { return d.stopped(); }));
    d.select(15, 15);
    const std::wstring typed = L" e mais uma frase digitada";
    std::size_t sent = 0;
    bool waited = false;
    CHECK(d.wait([&] {
        if (sent < typed.size()) {
            waited |= d.input.busy();
            d.letters(typed.substr(sent++, 1));
            // Depois de cada tecla, o cursor segue logo após ela.
            if (d.at() != Range{d.kept().size(), d.kept().size()} || d.shown() != d.kept()) return false;
        }
        return sent == typed.size() && !d.input.busy();
    }));
    CHECK(waited && d.kept().starts_with(L"inicio ") && d.kept().ends_with(L" meio fim" + typed) && d.kept().size() > 15 + typed.size());
    CHECK(d.at() == (Range{d.kept().size(), d.kept().size()}) && d.shown() == d.kept());

    // Uma seleção feita à mão continua sobre as mesmas palavras.
    const auto meio = d.kept().find(L"meio");
    d.select(0, 0);
    CHECK(d.speak(Action::pause));
    d.press(Action::pause);
    d.select(static_cast<LONG>(meio), static_cast<LONG>(meio + 4));
    const auto length = d.kept().size();
    CHECK(d.wait([&] { return !d.input.busy(); }) && d.kept().size() > length);
    CHECK(d.kept().substr(d.at().begin, d.at().end - d.at().begin) == L"meio");

    // Digitar no mesmo ponto do ditado pendente: a fala veio antes, e o cursor fica após o digitado.
    d.input.replace({0, d.kept().size()}, L"[]", false);
    d.show();
    d.select(1, 1);
    CHECK(d.speak(Action::pause));
    d.press(Action::pause);
    CHECK(d.wait([&] { return d.stopped(); }) && d.input.busy());
    d.letters(L"xyz");
    CHECK(d.kept() == L"[xyz]" && d.at() == (Range{4, 4}));
    CHECK(d.wait([&] { return !d.input.busy(); }));
    CHECK(d.kept().starts_with(L"[") && d.kept().ends_with(L" xyz]") && d.kept().size() > 10 && d.at().begin == d.kept().size() - 1);
    return !d.device.violations;
}

// Digitar sem parar enquanto fala, no fechamento e até o texto chegar. Nenhuma letra some nem muda de ordem.
bool meanwhile() {
    engine(L"spoken", L"250");
    Desk d(true);
    CHECK(d.ready && d.begin(L"[]"));
    d.editor.enter();
    d.select(1, 1);
    CHECK(d.speak(Action::pause));
    std::wstring typed;
    std::map<std::wstring, int> during;
    const auto type = [&] {
        const auto c = static_cast<wchar_t>(typed.size() % 5 == 4 ? L' ' : L'a' + typed.size() % 26);
        const auto live = !d.stopped();
        d.letters(std::wstring(1, c));
        typed += c;
        ++during[live ? d.input.situation().stopping ? L"fechando" : L"gravando" : d.input.busy() ? L"transcrevendo" : L"pronto"];
        return d.shown() == d.kept() && d.at() == Range{d.kept().size() - 1, d.kept().size() - 1};
    };
    for (int i = 0; i < 30; ++i) CHECK(type());
    CHECK(d.kept() == L"[" + typed + L"]" && d.input.draft().phase == Phase::dictating && d.input.capture());
    d.press(Action::pause);
    bool good = true;
    CHECK(d.wait([&] { good = good && type(); return !d.input.busy() && d.stopped(); }));
    for (int i = 0; i < 5; ++i) CHECK(type());
    for (const auto& [name, n] : during) std::printf("%s: %d letras\n", narrow(name).c_str(), n);
    CHECK(good && during[L"gravando"] >= 30 && during[L"transcrevendo"] > 5);
    // A fala fica no lugar onde começou, antes do que foi digitado.
    CHECK(d.kept().starts_with(L"[") && d.kept().ends_with(L" " + typed + L"]") && d.kept().size() > typed.size() + 5);

    // Escrever sobre a seleção que a fala ia trocar conserva os dois.
    d.input.replace({0, d.kept().size()}, L"um dois tres", false);
    d.show();
    d.select(3, 7);
    CHECK(d.speak(Action::pause));
    d.letters(L"2");
    CHECK(d.kept() == L"um 2 tres");
    d.press(Action::pause);
    CHECK(d.wait([&] { return !d.input.busy() && d.stopped(); }));
    CHECK(d.kept().starts_with(L"um ") && d.kept().ends_with(L" 2 tres") && d.kept().size() > 12);
    // Mouse 5 leva a fala e o que foi escrito durante ela.
    d.select(static_cast<LONG>(d.kept().size()), static_cast<LONG>(d.kept().size()));
    CHECK(d.speak(Action::pause));
    d.letters(L" fim");
    d.press(Action::confirm);
    // Sem mostrar a janela, para o texto confirmado não ser usado na despedida.
    for (const auto end = GetTickCount64() + 20000; !d.input.confirmations() && GetTickCount64() < end; Sleep(1)) d.input.poll(d.focus);
    const auto out = widen(d.input.take_confirmed());
    CHECK(out.starts_with(L"um ") && out.ends_with(L" fim") && out.find(L" 2 tres ") != out.npos);
    return !d.device.violations;
}

// A linha do tempo só tem palavras ditas. As digitadas não ganham um trecho do áudio.
bool timeline() {
    engine(L"spoken");
    Desk d(true);
    CHECK(d.ready && d.begin(L"antes "));
    d.editor.enter();
    d.select(6, 6);
    CHECK(d.speak(Action::pause));
    pump(300);
    d.press(Action::pause);
    CHECK(d.wait([&] { return !d.input.busy() && d.stopped(); }));
    const auto said = d.kept().substr(6);
    d.letters(L" digitada");
    pump(900);
    d.show();
    CHECK(d.kept() == L"antes " + said + L" digitada" && d.editor.history().size() > 4);
    const auto word = [&](Range r) { return d.kept().substr(r.begin, r.end - r.begin); };
    // Percorrer a linha inteira acende só o que foi dito, na ordem.
    std::wstring seen;
    std::size_t last = 0;
    for (int i = 0; i <= 200; ++i) {
        d.move(d.editor.timeline(i / 200.f));
        const auto lit = d.editor.lit();
        CHECK(lit && lit->begin >= last);
        if (seen.empty() || lit->begin != last) seen += (seen.empty() ? L"" : L" ") + word(*lit);
        last = lit->begin;
    }
    std::printf("dito \"%s\", na linha \"%s\"\n", narrow(said).c_str(), narrow(seen).c_str());
    CHECK(seen == said);
    // Apontar no texto: a palavra dita acende o trecho dela, e a digitada não acende nada.
    const auto over = [&](std::size_t at) {
        POINTL p{};
        d.editor.text().send(EM_POSFROMCHAR, reinterpret_cast<WPARAM>(&p), static_cast<LPARAM>(at));
        d.move({5, 5});
        d.move({p.x + 3, p.y + 14});
        return d.editor.lit();
    };
    const auto spoken = over(7);
    CHECK(spoken && spoken->begin == 6 && !over(2) && !over(d.kept().size() - 4));
    return true;
}

// Edições aleatórias nas teclas, com ditados chegando no meio. O rascunho e a tela nunca divergem.
bool random() {
    engine(L"spoken", L"15");
    Desk d(true);
    CHECK(d.ready && d.begin(L"base do texto"));
    d.editor.enter();
    std::mt19937 dice(20261223);
    const auto pick = [&](std::size_t n) { return std::uniform_int_distribution<std::size_t>(0, n - 1)(dice); };
    const std::wstring letters = L"aab  c\x00E7\x00E3o";
    std::map<int, int> count;
    const auto end = GetTickCount64() + 12000;
    int arrived = 0;
    std::size_t pieces = d.input.draft().segments.size();
    while (GetTickCount64() < end) {
        const auto action = pick(100);
        if (action < 55) d.letters(std::wstring(1, letters[pick(letters.size())]));
        else if (action < 65) d.key(pick(2) ? VK_BACK : VK_DELETE);
        else if (action < 69) d.key(VK_RETURN);
        else if (action < 80) d.key(pick(2) ? VK_LEFT : VK_RIGHT, pick(2) == 0, pick(3) == 0);
        else if (action < 88) d.key('Z', false, true);
        else if (action < 92) d.key('Y', false, true);
        else if (action < 95) d.letters(L"\xD83D\xDE00");
        else if (!d.input.busy() || !d.stopped()) {
            // Entre começar e parar, as teclas continuam chegando.
            if (d.stopped()) { CHECK(d.speak(Action::pause, 20)); }
            else {
                d.press(Action::pause);
                CHECK(d.wait([&] { return d.stopped(); }));
            }
        }
        ++count[static_cast<int>(action / 10)];
        d.input.poll(42);
        d.show();
        if (d.input.draft().segments.size() != pieces) { pieces = d.input.draft().segments.size(); ++arrived; }
        const auto at = d.editor.text().selection();
        if (d.shown() != d.kept() || at.cpMin != static_cast<LONG>(d.at().begin) || at.cpMax != static_cast<LONG>(d.at().end)) {
            std::printf("divergiu: tela %zu, rascunho %zu, cursor %ld-%ld e %zu-%zu\n", d.shown().size(), d.kept().size(), at.cpMin, at.cpMax, d.at().begin, d.at().end);
            return false;
        }
    }
    int total = 0;
    for (const auto& [kind, n] : count) total += n;
    std::printf("%d ações, %d ditados\n", total, arrived);
    CHECK(total > 200 && arrived > 3);
    while (d.input.undo()) { d.show(); CHECK(d.shown() == d.kept()); }
    CHECK(d.kept().empty());
    return true;
}

// Mouse 4 dita no cursor ou substitui a seleção, com os espaços certos em volta.
bool resume() {
    engine(L"spoken");
    Desk d(true);
    const auto dictate = [&] {
        if (!d.speak(Action::pause)) return false;
        d.press(Action::pause);
        return d.wait([&] { return !d.input.busy(); });
    };
    CHECK(d.ready && d.begin(L"bom dia mundo"));
    d.editor.enter();
    d.select(4, 4);
    CHECK(dictate() && d.kept().starts_with(L"bom ") && d.kept().ends_with(L" dia mundo") && d.kept().size() > 16);
    CHECK(d.kept().find(L"  ") == std::wstring::npos && d.input.undo() && d.kept() == L"bom dia mundo");
    d.show();
    d.select(4, 7);
    CHECK(d.speak(Action::pause));
    // Gravando, a seleção continua à vista. O trecho não acompanha o cursor.
    CHECK(d.kept() == L"bom dia mundo" && d.shown() == L"bom dia mundo");
    d.select(13, 13);
    d.press(Action::pause);
    CHECK(d.wait([&] { return !d.input.busy(); }));
    CHECK(d.kept().starts_with(L"bom ") && d.kept().ends_with(L" mundo") && d.kept().find(L"dia") == std::wstring::npos);
    CHECK(d.at() == (Range{d.kept().size(), d.kept().size()}));
    CHECK(d.input.undo() && d.kept() == L"bom dia mundo");
    d.show();

    // Falha preserva o texto e a seleção, e repetir ainda a substitui.
    engine(L"run_throw");
    d.select(4, 7);
    CHECK(d.speak(Action::pause));
    d.press(Action::pause);
    CHECK(d.wait([&] { return d.input.retained(); }) && d.kept() == L"bom dia mundo" && d.at() == (Range{4, 7}));
    engine(L"spoken");
    d.press(Action::pause);
    CHECK(d.wait([&] { return !d.input.busy(); }) && d.kept().find(L"dia") == std::wstring::npos && d.kept().ends_with(L" mundo"));
    return !d.device.violations;
}

// O foco só vem por pedido e só volta para uma janela que ainda existe.
bool focus() {
    Desk d;
    const auto window = d.editor.window();
    auto first = other();
    const auto second = other(300);
    desk::raise(first);
    CHECK(d.ready && d.begin(L"uma frase de teste") && desk::facing == first && GetFocus() == first);
    const auto click = [&](POINT p) {
        SendMessageW(window, WM_LBUTTONDOWN, MK_LBUTTON, MAKELPARAM(p.x, p.y));
        SendMessageW(window, WM_LBUTTONUP, 0, MAKELPARAM(p.x, p.y));
        pump();
    };
    // Um botão não toma o foco. O texto toma, e o cursor vai para o ponto clicado.
    click(d.editor.middle(Command::main));
    d.press(Action::pause);
    CHECK(desk::facing == first && d.kept() == L"uma frase de testeteste ");
    const auto& area = d.editor.text().area();
    click({area.left + 1, area.top + 20});
    CHECK(desk::facing == window && GetFocus() == window && d.at() == (Range{0, 0}) && d.editor.origin() == first);
    d.letters(L"X");
    CHECK(d.kept().starts_with(L"Xuma"));
    // Confirmar devolve o foco na hora, com a despedida ainda na tela.
    d.press(Action::confirm);
    CHECK(d.input.confirmations() == 1 && IsWindowVisible(window) && desk::facing == first && GetFocus() == first);

    // Pelo teclado, entrar e sair. A janela lembrada é a última que estava na frente.
    CHECK(d.begin(L"outra"));
    d.editor.enter();
    CHECK(desk::facing == window);
    d.editor.leave();
    CHECK(desk::facing == first);
    desk::raise(second);
    d.editor.enter();
    CHECK(d.editor.origin() == second);
    d.press(Action::cancel);
    CHECK(desk::facing == second && !IsWindowVisible(window));

    // Se a pessoa já foi para outra janela, fechar não mexe no foco dela.
    CHECK(d.begin(L"outra"));
    d.editor.enter();
    desk::raise(first);
    d.press(Action::cancel);
    CHECK(desk::facing == first);

    // A janela anterior foi fechada. O foco não é empurrado para nenhuma outra.
    desk::raise(second);
    CHECK(d.begin(L"outra"));
    d.editor.enter();
    DestroyWindow(second);
    d.press(Action::cancel);
    CHECK(desk::facing == window && !IsWindowVisible(window));
    // O modo pequeno não tem texto. Entrar abre a janela grande.
    desk::raise(first);
    CHECK(d.begin(L"outra"));
    click({660 - 32, 26});
    CHECK(d.editor.look().compact && desk::facing == first);
    d.editor.enter();
    CHECK(!d.editor.look().compact && desk::facing == window);
    DestroyWindow(first);
    return true;
}

UINT mark(const wchar_t* name) { return RegisterClipboardFormatW(name); }
bool marked() {
    return IsClipboardFormatAvailable(mark(L"ExcludeClipboardContentFromMonitorProcessing")) &&
        IsClipboardFormatAvailable(mark(L"CanIncludeInClipboardHistory")) && IsClipboardFormatAvailable(mark(L"CanUploadToCloudClipboard"));
}
// Copiar só a pedido, com as três marcas. Colar entra como texto simples e em um passo só.
bool clipboard() {
    engine(L"spoken", L"400");
    Desk d(true);
    CHECK(d.ready && d.begin(L"linha um\nlinha dois"));
    const auto window = d.editor.window();
    const auto start = GetClipboardSequenceNumber();
    d.editor.enter();
    d.letters(L"a");
    d.key(VK_BACK);
    d.key('A', false, true);
    d.select(6, 14);
    // Sem seleção não há o que copiar.
    d.select(0, 0);
    d.key('C', false, true);
    d.key('X', false, true);
    CHECK(GetClipboardSequenceNumber() == start && d.kept() == L"linha um\nlinha dois");
    d.select(6, 14);
    d.key('C', false, true);
    CHECK(GetClipboardSequenceNumber() != start && marked() && paste_text(window) == L"um\r\nlinha" && d.kept() == L"linha um\nlinha dois");
    const DWORD no = 0;
    CHECK(OpenClipboard(window));
    for (const auto* name : {L"CanIncludeInClipboardHistory", L"CanUploadToCloudClipboard"}) {
        const auto* value = static_cast<const DWORD*>(GlobalLock(GetClipboardData(mark(name))));
        CHECK(value && *value == no);
    }
    CloseClipboard();
    // Recortar, colar e desfazer.
    d.key('X', false, true);
    CHECK(d.kept() == L"linha  dois" && marked());
    d.key('V', false, true);
    CHECK(d.kept() == L"linha um\nlinha dois" && d.shown() == d.kept() && d.at() == (Range{14, 14}));
    d.key('Z', false, true);
    d.key('Z', false, true);
    CHECK(d.kept() == L"linha um\nlinha dois");
    d.select(0, 5);
    d.key(VK_INSERT, false, true);
    CHECK(paste_text(window) == L"linha");
    d.key(VK_DELETE, true);
    CHECK(d.kept() == L" um\nlinha dois");
    d.key(VK_INSERT, true);
    CHECK(d.kept() == L"linha um\nlinha dois");

    // O botão copia tudo. A prévia e o ditado pendente não entram.
    d.select(static_cast<LONG>(d.kept().size()), static_cast<LONG>(d.kept().size()));
    CHECK(d.speak(Action::pause));
    auto scene = d.composer.compose(d.input);
    CHECK(scene.tools[3] && scene.tools[1]);
    scene.text += L" prévia solta";
    scene.provisional = {{19, scene.text.size()}};
    scene.insets = {{{19, scene.text.size()}, 19}};
    d.editor.show(scene);
    // Gravando, Desfazer, Copiar, o modo pequeno e os dois botões de baixo estão ligados.
    for (int i = 0; i < 4; ++i) d.key(VK_TAB);
    d.key(VK_RETURN);
    for (int i = 0; i < 4; ++i) d.key(VK_TAB, true);
    CHECK(paste_text(window) == L"linha um\r\nlinha dois" && marked());
    d.press(Action::pause);
    CHECK(d.wait([&] { return !d.input.busy(); }));

    // Com a área presa por outro programa, recortar não apaga.
    const auto kept = d.kept();
    std::atomic<int> stage = 0;
    std::thread holder([&] {
        OpenClipboard(nullptr);
        stage = 1;
        while (stage == 1) Sleep(1);
        CloseClipboard();
    });
    while (!stage) Sleep(1);
    d.select(0, 5);
    d.key('X', false, true);
    const bool intact = d.kept() == kept && d.editor.told().starts_with(L"Não foi possível copiar");
    d.key('V', false, true);
    stage = 2;
    holder.join();
    CHECK(intact && d.kept() == kept);
    return !d.device.violations;
}

// Esc fecha a consulta, e só o seguinte segue adiante. A mesma cena não a reabre.
bool escape() {
    Desk d;
    CHECK(d.ready && d.begin(L"marca para quarta"));
    CHECK(!d.editor.dismiss());
    auto scene = d.composer.compose(d.input);
    scene.marks = {{{11, 17}, true}};
    scene.consult = Consult{0, L"Atenção: dia", L"terça"};
    d.editor.show(scene);
    const auto bubble = [] {
        HWND found = nullptr;
        EnumThreadWindows(GetCurrentThreadId(), [](HWND w, LPARAM out) -> BOOL {
            wchar_t name[32]{};
            GetClassNameW(w, name, 32);
            if (IsWindowVisible(w) && !std::wcscmp(name, L"Enuncy.Aviso")) *reinterpret_cast<HWND*>(out) = w;
            return TRUE;
        }, reinterpret_cast<LPARAM>(&found));
        return found != nullptr;
    };
    CHECK(bubble() && d.editor.dismiss() && !bubble() && !d.editor.dismiss());
    d.editor.show(scene);
    CHECK(!bubble() && d.shown() == L"marca para quarta");
    // Uma consulta nova abre de novo, também pela tecla.
    scene.consult->original = L"segunda";
    d.editor.show(scene);
    CHECK(bubble());
    d.editor.enter();
    d.key(VK_ESCAPE);
    CHECK(!bubble() && IsWindowVisible(d.editor.window()) && d.kept() == L"marca para quarta");
    return true;
}

// O que um leitor de tela recebe, por um cliente de verdade em outra thread. Tudo feito só pelo teclado.
bool access() {
    Desk d;
    CHECK(d.ready && d.begin(L"uma frase"));
    d.editor.enter();
    const auto ask = [&](const wchar_t* press) { return desk::read(d.editor.window(), press); };
    const auto names = desk::names;
    auto list = ask(nullptr);
    CHECK(names(list) == L"Revisão automática*|Comandos de voz*|Desfazer|Refazer*|Copiar|Novo rascunho*|Rascunhos*|Só o indicador|Texto do ditado<|Retomar|Inserir|");
    for (const auto& s : list) CHECK(s.name == L"Texto do ditado" ? s.type != UIA_ButtonControlTypeId : s.type == UIA_ButtonControlTypeId && s.invoke);
    // Tab percorre o que está ligado e volta ao texto. Letras em um botão não escrevem.
    std::wstring order;
    for (int i = 0; i < 7; ++i) {
        d.key(VK_TAB);
        if (i == 0) d.letters(L"zz");
        for (const auto& s : ask(nullptr)) if (s.focus) order += s.name + L"|";
    }
    CHECK(order == L"Retomar|Inserir|Desfazer|Copiar|Só o indicador|Texto do ditado|Retomar|" && d.kept() == L"uma frase");
    // Espaço aciona o botão com foco. O nome acompanha o estado.
    d.key(VK_SPACE);
    CHECK(d.input.draft().phase == Phase::dictating && names(ask(nullptr)).find(L"Pausar<|") != std::wstring::npos);
    d.key(VK_RETURN);
    CHECK(d.kept() == L"uma fraseteste ");
    // Shift+Tab volta ao texto.
    d.key(VK_TAB, true);
    d.letters(L"!");
    CHECK(d.kept() == L"uma fraseteste !");
    // O leitor de tela aciona pelo próprio pedido. Um botão desligado não atende.
    ask(L"Desfazer");
    CHECK(d.kept() == L"uma fraseteste ");
    ask(L"Rascunhos");
    CHECK(d.kept() == L"uma fraseteste " && d.shown() == d.kept());
    // Ditar, pausar e confirmar pelos atalhos da janela.
    d.key(VK_SPACE, false, true);
    CHECK(d.input.draft().phase == Phase::dictating && d.kept() == L"uma fraseteste ");
    d.key(VK_SPACE, false, true);
    CHECK(d.kept() == L"uma fraseteste teste ");
    d.key(VK_RETURN, false, true);
    CHECK(d.input.confirmations() == 1 && d.input.take_confirmed().empty());
    return true;
}
struct Listener : IUIAutomationEventHandler, IUIAutomationFocusChangedEventHandler, IUIAutomationNotificationEventHandler {
    std::atomic<int> moves = 0, focused = 0;
    std::string read, states, calls;
    std::mutex turn;
    void call(const wchar_t* open, BSTR text, const wchar_t* close) {
        const std::lock_guard held(turn);
        calls += narrow(open + std::wstring(text) + close);
    }
    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID id, void** out) override {
        *out = id == __uuidof(IUnknown) || id == __uuidof(IUIAutomationEventHandler) ? static_cast<IUIAutomationEventHandler*>(this) :
            id == __uuidof(IUIAutomationFocusChangedEventHandler) ? static_cast<IUIAutomationFocusChangedEventHandler*>(this) :
            id == __uuidof(IUIAutomationNotificationEventHandler) ? static_cast<IUIAutomationNotificationEventHandler*>(this) : static_cast<void*>(nullptr);
        return *out ? S_OK : E_NOINTERFACE;
    }
    ULONG STDMETHODCALLTYPE AddRef() override { return 2; }
    ULONG STDMETHODCALLTYPE Release() override { return 1; }
    HRESULT STDMETHODCALLTYPE HandleAutomationEvent(IUIAutomationElement* from, EVENTID event) override {
        // De trás, o Narrador só fala o alerta, e o que ele lê é o nome.
        if (event == UIA_SystemAlertEventId) {
            BSTR name = nullptr;
            if (SUCCEEDED(from->get_CurrentName(&name)) && name) call(L"{", name, L"}");
            SysFreeString(name);
            return S_OK;
        }
        ++moves;
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE HandleFocusChangedEvent(IUIAutomationElement*) override {
        ++focused;
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE HandleNotificationEvent(IUIAutomationElement*, NotificationKind, NotificationProcessing, BSTR text, BSTR subject) override {
        if (text && subject && std::wstring_view(subject) == L"Enuncy.Texto") read += "<" + narrow(text) + ">";
        if (text && subject && std::wstring_view(subject) == L"Enuncy.Estado") states += "<" + narrow(text) + ">";
        if (text) call(L"[", text, L"]");
        return S_OK;
    }
};
// Roda em outro processo, como o Narrador. Escreve o que há no elemento com foco: tipo, letra, linha e texto.
int peek(HWND window, bool hear) {
    using Microsoft::WRL::ComPtr;
    CoInitializeEx(nullptr, COINIT_MULTITHREADED);
    {
        ComPtr<IUIAutomation> automation;
        ComPtr<IUIAutomationElement> root, at;
        ComPtr<IUIAutomationTreeWalker> walker;
        if (FAILED(CoCreateInstance(CLSID_CUIAutomation8, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&automation))) || FAILED(patient(automation.Get())) ||
            FAILED(automation->ElementFromHandle(window, &root)) || FAILED(automation->get_RawViewWalker(&walker))) return 1;
        walker->GetFirstChildElement(root.Get(), &at);
        for (BOOL focus = FALSE; at;) {
            at->get_CurrentHasKeyboardFocus(&focus);
            if (focus) break;
            ComPtr<IUIAutomationElement> next;
            walker->GetNextSiblingElement(at.Get(), &next);
            at = next;
        }
        if (!at) return 2;
        int type = 0;
        at->get_CurrentControlType(&type);
        const auto grab = [](IUIAutomationTextRange* range) {
            BSTR raw = nullptr;
            std::wstring out = L"(falha)";
            if (range && SUCCEEDED(range->GetText(-1, &raw)) && raw) out.assign(raw, SysStringLen(raw));
            SysFreeString(raw);
            for (auto& c : out) if (c < 32) c = L'/';
            return out;
        };
        ComPtr<IUIAutomationTextPattern> pattern;
        ComPtr<IUIAutomationTextRange> document, range;
        ComPtr<IUIAutomationTextRangeArray> ranges;
        at->GetCurrentPatternAs(UIA_TextPatternId, IID_PPV_ARGS(&pattern));
        std::wstring letter = L"(falha)", line = letter;
        if (pattern) {
            pattern->get_DocumentRange(&document);
            if (SUCCEEDED(pattern->GetSelection(&ranges)) && ranges && SUCCEEDED(ranges->GetElement(0, &range)) && range) {
                range->ExpandToEnclosingUnit(TextUnit_Character);
                letter = grab(range.Get());
                range->ExpandToEnclosingUnit(TextUnit_Line);
                line = grab(range.Get());
            }
        }
        ComPtr<IUIAutomationValuePattern> value;
        BSTR raw = nullptr;
        at->GetCurrentPatternAs(UIA_ValuePatternId, IID_PPV_ARGS(&value));
        if (value) value->get_CurrentValue(&raw);
        if (hear) {
            Listener own;
            automation->AddAutomationEventHandler(UIA_Text_TextSelectionChangedEventId, at.Get(), TreeScope_Element, nullptr, &own);
            automation->AddFocusChangedEventHandler(nullptr, &own);
            ComPtr<IUIAutomation5> newer;
            if (SUCCEEDED(automation.As(&newer))) newer->AddNotificationEventHandler(root.Get(), TreeScope_Subtree, nullptr, &own);
            Sleep(4000);
            std::printf("avisos %d de foco %d ", own.moves.load(), own.focused.load());
            automation->RemoveAllEventHandlers();
            for (auto& ch : own.read) if (ch == '\n' || ch == '\r') ch = '/';
            std::printf("lido %s ", own.read.c_str());
        }
        std::printf("tipo %d letra [%s] linha [%s] texto [%s] valor [%s]", type, narrow(letter).c_str(), narrow(line).c_str(), narrow(grab(document.Get())).c_str(),
            raw ? narrow(raw).c_str() : "sem");
    }
    CoUninitialize();
    return 0;
}
// Ouve, de outro processo, só os avisos de estado e na ordem em que saem. A janela pode nem ter foco nem estar à vista.
std::wstring told_event(HWND window, const wchar_t* which) { return L"Local\\Enuncy.E10." + std::to_wstring(reinterpret_cast<std::uintptr_t>(window)) + which; }
int overhear(HWND window, bool all) {
    using Microsoft::WRL::ComPtr;
    const auto ready = OpenEventW(EVENT_MODIFY_STATE, FALSE, told_event(window, L".pronto").c_str());
    const auto end = OpenEventW(SYNCHRONIZE, FALSE, told_event(window, L".fim").c_str());
    if (!ready || !end) return 1;
    CoInitializeEx(nullptr, COINIT_MULTITHREADED);
    {
        ComPtr<IUIAutomation> automation;
        ComPtr<IUIAutomation5> newer;
        ComPtr<IUIAutomationElement> root;
        Listener own;
        if (FAILED(CoCreateInstance(CLSID_CUIAutomation8, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&automation))) || FAILED(patient(automation.Get())) || FAILED(automation.As(&newer)) ||
            FAILED(automation->ElementFromHandle(window, &root)) || FAILED(newer->AddNotificationEventHandler(root.Get(), TreeScope_Subtree, nullptr, &own))) return 2;
        ComPtr<IUIAutomationElement> herald;
        if (all) {
            HWND quiet = nullptr;
            while ((quiet = FindWindowExW(nullptr, quiet, L"Enuncy.Alerta", nullptr)) != nullptr && GetWindow(quiet, GW_OWNER) != window) {}
            if (!quiet || IsWindowVisible(quiet) || FAILED(automation->ElementFromHandle(quiet, &herald)) ||
                FAILED(automation->AddAutomationEventHandler(UIA_SystemAlertEventId, herald.Get(), TreeScope_Element, nullptr, &own))) return 3;
        }
        SetEvent(ready);
        WaitForSingleObject(end, 12000);
        // O último aviso ainda pode estar a caminho.
        Sleep(300);
        automation->RemoveAllEventHandlers();
        std::printf("%s", all ? own.calls.c_str() : own.states.c_str());
    }
    CoUninitialize();
    return 0;
}
std::string outside(HWND window, const wchar_t* mode = L"peek", std::function<void()> each = {}) {
    SECURITY_ATTRIBUTES inherit{sizeof(inherit), nullptr, TRUE};
    HANDLE from = nullptr, to = nullptr;
    if (!CreatePipe(&from, &to, &inherit, 0)) return {};
    wchar_t self[MAX_PATH]{}, name[64]{};
    GetModuleFileNameW(nullptr, self, MAX_PATH);
    DWORD size = 0;
    GetUserObjectInformationW(GetThreadDesktop(GetCurrentThreadId()), UOI_NAME, name, sizeof(name), &size);
    auto command = L"\"" + std::wstring(self) + L"\" " + mode + L" " + std::to_wstring(reinterpret_cast<std::uintptr_t>(window));
    STARTUPINFOW startup{sizeof(startup)};
    startup.lpDesktop = name;
    startup.dwFlags = STARTF_USESTDHANDLES;
    startup.hStdOutput = to;
    PROCESS_INFORMATION process{};
    const bool begun = CreateProcessW(nullptr, command.data(), nullptr, nullptr, TRUE, CREATE_NO_WINDOW, nullptr, nullptr, &startup, &process) != FALSE;
    CloseHandle(to);
    std::string said;
    if (begun) {
        for (const auto end = GetTickCount64() + 15000; WaitForSingleObject(process.hProcess, 0) == WAIT_TIMEOUT && GetTickCount64() < end;) { desk::pump(); Sleep(1); if (each) each(); }
        TerminateProcess(process.hProcess, 3);
        char part[512];
        for (DWORD read = 0; ReadFile(from, part, sizeof(part), &read, nullptr) && read;) said.append(part, read);
        CloseHandle(process.hThread);
        CloseHandle(process.hProcess);
    }
    CloseHandle(from);
    return said;
}
// O Narrador lê de outro processo: ao entrar, por letra e por linha, com aviso a cada movimento do cursor.
bool reader() {
    Desk d;
    CHECK(d.ready && d.begin(L"uma frase\noutra linha"));
    d.editor.enter();
    pump(100);
    // Sem o estilo de barra de título, o Narrador se cala quando o cursor anda. A barra em si não ocupa espaço.
    RECT whole{}, inner{};
    GetWindowRect(d.editor.window(), &whole);
    GetClientRect(d.editor.window(), &inner);
    CHECK((GetWindowLongPtrW(d.editor.window(), GWL_STYLE) & WS_CAPTION) == WS_CAPTION);
    CHECK(inner.right == whole.right - whole.left && inner.bottom == whole.bottom - whole.top);
    const auto found = [&](const char* letter, const char* line, const wchar_t* mode = L"peek", std::function<void()> each = {}) {
        const auto said = outside(d.editor.window(), mode, std::move(each));
        std::printf("%s\n", said.c_str());
        return said.find("tipo " + std::to_string(UIA_DocumentControlTypeId) + " letra [" + letter + "] linha [" + line + "] texto [uma frase/outra linha]") != said.npos &&
            (mode[0] == L'p' || (said.find("avisos ") != said.npos && std::atoi(said.c_str() + said.find("avisos ") + 7) >= 6 && said.find("de foco 0 ") == said.npos &&
                // Uma leitura por entrada. A segunda entrada foi interrompida por uma seta, e a pessoa não ouve o texto por cima da letra.
                said.find("lido <uma frase/outra linha> ") != said.npos));
    };
    CHECK(found("", "outra linha"));
    d.key(VK_HOME);
    CHECK(found("o", "outra linha"));
    d.key(VK_RIGHT);
    CHECK(found("u", "outra linha"));
    d.key(VK_UP);
    CHECK(found("m", "uma frase/"));
    const auto start = GetTickCount64();
    int pressed = 0;
    CHECK(found("m", "uma frase/", L"hear", [&] {
        if (GetTickCount64() - start > 1200 + pressed * 150u && pressed < 6) { ++pressed; d.key(pressed % 2 ? VK_LEFT : VK_RIGHT); }
        // Sair e voltar, como em Ctrl+F2.
        if (pressed == 6 && GetTickCount64() - start > 2400) { ++pressed; desk::facing = nullptr; SetFocus(nullptr); }
        if (pressed == 7 && GetTickCount64() - start > 2700) { ++pressed; d.editor.enter(); }
        if (pressed == 8 && GetTickCount64() - start > 3300) { ++pressed; desk::facing = nullptr; SetFocus(nullptr); d.editor.enter(); }
        if (pressed == 9 && GetTickCount64() - start > 3400) { ++pressed; d.key(VK_RIGHT); d.key(VK_LEFT); }
    }));
    return true;
}
// Com o microfone aberto, a voz do leitor de tela entraria no ditado.
bool hushed() {
    engine(L"spoken", L"250");
    Desk d(true);
    CHECK(d.ready && d.begin(L"uma frase"));
    d.editor.enter();
    d.select(0, 0);
    CHECK(d.speak(Action::pause));
    const auto start = GetTickCount64();
    int step = 0;
    const auto said = outside(d.editor.window(), L"hear", [&] {
        if (step == 0 && GetTickCount64() - start > 1500) { ++step; desk::facing = nullptr; SetFocus(nullptr); }
        if (step == 1 && GetTickCount64() - start > 1800) { ++step; d.editor.enter(); }
    });
    std::printf("%s\n", said.c_str());
    CHECK(d.input.draft().phase == Phase::dictating && d.input.capture());
    CHECK(said.find("de foco 1 lido  tipo") != said.npos);
    return true;
}
// O resultado de uma entrega é a última coisa que o leitor de tela diz. Outro aviso logo depois calaria este.
bool told() {
    struct Case { const wchar_t* title; const wchar_t* brief; Act act; bool attention; };
    const Case cases[]{{L"Inserido no Bloco de Notas", L"", Act::insert, false}, {L"Não conferido no Bloco de Notas", L"Não conferido. Olhe lá", Act::insert, true},
        {L"Copiado", L"", Act::copy, false}};
    for (const bool compact : {false, true})
        for (const bool motion : {true, false})
            for (const auto& c : cases) {
                EditorWindow editor;
                Look look;
                look.compact = compact, look.as_left = true;
                EditorWindow::Options options{false};
                options.motion = motion ? +[] { return true; } : +[] { return false; };
                // Na frente, o resultado sai no aviso de estado. De trás, sai no alerta, e quem confere é behind.
                static HWND ahead;
                options.front = +[]() -> HWND { return ahead; };
                CHECK(editor.create(look, options));
                ahead = editor.window();
                const auto ready = CreateEventW(nullptr, TRUE, FALSE, told_event(editor.window(), L".pronto").c_str());
                const auto end = CreateEventW(nullptr, TRUE, FALSE, told_event(editor.window(), L".fim").c_str());
                CHECK(ready && end);
                Scene scene;
                scene.mood = Mood::paused;
                scene.text = L"uma frase";
                scene.dictation = scene.generation = 1;
                CHECK(editor.show(scene));
                int step = 0;
                ULONGLONG at = 0;
                const auto said = outside(editor.window(), L"told", [&] {
                    if (step == 0 && WaitForSingleObject(ready, 0) == WAIT_OBJECT_0) {
                        scene.mood = Mood::delivering;
                        scene.act = c.act;
                        editor.show(scene);
                        Scene over;
                        over.rest = true;
                        over.closed = 1;
                        over.note = Note{c.act == Act::copy ? Glyph::copy : c.attention ? Glyph::eye : Glyph::check, c.title, L"2 palavras", L"", c.attention, c.brief};
                        editor.show(over);
                        ++step;
                        at = GetTickCount64();
                    }
                    if (step == 1 && GetTickCount64() - at > 2500) { ++step; SetEvent(end); }
                });
                CloseHandle(ready);
                CloseHandle(end);
                const std::wstring title = compact && *c.brief ? c.brief : c.title;
                const auto wanted = "<" + narrow(title), last = said.empty() ? said : said.substr(said.rfind('<'));
                std::printf("%s, animação %s: %s\n", compact ? "só o indicador" : "janela", motion ? "ligada" : "desligada", said.c_str());
                CHECK(step == 2 && last.starts_with(wanted));
            }
    return true;
}
// H4. Com outro programa na frente, o resultado e o que impede ditar saem uma vez, no alerta que o Narrador fala. O resto continua no comum.
bool behind() {
    static HWND ahead;
    ahead = nullptr;
    const auto ends = [](const wchar_t* title, bool attention, const wchar_t* brief = L"") {
        Scene scene;
        scene.rest = true;
        scene.closed = 1;
        scene.note = Note{attention ? Glyph::eye : Glyph::check, title, L"2 palavras", L"", attention, brief};
        return scene;
    };
    const auto stops = [](const wchar_t* title, bool refused) {
        Scene scene;
        scene.mood = Mood::error;
        scene.text = L"uma frase";
        scene.dictation = scene.generation = 1;
        scene.refused = refused;
        scene.card = Card{title, L"Seu texto está guardado.", L"Tentar de novo", Command::retry};
        return scene;
    };
    auto recording = stops(L"", false);
    recording.mood = Mood::recording;
    recording.card.reset();
    struct Case { const char* name; Scene scene; const char *wide, *tiny; bool ours = false, talking = false; };
    const Case cases[]{
        {"inserido", ends(L"Inserido no Bloco de Notas", false), "{Inserido no Bloco de Notas. 2 palavras}", "{Inserido no Bloco de Notas}"},
        {"não conferido", ends(L"Não conferido no Bloco de Notas", true, L"Não conferido. Olhe lá"), "{Não conferido no Bloco de Notas. 2 palavras}", "{Não conferido. Olhe lá}"},
        {"microfone", stops(L"Microfone não encontrado", false), "{Microfone não encontrado. Seu texto está guardado.}", "{Microfone não encontrado. Seu texto está guardado.}"},
        {"senha", stops(L"Campo de senha", true), "{Campo de senha. Seu texto está guardado.}", "{Campo de senha. Seu texto está guardado.}"},
        // Com o microfone aberto, a voz do Narrador entraria no ditado.
        {"gravando", recording, "", "", false, true},
        // Na frente, tudo sai como antes de H4.
        {"na frente, inserido", ends(L"Inserido no Bloco de Notas", false), "[Inserido no Bloco de Notas. 2 palavras]", "[Inserido no Bloco de Notas]", true},
        {"na frente, microfone", stops(L"Microfone não encontrado", false), "", "", true},
    };
    for (const bool compact : {false, true})
        for (const auto& c : cases) {
            EditorWindow editor;
            Look look;
            look.compact = compact, look.as_left = true;
            EditorWindow::Options options{false};
            options.motion = +[] { return false; };
            options.front = +[]() -> HWND { return ahead; };
            CHECK(editor.create(look, options));
            ahead = c.ours ? editor.window() : nullptr;
            const auto ready = CreateEventW(nullptr, TRUE, FALSE, told_event(editor.window(), L".pronto").c_str());
            const auto end = CreateEventW(nullptr, TRUE, FALSE, told_event(editor.window(), L".fim").c_str());
            CHECK(ready && end);
            Scene scene;
            scene.mood = Mood::paused;
            scene.text = L"uma frase";
            scene.dictation = scene.generation = 1;
            CHECK(editor.show(scene));
            int step = 0;
            ULONGLONG at = 0;
            const auto said = outside(editor.window(), L"behind", [&] {
                if (step == 0 && WaitForSingleObject(ready, 0) == WAIT_OBJECT_0) {
                    if (c.scene.rest) {
                        scene.mood = Mood::delivering;
                        editor.show(scene);
                    }
                    editor.show(c.scene);
                    if (c.talking) editor.tell(L"Pause antes de trocar de rascunho");
                    // A mesma cena de novo, como o host faz a cada mudança. Não pode repetir o aviso.
                    editor.show(c.scene);
                    ++step;
                    at = GetTickCount64();
                }
                if (step == 1 && GetTickCount64() - at > 1500) { ++step; SetEvent(end); }
            });
            CloseHandle(ready);
            CloseHandle(end);
            const std::string wanted = compact ? c.tiny : c.wide;
            std::printf("%s, %s: %s\n", compact ? "pequena" : "grande", c.name, said.c_str());
            CHECK(step == 2 && said.find("uma frase") == said.npos);
            const auto first = said.find('{');
            if (c.ours || wanted.empty()) CHECK(first == said.npos && said.find(wanted) != said.npos);
            else CHECK(said.find(wanted) != said.npos && said.find(wanted) == first && said.find('{', first + 1) == said.npos);
        }
    return true;
}
} // namespace

int wmain(int argc, wchar_t** argv) {
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    setvbuf(stdout, nullptr, _IONBF, 0);
    SetConsoleOutputCP(CP_UTF8);
    const std::wstring_view which = argc > 1 ? argv[1] : L"";
    if (which == L"peek" && argc == 3) return peek(reinterpret_cast<HWND>(std::wcstoull(argv[2], nullptr, 10)), false);
    if (which == L"hear" && argc == 3) return peek(reinterpret_cast<HWND>(std::wcstoull(argv[2], nullptr, 10)), true);
    if ((which == L"told" || which == L"behind") && argc == 3) return overhear(reinterpret_cast<HWND>(std::wcstoull(argv[2], nullptr, 10)), which == L"behind");
    if (which == L"clipboard") {
        // Estação própria: a área de transferência pertence a ela, e não à sessão da pessoa.
        // Os outros cenários não copiam nem colam, e precisam do teclado e do mouse da estação comum.
        const auto station = CreateWindowStationW(nullptr, 0, GENERIC_ALL, nullptr);
        if (!station || !SetProcessWindowStation(station)) return 1;
        // O Windows dá a mesma estação sem nome a todos os processos da sessão. Um teste por vez.
        const auto turn = CreateMutexW(nullptr, FALSE, L"Local\\Enuncy.D5.Area");
        const auto got = turn ? WaitForSingleObject(turn, 40000) : WAIT_FAILED;
        if (got != WAIT_OBJECT_0 && got != WAIT_ABANDONED) return 1;
    }
    const auto name = L"Enuncy.D5." + std::to_wstring(GetCurrentProcessId());
    const auto desktop = CreateDesktopW(name.c_str(), nullptr, nullptr, 0, GENERIC_ALL, nullptr);
    if (!desktop || !SetThreadDesktop(desktop)) return 1;
    CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    const bool passed = which == L"keys" ? keys() : which == L"arrive" ? arrive() : which == L"meanwhile" ? meanwhile() : which == L"timeline" ? timeline() : which == L"random" ? random() : which == L"resume" ? resume() :
        which == L"focus" ? focus() : which == L"clipboard" ? clipboard() : which == L"escape" ? escape() : which == L"access" ? access() : which == L"reader" ? reader() : which == L"told" ? told() : which == L"behind" ? behind() : which == L"hushed" && hushed();
    return passed ? 0 : 1;
}
