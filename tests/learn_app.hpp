// Aprender com as correções, no programa inteiro, para privacy.cpp. As frases são fictícias, e o destino é a janela de outro processo.
// O motor falso diz sempre "Falei com o Cauê sobre o git hub. A Raissa ligou."
namespace learning {
constexpr auto heard_text = L"Falei com o Cauê sobre o git hub. A Raissa ligou.";
constexpr auto learn_key = L"Aprender com as correções";

std::vector<Term> dictionary() { const WordFile now(file(Store::dictionary)); return now.current() ? now.current()->list() : std::vector<Term>{{.spelling = L"ilegível"}}; }
// O uso de cada termo não importa aqui. Espera pelo arquivo sem o abrir no meio de uma troca: o tamanho se consulta sem abrir.
bool holds(std::vector<Term> wanted) {
    const auto size = [] { std::error_code error; const auto n = fs::file_size(file(Store::dictionary), error); return error ? 0 : n; };
    std::uintmax_t seen = ~0ull;
    std::vector<Term> now;
    const auto end = GetTickCount64() + 10000;
    do {
        if (const auto n = size(); n != seen) {
            const WordFile file_now(n ? file(Store::dictionary) : fs::path());
            // O tamanho já é o novo, mas outro processo ainda pode segurar o arquivo. Sem ler, tenta de novo.
            if (file_now.current()) {
                seen = n;
                now = file_now.current()->list();
                for (auto& one : now) one.uses = 0;
                if (now == wanted) return true;
            }
        }
        Sleep(20);
    } while (GetTickCount64() < end);
    std::fprintf(stderr, "no dicionário: %s\n", read_bytes(file(Store::dictionary)).c_str());
    return false;
}
Term learned(const wchar_t* fixed, const wchar_t* said) { return {.spelling = fixed, .heard = {said}, .learned = today}; }
bool begin(const std::map<std::string, std::string>& chosen = {{"learning", "true"}}) {
    SetEnvironmentVariableW(L"ENUNCY_FAKE", L"words");
    return ready(chosen);
}
bool talk(const wchar_t* expected = heard_text) {
    if (!dictate()) { std::fprintf(stderr, "não gravou\n"); return false; }
    press(pause);
    if (!paused() || !waiting_text() || !until([&] { return scene().text.find(expected) != std::wstring::npos; })) { std::fprintf(stderr, "à vista: %s\n", narrow(scene().text).c_str()); return false; }
    return true;
}
// Como a pessoa: leva o cursor até o fim da palavra, apaga e escreve a outra.
bool fix(std::wstring_view said, std::wstring_view fixed) {
    const auto before = scene().text;
    const auto at = before.find(said);
    if (at == before.npos) return false;
    const auto end = at + said.size(), now = scene().selection.end;
    for (auto i = (std::min)(now, end); i < (std::max)(now, end); ++i) PostMessageW(::editor, WM_KEYDOWN, now > end ? VK_LEFT : VK_RIGHT, 1);
    if (!until([&] { return scene().selection.begin == end; })) { std::fprintf(stderr, "cursor em %zu, e não em %zu, saindo de %zu\n", scene().selection.begin, end, now); return false; }
    // Direto à janela, sem a tradução do Windows. Um acento que alguém deixou pendente em outro programa entraria aqui.
    for (std::size_t i = 0; i < said.size(); ++i) SendMessageW(::editor, WM_KEYDOWN, VK_BACK, 1);
    letters(fixed);
    auto after = before;
    after.replace(at, said.size(), fixed);
    if (until([&] { return scene().text == after; })) return true;
    std::fprintf(stderr, "escrito: %s\n", narrow(scene().text).c_str());
    return false;
}
bool lesson(std::wstring_view said, std::wstring_view fixed, const wchar_t* expected = heard_text) { return talk(expected) && fix(said, fixed) && confirmed(); }
// O que o cofre leria da contagem, sem o número de cada item.
Texts counted() { auto list = stowed(Keep::learning); std::ranges::sort(list); return list; }
bool counts(Texts wanted) {
    std::ranges::sort(wanted);
    if (until([&] { return counted() == wanted; })) return true;
    for (const auto& one : counted()) std::fprintf(stderr, "na contagem: %s\n", narrow(one).c_str());
    return false;
}
bool offers(std::wstring_view item) { return look_at_menu().has(item); }
// O aviso à vista que começa assim. Pode haver mais de um ao mesmo tempo.
HWND bubble(std::wstring_view title = {}, std::set<std::wstring>* seen = nullptr) {
    struct Hunt { std::wstring_view title; std::set<std::wstring>* seen; HWND found; } hunt{title, seen, nullptr};
    EnumWindows([](HWND window, LPARAM out) -> BOOL {
        wchar_t name[32]{};
        DWORD owner = 0;
        GetWindowThreadProcessId(window, &owner);
        GetClassNameW(window, name, 32);
        if (owner == GetCurrentProcessId() && IsWindowVisible(window) && !std::wcscmp(name, L"Enuncy.Aviso")) {
            auto& want = *reinterpret_cast<Hunt*>(out);
            wchar_t text[200]{};
            GetWindowTextW(window, text, 200);
            if (want.seen) want.seen->insert(text);
            if (std::wstring_view(text).starts_with(want.title)) want.found = window;
        }
        return TRUE;
    }, reinterpret_cast<LPARAM>(&hunt));
    return hunt.found;
}
// Espera a nota com este começo.
bool noted(std::wstring_view title, ULONGLONG limit = 20000) {
    std::set<std::wstring> seen;
    const bool found = until([&] { return bubble(title, &seen) != nullptr; }, limit);
    if (!found && limit > 1000) {
        for (const auto& one : seen) std::fprintf(stderr, "outra nota: %s\n", narrow(one).c_str());
        for (const auto& one : counted()) std::fprintf(stderr, "na contagem: %s\n", narrow(one).c_str());
    }
    return found;
}
// Do lado direito para o esquerdo, em pixels a 100%.
void click_note(HWND window, int from_right) {
    RECT r{};
    GetClientRect(window, &r);
    const auto dpi = static_cast<int>(GetDpiForWindow(window));
    const auto at = MAKELPARAM(r.right - from_right * dpi / 96, r.bottom / 2);
    PostMessageW(window, WM_LBUTTONDOWN, MK_LBUTTON, at);
    PostMessageW(window, WM_LBUTTONUP, 0, at);
}
std::atomic<int> chimes = 0, wrong_chimes = 0;
bool listen(const BYTE* wave) {
    static const auto known = cue_wave(Cue::learned);
    if (wave && !std::memcmp(known.data(), wave, known.size())) { ++chimes; if (!device.closed()) ++wrong_chimes; }
    return true;
}
struct Place {
    Outside outside;
    bool good = false;
    explicit Place(int field = 101, const wchar_t* kind = L"fields") : outside(L"destination_tests.exe", kind) { good = outside.window && outside.focus(field); facing = outside.window; }
};

// Desligado, nada é observado, contado, gravado, oferecido ou mostrado. Cancelar também não ensina.
bool off() {
    CHECK(begin({}));
    Place place;
    CHECK(place.good);
    {
        Opened app;
        CHECK(up());
        for (int i = 0; i < 2; ++i) CHECK(talk() && fix(L"Cauê", L"Kauê") && fix(L"sobre", L"sobra") && confirmed());
        Sleep(700);
        CHECK(!fs::exists(file(Store::dictionary)) && !on_paper(Store::lessons) && !fs::exists(home() / L"prazos") && !legible(L"Kauê") && !legible(L"sobra"));
        const auto menu = look_at_menu();
        CHECK(!menu.has(L"dicionário") && !menu.has(L"rocar"));
        // Ligar depois não ensina o que já saiu.
        CHECK(panel(privately) && !panes::on(learn_key) && flip(learn_key) && until([] { return on_disk().learning; }));
        Sleep(700);
        CHECK(!fs::exists(file(Store::dictionary)) && !on_paper(Store::lessons));
        CHECK(talk() && fix(L"Cauê", L"Kauê"));
        press(cancel);
        CHECK(resting());
        Sleep(700);
        CHECK(!fs::exists(file(Store::dictionary)) && !on_paper(Store::lessons));
        // Ligado, a próxima ensina. Desligado de novo, a seguinte não.
        CHECK(lesson(L"Cauê", L"Kauê") && holds({learned(L"Kauê", L"Cauê")}));
        CHECK(flip(learn_key) && until([] { return !on_disk().learning; }) && !offers(L"Tirar Kauê"));
        CHECK(talk(L"Falei com o Kauê sobre") && fix(L"Raissa", L"Rayssa") && confirmed());
        Sleep(700);
        CHECK(holds({learned(L"Kauê", L"Cauê")}) && !on_paper(Store::lessons) && app.close());
    }
    return true;
}

// Um nome entra na primeira vez. A nota vem uma vez, depois do resultado, e Desfazer vale pelo mouse e pela bandeja.
bool note() {
    CHECK(begin());
    write_bytes(file(Store::look), R"({"version":1,"theme":"system","compact":false,"width":660,"height":0,"sounds":true,"soundDictation":true,"soundWindow":true,"soundWarnings":true,"soundPanels":true})");
    Place place;
    CHECK(place.good);
    adjust = [before = adjust](Shell& shell) { before(shell); shell.sound = listen; };
    chimes = wrong_chimes = 0;
    Opened app;
    CHECK(up() && lesson(L"Cauê", L"Kauê") && holds({learned(L"Kauê", L"Cauê")}));
    // O texto entregue é o que a pessoa escreveu.
    CHECK(until([&] { return place.outside.text(101).find(L"Falei com o Kauê sobre o git hub.") != std::wstring::npos; }));
    // O resultado vem primeiro. A do dicionário aparece logo abaixo dele, com ele ainda à vista.
    CHECK(noted(L"Kauê adicionado ao dicionário", 6000) && bubble(L"Inserido") && until([] { return chimes == 1; }));
    const auto first = bubble(L"Kauê adicionado");
    Sleep(700);
    RECT above{}, below{};
    CHECK(GetWindowRect(bubble(L"Inserido"), &above) && GetWindowRect(first, &below) && below.top > above.top && below.left == above.left);
    CHECK(offers(L"Tirar Kauê do dicionário"));
    click_note(first, 50);
    CHECK(holds({}) && counts({L"x\t1\tCauê\tKauê"}) && !offers(L"Tirar Kauê"));
    // O mesmo par não volta sozinho, nem vira pergunta.
    for (int i = 0; i < 2; ++i) CHECK(lesson(L"Cauê", L"Kauê"));
    Sleep(500);
    CHECK(holds({}) && counts({L"x\t1\tCauê\tKauê"}) && !offers(L"Sempre trocar"));
    // Outro nome, na mesma situação, entra. Pela bandeja, com o teclado.
    CHECK(lesson(L"Raissa", L"Rayssa") && holds({learned(L"Rayssa", L"Raissa")}) && choose(L't') && holds({}));
    CHECK(counts({L"x\t1\tCauê\tKauê", L"x\t1\tRaissa\tRayssa"}) && chimes == 1 && !wrong_chimes);
    // Só o par fica guardado, e cifrado.
    CHECK(!legible(L"Falei") && !legible(L"Rayssa") && !legible(L"Raissa"));
    return app.close();
}

// Uma palavra comum só vira pergunta na segunda correção igual, uma vez, e só entra com o sim.
bool doubt() {
    CHECK(begin());
    Place place;
    CHECK(place.good);
    {
        Opened app;
        CHECK(up() && lesson(L"sobre", L"sobra") && counts({L"c\t1\tsobre\tsobra"}) && !offers(L"Sempre trocar"));
        CHECK(!fs::exists(file(Store::dictionary)) && !legible(L"sobra") && !legible(L"Falei") && app.close());
    }
    // A contagem continua depois de fechar o programa.
    Opened app;
    CHECK(up() && lesson(L"sobre", L"sobra") && counts({L"c\t2\tsobre\tsobra"}) && offers(L"Sempre trocar “sobre” por “sobra”") && offers(L"Não trocar “sobre” por “sobra”"));
    CHECK(!fs::exists(file(Store::dictionary)));
    // Não, pela nota. Trocar sempre fica ao lado.
    CHECK(noted(L"Sempre trocar “sobre” por “sobra”?"));
    Sleep(400);
    click_note(bubble(L"Sempre trocar"), 40);
    CHECK(counts({L"x\t1\tsobre\tsobra"}) && !offers(L"rocar"));
    for (int i = 0; i < 2; ++i) CHECK(lesson(L"sobre", L"sobra"));
    Sleep(500);
    CHECK(!offers(L"rocar") && !fs::exists(file(Store::dictionary)));
    // Sim, pela nota, com outro par.
    for (int i = 0; i < 2; ++i) CHECK(lesson(L"ligou", L"legou"));
    CHECK(offers(L"Sempre trocar “ligou” por “legou”"));
    CHECK(noted(L"Sempre trocar “ligou” por “legou”?"));
    Sleep(400);
    click_note(bubble(L"Sempre trocar"), 110);
    CHECK(holds({learned(L"legou", L"ligou")}) && !offers(L"Sempre trocar") && offers(L"Tirar legou do dicionário"));
    // Duas perguntas no mesmo ditado aparecem juntas, e cada uma responde por si.
    constexpr auto after = L"A Raissa legou";
    for (int i = 0; i < 2; ++i) CHECK(talk(after) && fix(L"Falei", L"Falou") && fix(L"Cauê", L"cauda") && confirmed());
    CHECK(noted(L"Sempre trocar “Falei” por “Falou”?") && noted(L"Sempre trocar “Cauê” por “cauda”?"));
    Sleep(400);
    click_note(bubble(L"Sempre trocar “Falei”"), 110);
    CHECK(holds({learned(L"legou", L"ligou"), learned(L"Falou", L"Falei")}) && bubble(L"Sempre trocar “Cauê”"));
    click_note(bubble(L"Sempre trocar “Cauê”"), 40);
    CHECK(until([] { return !bubble(L"Sempre trocar"); }) && counts({L"c\t2\tFalei\tFalou", L"c\t2\tligou\tlegou", L"x\t1\tsobre\tsobra", L"x\t1\tCauê\tcauda"}));
    return app.close();
}

// Um campo de senha nunca ensina, nem o que passou por um.
bool secret() {
    CHECK(begin());
    Place place(103);
    CHECK(place.good);
    Opened app;
    CHECK(up());
    for (int i = 0; i < 2; ++i) CHECK(talk() && until([] { return scene().aim.barrier == Barrier::secret; }) && fix(L"Cauê", L"Kauê") && fix(L"sobre", L"sobra") && confirmed());
    Sleep(700);
    CHECK(!fs::exists(file(Store::dictionary)) && !on_paper(Store::lessons) && !offers(L"dicionário"));
    // Começou no campo comum, passou pelo de senha e voltou.
    CHECK(place.outside.focus(101) && talk() && fix(L"Cauê", L"Kauê") && place.outside.focus(103) && until([] { return scene().aim.barrier == Barrier::secret; }));
    CHECK(place.outside.focus(101) && until([] { return scene().aim.barrier != Barrier::secret; }) && confirmed());
    Sleep(700);
    CHECK(!fs::exists(file(Store::dictionary)) && !on_paper(Store::lessons));
    // O mesmo ditado, só no campo comum, ensina. É o que prova que o teste vê a diferença.
    CHECK(lesson(L"Cauê", L"Kauê") && holds({learned(L"Kauê", L"Cauê")}));
    return app.close();
}

// Restaurar duas vezes uma troca pausa aquela variante, e as outras continuam.
bool tired() {
    CHECK(begin());
    write_bytes(file(Store::dictionary), R"({"version":1,"terms":[{"term":"Kauê","heard":["Cauê","Cauã"]}]})");
    Place place;
    CHECK(place.good);
    Opened app;
    CHECK(up());
    const auto back = [&] {
        CHECK(talk(L"Falei com o Kauê sobre") && scene().marks.size() == 1);
        ask_for(Command::restore, scene().marks[0].id);
        return until([] { return scene().text.find(L"Cauê") != std::wstring::npos; }) && confirmed();
    };
    CHECK(back() && counts({L"r\t1\tCauê\tKauê"}) && !offers(L"Voltar a trocar") && holds({{L"Kauê", {L"Cauê", L"Cauã"}}}));
    CHECK(back() && holds({{L"Kauê", {L"Cauã"}}}) && counts({L"x\t1\tCauê\tKauê"}) && offers(L"Voltar a trocar Cauê"));
    // Pausada, ela não troca, e a pessoa pode voltar atrás.
    CHECK(talk());
    press(cancel);
    CHECK(resting() && choose(L'g') && holds({{L"Kauê", {L"Cauã", L"Cauê"}}}) && counts({}) && !offers(L"Voltar a trocar"));
    CHECK(talk(L"Falei com o Kauê sobre"));
    press(cancel);
    return resting() && app.close();
}

// Com outro ditado logo em seguida, a nota espera a vez. Durante a gravação não há nota nem som.
bool late() {
    CHECK(begin());
    write_bytes(file(Store::look), R"({"version":1,"theme":"system","compact":false,"width":660,"height":0,"sounds":true,"soundDictation":true,"soundWindow":true,"soundWarnings":true,"soundPanels":true})");
    Place place;
    CHECK(place.good);
    adjust = [before = adjust](Shell& shell) { before(shell); shell.sound = listen; };
    chimes = wrong_chimes = 0;
    Opened app;
    CHECK(up() && lesson(L"Cauê", L"Kauê") && holds({learned(L"Kauê", L"Cauê")}));
    CHECK(dictate());
    // Mais do que a pausa que solta a nota com a tela livre, e menos do que a espera por um microfone mudo.
    const auto end = GetTickCount64() + 2500;
    bool quiet = true;
    while (GetTickCount64() < end && quiet) { quiet = !bubble() && !chimes; Sleep(20); }
    CHECK(quiet && !device.closed());
    press(cancel);
    // Primeiro o aviso do ditado cancelado, depois a palavra.
    CHECK(resting() && until([] { return chimes == 1 && bubble(); }, 15000) && !wrong_chimes);
    // Abrir outro ditado tira a nota da tela, e a bandeja continua com Desfazer.
    CHECK(dictate() && until([] { return !bubble(); }));
    press(cancel);
    CHECK(resting() && offers(L"Tirar Kauê do dicionário") && choose(L't') && holds({}) && chimes == 1);
    return app.close();
}

// As duas páginas: a chave, a origem, o que Apagar leva e o que Desfazer devolve.
bool page() {
    CHECK(begin({}));
    write_bytes(file(Store::dictionary), R"({"version":1,"terms":[{"term":"Enuncy","heard":["enunci"]}]})");
    Place place;
    CHECK(place.good);
    Opened app;
    CHECK(up() && panel(lexicon) && panes::says(L"Desligado. Só entra aqui o que você adicionar.") && click(L"Mudar em Privacidade"));
    CHECK(until([] { return panes::on(privately); }) && focused(learn_key) && !panes::on(learn_key) && flip(learn_key) && until([] { return on_disk().learning; }));
    CHECK(panel(lexicon) && panes::says(L"Ligado. Nomes corrigidos entram sozinhos, com aviso e desfazer."));
    const Term mine{L"Enuncy", {L"enunci"}};
    CHECK(lesson(L"Cauê", L"Kauê") && holds({mine, learned(L"Kauê", L"Cauê")}));
    CHECK(until([] { return std::ranges::any_of(panes::all(), [](const auto& one) { return one.name.starts_with(L"Kauê. ") && one.reachable; }); }));
    for (const auto& one : panes::all()) if (one.name.starts_with(L"Kauê. ") && one.reachable) { CHECK(panes::press(one.name)); break; }
    CHECK(shown(L"Aprendido em 24 de dezembro") && click(L"Remover") && holds({mine}) && counts({L"x\t1\tCauê\tKauê"}));
    CHECK(click(L"Desfazer") && holds({mine, learned(L"Kauê", L"Cauê")}) && counts({}));
    // Apagar o aprendizado deixa o que a pessoa escreveu.
    constexpr auto after = L"Falei com o Kauê sobre";
    CHECK(lesson(L"sobre", L"sobra", after) && counts({L"c\t1\tsobre\tsobra"}) && panel(privately) && shown(L"Guardado: 1 termo aprendido, 1 KB."));
    CHECK(flip(learn_key) && shown(L"Desligado. O que já existe continua guardado: 1 termo aprendido, 1 KB.") && holds({mine, learned(L"Kauê", L"Cauê")}));
    CHECK(click(L"Manter guardado") && gone(L"Manter guardado") && flip(learn_key));
    // Ligado de novo, a contagem continua de onde estava.
    CHECK(lesson(L"sobre", L"sobra", after) && counts({L"c\t2\tsobre\tsobra"}) && offers(L"Sempre trocar"));
    CHECK(click(L"Apagar os nomes aprendidos") && focused(L"Cancelar") && there(L"Apagar os nomes aprendidos?") && panes::says(L"Os termos que você escreveu ficam. Não há como desfazer."));
    CHECK(click(L"Apagar") && holds({mine}) && until([] { return !on_paper(Store::lessons); }) && !offers(L"Sempre trocar") && on_disk().learning);
    return app.close();
}
} // namespace learning
