// O roteiro de G3 na tela em uso: ligar as estatísticas, ditar com a fala de mentira, ver o tamanho mudar, desligar pelas duas respostas e apagar, nos dois monitores.
// O motor, o microfone e o destino são os falsos, sem som. Só com a pessoa avisada e o PC livre. Depois ela experimenta. Em outra área de trabalho, é o ensaio.
namespace live::numbers {
using namespace ::stats;
bool sized(HWND window, int wide, const RECT& area) {
    const int dpi = static_cast<int>(GetDpiForWindow(window));
    for (int i = 0; i < 2; ++i) SetWindowPos(window, nullptr, area.left + 30, area.top + 20, (std::min)(static_cast<int>(area.right - area.left) - 40, MulDiv(wide, dpi, 96)), (std::min)(static_cast<int>(area.bottom - area.top) - 40, MulDiv(900, dpi, 96)), SWP_NOZORDER | SWP_NOACTIVATE), drawn();
    return true;
}
bool closed() {
    PostMessageW(panes::window(), WM_CLOSE, 0, 0);
    return until([] { return !panes::window(); });
}
bool spoken(HWND place, std::uint64_t words, std::uint64_t dictations) { return live::learning::facing_place(place) && one() && holds(words, dictations); }
bool tour(int screen, const RECT& area, HWND place) {
    const auto tag = std::to_string(screen + 1);
    SetWindowPos(place, HWND_TOP, area.left + 40, area.top + 40, 560, 260, SWP_NOACTIVATE | SWP_SHOWWINDOW);
    CHECK(page(privately));
    const auto window = panes::window();
    CHECK(sized(window, 960, area) && !panes::on(key_name) && picture(window, "num-desligada-" + tag));
    CHECK(click(key_name) && until([] { return on_disk().statistics; }) && there(term_name) && picture(window, "num-ligada-" + tag));
    CHECK(picked(term_name, L"12 meses") && picked(term_name, L"Até eu apagar"));
    // A linha acompanha cada ditado.
    CHECK(spoken(place, said, 1) && page(privately) && shown(L"Guardado: 11 palavras somadas, 1 KB.") && picture(window, "num-um-" + tag));
    CHECK(spoken(place, 2 * said, 2) && page(privately) && shown(L"Guardado: 22 palavras somadas, 1 KB."));
    CHECK(sized(window, 520, area) && picture(window, "num-estreita-" + tag) && sized(window, 960, area));
    // Desligar, pelas duas respostas.
    CHECK(click(key_name) && until([] { return there(L"Manter guardado"); }) && picture(window, "num-pergunta-" + tag) && click(L"Manter guardado") && gone(L"Manter guardado") && holds(2 * said, 2));
    CHECK(click(key_name) && until([] { return on_disk().statistics; }) && click(key_name) && until([] { return there(L"Apagar agora"); }) && click(L"Apagar agora") && until(nothing) && picture(window, "num-apagada-" + tag));
    // Apagar pela linha e por Apagar tudo.
    CHECK(click(key_name) && until([] { return on_disk().statistics; }) && spoken(place, said, 1) && page(privately) && shown(L"Guardado: 11 palavras somadas, 1 KB."));
    CHECK(click(erase_name) && focused(L"Cancelar") && picture(window, "num-dialogo-" + tag) && click(L"Cancelar") && gone(L"Cancelar") && click(erase_name) && focused(L"Cancelar") && click(L"Apagar") && until(nothing));
    CHECK(spoken(place, said, 1) && page(privately) && click(L"Apagar tudo") && focused(L"Cancelar") && picture(window, "num-tudo-" + tag) && click(L"Cancelar") && gone(L"Cancelar"));
    CHECK(click(key_name) && until([] { return there(L"Apagar agora"); }) && click(L"Apagar agora") && until(nothing));
    return closed();
}
int play(const fs::path& where, bool rehearsing) {
    rehearsal = rehearsing;
    out = where;
    fs::create_directories(out);
    begin({});
    adjust = [before = adjust](Shell& shell) {
        if (before) before(shell);
        if (!rehearsal) shell.foreground = GetForegroundWindow, shell.hands.raise = SetForegroundWindow, shell.hands.key = GetAsyncKeyState;
    };
    POINT start_at{};
    GetCursorPos(&start_at);
    bool good = false;
    {
        Guide guide;
        guide.say(L"TESTE SEM VOCÊ, por uns dois minutos.\nNão mexa no mouse nem no teclado.\n\nF12: parar tudo.");
        ::learning::Place place(101, L"stage");
        Opened app;
        const auto areas = screens();
        const auto all = [&] {
            CHECK(place.good && up());
            for (int i = 0; i < static_cast<int>(areas.size()); ++i) {
                CHECK(panel(visuals) && panes::press(i ? L"Escuro" : L"Claro") && until([&] { return LookFile(file(Store::look)).current().theme == (i ? Theme::dark : Theme::light); }) && closed());
                CHECK(tour(i, areas[i], place.outside.window));
            }
            return true;
        };
        good = all();
        if (!rehearsal) SetCursorPos(start_at.x, start_at.y);
        if (good) {
            good = page(privately);
            guide.say(L"AGORA É COM VOCÊ, por uns 5 minutos. A fala é de mentira, sempre a mesma, com 11 palavras.\n1. Em Privacidade, ligue Estatísticas.\n2. Aperte F9 para ditar e clique em Inserir. Veja o número da linha subir.\n3. Desligue pelas duas respostas, e apague.\n\nF9: ditado novo.");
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
} // namespace live::numbers
