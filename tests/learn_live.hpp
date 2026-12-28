// O roteiro de F10 na tela em uso: corrigir um ditado de mentira e responder às notas com o mouse, nos dois monitores, e as páginas Dicionário e Privacidade.
// O motor, o microfone e o destino são os falsos, sem som. Só com a pessoa avisada e o PC livre. Depois ela experimenta. Em outra área de trabalho, é o ensaio.
namespace live::learning {
using namespace ::learning;
// Um botão da nota, contado a partir da direita, com o mouse de verdade.
bool answer(std::wstring_view title, int from_right) {
    const auto window = bubble(title);
    CHECK(window && !stopped());
    if (rehearsal) { click_note(window, from_right); return true; }
    // Ela desce ao surgir. O clique espera o lugar final.
    Sleep(600);
    RECT r{};
    GetClientRect(window, &r);
    POINT at{r.right - from_right * static_cast<int>(GetDpiForWindow(window)) / 96, r.bottom / 2};
    ClientToScreen(window, &at);
    SetCursorPos(at.x, at.y);
    Sleep(300);
    CHECK(WindowFromPoint(at) == window);
    for (const DWORD flag : {MOUSEEVENTF_LEFTDOWN, MOUSEEVENTF_LEFTUP}) {
        INPUT one{};
        one.type = INPUT_MOUSE;
        one.mi.dwFlags = flag;
        CHECK(SendInput(1, &one, sizeof(one)) == 1);
        Sleep(40);
    }
    return true;
}
// Na tela em uso, quem tem o foco é a janela de verdade. O campo do teste precisa estar na frente, como estaria o programa da pessoa.
bool facing_place(HWND place) {
    facing = place;
    if (rehearsal) return true;
    if (GetForegroundWindow() == place || front(place)) return true;
    // Nunca o título da janela, que é da pessoa.
    std::fprintf(stderr, "o campo de teste não foi para a frente\n");
    return false;
}
bool taught(HWND place, std::wstring_view said, std::wstring_view fixed, const wchar_t* expected = heard_text) { return facing_place(place) && lesson(said, fixed, expected); }
bool pictured(std::wstring_view title, const std::string& name) { return noted(title) && (Sleep(1300), picture(bubble(title), name)); }
// Sem passar pelas páginas, a próxima volta também começa do zero.
bool pages = true;
bool forget() {
    CHECK(panel(privately) && panes::press(L"Apagar os nomes aprendidos") && until([] { return there(L"Apagar os nomes aprendidos?"); }) && panes::press(L"Apagar") && holds({}) && until([] { return !on_paper(Store::lessons); }));
    PostMessageW(panes::window(), WM_CLOSE, 0, 0);
    return until([] { return !panes::window(); });
}
bool tour(int screen, const RECT& area, HWND place) {
    const auto tag = std::to_string(screen + 1);
    SetWindowPos(place, HWND_TOP, area.left + 40, area.top + 40, 560, 260, SWP_NOACTIVATE | SWP_SHOWWINDOW);
    // Um nome entra na primeira vez, e Desfazer o tira.
    CHECK(facing_place(place));
    CHECK(talk() && fix(L"Cauê", L"Kauê") && picture(GetAncestor(editor, GA_ROOT), "ditado-" + tag) && confirmed());
    CHECK(pictured(L"Kauê adicionado ao dicionário", "nota-nome-" + tag) && answer(L"Kauê adicionado", 50) && holds({}) && pictured(L"Kauê saiu do dicionário", "nota-saiu-" + tag));
    // Uma palavra comum vira pergunta na segunda vez.
    CHECK(taught(place, L"sobre", L"sobra") && taught(place, L"sobre", L"sobra") && pictured(L"Sempre trocar “sobre” por “sobra”?", "nota-duvida-" + tag) && answer(L"Sempre trocar", 110) && holds({learned(L"sobra", L"sobre")}));
    CHECK(taught(place, L"Raissa", L"Rayssa", L"Falei com o Cauê sobra o git hub") && holds({learned(L"sobra", L"sobre"), learned(L"Rayssa", L"Raissa")}));
    // Uma nota pode cobrir um botão da página, e o mouse parado em cima dela a segura.
    if (!rehearsal) SetCursorPos(area.right - 5, area.top + 5);
    CHECK(until([] { return !bubble(); }, 15000));
    // As duas páginas.
    if (!pages) return holds({learned(L"sobra", L"sobre"), learned(L"Rayssa", L"Raissa")}) && forget();
    CHECK(page(lexicon));
    const auto window = panes::window();
    const int dpi = static_cast<int>(GetDpiForWindow(window));
    for (int i = 0; i < 2; ++i) SetWindowPos(window, nullptr, area.left + 30, area.top + 20, (std::min)(static_cast<int>(area.right - area.left) - 40, MulDiv(960, dpi, 96)), (std::min)(static_cast<int>(area.bottom - area.top) - 40, MulDiv(860, dpi, 96)), SWP_NOZORDER | SWP_NOACTIVATE), drawn();
    std::wstring term;
    for (const auto& one : panes::all()) if (one.name.starts_with(L"Rayssa. ") && one.reachable) term = one.name;
    CHECK(!term.empty() && click(term.c_str()) && until([] { return panes::says(L"Aprendido em 24 de dezembro"); }) && picture(window, "dic-" + tag));
    CHECK(click(L"Mudar em Privacidade") && focused(learn_key) && picture(window, "priv-" + tag));
    CHECK(click(learn_key) && until([] { return there(L"Manter guardado"); }) && picture(window, "priv-desligado-" + tag) && click(L"Manter guardado") && gone(L"Manter guardado") && click(learn_key) && until([] { return on_disk().learning; }));
    CHECK(click(L"Apagar os nomes aprendidos") && focused(L"Cancelar") && picture(window, "priv-pergunta-" + tag) && click(L"Apagar") && holds({}) && until([] { return !on_paper(Store::lessons); }));
    PostMessageW(window, WM_CLOSE, 0, 0);
    return until([] { return !panes::window(); });
}
int play(const fs::path& where, bool rehearsing, bool with_pages = true) {
    rehearsal = rehearsing;
    pages = with_pages;
    out = where;
    fs::create_directories(out);
    begin();
    adjust = [before = adjust](Shell& shell) {
        before(shell);
        if (!rehearsal) shell.foreground = GetForegroundWindow, shell.hands.raise = SetForegroundWindow, shell.hands.key = GetAsyncKeyState;
    };
    POINT start_at{};
    GetCursorPos(&start_at);
    bool good = false;
    {
        Guide guide;
        guide.say(L"TESTE SEM VOCÊ, por uns três minutos.\nNão mexa no mouse nem no teclado.\n\nF12: parar tudo.");
        Place place(101, L"stage");
        Opened app;
        const auto areas = screens();
        const auto all = [&] {
            CHECK(place.good && up());
            for (int i = 0; i < static_cast<int>(areas.size()); ++i) {
                CHECK(tour(i, areas[i], place.outside.window));
                CHECK(panel(visuals) && panes::press(i ? L"Claro" : L"Escuro") && until([&] { return LookFile(file(Store::look)).current().theme == (i ? Theme::light : Theme::dark); }));
                PostMessageW(panes::window(), WM_CLOSE, 0, 0);
                CHECK(until([] { return !panes::window(); }));
            }
            return true;
        };
        good = all();
        if (!rehearsal) SetCursorPos(start_at.x, start_at.y);
        if (good) {
            good = page(lexicon);
            guide.say(L"AGORA É COM VOCÊ, por uns 5 minutos. A fala é de mentira, sempre a mesma.\n1. Aperte F9. Troque Cauê por Kauê e clique em Inserir. A nota surge abaixo.\n2. F9 de novo: o nome já sai certo. Clique nele e volte ao original, em dois ditados.\n3. Em dois ditados, troque sobre por sobra.\n\nF9: ditado novo.");
            guide.closable();
            // Como atalho do Windows, F9 também dá ao teste o direito de trazer o campo para a frente.
            if (!rehearsal) RegisterHotKey(nullptr, 1, MOD_NOREPEAT, VK_F9);
            const auto end = GetTickCount64() + 1200000;
            int left = rehearsal ? 2 : -1;
            while (good && GetTickCount64() < end && left && !stopped()) {
                if (guide.ended()) break;
                MSG message{};
                if ((rehearsal || PeekMessageW(&message, nullptr, WM_HOTKEY, WM_HOTKEY, PM_REMOVE)) && shows(L"| Repouso |")) {
                    if (!rehearsal) SetForegroundWindow(place.outside.window), until([&] { return GetForegroundWindow() == place.outside.window; }, 1000);
                    // Pausa sozinho, para a pessoa só precisar corrigir.
                    if (dictate()) press(pause), paused();
                    if (rehearsal) { good = waiting_text(); press(cancel); good = resting() && good; --left; }
                }
                Sleep(15);
            }
            if (!rehearsal) UnregisterHotKey(nullptr, 1);
        }
        good = app.close() && good;
        guide.say(good ? L"Pronto. Obrigado! Conte na conversa o que achou." : L"O roteiro parou. Vou olhar o que houve e te aviso.");
        Sleep(rehearsal ? 100 : 4000);
    }
    adjust = {};
    std::printf("%s\n", good ? "passou" : "FALHOU");
    return good ? 0 : 1;
}
} // namespace live::learning
