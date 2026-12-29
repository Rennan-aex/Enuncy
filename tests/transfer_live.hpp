// O roteiro de F12 na tela em uso: levar, trazer e o histórico em texto, com o mouse e com as janelas de arquivo do Windows, nos dois monitores.
// O motor e o microfone são os falsos, sem som, e os textos são inventados. Só com a pessoa avisada e o PC livre. Depois ela experimenta. Em outra área de trabalho, é o ensaio.
namespace live::transfer {
using namespace ::carrying_over;
constexpr CONTROLTYPEID a_button = UIA_ButtonControlTypeId, a_radio = UIA_RadioButtonControlTypeId;
bool click(const wchar_t* name, CONTROLTYPEID type) { return !stopped() && (rehearsal ? panes::press(name, panes::window(), type) : mouse_click(name, stopped, type)); }
// A janela de arquivo do Windows. O caminho inteiro vai no campo do nome, e nenhuma foto é feita, porque ela mostra as pastas da pessoa.
bool answer(const fs::path& path) {
    HWND window = nullptr, edit = nullptr;
    const auto look = [&] {
        window = edit = nullptr;
        EnumWindows([](HWND w, LPARAM found) -> BOOL {
            wchar_t name[32]{};
            DWORD owner = 0;
            GetWindowThreadProcessId(w, &owner);
            GetClassNameW(w, name, 32);
            if (owner != GetCurrentProcessId() || wcscmp(name, L"#32770") || !IsWindowVisible(w)) return TRUE;
            *reinterpret_cast<HWND*>(found) = w;
            return FALSE;
        }, reinterpret_cast<LPARAM>(&window));
        if (window) EnumChildWindows(window, [](HWND w, LPARAM found) -> BOOL {
            wchar_t name[32]{};
            GetClassNameW(w, name, 32);
            const auto id = GetDlgCtrlID(w);
            if (wcscmp(name, L"Edit") || (id != 1148 && id != 1001)) return TRUE;
            *reinterpret_cast<HWND*>(found) = w;
            return FALSE;
        }, reinterpret_cast<LPARAM>(&edit));
        return edit != nullptr;
    };
    CHECK(until(look));
    // A lista de pastas ainda carrega quando a janela surge.
    Sleep(900);
    if (path.empty()) PostMessageW(window, WM_COMMAND, IDCANCEL, 0);
    else {
        SendMessageW(edit, WM_SETTEXT, 0, reinterpret_cast<LPARAM>(path.c_str()));
        Sleep(200);
        PostMessageW(window, WM_COMMAND, IDOK, 0);
    }
    return until([&] { return !IsWindow(window); });
}
const auto newer = R"({"enuncy":"transfer","version":2})";
fs::path desk() { return folder->root / L"Arquivos do teste"; }
// Um computador em uso, com um termo que disputa a mesma variante, e os arquivos que a pessoa vai trazer.
bool stock() {
    for (const auto id : {Store::look, Store::phrases}) fs::remove(file(id));
    CHECK(ready());
    write_bytes(file(Store::dictionary), R"({"version":1,"terms":[{"term":"Thayná","heard":["Tainá"]},{"term":"Vila Aurora"},{"term":"GitHub"}]})");
    write_bytes(file(Store::profiles), "{\"version\":2,\"programs\":{\"Code\":\"copy\"},\"sites\":{}}\n");
    auto theirs = other();
    theirs.words = std::make_shared<const Words>(*Words::of({{L"Kauê", {L"Cauê"}}, {L"GitHub", {L"git hub"}}, {L"Tainara", {L"Tainá", L"Tay nara"}}, {L"Marcenaria Teixeira", {L"marcenaria Texeira"}}}));
    fs::create_directories(desk());
    write_bytes(desk() / L"enuncy-notebook.json", *pack(theirs, {true, true, true, true}));
    write_bytes(desk() / L"enuncy-do-futuro.json", newer);
    return true;
}
bool tour(int screen, const RECT& area, HWND field) {
    const auto tag = std::to_string(screen + 1);
    SetWindowPos(field, HWND_TOP, area.left + 40, area.top + 40, 560, 260, SWP_NOACTIVATE | SWP_SHOWWINDOW);
    CHECK(page(carrying));
    const auto window = panes::window();
    const auto place = [&](int wide, int tall) {
        const int dpi = static_cast<int>(GetDpiForWindow(window));
        const int w = (std::min)(static_cast<int>(area.right - area.left) - 40, MulDiv(wide, dpi, 96)), h = (std::min)(static_cast<int>(area.bottom - area.top) - 40, MulDiv(tall, dpi, 96));
        return SetWindowPos(window, nullptr, area.left + 30, area.top + 20, w, h, SWP_NOZORDER | SWP_NOACTIVATE) && drawn();
    };
    CHECK(place(960, 860) && place(960, 860) && picture(window, "inicio-" + tag));
    // Salvar, com desistência antes.
    const auto saved = desk() / (L"levado-" + std::to_wstring(screen + 1) + L".json");
    CHECK(click(save_button, a_button) && answer({}) && !panes::says(L"Salvo em"));
    CHECK(click(save_button, a_button) && answer(saved) && shown(L"Salvo em Arquivos do teste\\levado-") && reads(saved) && picture(window, "salvo-" + tag));
    // Um arquivo de outra versão, e depois o certo.
    CHECK(click(open_button, a_button) && answer(desk() / L"enuncy-do-futuro.json") && shown(L"Ele foi feito por uma versão mais nova do Enuncy.") && picture(window, "recusado-" + tag));
    const auto before = disk();
    CHECK(click(L"Escolher outro", a_button) && answer(L"enuncy-notebook.json") && carrying_over::picked(join) && shown(L"a variante Tainá já é de Thayná, e a sua fica.") && picture(window, "juntar-" + tag));
    CHECK(click(swap, a_radio) && until([] { return offers(swap); }) && picture(window, "substituir-" + tag));
    CHECK(place(520, 860) && picture(window, "estreita-" + tag) && place(960, 860) && disk() == before);
    CHECK(click(join, a_radio) && until([] { return offers(join); }) && click(join, a_button) && shown(L"3 termos entraram, 1 termo ganhou variantes, 1 frase mudou e 2 destinos entraram.") && focused(L"Certo") && picture(window, "importado-" + tag));
    CHECK(learning::dictionary().size() == 6 && placed().size() == 3 && !fs::exists(file(Store::transfer)) && click(L"Certo", a_button) && until([] { return offers(open_button); }));
    // Vale na próxima fala.
    PostMessageW(window, WM_CLOSE, 0, 0);
    CHECK(until([] { return !panes::window(); }) && live::learning::facing_place(field));
    CHECK(learning::talk(L"Falei com o Kauê sobre o GitHub. A Raissa ligou.") && picture(GetAncestor(editor, GA_ROOT), "ditado-" + tag));
    press(cancel);
    CHECK(resting());
    // O histórico, depois da pergunta.
    fs::remove_all(home() / L"historico");
    CHECK(stock_up() && page(carrying) && click(L"Ver Histórico", a_button) && focused(L"Salvar como texto"));
    const auto again = panes::window();
    SetWindowPos(again, nullptr, area.left + 30, area.top + 20, 0, 0, SWP_NOZORDER | SWP_NOACTIVATE | SWP_NOSIZE);
    const auto written = desk() / (L"historico-" + std::to_wstring(screen + 1) + L".txt");
    CHECK(until([] { return offers(L"Salvar como texto"); }) && picture(again, "historico-" + tag) && click(L"Salvar como texto", a_button) && focused(give_up) && picture(again, "historico-pergunta-" + tag));
    CHECK(click(L"Escolher onde salvar", a_button) && answer(written) && shown(L"Salvo em Arquivos do teste\\historico-") && picture(again, "historico-salvo-" + tag) && read_bytes(written).find("sobremesa") != std::string::npos);
    PostMessageW(again, WM_CLOSE, 0, 0);
    return until([] { return !panes::window(); });
}
// Com alone, só a parte da pessoa.
int play(const fs::path& where, bool rehearsing, bool alone = false) {
    rehearsal = rehearsing;
    out = where;
    fs::create_directories(out);
    SetEnvironmentVariableW(L"ENUNCY_FAKE", L"words");
    POINT start_at{};
    GetCursorPos(&start_at);
    bool good = false;
    {
        Guide guide;
        if (!alone) guide.say(L"TESTE SEM VOCÊ, por uns dois minutos.\nNão mexa no mouse nem no teclado. As janelas de arquivo abrem e fecham sozinhas.\n\nF12: parar tudo.");
        learning::Place place(101, L"stage");
        good = place.good && stock();
        // As janelas de arquivo são as do Windows, e o relógio é o de verdade.
        adjust = [](Shell& shell) { shell.files = desk(); if (!rehearsal) shell.foreground = GetForegroundWindow, shell.hands.raise = SetForegroundWindow, shell.hands.key = GetAsyncKeyState; };
        Opened app;
        const auto areas = screens();
        const auto all = [&] {
            CHECK(good && up());
            if (alone) return stock_up();
            for (int i = 0; i < static_cast<int>(areas.size()); ++i) {
                write_bytes(file(Store::dictionary), R"({"version":1,"terms":[{"term":"Thayná","heard":["Tainá"]},{"term":"Vila Aurora"},{"term":"GitHub"}]})");
                write_bytes(file(Store::profiles), "{\"version\":2,\"programs\":{\"Code\":\"copy\"},\"sites\":{}}\n");
                fs::remove(file(Store::phrases));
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
            write_bytes(file(Store::dictionary), R"({"version":1,"terms":[{"term":"Thayná","heard":["Tainá"]},{"term":"Vila Aurora"},{"term":"GitHub"}]})");
            write_bytes(file(Store::profiles), "{\"version\":2,\"programs\":{\"Code\":\"copy\"},\"sites\":{}}\n");
            fs::remove(file(Store::phrases));
            good = page(carrying);
            guide.say(L"AGORA É COM VOCÊ, por uns 5 minutos. Tudo aqui é inventado, e nada seu muda.\n1. Salvar arquivo, na pasta que abrir.\n2. Escolher arquivo: enuncy-notebook. Compare Juntar e Substituir e confirme.\n3. Escolher arquivo de novo: enuncy-do-futuro, que é recusado.\n4. Ver Histórico, e lá, Salvar como texto.");
            guide.closable();
            if (!rehearsal && good) until([&] { return guide.ended() || stopped(); }, 1200000);
        }
        good = app.close() && good;
        guide.say(good ? L"Pronto. Obrigado! Conte na conversa o que achou." : L"O roteiro parou. Vou olhar o que houve e te aviso.");
        Sleep(rehearsal ? 100 : 4000);
    }
    adjust = {};
    std::printf("%s\n", good ? "passou" : "FALHOU");
    return good ? 0 : 1;
}
} // namespace live::transfer
