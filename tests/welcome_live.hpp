#pragma once
// Roteiro das boas-vindas na tela em uso. Só com autorização: move o mouse, digita e, com "narrador", fala em voz alta. F12 para.
// O programa é o de verdade, com pasta própria, motor falso e microfone falso. Só welcome.cpp inclui este arquivo, no meio dele.
namespace live {
fs::path out;
UINT number = 0;
bool stopped() { return GetAsyncKeyState(VK_F12) < 0; }
BOOL WINAPI badge(DWORD action, PNOTIFYICONDATAW icon) {
    number = icon->uID;
    notify(action, icon);
    return Shell_NotifyIconW(action, icon);
}
void mouse(DWORD flag) {
    INPUT one{};
    one.type = INPUT_MOUSE;
    one.mi.dwFlags = flag;
    SendInput(1, &one, sizeof(one));
    Sleep(40);
}
// Uma janela do teste recebe um clique antes, como o instalador ou o menu Iniciar receberia. Sem isso, o Windows não deixa outra janela passar para a frente.
struct Start {
    std::thread thread;
    explicit Start(const RECT& area) {
        std::atomic<HWND> made = nullptr;
        thread = std::thread([&] {
            WNDCLASSW type{};
            type.lpfnWndProc = DefWindowProcW;
            type.hInstance = GetModuleHandleW(nullptr);
            type.hbrBackground = reinterpret_cast<HBRUSH>(COLOR_WINDOW + 1);
            type.lpszClassName = L"Enuncy.RoteiroH6";
            RegisterClassW(&type);
            const auto window = CreateWindowExW(WS_EX_TOPMOST, type.lpszClassName, L"Teste do Enuncy. F12 para", WS_OVERLAPPEDWINDOW | WS_VISIBLE, area.left + 40, area.top + 40, 420, 120, nullptr, nullptr, type.hInstance, nullptr);
            made = window;
            MSG message{};
            while (GetMessageW(&message, nullptr, 0, 0) > 0) DispatchMessageW(&message);
            DestroyWindow(window);
        });
        while (!made) Sleep(1);
        SetCursorPos(area.left + 200, area.top + 100);
        Sleep(150);
        mouse(MOUSEEVENTF_LEFTDOWN), mouse(MOUSEEVENTF_LEFTUP);
        Sleep(150);
        SetCursorPos((area.left + area.right) / 2, area.bottom - 40);
    }
    ~Start() { PostThreadMessageW(GetThreadId(thread.native_handle()), WM_QUIT, 0, 0); thread.join(); }
};
bool click(const wchar_t* name, bool twice = false) {
    const auto one = panes::find(name, welcome());
    RECT r{};
    CHECK(!stopped() && one && SUCCEEDED(one->element->get_CurrentBoundingRectangle(&r)));
    const POINT at{(r.left + r.right) / 2, (r.top + r.bottom) / 2};
    CHECK(GetAncestor(WindowFromPoint(at), GA_ROOT) == welcome());
    SetCursorPos(at.x, at.y);
    Sleep(150);
    for (int i = 0; i < (twice ? 2 : 1); ++i) mouse(MOUSEEVENTF_LEFTDOWN), mouse(MOUSEEVENTF_LEFTUP);
    return true;
}
bool tap(std::initializer_list<WORD> codes) {
    DWORD owner = 0;
    GetWindowThreadProcessId(GetForegroundWindow(), &owner);
    CHECK(!stopped() && owner == GetCurrentProcessId());
    const auto send = [](WORD code, bool down) {
        INPUT one{};
        one.type = INPUT_KEYBOARD;
        one.ki.wVk = code;
        one.ki.wScan = static_cast<WORD>(MapVirtualKeyW(code, MAPVK_VK_TO_VSC));
        one.ki.dwFlags = (down ? 0 : KEYEVENTF_KEYUP) | (code == VK_INSERT ? KEYEVENTF_EXTENDEDKEY : 0);
        SendInput(1, &one, sizeof(one));
    };
    for (const auto code : codes) send(code, true);
    for (auto it = std::rbegin(codes); it != std::rend(codes); ++it) send(*it, false);
    Sleep(120);
    return true;
}
bool picture(const std::string& name) {
    RECT r{};
    CHECK(GetWindowRect(welcome(), &r));
    InflateRect(&r, -8, -8);
    store(out, shot(r), name);
    return true;
}
// Os tamanhos que a janela mostrou, e o maior intervalo entre dois deles.
struct Trail { std::vector<RECT> spots; double widest = 0; };
Trail follow(HWND window, int most) {
    Trail trail;
    LARGE_INTEGER rate{}, now{};
    QueryPerformanceFrequency(&rate);
    double before = 0;
    const auto end = GetTickCount64() + most;
    for (RECT r{}; GetTickCount64() < end && IsWindow(window) && GetWindowRect(window, &r); Sleep(1)) {
        if (!trail.spots.empty() && EqualRect(&r, &trail.spots.back())) continue;
        QueryPerformanceCounter(&now);
        const double at = double(now.QuadPart) / rate.QuadPart * 1000;
        if (trail.spots.size() > 1) trail.widest = (std::max)(trail.widest, at - before);
        before = at;
        trail.spots.push_back(r);
    }
    return trail;
}
void prepare(const char* theme) {
    std::error_code ignored;
    for (const auto& one : fs::directory_iterator(folder->profile.directory)) fs::remove_all(one.path(), ignored);
    write_bytes(folder->file(Store::look), std::string(R"({"version":1,"theme":")") + theme + R"(","compact":false,"width":660,"height":0})");
    adjust = [](Shell& shell) {
        greeting(shell);
        shell.notify = badge;
        shell.foreground = GetForegroundWindow;
    };
}
bool opening(const std::string& name) {
    CHECK(until([] { return welcome() != nullptr; }));
    const auto window = welcome();
    const auto appeared = follow(window, 700);
    CHECK(picture(name + "-abertura"));
    const auto grown = follow(window, 1600);
    std::printf("%s: na frente %d, abertura em %zu passos, crescimento em %zu, maior intervalo %.0f ms\n", name.c_str(), GetForegroundWindow() == window, appeared.spots.size(), grown.spots.size(), grown.widest);
    return true;
}
std::vector<RECT> areas() {
    std::vector<RECT> all;
    EnumDisplayMonitors(nullptr, nullptr, [](HMONITOR m, HDC, LPRECT, LPARAM to) -> BOOL {
        MONITORINFO info{sizeof(info), {}, {}, 0};
        GetMonitorInfoW(m, &info);
        reinterpret_cast<std::vector<RECT>*>(to)->push_back(info.rcWork);
        return TRUE;
    }, reinterpret_cast<LPARAM>(&all));
    return all;
}
bool play() {
    int screen = 0;
    for (const auto& area : areas()) {
        const auto name = "monitor" + std::to_string(++screen);
        {
            // Com o mouse, até Concluir.
            prepare("light");
            Start start(area);
            Opened app;
            CHECK(opening(name) && picture(name + "-1"));
            CHECK(click(L"Continuar"));
            Sleep(230);
            CHECK(picture(name + "-troca"));
            Sleep(900);
            CHECK(says(L"2 de 3") && click(L"Histórico") && click(L"Estatísticas"));
            Sleep(500);
            CHECK(picture(name + "-2") && click(L"Continuar"));
            Sleep(1000);
            CHECK(picture(name + "-3") && click(L"Concluir"));
            const auto flight = follow(welcome(), 1500);
            NOTIFYICONIDENTIFIER id{sizeof(id), ::tray, number, {}};
            RECT icon{};
            Shell_NotifyIconGetRect(&id, &icon);
            CHECK(!flight.spots.empty());
            const auto& end = flight.spots.back();
            std::printf("%s: saída em %zu passos, maior intervalo %.0f ms, fim em (%ld, %ld), ícone em (%ld, %ld)\n", name.c_str(), flight.spots.size(), flight.widest, (end.left + end.right) / 2, (end.top + end.bottom) / 2, (icon.left + icon.right) / 2, (icon.top + icon.bottom) / 2);
            CHECK(gone() && until([] { return on_disk().history && on_disk().statistics && on_disk().prizes; }) && !on_disk().drafts);
            // Aberto de novo, mostra os painéis.
            auto again = app.shell();
            again.greet = false;
            CHECK(!run_host(again) && until([] { return panes::window() != nullptr; }));
            Sleep(700);
            std::printf("%s: painéis na frente %d\n", name.c_str(), GetForegroundWindow() == panes::window());
            CHECK(app.close());
        }
        {
            // Com o teclado, no escuro, e fechando no meio.
            prepare("dark");
            Start start(area);
            Opened app;
            CHECK(until([] { return welcome() != nullptr; }));
            Sleep(500);
            CHECK(tap({VK_SPACE}));
            Sleep(400);
            CHECK(picture(name + "-escuro-1") && click(L"Continuar", true));
            Sleep(1000);
            CHECK(says(L"2 de 3") && tap({VK_TAB}) && tap({VK_TAB}) && tap({VK_SPACE}));
            Sleep(500);
            CHECK(picture(name + "-escuro-2") && tap({VK_ESCAPE}) && gone() && on_disk() == Settings{} && app.close());
        }
    }
    return true;
}
// Só abre, para a pessoa mexer. Termina quando ela fecha as boas-vindas e os painéis.
bool shown() {
    prepare("system");
    Opened app;
    CHECK(until([] { return welcome() != nullptr; }));
    while (welcome() || panes::window()) Sleep(100);
    Sleep(1500);
    while (panes::window()) Sleep(100);
    return app.close();
}
// O que o Narrador disse por último, copiado por ele mesmo.
bool narrated() {
    CHECK(!narrator() && !areas().empty());
    if (CountClipboardFormats() && !IsClipboardFormatAvailable(CF_UNICODETEXT)) { std::printf("a área de transferência não tem texto, então o Narrador ficou de fora\n"); return false; }
    prepare("light");
    Start start(areas().front());
    const auto kept_text = paste_text(nullptr);
    ShellExecuteW(nullptr, L"open", L"narrator.exe", nullptr, nullptr, SW_SHOWMINNOACTIVE);
    CHECK(until([] { return narrator() != 0; }));
    struct Close {
        std::optional<std::wstring> text;
        ~Close() { leave_narrator(); if (text) copy_text(::tray, *text); }
    } close{kept_text};
    Sleep(9000);
    Start front(areas().front());
    Opened app;
    CHECK(until([] { return welcome() != nullptr; }));
    const auto heard = [](const char* step, int wait) {
        Sleep(wait);
        if (!tap({VK_INSERT, VK_CONTROL, 'X'})) return false;
        Sleep(700);
        const auto said = paste_text(nullptr).value_or(L"");
        std::string text(said.size() * 3 + 1, 0);
        text.resize(WideCharToMultiByte(CP_UTF8, 0, said.data(), static_cast<int>(said.size()), text.data(), static_cast<int>(text.size()), nullptr, nullptr));
        std::printf("Narrador, %s: %s\n", step, text.c_str());
        Sleep(2500);
        return true;
    };
    CHECK(heard("ao abrir", 7000) && tap({VK_TAB}) && heard("no botão", 3000) && tap({VK_RETURN}) && heard("no passo 2", 5000));
    CHECK(tap({VK_TAB}) && heard("na chave", 6000) && tap({VK_SPACE}) && heard("ao ligar", 2500));
    CHECK(tap({VK_ESCAPE}) && gone() && app.close());
    return true;
}
} // namespace live
