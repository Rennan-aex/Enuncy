// Importar e exportar com o programa aberto, para privacy.cpp. Os termos e as frases são fictícios, e nenhuma janela do Windows aparece.
namespace carrying_over {
constexpr auto save_button = L"Salvar arquivo", open_button = L"Escolher arquivo", join = L"Juntar", swap = L"Substituir", give_up = L"Cancelar";
// O que a pessoa escolheria nas janelas do Windows. Vazio, ela desistiu. offered é o nome que o programa sugeriu.
std::optional<fs::path> incoming, outgoing;
std::wstring offered;
std::atomic<int> asked = 0;
bool begin(const std::map<std::string, std::string>& chosen = {}) {
    SetEnvironmentVariableW(L"ENUNCY_FAKE", L"words");
    CHECK(ready(chosen));
    incoming.reset(), outgoing.reset(), offered.clear();
    adjust = [](Shell& shell) {
        shell.vault.clock = [] { return Moment{today, 600}; };
        shell.open_file = [](HWND) { ++asked; return incoming; };
        shell.save_file = [](HWND, const std::wstring& name) { ++asked; offered = name; return outgoing; };
    };
    return true;
}
bool offers(const wchar_t* name) { return std::ranges::any_of(panes::all(), [&](const auto& one) { return one.name == name && one.type == UIA_ButtonControlTypeId && one.enabled; }); }
// Dois controles podem ter o mesmo nome, como o rádio e o botão Juntar.
bool confirm_button(const wchar_t* name) { return offers(name) && panes::press(name, panes::window(), UIA_ButtonControlTypeId); }
bool picked(const wchar_t* name) { return until([&] { return std::ranges::any_of(panes::all(), [&](const auto& one) { return one.name == name && one.type == UIA_RadioButtonControlTypeId && one.on.value_or(false) && one.focused; }); }); }
bool bring(const Belongings& from) {
    const auto bytes = pack(from, {true, true, true, true});
    if (!bytes) return false;
    incoming = folder->root / L"trazido.json";
    write_bytes(*incoming, *bytes);
    return click(offers(open_button) ? open_button : L"Escolher outro") && shown(L"trazido.json. Nada muda até você confirmar.");
}
// O programa grava o selo da pasta do motor pouco depois de abrir. Só depois disso a pasta fica parada para comparar.
bool settled() { return until([] { return !on_disk().engine.seal.empty(); }); }
std::optional<Belongings> reads(const fs::path& path) { auto why = Refused::none; return unpack_file(path, why); }
std::vector<Profiles::Place> placed() { return Profiles(file(Store::profiles)).places(); }
// Tudo ligado e tudo mudado, como em outro computador em uso.
Belongings other() {
    Settings s;
    s.shortcuts[0] = "F8";
    s.require_pause = s.startup = s.history = s.drafts = s.recovery = s.learning = s.statistics = true;
    s.review = Reviewing::model;
    s.engine.path = L"C:\\Outro\\motor";
    Look look;
    look.theme = Theme::dark;
    look.review = look.voice = true;
    auto phrases = Phrases::standard();
    phrases.add(L"pula linha", Say::line);
    return {s, look, phrases, std::vector<Profiles::Place>{{L"destination_tests", false, {Act::send, SendKey::enter}}, {L"keep.google.com", true, Act::copy}},
        std::make_shared<const Words>(*Words::of({{L"Kauê", {L"Cauê"}}, {L"GitHub", {L"git hub"}}}))};
}

// Antes de salvar, a página diz que o arquivo se lê e o que vai nele. O histórico só sai na página dele, depois de uma pergunta.
bool warning() {
    CHECK(begin({{"history", "true"}}));
    {
        Vault vault(home(), timed());
        vault.allow(keeping(true, false, false));
        CHECK(vault.add(entry(eve - 1, 500, L"jabuticaba de ontem")) && vault.add(entry(eve, 30, L"pitanga de hoje")));
    }
    write_bytes(file(Store::dictionary), R"({"version":1,"terms":[{"term":"Kauê","heard":["Cauê"]}]})");
    write_bytes(file(Store::profiles), R"({"version":2,"programs":{"notepad":"copy"},"sites":{"keep.google.com":"copy"}})" "\n");
    Opened app;
    CHECK(up() && settled());
    const auto before = disk();
    CHECK(panel(carrying) && panes::says(L"O arquivo não é cifrado. Quem o abrir lê os termos e os nomes de programas e sites.") && panes::says(L"Pastas dos motores e os números das estatísticas nunca vão no arquivo. O histórico tem saída própria, na página dele."));
    constexpr const wchar_t* items[]{L"Preferências", L"Comandos de voz", L"Destinos", L"Dicionário"};
    const auto on = [](const wchar_t* name) { return std::ranges::any_of(panes::all(), [&](const auto& one) { return one.name == name && one.on.value_or(false) && !one.help.empty(); }); };
    const auto turn = [&](const wchar_t* name) {
        const bool was = on(name);
        for (const auto& one : panes::all()) if (one.name == name && one.on && !one.help.empty()) {
            panes::ComPtr<IUIAutomationTogglePattern> knob;
            return SUCCEEDED(one.element->GetCurrentPatternAs(UIA_TogglePatternId, IID_PPV_ARGS(&knob))) && knob && SUCCEEDED(knob->Toggle()) && until([&] { return on(name) != was; });
        }
        return false;
    };
    for (const auto* name : items) CHECK(on(name));
    CHECK(panes::says(L"8 ações e suas frases") && panes::says(L"2 programas e sites") && panes::says(L"1 termo e variantes"));
    for (const auto* name : items) CHECK(turn(name));
    CHECK(shown(L"Escolha ao menos um item.") && !offers(save_button) && !asked);
    // A pessoa desiste na janela do Windows.
    CHECK(turn(items[3]) && offers(save_button) && !panes::says(L"Escolha ao menos um item.") && click(save_button) && until([] { return asked == 1; }) && until([] { return offers(save_button); }) && !panes::says(L"Salvo em"));
    CHECK(offered.starts_with(L"enuncy-") && offered.ends_with(L".json") && offered.size() == 17);
    outgoing = folder->root / L"só termos.json";
    CHECK(click(save_button) && shown(L"\\só termos.json, com 1 KB.") && fs::exists(*outgoing));
    const auto only = reads(*outgoing);
    CHECK(only && only->words && only->words->list().size() == 1 && !only->settings && !only->look && !only->phrases && !only->places);
    // Mudar a escolha tira o aviso, porque ele fala do arquivo de antes.
    CHECK(turn(items[0]) && turn(items[1]) && turn(items[2]) && until([] { return !panes::says(L"Salvo em"); }));
    outgoing = folder->root / L"tudo.json";
    CHECK(click(save_button) && shown(L"\\tudo.json, com 1 KB."));
    const auto all = reads(*outgoing);
    const auto written = read_bytes(*outgoing);
    CHECK(all && all->settings && all->look && all->phrases && all->places->size() == 2 && all->words);
    for (const auto* text : {"motor de", "perfil", "jabuticaba", "pitanga", "Enuncy F3"}) CHECK(written.find(text) == written.npos);
    // Por cima de um arquivo do próprio Enuncy, não.
    outgoing = file(Store::dictionary);
    CHECK(click(save_button) && shown(L"Nada foi salvo. Não deu para gravar neste lugar. Escolha outro.") && disk() == before);
    // Trocar de página limpa o que a última vez deixou.
    CHECK(panel(past) && panel(carrying) && !panes::says(L"Nada foi salvo"));

    // Da página, um botão leva à saída do histórico.
    CHECK(panel(carrying) && click(L"Ver Histórico") && shown(L"pitanga de hoje") && focused(L"Salvar como texto"));
    const int asks = asked;
    outgoing = folder->root / L"meu histórico.txt";
    CHECK(click(L"Salvar como texto") && shown(L"O arquivo fica legível para quem o abrir. O histórico cifrado continua aqui.") && focused(give_up) && asked == asks);
    CHECK(click(give_up) && until([] { return !panes::says(L"O arquivo fica legível"); }) && asked == asks && !fs::exists(*outgoing));
    CHECK(click(L"Salvar como texto") && focused(give_up) && click(L"Escolher onde salvar") && shown(L"\\meu histórico.txt") && offered == L"historico-enuncy.txt");
    const auto text = read_bytes(*outgoing);
    CHECK(text.starts_with("\xEF\xBB\xBFHistórico do Enuncy\r\n") && text.find("00:30, Bloco de Notas\r\npitanga de hoje\r\n") != text.npos && text.find("jabuticaba de ontem") > text.find("pitanga"));
    CHECK(disk() == before);
    // O que não se entende não vai, e a página diz qual é.
    write_bytes(file(Store::dictionary), "{");
    CHECK(panel(carrying) && shown(L"O arquivo daqui não foi entendido, então não vai.") && !on(items[3]) && on(items[0]));
    outgoing = folder->root / L"resto.json";
    CHECK(click(save_button) && shown(L"\\resto.json, com") && reads(*outgoing) && !reads(*outgoing)->words && read_bytes(file(Store::dictionary)) == "{");
    return app.close();
}

// Escolher, conferir, desistir, juntar e substituir, com um ditado aberto no meio.
bool use() {
    CHECK(begin());
    Outside outside;
    CHECK(outside.window && outside.focus(101));
    facing = outside.window;
    write_bytes(file(Store::dictionary), R"({"version":1,"terms":[{"term":"Tainá Lima","heard":["Caue"]}]})");
    Opened app;
    // Um ditado aberto antes da importação.
    CHECK(up() && settled() && learning::talk() && panel(carrying));
    const auto text = scene().text;
    const auto before = disk();
    CHECK(bring(other()) && picked(join) && disk() == before);
    CHECK(panes::says(L"Entram 2 termos.") && panes::says(L"Entra 1 frase.") && panes::says(L"Entram 2 destinos. O envio não é importado.") && panes::says(L"Não mudam.") && panes::says(L"Nunca são ligados por um arquivo: envio automático, revisor, comandos de voz"));
    CHECK(click(swap) && until([] { return panes::says(L"Seu termo sai. Entram 2."); }) && panes::says(L"Tema, teclas e pausa antes de confirmar mudam.") && offers(swap) && disk() == before);
    CHECK(click(give_up) && focused(open_button) && disk() == before);
    // Esc também desiste, sem fechar a janela.
    CHECK(bring(other()) && picked(join));
    PostMessageW(panes::window(), WM_KEYDOWN, VK_ESCAPE, 1);
    CHECK(focused(open_button) && panes::window() && disk() == before);

    // Os recusados, cada um com o motivo.
    const auto good = *pack(other(), {true, true, true, true});
    incoming = folder->root / L"ruim.json";
    for (const auto& [bytes, why] : {std::pair{R"({"enuncy":"transfer","version":2})"s, L"Ele foi feito por uma versão mais nova do Enuncy. Nada mudou aqui."}, {good.substr(0, good.size() / 2), L"Ele está incompleto, foi alterado ou não é do Enuncy. Nada mudou aqui."},
             {good + std::string(transfer_limit, ' '), L"Ele passa de 5 MB, o limite de um arquivo do Enuncy. Nada mudou aqui."}}) {
        write_bytes(*incoming, bytes);
        CHECK(click(offers(open_button) ? open_button : L"Escolher outro") && shown(why) && panes::says(L"Arquivo recusado") && focused(L"Escolher outro") && disk() == before);
    }
    fs::remove(*incoming);
    CHECK(click(L"Escolher outro") && shown(L"Não deu para ler este arquivo. Nada mudou aqui."));

    // Algo muda à mão depois da prévia. Nada entra, e a lista nova pede outra confirmação.
    CHECK(bring(other()) && picked(join));
    write_bytes(file(Store::dictionary), R"({"version":1,"terms":[{"term":"Tainá Lima"},{"term":"GitHub","heard":["guitar hub"]}]})");
    const auto changed = disk();
    CHECK(confirm_button(join) && shown(L"Algo mudou aqui. Confira a lista de novo") && until([] { return panes::says(L"Entra 1 termo. 1 termo seu ganha variantes."); }) && disk() == changed);
    // Outro programa segura um dos arquivos. Volta tudo, no disco e na memória.
    CHECK(until([] { return offers(join); }));
    write_bytes(file(Store::profiles), "{\"version\":2,\"programs\":{},\"sites\":{}}\n");
    const auto still = disk();
    {
        const auto held = CreateFileW(file(Store::dictionary).c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, 0, nullptr);
        const bool said = confirm_button(join) && shown(L"O disco recusou a gravação, e tudo voltou a ser como antes.") && panes::says(L"Nada foi importado");
        CloseHandle(held);
        CHECK(said && disk() == still);
    }
    // Juntar vale na próxima fala. O texto que já estava aberto não muda.
    CHECK(bring(other()) && picked(join) && confirm_button(join) && shown(L"1 termo entrou, 1 termo ganhou variantes, 1 frase mudou e 2 destinos entraram. Comandos de voz, envio automático"));
    CHECK(focused(L"Certo") && click(L"Certo") && focused(open_button));
    CHECK(learning::dictionary().size() == 3 && placed() == (std::vector<Profiles::Place>{{L"destination_tests", false, Act::insert}, {L"keep.google.com", true, Act::copy}}) && scene().text == text);
    CHECK(!fs::exists(file(Store::transfer)) && on_disk().shortcuts[0] == "Ctrl+Mouse4");
    CHECK(confirmed() && learning::talk(L"Falei com o Kauê sobre o GitHub. A Raissa ligou."));
    press(cancel);
    CHECK(resting());

    // Substituir muda também teclas e tema, sem reiniciar.
    write_bytes(file(Store::dictionary), R"({"version":1,"terms":[{"term":"Sai daqui"}]})");
    CHECK(bring(other()) && picked(join) && click(swap) && until([] { return offers(swap); }) && confirm_button(swap) && shown(L"Os itens do arquivo ficaram no lugar dos seus."));
    const auto now = on_disk();
    CHECK(now.shortcuts[0] == "F8" && now.require_pause && LookFile(file(Store::look)).current().theme == Theme::dark && until([] { std::lock_guard lock(text_mutex); return std::ranges::any_of(chords, [](const auto& one) { return one.second == Combo{0, VK_F8}; }); }));
    CHECK(learning::dictionary() == other().words->list() && panel(sounds) && until([] { return panes::says(L"F8"); }) && panel(lexicon) && !panes::says(L"Sai daqui"));
    return app.close();
}

// Com tudo ligado no arquivo, nada liga aqui, nem no disco, nem na página, nem no que o programa faz depois.
bool safe() {
    for (const bool replace : {false, true}) {
        fs::remove_all(home());
        fs::create_directories(home());
        CHECK(begin());
        Outside outside;
        CHECK(outside.window && outside.focus(101));
        facing = outside.window;
        Opened app;
        CHECK(up() && panel(carrying) && bring(other()) && picked(join));
        if (replace) CHECK(click(swap) && until([] { return offers(swap); }));
        CHECK(confirm_button(replace ? swap : join) && shown(L"Comandos de voz, envio automático, revisor, histórico, rascunhos, recuperação, aprendizado, estatísticas e início com o Windows continuam desligados até você ligar."));
        const auto now = on_disk();
        const auto look = LookFile(file(Store::look)).current();
        CHECK(now.review == Reviewing::direct && !now.history && !now.drafts && !now.recovery && !now.learning && !now.statistics && !now.startup && !look.review && !look.voice && folder->registered().empty());
        CHECK(fs::path(now.engine.path) == folder->root / L"motor" && placed()[0].wish.act == Act::insert);
        CHECK(panel(general_page) && !panes::on(starting_up) && panel(voicing) && !panes::on(voicing + L", Experimental"s) && panel(privately));
        for (const auto* name : keys) CHECK(!panes::on(name));
        // Uma sessão inteira depois: nada fica no disco, e confirmar insere sem enviar.
        CHECK(learning::talk(L"Falei com o Kauê sobre o GitHub. A Raissa ligou.") && scene().aim.wanted.act == Act::insert);
        letters(L" jabuticaba");
        CHECK(until([] { return scene().text.ends_with(L"jabuticaba"); }));
        Sleep(1300);
        CHECK(confirmed() && kept_kinds().empty() && !legible(L"jabuticaba") && !created(review_exe) && app.close() && kept_kinds().empty());
    }
    return true;
}
} // namespace carrying_over
