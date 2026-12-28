// O roteiro de F7 na tela em uso: as páginas Comandos de voz e Destinos com mouse e teclado, nos dois monitores, e o envio com as teclas de verdade
// em uma janela do teste. O motor e o microfone são os falsos. Só com a pessoa avisada e o PC livre. Depois ela experimenta as páginas.
// Em outra área de trabalho, o mesmo roteiro é o ensaio: sem mouse e sem teclas.
#include "guide.hpp"
#include "mouse.hpp"

namespace live {
bool rehearsal = false;
fs::path out;
bool stopped() { return !rehearsal && GetAsyncKeyState(VK_F12) < 0; }
bool picture(HWND window, const std::string& name) {
    RECT r{};
    CHECK(GetWindowRect(window, &r));
    // O contorno arredondado mostraria um pouco do que está atrás.
    InflateRect(&r, -8, -8);
    Sleep(700);
    store(out, shot(r), name);
    return true;
}
bool click(const wchar_t* name) { return !stopped() && (rehearsal ? panes::press(name) : mouse_click(name, stopped)); }
// Só com a janela certa na frente. Fora dela, nenhuma tecla sai.
bool type(std::wstring_view text) {
    for (const auto c : text) {
        if (rehearsal) { c == L'\r' ? key(VK_RETURN) : letters({&c, 1}); continue; }
        CHECK(!stopped() && GetForegroundWindow() == panes::window());
        INPUT keys[2]{};
        for (auto& one : keys) {
            one.type = INPUT_KEYBOARD;
            if (c == L'\r') one.ki.wVk = VK_RETURN;
            else one.ki.wScan = c, one.ki.dwFlags = KEYEVENTF_UNICODE;
        }
        keys[1].ki.dwFlags |= KEYEVENTF_KEYUP;
        CHECK(SendInput(2, keys, sizeof(INPUT)) == 2);
        Sleep(25);
    }
    return drawn();
}
bool picked(const wchar_t* list, const wchar_t* item) {
    if (rehearsal) return put(list, item) && until([&] { return value(list) == item; });
    CHECK(click(list) && until([&] { return there(item); }, 2000));
    CHECK(picture(panes::window(), "lista") && click(item));
    return until([&] { return value(list) == item; }, 3000);
}
bool front(HWND window) {
    if (rehearsal) return true;
    // O Windows deixa trocar a janela da frente depois de um clique nela.
    RECT r{};
    GetWindowRect(window, &r);
    SetWindowPos(window, HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
    SetCursorPos(r.left + 160, r.top + 14);
    Sleep(80);
    for (const DWORD flag : {MOUSEEVENTF_LEFTDOWN, MOUSEEVENTF_LEFTUP}) {
        INPUT one{};
        one.type = INPUT_MOUSE;
        one.mi.dwFlags = flag;
        SendInput(1, &one, sizeof(one));
        Sleep(40);
    }
    return until([&] { return GetForegroundWindow() == window; }, 3000);
}
std::vector<RECT> screens() {
    std::vector<RECT> all;
    EnumDisplayMonitors(nullptr, nullptr, [](HMONITOR m, HDC, LPRECT, LPARAM to) -> BOOL {
        MONITORINFO info{sizeof(info), {}, {}, 0};
        GetMonitorInfoW(m, &info);
        reinterpret_cast<std::vector<RECT>*>(to)->push_back(info.rcWork);
        return TRUE;
    }, reinterpret_cast<LPARAM>(&all));
    return all;
}
bool page(const wchar_t* name) { return panel(name) && (rehearsal || front(panes::window())); }

bool tour(int screen, const RECT& area) {
    const auto tag = std::to_string(screen + 1);
    CHECK(page(voicing));
    const auto window = panes::window();
    const auto place = [&](int wide, int tall) {
        const int dpi = static_cast<int>(GetDpiForWindow(window));
        const int w = (std::min)(static_cast<int>(area.right - area.left) - 40, MulDiv(wide, dpi, 96)), h = (std::min)(static_cast<int>(area.bottom - area.top) - 40, MulDiv(tall, dpi, 96));
        return SetWindowPos(window, nullptr, area.left + 30, area.top + 20, w, h, SWP_NOZORDER | SWP_NOACTIVATE) && drawn();
    };
    // Duas vezes, porque a escala só muda depois de a janela chegar ao outro monitor.
    CHECK(place(960, 900) && place(960, 900));
    const auto master = voicing + L", Experimental"s;
    const bool was = panes::on(master);
    CHECK(click(master.c_str()) && until([&] { return panes::on(master) != was; }, 3000));
    CHECK(click(L"Adicionar frase a Nova linha") && focused(L"Nova frase para Nova linha") && type(L"Novo parágrafo\r") && until([] { return panes::says(L"já é de Novo parágrafo"); }, 3000) && picture(window, "voz-recusa-" + tag));
    for (int i = 0; i < 14; ++i) { if (rehearsal) key(VK_BACK); else { INPUT back[2]{}; for (auto& one : back) one.type = INPUT_KEYBOARD, one.ki.wVk = VK_BACK; back[1].ki.dwFlags = KEYEVENTF_KEYUP; CHECK(GetForegroundWindow() == window); SendInput(2, back, sizeof(INPUT)); Sleep(20); } }
    CHECK(type(L"pula linha\r") && until([] { return there(L"Remover a frase pula linha"); }, 3000) && picture(window, "voz-nova-" + tag));
    CHECK(click(L"Remover a frase pula linha") && until([] { return there(L"“pula linha” removida"); }, 3000) && picture(window, "voz-tirada-" + tag) && click(undo) && until([] { return there(L"Remover a frase pula linha"); }, 3000));
    CHECK(click(usual) && until([] { return !there(L"Remover a frase pula linha"); }, 3000) && picture(window, "voz-fim-" + tag));
    CHECK(place(520, 900) && picture(window, "voz-estreita-" + tag) && place(960, 900));
    CHECK(panes::press(destinies) && until([] { return there(L"Ação em Codex"); }) && picture(window, "destinos-" + tag));
    CHECK(click(L"Shift no envio em Codex") && until([] { return panes::on(L"Shift no envio em Codex"); }, 3000) && picked(L"Ação em keep.google.com", L"Inserir") && picked(L"Ação em keep.google.com", L"Copiar"));
    CHECK(click(L"Remover Claude Code") && until([] { return !there(L"Remover Claude Code"); }, 3000) && picture(window, "destinos-tirado-" + tag) && click(undo) && until([] { return there(L"Remover Claude Code"); }, 3000));
    CHECK(click(L"Shift no envio em Codex") && place(520, 900) && picture(window, "destinos-estreita-" + tag) && place(960, 900));
    PostMessageW(window, WM_CLOSE, 0, 0);
    return until([] { return !panes::window(); });
}
// O envio inteiro com as teclas de verdade, em uma janela do teste que diz o que recebeu.
bool sends(const Outside& box) {
    CHECK(box.window);
    CHECK(front(box.window));
    CHECK(box.focus(101));
    facing = box.window;
    CHECK(dictate());
    press(pause);
    CHECK(paused() && until([] { return scene().mood == Mood::paused && scene().act == Act::send; }));
    Sleep(500);
    CHECK(picture(editor, "envio") && !stopped());
    press(confirm);
    CHECK(until([] { return scene().note.has_value(); }) && scene().note->title == L"Inserido e Ctrl + Shift + Enter enviado");
    if (rehearsal) return true;
    wchar_t title[128]{};
    CHECK(until([&] { GetWindowTextW(box.window, title, 128); return title == L"Recebi Ctrl Shift Enter"s; }, 3000));
    return true;
}

int play(const fs::path& where, bool rehearsing) {
    rehearsal = rehearsing;
    out = where;
    fs::create_directories(out);
    ready();
    write_bytes(file(Store::profiles), places(R"("Claude Code":"insert","Codex":"send:ctrl+enter","chrome":"copy","lists_tests":"send:ctrl+shift+enter")", R"("keep.google.com":"copy","web.whatsapp.com":"send:enter")"));
    adjust = [](Shell& shell) {
        if (rehearsal) shell.hands.send = take_keys;
        else shell.foreground = GetForegroundWindow, shell.hands.raise = SetForegroundWindow, shell.hands.key = GetAsyncKeyState, shell.hands.send = SendInput;
    };
    POINT home{};
    GetCursorPos(&home);
    bool good = false;
    {
        Guide guide;
        guide.say(L"TESTE SEM VOCÊ, por uns dois minutos.\nNão mexa no mouse nem no teclado.\n\nF12: parar tudo.");
        Outside box(L"lists_tests.exe");
        Opened app;
        const auto all = [&] {
            CHECK(up());
            const auto areas = screens();
            for (int i = 0; i < static_cast<int>(areas.size()); ++i) {
                auto look = LookFile(file(Store::look)).current();
                CHECK(tour(i, areas[i]));
                CHECK(panel(visuals) && panes::press(i ? L"Claro" : L"Escuro") && until([&] { return LookFile(file(Store::look)).current().theme == (i ? Theme::light : Theme::dark); }));
                PostMessageW(panes::window(), WM_CLOSE, 0, 0);
                CHECK(until([] { return !panes::window(); }));
            }
            CHECK(sends(box));
            return true;
        };
        good = all();
        if (!rehearsal) SetCursorPos(home.x, home.y);
        if (good) {
            ShowWindow(box.window, SW_HIDE);
            good = resting() && page(voicing);
            guide.say(L"AGORA É COM VOCÊ, por uns 5 minutos. As frases e os destinos são de mentira.\nComandos de voz: crie uma frase, remova, desfaça.\nDestinos: troque uma ação, ligue Ctrl, Alt ou Shift, tire um da lista.\n\nF8: terminei.   F12: parar tudo.");
            // F8 fecha. Os painéis podem ser fechados antes, sem encerrar.
            if (!rehearsal && good) until([] { return GetAsyncKeyState(VK_F8) < 0 || stopped(); }, 1200000);
        }
        good = app.close() && good;
        guide.say(good ? L"Pronto. Obrigado! Conte na conversa o que achou." : L"O roteiro parou. Vou olhar o que houve e te aviso.");
        Sleep(rehearsal ? 100 : 4000);
    }
    adjust = {};
    std::printf("%s\n", good ? "passou" : "FALHOU");
    return good ? 0 : 1;
}

// A janela que recebe o envio. Outside a abre em outro processo e lê o número dela.
int box() {
    static WNDPROC before;
    WNDCLASSW type{};
    type.hInstance = GetModuleHandleW(nullptr);
    type.lpszClassName = L"Enuncy.Caixa";
    type.hbrBackground = reinterpret_cast<HBRUSH>(COLOR_WINDOW + 1);
    type.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    type.lpfnWndProc = [](HWND w, UINT m, WPARAM a, LPARAM b) -> LRESULT {
        if (m == WM_APP + 1) { SetFocus(GetDlgItem(w, static_cast<int>(a))); return 1; }
        if (m == WM_ACTIVATE && LOWORD(a)) { SetFocus(GetDlgItem(w, 101)); return 0; }
        if (m == WM_DESTROY) { PostQuitMessage(0); return 0; }
        return DefWindowProcW(w, m, a, b);
    };
    RegisterClassW(&type);
    const auto window = CreateWindowExW(0, type.lpszClassName, L"Janela de teste do Enuncy", WS_OVERLAPPEDWINDOW | WS_VISIBLE, 120, 120, 620, 260, nullptr, nullptr, type.hInstance, nullptr);
    const auto field = CreateWindowExW(0, L"EDIT", L"", WS_CHILD | WS_VISIBLE | WS_BORDER | ES_MULTILINE, 12, 12, 570, 180, window, reinterpret_cast<HMENU>(static_cast<INT_PTR>(101)), type.hInstance, nullptr);
    before = reinterpret_cast<WNDPROC>(SetWindowLongPtrW(field, GWLP_WNDPROC, reinterpret_cast<LONG_PTR>(+[](HWND w, UINT m, WPARAM a, LPARAM b) -> LRESULT {
        if (m == WM_KEYDOWN && a == VK_RETURN) {
            std::wstring said = L"Recebi";
            for (const auto& [code, name] : {std::pair{VK_CONTROL, L" Ctrl"}, {VK_MENU, L" Alt"}, {VK_SHIFT, L" Shift"}}) if (GetKeyState(code) < 0) said += name;
            SetWindowTextW(GetParent(w), (said + L" Enter").c_str());
            SetWindowTextW(w, L"");
            return 0;
        }
        if (m == WM_CHAR && (a == L'\r' || a == L'\n')) return 0;
        return CallWindowProcW(before, w, m, a, b);
    })));
    // De uma vez, porque quem lê só espera a primeira parte.
    const auto number = std::to_string(reinterpret_cast<ULONG_PTR>(window)) + "\n";
    DWORD written = 0;
    WriteFile(GetStdHandle(STD_OUTPUT_HANDLE), number.data(), static_cast<DWORD>(number.size()), &written, nullptr);
    MSG message{};
    while (GetMessageW(&message, nullptr, 0, 0) > 0) { TranslateMessage(&message); DispatchMessageW(&message); }
    return 0;
}
} // namespace live
