// O que os roteiros da tela em uso têm em comum: mouse, teclado, fotos e os monitores. Incluído por quem já tem put, value, there, key, letters, drawn e panel.
#include "guide.hpp"
#include "mouse.hpp"

namespace live {
bool rehearsal = false;
fs::path out;
bool stopped() { return !rehearsal && GetAsyncKeyState(VK_F12) < 0; }
bool picture(HWND window, const std::string& name) {
    // A janela de ditado cresce ao abrir.
    Sleep(700);
    RECT r{};
    CHECK(GetWindowRect(window, &r));
    // O contorno arredondado mostraria um pouco do que está atrás.
    InflateRect(&r, -8, -8);
    store(out, shot(r), name);
    return true;
}
bool click(const wchar_t* name) { return !stopped() && (rehearsal ? panes::press(name) : mouse_click(name, stopped)); }
// Só com a janela certa na frente. Fora dela, nenhuma tecla sai.
bool type(std::wstring_view text) {
    for (const auto c : text) {
        if (rehearsal) { c == L'\r' ? key(VK_RETURN) : letters({&c, 1}); continue; }
        CHECK(!stopped() && GetForegroundWindow() == panes::window());
        INPUT strokes[2]{};
        for (auto& one : strokes) {
            one.type = INPUT_KEYBOARD;
            if (c == L'\r') one.ki.wVk = VK_RETURN;
            else one.ki.wScan = c, one.ki.dwFlags = KEYEVENTF_UNICODE;
        }
        strokes[1].ki.dwFlags |= KEYEVENTF_KEYUP;
        CHECK(SendInput(2, strokes, sizeof(INPUT)) == 2);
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
} // namespace live
