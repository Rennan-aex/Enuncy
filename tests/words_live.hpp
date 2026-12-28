// O roteiro de F9 na tela em uso: a página Dicionário com mouse e teclado, nos dois monitores, e um ditado de mentira com as palavras trocadas.
// O motor e o microfone são os falsos. Só com a pessoa avisada e o PC livre. Depois ela experimenta. Em outra área de trabalho, é o ensaio.
namespace live::words {
bool click_row(const wchar_t* term) { const auto name = row(term); return !name.empty() && click(name.c_str()); }
void back(int times) {
    for (int i = 0; i < times; ++i) {
        if (rehearsal) { key(VK_BACK); continue; }
        if (GetForegroundWindow() != panes::window()) return;
        INPUT one[2]{};
        for (auto& stroke : one) stroke.type = INPUT_KEYBOARD, stroke.ki.wVk = VK_BACK;
        one[1].ki.dwFlags = KEYEVENTF_KEYUP;
        SendInput(2, one, sizeof(INPUT));
        Sleep(20);
    }
    drawn();
}
void fill() {
    WordFile hand(file(Store::dictionary));
    hand.change([](Words& now) {
        now = *Words::of({{L"Thayná", {L"Tainá", L"Tainara"}, {}, false, 23}, {L"Kauê", {L"Cauê"}, {}, false, 19}, {L"GitHub", {L"git hub", L"guitar hub"}, {}, false, 12}, {L"Raíssa", {L"Raissa", L"Haíssa"}, {}, false, 6},
            {L"Vila Aurora", {}, {}, false, 4}, {L"NF-e", {L"nfe"}, L"Code", false, 3}, {L"Wesley", {L"Uesley"}, {}, true, 2}, {L"Marcenaria Teixeira", {L"marcenaria Texeira"}, {}, false, 1}});
        return true;
    });
}
bool tour(int screen, const RECT& area) {
    const auto tag = std::to_string(screen + 1);
    CHECK(page(lexicon));
    const auto window = panes::window();
    const auto place = [&](int wide, int tall) {
        const int dpi = static_cast<int>(GetDpiForWindow(window));
        const int w = (std::min)(static_cast<int>(area.right - area.left) - 40, MulDiv(wide, dpi, 96)), h = (std::min)(static_cast<int>(area.bottom - area.top) - 40, MulDiv(tall, dpi, 96));
        return SetWindowPos(window, nullptr, area.left + 30, area.top + 20, w, h, SWP_NOZORDER | SWP_NOACTIVATE) && drawn();
    };
    // Duas vezes, porque a escala só muda depois de a janela chegar ao outro monitor.
    CHECK(place(960, 860) && place(960, 860) && picture(window, "dic-" + tag));
    CHECK(click(new_word) && focused(spelling) && picture(window, "dic-novo-" + tag) && type(L"thayná\r") && until([] { return panes::says(L"Este termo já está no dicionário."); }) && picture(window, "dic-recusa-" + tag));
    back(6);
    CHECK(type(L"Ibirapuera\r") && is_open(L"Ibirapuera") && focused(variant) && type(L"Ibirapoera\r") && until([] { return there(L"Remover a variante Ibirapoera"); }) && type(L"Cauê\r") && until([] { return panes::says(L"“Cauê” já é de Kauê."); }) && picture(window, "dic-variante-" + tag));
    CHECK(click(L"Remover a variante Ibirapoera") && until([] { return there(L"“Ibirapoera” removida"); }) && click(undo) && until([] { return there(L"Remover a variante Ibirapoera"); }));
    CHECK(picked(scope, L"Code") && picked(scope, L"Todos os programas") && click(L"Pausar") && until([] { return row(L"Ibirapuera").ends_with(L"Pausado"); }) && picture(window, "dic-pausado-" + tag));
    CHECK(place(520, 860) && picture(window, "dic-estreita-" + tag) && place(960, 860));
    CHECK(click(L"Remover") && unlisted(L"Ibirapuera") && picture(window, "dic-removido-" + tag) && click(undo) && listed(L"Ibirapuera") && click_row(L"Ibirapuera") && is_open(L"Ibirapuera") && click(L"Remover") && unlisted(L"Ibirapuera"));
    CHECK(picked(L"Ordem", L"De A a Z") && picked(L"Ordem", L"Mais usados") && (rehearsal ? reach(hunt) : click(hunt)) && focused(hunt) && type(L"raissa") && shown({L"Raíssa"}) && picture(window, "dic-busca-" + tag));
    back(6);
    CHECK(click(L"Limpar tudo") && until([] { return panes::says(L"Nenhum termo ainda"); }) && picture(window, "dic-vazio-" + tag) && click(undo) && listed(L"Thayná"));
    PostMessageW(window, WM_CLOSE, 0, 0);
    return until([] { return !panes::window(); });
}
bool swaps() {
    CHECK(dictate());
    press(pause);
    CHECK(paused() && until([] { return scene().editable; }) && scene().text.starts_with(L"Falei com o Kauê sobre o GitHub. A Raíssa ligou."));
    Sleep(500);
    return picture(editor, "ditado");
}
int play(const fs::path& where, bool rehearsing) {
    rehearsal = rehearsing;
    out = where;
    fs::create_directories(out);
    ready();
    fill();
    SetEnvironmentVariableW(L"ENUNCY_FAKE", L"words");
    adjust = [](Shell& shell) { if (!rehearsal) shell.hands.raise = SetForegroundWindow, shell.hands.key = GetAsyncKeyState; };
    POINT home{};
    GetCursorPos(&home);
    bool good = false;
    {
        Guide guide;
        guide.say(L"TESTE SEM VOCÊ, por uns dois minutos.\nNão mexa no mouse nem no teclado.\n\nF12: parar tudo.");
        Opened app;
        const auto all = [&] {
            CHECK(up());
            const auto areas = screens();
            for (int i = 0; i < static_cast<int>(areas.size()); ++i) {
                CHECK(tour(i, areas[i]));
                CHECK(panel(visuals) && panes::press(i ? L"Claro" : L"Escuro") && until([&] { return LookFile(file(Store::look)).current().theme == (i ? Theme::light : Theme::dark); }));
                PostMessageW(panes::window(), WM_CLOSE, 0, 0);
                CHECK(until([] { return !panes::window(); }));
            }
            return swaps();
        };
        good = all();
        if (!rehearsal) SetCursorPos(home.x, home.y);
        if (good) {
            good = page(lexicon);
            guide.say(L"AGORA É COM VOCÊ, por uns 5 minutos. Os nomes são de mentira.\nDicionário: crie um termo, mude, pause, remova, desfaça, procure.\nDitado: clique em uma palavra trocada para ver a original.\n\nF8: terminei.   F12: parar tudo.");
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
} // namespace live::words
