#pragma once
// Roteiro de F4 na tela em uso. Só roda com autorização e a pessoa avisada, porque põe um ícone na bandeja, abre janelas, move o mouse,
// digita, liga o Narrador em voz alta e troca a área de transferência. Se outra janela ficar na frente, para sem digitar nela.
// O programa é o de verdade, com pasta própria, motor falso e microfone falso. Só panes.cpp inclui este arquivo, no meio dele.
namespace live {
inline fs::path images;
inline std::atomic<UINT> number = 0;
inline BOOL WINAPI badge(DWORD action, PNOTIFYICONDATAW icon) {
    number = icon->uID;
    notify(action, icon);
    return Shell_NotifyIconW(action, icon);
}
inline void key(WORD code, bool down) {
    INPUT input{};
    input.type = INPUT_KEYBOARD;
    input.ki.wVk = code;
    input.ki.wScan = static_cast<WORD>(MapVirtualKeyW(code, MAPVK_VK_TO_VSC));
    // Sem esta marca, setas e Home são do teclado numérico, e o Narrador as toma para si.
    const bool extended = (code >= VK_PRIOR && code <= VK_DOWN) || code == VK_DELETE;
    input.ki.dwFlags = (down ? 0 : KEYEVENTF_KEYUP) | (extended ? KEYEVENTF_EXTENDEDKEY : 0);
    SendInput(1, &input, sizeof(input));
}
inline HWND shown_menu() {
    HWND found = nullptr;
    EnumWindows([](HWND w, LPARAM out) -> BOOL {
        wchar_t name[16]{};
        DWORD owner = 0;
        GetWindowThreadProcessId(w, &owner);
        GetClassNameW(w, name, 16);
        if (owner != GetCurrentProcessId() || wcscmp(name, L"#32768") || !IsWindowVisible(w)) return TRUE;
        *reinterpret_cast<HWND*>(out) = w;
        return FALSE;
    }, reinterpret_cast<LPARAM>(&found));
    return found;
}
inline bool ours() {
    DWORD owner = 0;
    GetWindowThreadProcessId(GetForegroundWindow(), &owner);
    return owner == GetCurrentProcessId();
}
inline bool tap(std::initializer_list<WORD> codes) {
    if (!ours()) { std::printf("outra janela na frente, roteiro parado\n"); return false; }
    for (const auto code : codes) key(code, true);
    for (auto it = std::rbegin(codes); it != std::rend(codes); ++it) key(*it, false);
    Sleep(80);
    return true;
}
inline void click(POINT p, bool right = false) {
    SetCursorPos(p.x, p.y);
    Sleep(60);
    INPUT input[2]{};
    input[0].type = input[1].type = INPUT_MOUSE;
    input[0].mi.dwFlags = right ? MOUSEEVENTF_RIGHTDOWN : MOUSEEVENTF_LEFTDOWN;
    input[1].mi.dwFlags = right ? MOUSEEVENTF_RIGHTUP : MOUSEEVENTF_LEFTUP;
    SendInput(2, input, sizeof(INPUT));
    Sleep(60);
}
inline bool click(const wchar_t* name) {
    for (int attempt = 0; attempt < 2; ++attempt) {
        const auto one = panes::find(name);
        RECT r{};
        if (!one || FAILED(one->element->get_CurrentBoundingRectangle(&r))) return false;
        const POINT p{(r.left + r.right) / 2, (r.top + r.bottom) / 2};
        // O aviso de um ditado encerrado fica seis segundos por cima.
        if (until([&] { return GetAncestor(WindowFromPoint(p), GA_ROOT) == panes::window(); }, 7000)) {
            click(p);
            return true;
        }
        // Fora da parte à vista, o foco rola a página até ele.
        one->element->SetFocus();
        Sleep(400);
    }
    std::printf("o ponto não é da janela\n");
    return false;
}
// O menu de verdade, desenhado. Um menu em branco tem uma cor só.
inline bool drawn(HWND window) {
    Sleep(400);
    RECT r{};
    GetWindowRect(window, &r);
    std::set<COLORREF> colors;
    const auto screen = GetDC(nullptr), memory = CreateCompatibleDC(screen);
    const auto bitmap = CreateCompatibleBitmap(screen, r.right - r.left, r.bottom - r.top);
    const auto old = SelectObject(memory, bitmap);
    BitBlt(memory, 0, 0, r.right - r.left, r.bottom - r.top, screen, r.left, r.top, SRCCOPY | CAPTUREBLT);
    for (int y = 12; y < r.bottom - r.top - 12; y += 2) for (int x = 12; x < r.right - r.left - 12; x += 2) colors.insert(GetPixel(memory, x, y));
    SelectObject(memory, old);
    DeleteObject(bitmap);
    DeleteDC(memory);
    ReleaseDC(nullptr, screen);
    return colors.size() > 20;
}
// Só o interior da janela, para a imagem não mostrar o que está aberto no computador.
inline void capture(HWND window, const char* name) {
    if (images.empty()) return;
    Sleep(500);
    RECT r{};
    GetWindowRect(window, &r);
    InflateRect(&r, -10, -10);
    const int width = r.right - r.left, height = r.bottom - r.top;
    const auto screen = GetDC(nullptr), memory = CreateCompatibleDC(screen);
    BITMAPINFO info{};
    info.bmiHeader = {sizeof(BITMAPINFOHEADER), width, -height, 1, 32, BI_RGB, 0, 0, 0, 0, 0};
    void* bits = nullptr;
    const auto bitmap = CreateDIBSection(screen, &info, DIB_RGB_COLORS, &bits, nullptr, 0);
    const auto old = SelectObject(memory, bitmap);
    BitBlt(memory, 0, 0, width, height, screen, r.left, r.top, SRCCOPY | CAPTUREBLT);
    GdiFlush();
    std::ofstream(images / (std::string(name) + "_" + std::to_string(width) + "_" + std::to_string(height) + "_.bgra"), std::ios::binary).write(static_cast<const char*>(bits), width * height * 4ll);
    SelectObject(memory, old);
    DeleteObject(bitmap);
    DeleteDC(memory);
    ReleaseDC(nullptr, screen);
}
// O clique de verdade no ícone. Se o Windows o guardou na área dos ícones ocultos, a posição é a da seta que abre essa área.
inline bool open_menu() {
    static bool told = false;
    NOTIFYICONIDENTIFIER id{sizeof(id), ::tray, number, {}};
    const auto at = [&](POINT& p) {
        RECT r{};
        if (FAILED(Shell_NotifyIconGetRect(&id, &r))) return false;
        p = {(r.left + r.right) / 2, (r.top + r.bottom) / 2};
        return true;
    };
    POINT first{}, next{};
    if (at(first)) {
        click(first);
        // O clique comum no ícone também abre o menu.
        if (until([] { return shown_menu() != nullptr; }, 700)) return true;
        if (at(next) && (next.x != first.x || next.y != first.y)) {
            click(next, true);
            if (until([] { return shown_menu() != nullptr; }, 1000)) return true;
        }
    }
    // Sem alcançar o ícone, o pedido é o mesmo que o Windows manda no clique.
    if (!std::exchange(told, true)) std::printf("ícone fora do alcance do mouse, (%ld, %ld) e (%ld, %ld)\n", first.x, first.y, next.x, next.y);
    PostMessageW(::tray, WM_APP + 1, MAKEWPARAM(first.x, first.y), MAKELPARAM(NIN_SELECT, number));
    return until([] { return shown_menu() != nullptr; }, 1500);
}
inline bool pick(WORD letter) {
    if (!open_menu() || !until([] { return ours(); }, 1000)) return false;
    Sleep(200);
    return tap({letter}) && until([] { return !shown_menu(); }, 2000);
}
inline std::wstring focused() {
    for (const auto& one : panes::all()) if (one.focused) return one.name;
    return {};
}
// O programa em que a pessoa estaria, com um campo de texto.
struct Desk {
    HWND window{};
    std::thread thread;
    Desk() {
        std::atomic<bool> made = false;
        thread = std::thread([&] {
            // A classe STATIC deixaria o clique atravessar.
            WNDCLASSW type{};
            type.lpfnWndProc = DefWindowProcW;
            type.hInstance = GetModuleHandleW(nullptr);
            type.hbrBackground = reinterpret_cast<HBRUSH>(COLOR_WINDOW + 1);
            type.hCursor = LoadCursorW(nullptr, IDC_ARROW);
            type.lpszClassName = L"Enuncy.RoteiroF4";
            RegisterClassW(&type);
            window = CreateWindowExW(0, type.lpszClassName, L"Janela de teste do Enuncy", WS_OVERLAPPEDWINDOW | WS_VISIBLE, 80, 80, 460, 220, nullptr, nullptr, type.hInstance, nullptr);
            CreateWindowExW(0, L"EDIT", L"", WS_CHILD | WS_VISIBLE | WS_BORDER | ES_MULTILINE, 10, 10, 400, 140, window, nullptr, nullptr, nullptr);
            SetForegroundWindow(window);
            made = true;
            MSG message{};
            while (GetMessageW(&message, nullptr, 0, 0) > 0) { TranslateMessage(&message); DispatchMessageW(&message); }
            DestroyWindow(window);
        });
        while (!made) Sleep(1);
    }
    ~Desk() {
        PostThreadMessageW(GetThreadId(thread.native_handle()), WM_QUIT, 0, 0);
        thread.join();
    }
    // O primeiro clique pode só fechar a área dos ícones ocultos.
    bool front() const {
        for (int attempt = 0; attempt < 4; ++attempt) {
            if (until([&] { return GetForegroundWindow() == window; }, attempt ? 600 : 50)) return true;
            RECT r{};
            GetWindowRect(window, &r);
            const POINT p{r.left + 200, r.top + 16};
            if (const auto there = GetAncestor(WindowFromPoint(p), GA_ROOT); there != window) {
                wchar_t name[64]{};
                GetClassNameW(there, name, 64);
                std::printf("coberta por %ls\n", name);
                SetForegroundWindow(window);
            } else click(p);
        }
        return until([&] { return GetForegroundWindow() == window; }, 600);
    }
};

inline bool use(const Desk& desk) {
    CHECK(desk.front() && until([] { return shows(L"| Turbo |"); }) && until([] { return shows(L"| Repouso |"); }));
    CHECK(open_menu());
    CHECK(drawn(shown_menu()));
    capture(shown_menu(), "tela-menu");
    CHECK(tap({VK_ESCAPE}) && until([] { return !shown_menu(); }));
    // Iniciar volta para a janela de antes, e não para a barra de tarefas.
    CHECK(desk.front());
    device.flowing = true;
    device.feed(60, {0.5f});
    CHECK(pick('I') && until([] { return scene().mood == Mood::recording; }) && until([&] { return GetForegroundWindow() == desk.window; }));
    CHECK(open_menu());
    CHECK(drawn(shown_menu()));
    capture(shown_menu(), "tela-menu-gravando");
    CHECK(tap({VK_ESCAPE}) && desk.front());
    std::printf("menu: iniciou na janela de antes\n");
    // Os painéis com o ditado aberto, e Esc fechando só os painéis.
    CHECK(pick('P') && until([] { return panes::window() && GetForegroundWindow() == panes::window(); }) && until([] { return panes::says(L"Há um ditado em curso"); }));
    CHECK(tap({VK_ESCAPE}) && until([] { return !panes::window(); }) && scene().mood == Mood::recording);
    CHECK(desk.front());
    ::PostMessageW(::tray, WM_APP + 2, static_cast<WPARAM>(scene().generation) << 8 | pause, reinterpret_cast<LPARAM>(desk.window));
    CHECK(until([] { return device.closed() && scene().mood == Mood::paused; }));
    device.flowing = false;
    ::PostMessageW(::tray, WM_APP + 2, static_cast<WPARAM>(scene().generation) << 8 | cancel, reinterpret_cast<LPARAM>(desk.window));
    CHECK(until([] { return shows(L"| Repouso |"); }));
    // Teclado real.
    const int attempts = device.attempts;
    CHECK(pick('P') && until([] { return panes::window() && GetForegroundWindow() == panes::window(); }) && until([] { return panes::on(general); }));
    capture(panes::window(), "tela-geral");
    const auto reach = [](const wchar_t* name) {
        for (int i = 0; i < 20 && focused() != name; ++i) if (!tap({VK_TAB})) return false;
        return focused() == name;
    };
    CHECK(reach(general) && tap({VK_DOWN}) && until([] { return panes::on(speaking); }) && reach(direct) && tap({VK_DOWN}) && until([] { return panes::on(rules); }) && until([] { return kept().review == Reviewing::rules; }));
    CHECK(tap({VK_DOWN}) && until([] { return panes::on(model) && panes::says(L"Pasta do revisor"); }) && reach(glimpse) && tap({VK_SPACE}) && until([] { return !panes::on(glimpse) && !kept().preview; }));
    capture(panes::window(), "tela-revisao");
    std::printf("teclado: páginas, modos e chaves\n");
    // Mouse real.
    CHECK(click(rules) && until([] { return panes::on(rules); }) && click(glimpse) && until([] { return panes::on(glimpse); }) && click(general) && until([] { return panes::on(general); }));
    const auto window = panes::window();
    ShowWindow(window, SW_MINIMIZE);
    CHECK(until([&] { return IsIconic(window) != FALSE; }) && pick('P') && until([&] { return !IsIconic(window) && GetForegroundWindow() == window; }) && panes::window() == window);
    std::printf("mouse e segunda abertura: a mesma janela\n");
    CHECK(tap({VK_ESCAPE}) && until([] { return !panes::window(); }) && desk.front());
    // O tema escuro, pela página.
    CHECK(pick('P') && until([] { return panes::window() && GetForegroundWindow() == panes::window(); }) && click(visuals) && click(L"Escuro") && until([] { return LookFile(folder->file(Store::look)).current().theme == Theme::dark; }));
    CHECK(click(general) && tap({VK_ESCAPE}) && until([] { return !panes::window(); }));
    CHECK(desk.front() && open_menu());
    CHECK(drawn(shown_menu()));
    capture(shown_menu(), "tela-menu-e");
    CHECK(tap({'P'}) && until([] { return panes::window() && GetForegroundWindow() == panes::window(); }) && until([] { return panes::on(general); }));
    capture(panes::window(), "tela-geral-e");
    CHECK(click(speaking) && until([] { return panes::on(speaking); }));
    capture(panes::window(), "tela-revisao-e");
    CHECK(tap({VK_ESCAPE}) && until([] { return !panes::window(); }) && device.attempts == attempts);
    CHECK(desk.front() && pick('S') && until([] { return shows(L"Atalhos suspensos"); }) && desk.front() && open_menu());
    CHECK(drawn(shown_menu()));
    capture(shown_menu(), "tela-menu-suspenso-e");
    CHECK(tap({VK_ESCAPE}));
    std::printf("tema escuro e suspenso vistos\n");
    return true;
}

inline DWORD running(const wchar_t* name) {
    PROCESSENTRY32W entry{sizeof(entry)};
    const auto all = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    DWORD found = 0;
    for (auto more = Process32FirstW(all, &entry); more && !found; more = Process32NextW(all, &entry)) if (!_wcsicmp(entry.szExeFile, name)) found = entry.th32ProcessID;
    CloseHandle(all);
    return found;
}
inline void finish(const wchar_t* name) {
    if (!_wcsicmp(name, L"Narrator.exe")) return leave_narrator();
    const auto id = running(name);
    const auto process = id ? OpenProcess(PROCESS_TERMINATE | SYNCHRONIZE, FALSE, id) : nullptr;
    if (!process) return;
    TerminateProcess(process, 0);
    WaitForSingleObject(process, 5000);
    CloseHandle(process);
}
// Narrador+Ctrl+X copia a última frase que ele falou. É a medida do que foi lido de verdade.
inline bool pages(const Desk& desk, std::function<std::wstring()> heard);
inline bool reading(const Desk& desk, bool whole = false) {
    // Só abre se a pessoa não estiver usando o Narrador. Assim o roteiro só fecha o que ele abriu.
    CHECK(!running(L"Narrator.exe"));
    ShellExecuteW(nullptr, L"open", L"narrator.exe", nullptr, nullptr, SW_SHOWMINNOACTIVE);
    CHECK(until([] { return running(L"Narrator.exe") != 0; }));
    struct Close { ~Close() { finish(L"Narrator.exe"); } } close;
    if (until([] { return running(L"NarratorQuickStart.exe") != 0; }, 12000)) { Sleep(1500); finish(L"NarratorQuickStart.exe"); }
    Sleep(1500);
    if (whole) return pages(desk, [&] {
        if (!tap({VK_INSERT, VK_CONTROL, 'X'})) return std::wstring{};
        Sleep(600);
        auto spoken = paste_text(desk.window).value_or(L"");
        Sleep(1800);
        return spoken;
    });
    int wrong = 0;
    const auto step = [&](const char* name, std::initializer_list<WORD> keys, std::initializer_list<const wchar_t*> wanted, int wait = 4000) {
        for (const auto one : keys) if (!tap({one})) return false;
        Sleep(wait);
        if (!tap({VK_INSERT, VK_CONTROL, 'X'})) return false;
        Sleep(600);
        const auto heard = paste_text(desk.window).value_or(L"");
        bool good = true;
        for (const auto* part : wanted) good &= heard.find(part) != heard.npos;
        wrong += !good;
        std::printf("%-20s \"%s\"%s\n", name, narrow(heard).c_str(), good ? "" : "  FALTOU");
        // O próprio aviso de cópia é falado.
        Sleep(1800);
        return true;
    };
    CHECK(desk.front() && until([] { return shows(L"| Repouso |"); }) && open_menu());
    Sleep(2500);
    CHECK(step("menu", {VK_DOWN}, {}) && step("menu, seguinte", {VK_DOWN}, {}) && tap({VK_ESCAPE}));
    CHECK(desk.front() && pick('P') && until([] { return panes::window() && GetForegroundWindow() == panes::window(); }));
    Sleep(4000);
    CHECK(step("página", {VK_DOWN}, {L"Transcrição e revisão"}) && step("modo", {VK_TAB}, {L"Direto"}) && step("outro modo", {VK_DOWN}, {L"Regras locais"}));
    CHECK(step("modelo", {VK_DOWN}, {L"Experimental"}, 5000));
    for (int i = 0; i < 20 && focused() != glimpse; ++i) CHECK(tap({VK_TAB}));
    Sleep(5000);
    CHECK(step("chave", {VK_TAB}, {pausing}) && step("chave ligada", {VK_SPACE}, {}, 3000));
    CHECK(tap({VK_ESCAPE}));
    std::printf("Narrador: %d frases sem o esperado\n", wrong);
    return !wrong;
}

// G7. A página Estatísticas e o teste de digitação só com o teclado: períodos, barras, conquistas, um teste cancelado e outro até o fim.
// Com heard, o Narrador diz cada um deles. O foco começa na lista de páginas.
inline bool numbers(std::size_t screen, const std::function<std::wstring()>& heard, int& wrong) {
    constexpr auto field = L"Digite aqui o texto acima";
    const auto told = [&](const std::wstring& wanted, int wait = 4000) {
        if (!heard) return;
        Sleep(wait);
        const auto spoken = heard();
        const bool good = spoken.find(wanted) != spoken.npos;
        wrong += !good;
        std::printf("%s, %s: \"%s\"%s\n", narrow(counted).c_str(), narrow(wanted).c_str(), narrow(spoken).c_str(), good ? "" : "  FALTOU");
    };
    const auto reach = [](std::function<bool(const panes::Seen&)> right) {
        for (int i = 0; i < 40; ++i) {
            for (const auto& one : panes::all()) if (one.focused && right(one)) return one.name;
            if (!tap({VK_TAB})) break;
        }
        return std::wstring{};
    };
    const auto named = [&](std::wstring name) { return !reach([&](const panes::Seen& one) { return one.name.starts_with(name); }).empty(); };
    const auto typing = [](std::wstring_view text) {
        for (const auto letter : text) {
            if (!ours()) return false;
            INPUT pair[2]{};
            for (auto& one : pair) one.type = INPUT_KEYBOARD, one.ki.wScan = letter, one.ki.dwFlags = KEYEVENTF_UNICODE;
            pair[1].ki.dwFlags |= KEYEVENTF_KEYUP;
            SendInput(2, pair, sizeof(INPUT));
            Sleep(30);
        }
        return true;
    };
    const auto shot = [&](const char* name) { if (!heard) capture(panes::window(), (std::string("numeros-") + name + "-" + std::to_string(screen + 1)).c_str()); };
    CHECK(until([] { return panes::on(counted) && panes::says(L"750 palavras hoje."); }) && named(L"Hoje"));
    for (const auto* period : {L"Semana", L"Total"}) {
        CHECK(tap({VK_RIGHT}) && until([&] { return panes::on(period) && focused() == period; }));
        told(period);
    }
    for (const auto* period : {L"Semana", L"Hoje"}) CHECK(tap({VK_LEFT}) && until([&] { return panes::on(period) && focused() == period; }));
    const auto bar = reach([](const panes::Seen& one) { return one.type == UIA_DataItemControlTypeId; });
    CHECK(!bar.empty() && tap({VK_HOME}) && until([] { return focused() == L"7h: 0 palavras"; }));
    for (int i = 0; i < 2; ++i) CHECK(tap({VK_RIGHT}));
    CHECK(until([] { return focused() == L"9h: 750 palavras"; }));
    told(L"9h: 750 palavras");
    shot("barra");
    // As conquistas, e a volta por Esc com o foco no botão.
    CHECK(named(L"Ver conquistas, "));
    const auto button = focused();
    told(button);
    CHECK(tap({VK_RETURN}) && until([] { return focused() == L"Voltar" && panes::says(L"50 palavras. Um bilhete."); }));
    told(L"Voltar");
    shot("conquistas");
    CHECK(tap({VK_ESCAPE}) && until([&] { return panes::window() && focused() == button; }));
    // O teste, cancelado com Esc e depois até o fim do minuto.
    const auto begin = [&] {
        for (int i = 0; i < 40 && focused() != L"Fazer o teste" && focused() != L"Refazer o teste"; ++i) if (!tap({VK_TAB})) return false;
        return tap({VK_RETURN}) && until([&] { return focused() == field; });
    };
    CHECK(begin());
    told(field);
    CHECK(typing(L"zepelim ") && tap({VK_ESCAPE}) && until([] { return panes::window() && panes::says(L"Teste cancelado."); }) && begin());
    std::wstring sample;
    for (const auto text : samples()) if (panes::says(text.substr(0, 20))) sample = text;
    const auto words = words_in(sample);
    CHECK(words.size() > 14 && typing(sample.substr(0, words[13].end + 1)));
    shot("teste");
    CHECK(until([] { return panes::says(L"14 palavras certas por minuto."); }, 75000));
    told(L"14 palavras certas por minuto", 3000);
    shot("resultado");
    CHECK(until([] { const auto left = decode_record(read_bytes(folder->file(Store::statistics))); return left && left->figures.typing.value == 14; }));
    Sleep(1500);
    CHECK(named(L"Ver estatísticas") && tap({VK_RETURN}) && until([] { return focused() == L"Hoje" && panes::says(L"14 palavras por minuto"); }));
    std::printf("Estatísticas: períodos, barras, conquistas e teste pelo teclado\n");
    return true;
}

// F13 e G7. As doze páginas só com o teclado: cada controle que aceita foco recebe Tab uma vez, tem nome e tipo, e nada muda no caminho.
// Com heard, o Narrador lê o nome de cada página e o primeiro controle dela.
inline bool pages(const Desk& desk, std::function<std::wstring()> heard) {
    const std::vector<std::wstring> all{general, speaking, sounds, voicing, lexicon, destinies, past, counted, visuals, powers, privately, carrying};
    const auto before = on_disk();
    const int attempts = device.attempts;
    int wrong = 0;
    CHECK(desk.front() && until([] { return shows(L"| Turbo |"); }) && until([] { return shows(L"| Repouso |"); }) && pick('P'));
    CHECK(until([] { return panes::window() && GetForegroundWindow() == panes::window(); }) && until([] { return panes::on(general); }));
    std::vector<RECT> areas;
    EnumDisplayMonitors(nullptr, nullptr, [](HMONITOR monitor, HDC, LPRECT, LPARAM out) -> BOOL {
        MONITORINFO info{sizeof(info)};
        if (GetMonitorInfoW(monitor, &info)) reinterpret_cast<std::vector<RECT>*>(out)->push_back(info.rcWork);
        return TRUE;
    }, reinterpret_cast<LPARAM>(&areas));
    if (heard) areas.resize(1);
    for (std::size_t screen = 0; screen < areas.size(); ++screen) {
        const auto& area = areas[screen];
        const auto window = panes::window();
        SetWindowPos(window, nullptr, area.left + 40, area.top + 30, 0, 0, SWP_NOZORDER | SWP_NOACTIVATE | SWP_NOSIZE);
        Sleep(600);
        // Volta à primeira página, pela lista.
        for (int i = 0; i < 80 && std::ranges::find(all, focused()) == all.end(); ++i) CHECK(tap({VK_TAB}));
        for (int i = 0; i < 12 && !panes::on(general); ++i) CHECK(tap({VK_UP}));
        std::set<std::wstring> met;
        for (std::size_t turn = 0; turn < all.size(); ++turn) {
            if (turn) CHECK(tap({VK_DOWN}));
            Sleep(heard ? 5000 : 400);
            const auto page = focused();
            CHECK(std::ranges::find(all, page) != all.end() && until([&] { return panes::on(page); }));
            met.insert(page);
            if (heard) {
                const auto spoken = heard();
                const bool good = spoken.find(page) != spoken.npos;
                wrong += !good;
                std::printf("%s: \"%s\"%s\n", narrow(page).c_str(), narrow(spoken).c_str(), good ? "" : "  FALTOU");
            }
            // Um grupo de opções é uma parada só, e as setas andam nele. As barras de um desenho também.
            std::multiset<std::wstring> stops;
            for (const auto& one : panes::all()) {
                if (!one.reachable || !one.enabled || std::ranges::find(all, one.name) != all.end()) continue;
                if (one.name.empty() || !one.type) { ++wrong; std::printf("%s: controle sem nome ou tipo\n", narrow(page).c_str()); }
                if (one.type != UIA_RadioButtonControlTypeId && one.type != UIA_ListItemControlTypeId && one.type != UIA_TabItemControlTypeId && one.type != UIA_DataItemControlTypeId) stops.insert(one.name);
            }
            const auto total = stops.size();
            int taps = 0;
            for (; taps < 150; ++taps) {
                CHECK(tap({VK_TAB}));
                const auto now = focused();
                if (now == page) break;
                if (now.empty()) { ++wrong; std::printf("%s: foco sem nome\n", narrow(page).c_str()); }
                if (const auto it = stops.find(now); it != stops.end()) stops.erase(it);
                if (heard && !taps) {
                    Sleep(3500);
                    const auto spoken = heard();
                    const bool good = spoken.find(now) != spoken.npos;
                    wrong += !good;
                    std::printf("%s, %s: \"%s\"%s\n", narrow(page).c_str(), narrow(now).c_str(), narrow(spoken).c_str(), good ? "" : "  FALTOU");
                }
            }
            CHECK(taps < 150);
            for (const auto& left : stops) { ++wrong; std::printf("%s: o teclado não chega a %s\n", narrow(page).c_str(), narrow(left).c_str()); }
            std::printf("%s: %zu controles, %d paradas\n", narrow(page).c_str(), total, taps);
            if (!heard) capture(window, ("pagina-" + std::to_string(screen + 1) + "-" + std::to_string(turn + 1)).c_str());
        }
        CHECK(met.size() == all.size());
        for (int i = 0; i < 12 && !panes::on(counted); ++i) CHECK(tap({VK_UP}) && (until([] { return panes::on(counted); }, 300) || true));
        CHECK(numbers(screen, heard, wrong));
    }
    CHECK(tap({VK_ESCAPE}) && until([] { return !panes::window(); }));
    // O selo de cada pasta é gravado quando a conferência dela termina, e não é escolha da pessoa.
    auto after = on_disk();
    std::printf("selos gravados: fala %d, revisor %d\n", after.engine.seal != before.engine.seal, after.reviewer.seal != before.reviewer.seal);
    after.engine.seal = before.engine.seal;
    after.reviewer.seal = before.reviewer.seal;
    CHECK(after == before);
    CHECK(device.attempts == attempts);
    std::printf("páginas: %zu, em %zu monitores, problemas %d\n", all.size(), areas.size(), wrong);
    return !wrong;
}

inline int play(const std::wstring& part, const wchar_t* directory) {
    images = directory;
    fs::create_directories(images);
    SetConsoleOutputCP(CP_UTF8);
    POINT cursor{};
    GetCursorPos(&cursor);
    // O que a pessoa copiou volta no fim. Se algo não puder voltar igual, o Narrador fica de fora.
    const auto held = keep_clipboard();
    const bool voice = part.starts_with(L"narrador"), whole = part.ends_with(L"paginas");
    if (voice && !held.whole) { std::printf("a área de transferência tem algo que não volta igual\n"); return 1; }
    write_bytes(folder->file(Store::settings), with({{"statistics", "true"}}));
    if (whole) {
        // Números inventados de um dia, para a página ter desenho, recordes e conquistas.
        Record made;
        auto& f = made.figures;
        const int day = local_moment().day;
        f.total = {750, 11, 351'500, 500'000};
        f.since = f.hours_day = f.streak_day = day;
        f.days[day] = f.weeks[week_of(day)] = f.total;
        f.hours[9] = 750;
        f.active_days = f.streak = 1;
        f.longest = {210, day}, f.fastest = {171, day}, f.busiest = {750, day}, f.steady = {1, day};
        f.reached[{Mark::first, 1}] = day;
        for (const auto mark : total_marks()) if (mark <= 750) f.reached[{Mark::total, mark}] = day;
        write_bytes(folder->file(Store::statistics), encode_record(made));
    }
    write_bytes(folder->file(Store::look), R"({"version":1,"theme":"light","compact":false,"width":660,"height":0})");
    adjust = [](Shell& shell) {
        shell.notify = badge;
        shell.foreground = GetForegroundWindow;
        shell.hands.raise = SetForegroundWindow;
    };
    bool passed = false;
    {
        const Desk desk;
        Opened app;
        passed = voice ? reading(desk, whole) : whole ? pages(desk, {}) : use(desk);
        device.flowing = false;
        passed = app.close() && passed;
    }
    if (voice) {
        Board board;
        bool back = false;
        for (int i = 0; i < 20 && !back; ++i, Sleep(50)) back = board.offer(L" ", GetClipboardSequenceNumber()) && board.owns() && board.give_back(held);
        std::printf("área de transferência %s\n", back ? "devolvida" : "NÃO devolvida");
    }
    SetCursorPos(cursor.x, cursor.y);
    std::printf("%s\n", passed ? "aprovado" : "reprovado");
    return passed ? 0 : 1;
}
} // namespace live
