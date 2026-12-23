// Editar, retomar e copiar na janela do produto, em uma área de trabalho própria e com texto fictício.
// A área de transferência também é própria do teste. A da pessoa nunca é lida nem alterada.
#include "clipboard.hpp"
#include "desk.hpp"

#include <atomic>
#include <map>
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

    // Durante a gravação nada muda, mas o cursor anda.
    d.press(Action::pause);
    CHECK(d.input.draft().phase == Phase::dictating);
    d.letters(L"abc");
    d.key(VK_BACK);
    d.key(VK_RETURN);
    d.key('Z', false, true);
    CHECK(d.kept() == L"x" && d.shown() == L"x" && !d.input.editable());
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
    CHECK(d.wait([&] { return d.input.editable(); }));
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
    CHECK(d.wait([&] { return d.input.editable(); }) && d.input.busy());
    d.letters(L"xyz");
    CHECK(d.kept() == L"[xyz]" && d.at() == (Range{4, 4}));
    CHECK(d.wait([&] { return !d.input.busy(); }));
    CHECK(d.kept().starts_with(L"[") && d.kept().ends_with(L" xyz]") && d.kept().size() > 10 && d.at().begin == d.kept().size() - 1);
    return !d.device.violations;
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
        else if (!d.input.busy()) {
            if (d.input.editable()) { CHECK(d.speak(Action::pause, 20)); }
            d.press(Action::pause);
            CHECK(d.wait([&] { return d.input.editable(); }));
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
    CHECK(scene.tools[3] && !scene.tools[1]);
    scene.text += L" prévia solta";
    scene.provisional = {{19, scene.text.size()}};
    scene.insets = {{{19, scene.text.size()}, 19}};
    d.editor.show(scene);
    // Gravando, só Copiar, o modo pequeno e os dois botões de baixo estão ligados.
    for (int i = 0; i < 3; ++i) d.key(VK_TAB);
    d.key(VK_RETURN);
    d.key(VK_TAB, true);
    d.key(VK_TAB, true);
    d.key(VK_TAB, true);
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
    const bool intact = d.kept() == kept;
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

struct Seen { std::wstring name; int type = 0; bool enabled = false, focus = false, invoke = false; };
// O que um leitor de tela recebe, por um cliente de verdade em outra thread. Tudo feito só pelo teclado.
bool access() {
    Desk d;
    CHECK(d.ready && d.begin(L"uma frase"));
    d.editor.enter();
    const auto desktop = GetThreadDesktop(GetCurrentThreadId());
    const auto window = d.editor.window();
    const auto ask = [&](const wchar_t* press) {
        std::vector<Seen> list;
        std::atomic<bool> done = false;
        std::thread client([&] {
            SetThreadDesktop(desktop);
            CoInitializeEx(nullptr, COINIT_MULTITHREADED);
            {
                ComPtr<IUIAutomation> automation;
                ComPtr<IUIAutomationElement> root;
                ComPtr<IUIAutomationTreeWalker> walker;
                if (SUCCEEDED(CoCreateInstance(CLSID_CUIAutomation8, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&automation))) &&
                    SUCCEEDED(automation->ElementFromHandle(window, &root)) && SUCCEEDED(automation->get_RawViewWalker(&walker))) {
                    ComPtr<IUIAutomationElement> at;
                    walker->GetFirstChildElement(root.Get(), &at);
                    while (at && list.size() < 20) {
                        Seen seen;
                        BSTR name = nullptr;
                        BOOL enabled = FALSE, focused = FALSE;
                        if (SUCCEEDED(at->get_CurrentName(&name)) && name) seen.name = name;
                        SysFreeString(name);
                        at->get_CurrentControlType(&seen.type);
                        at->get_CurrentIsEnabled(&enabled);
                        at->get_CurrentHasKeyboardFocus(&focused);
                        ComPtr<IUIAutomationInvokePattern> invoke;
                        at->GetCurrentPatternAs(UIA_InvokePatternId, IID_PPV_ARGS(&invoke));
                        seen.enabled = enabled != FALSE;
                        seen.focus = focused != FALSE;
                        seen.invoke = invoke != nullptr;
                        if (press && invoke && seen.name == press) invoke->Invoke();
                        list.push_back(seen);
                        ComPtr<IUIAutomationElement> next;
                        walker->GetNextSiblingElement(at.Get(), &next);
                        at = next;
                    }
                }
            }
            CoUninitialize();
            done = true;
        });
        while (!done) { pump(); Sleep(1); }
        client.join();
        pump(50);
        return list;
    };
    const auto names = [](const std::vector<Seen>& list) {
        std::wstring all;
        for (const auto& s : list) all += s.name + (s.enabled ? L"" : L"*") + (s.focus ? L"<" : L"") + L"|";
        return all;
    };
    auto list = ask(nullptr);
    CHECK(names(list) == L"Revisão automática*|Desfazer|Refazer*|Copiar|Novo rascunho*|Rascunhos*|Só o indicador|Texto do ditado<|Retomar|Confirmar|");
    for (const auto& s : list) CHECK(s.name == L"Texto do ditado" ? s.type != UIA_ButtonControlTypeId : s.type == UIA_ButtonControlTypeId && s.invoke);
    // Tab percorre o que está ligado e volta ao texto. Letras em um botão não escrevem.
    std::wstring order;
    for (int i = 0; i < 7; ++i) {
        d.key(VK_TAB);
        if (i == 0) d.letters(L"zz");
        for (const auto& s : ask(nullptr)) if (s.focus) order += s.name + L"|";
    }
    CHECK(order == L"Retomar|Confirmar|Desfazer|Copiar|Só o indicador|Texto do ditado|Retomar|" && d.kept() == L"uma frase");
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
} // namespace

int wmain(int argc, wchar_t** argv) {
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    setvbuf(stdout, nullptr, _IONBF, 0);
    SetConsoleOutputCP(CP_UTF8);
    const std::wstring_view which = argc > 1 ? argv[1] : L"";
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
    const bool passed = which == L"keys" ? keys() : which == L"arrive" ? arrive() : which == L"random" ? random() : which == L"resume" ? resume() :
        which == L"focus" ? focus() : which == L"clipboard" ? clipboard() : which == L"escape" ? escape() : which == L"access" && access();
    return passed ? 0 : 1;
}
