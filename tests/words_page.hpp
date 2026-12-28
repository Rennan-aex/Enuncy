// Página Dicionário de F9, com o arquivo, o ditado e a página Privacidade. Incluído por lists.cpp, que já tem put, value, there, key, letters, drawn e panel.

constexpr auto spelling = L"Grafia certa", variant = L"Nova variante", scope = L"Vale em", hunt = L"Buscar no dicionário", new_word = L"Adicionar termo";
std::vector<Term> terms() {
    // Uma leitura no meio de uma gravação pode falhar.
    for (int tries = 0;; ++tries) {
        const WordFile now(file(Store::dictionary));
        if (now.current()) return now.current()->list();
        if (tries == 50) return {{.spelling = L"ilegível"}};
        Sleep(5);
    }
}
// O Windows recusa trocar um arquivo aberto, mesmo que só para leitura. O teste espera pelo tamanho, que se consulta sem abrir, e só então lê.
bool holds(const std::vector<Term>& wanted) {
    const auto size = encode_words(*Words::of(wanted))->size();
    if (until([&] { std::error_code error; return fs::file_size(file(Store::dictionary), error) == size && !error && terms() == wanted; })) return true;
    std::fprintf(stderr, "no dicionário: %s\n", read_bytes(file(Store::dictionary)).c_str());
    return false;
}
// O nome da linha tem as variantes e o uso, que mudam.
std::wstring row(const std::wstring& term) {
    for (const auto& seen : panes::all()) if (seen.name.starts_with(term + L". ") && seen.reachable) return seen.name;
    return {};
}
bool listed(const std::wstring& term) { return until([&] { return !row(term).empty(); }); }
bool unlisted(const std::wstring& term) { return until([&] { return row(term).empty(); }); }
// Verdadeiro se o termo está aberto.
bool is_open(const std::wstring& term) { return until([&] { return there(spelling) && value(spelling) == term; }); }
bool open_term(const std::wstring& term) { const auto name = row(term); return !name.empty() && panes::press(name) && is_open(term); }
bool enter(std::wstring_view name, const wchar_t* text) { if (!reach(name) || !put(name, text)) return false; key(VK_RETURN); return drawn(); }
std::vector<std::wstring> rows() {
    std::vector<std::wstring> list;
    for (const auto& seen : panes::all()) if (seen.reachable && (seen.name.ends_with(L" usos") || seen.name.ends_with(L" uso") || seen.name.ends_with(L". Pausado"))) list.push_back(seen.name.substr(0, seen.name.find(L". ")));
    return list;
}
bool shown(const std::vector<std::wstring>& wanted) { return until([&] { return rows() == wanted; }); }

bool words_page() {
    CHECK(ready());
    const auto path = file(Store::dictionary);
    Opened app;
    CHECK(up() && panel(lexicon) && panes::says(L"Nenhum termo ainda") && !there(hunt) && !there(L"Limpar tudo") && !fs::exists(path));

    // Criar, com teclado. A grafia vazia é recusada, e Esc desiste sem gravar.
    CHECK(panes::press(new_word) && focused(spelling));
    key(VK_RETURN);
    CHECK(until([] { return panes::says(L"Escreva a grafia certa."); }) && !fs::exists(path));
    key(VK_ESCAPE);
    CHECK(until([] { return !there(spelling) && panes::says(L"Nenhum termo ainda"); }) && panes::window() && focused(new_word));
    CHECK(panes::press(new_word) && focused(spelling));
    letters(L"  Kauê  ");
    key(VK_RETURN);
    CHECK(holds({{L"Kauê"}}) && listed(L"Kauê") && is_open(L"Kauê") && focused(variant));
    letters(L"Cauê");
    key(VK_RETURN);
    CHECK(holds({{L"Kauê", {L"Cauê"}}}) && until([] { return there(L"Remover a variante Cauê"); }) && focused(variant) && value(variant).empty());
    // Cada recusa diz por quê, deixa o que a pessoa escreveu no campo e não grava.
    const auto kept = read_bytes(path);
    const std::pair<const wchar_t*, const wchar_t*> refused[]{{L"CAUÊ", L"“CAUÊ” já é deste termo."}, {L"kauê", L"“kauê” já é deste termo."}, {L"nova linha", L"Esta é uma frase de comando de voz. Escolha outra grafia."}, {L"diz “isso”", L"Aspas não cabem em um termo."}};
    for (const auto& [text, why] : refused) CHECK(enter(variant, text) && until([&] { return panes::says(why); }) && value(variant) == text && read_bytes(path) == kept);
    CHECK(!put(variant, std::wstring(65, L'a').c_str()) && put(variant, L""));
    CHECK(panes::press(new_word) && focused(spelling));
    for (const auto& [text, why] : {std::pair{L"KAUÊ", L"Este termo já está no dicionário."}, {L"cauê", L"“cauê” já é de Kauê."}, {L"Literalmente", L"Esta é uma frase de comando de voz. Escolha outra grafia."}})
        CHECK(enter(spelling, text) && until([&] { return panes::says(why); }) && value(spelling) == text && read_bytes(path) == kept);
    CHECK(enter(spelling, L"Raíssa") && holds({{L"Kauê", {L"Cauê"}}, {L"Raíssa"}}) && is_open(L"Raíssa"));

    // Editar. A grafia vale com Enter e ao sair do campo, e Esc devolve a que estava.
    CHECK(enter(spelling, L"Raissa") && holds({{L"Kauê", {L"Cauê"}}, {L"Raissa"}}) && is_open(L"Raissa") && focused(spelling));
    CHECK(put(spelling, L"Raí") && drawn());
    key(VK_ESCAPE);
    CHECK(is_open(L"Raissa") && terms()[1].spelling == L"Raissa");
    CHECK(put(spelling, L"Raíssa") && reach(variant) && holds({{L"Kauê", {L"Cauê"}}, {L"Raíssa"}}));
    // Sair pela linha de outro termo também guarda, e abre o outro.
    CHECK(reach(spelling) && put(spelling, L"Haíssa") && open_term(L"Kauê") && holds({{L"Kauê", {L"Cauê"}}, {L"Haíssa"}}));
    // Uma grafia recusada fica no campo com o motivo, e sair dali não a grava.
    CHECK(enter(spelling, L"Haíssa") && until([] { return panes::says(L"Este termo já está no dicionário."); }) && value(spelling) == L"Haíssa");
    key(VK_ESCAPE);
    CHECK(is_open(L"Kauê"));
    // Fechar a janela com a grafia escrita guarda.
    CHECK(reach(spelling) && put(spelling, L"Kauã") && drawn());
    PostMessageW(panes::window(), WM_CLOSE, 0, 0);
    CHECK(until([] { return !panes::window(); }) && holds({{L"Kauã", {L"Cauê"}}, {L"Haíssa"}}) && panel(lexicon) && !there(spelling));

    // Pausar risca o termo. Com ele pausado, outro pode usar a mesma palavra, e então ele não volta.
    CHECK(open_term(L"Kauã") && panes::press(L"Pausar") && holds({{L"Kauã", {L"Cauê"}, {}, true}, {L"Haíssa"}}) && until([] { return row(L"Kauã").ends_with(L"Pausado"); }));
    CHECK(open_term(L"Haíssa") && enter(variant, L"Cauê") && holds({{L"Kauã", {L"Cauê"}, {}, true}, {L"Haíssa", {L"Cauê"}}}) && open_term(L"Kauã"));
    CHECK(panes::press(L"Voltar a usar") && until([] { return panes::says(L"Uma palavra deste termo já é de Haíssa."); }) && terms()[0].paused);
    // Remover uma variante, com volta ao mesmo lugar.
    CHECK(open_term(L"Haíssa") && enter(variant, L"Raissa") && holds({{L"Kauã", {L"Cauê"}, {}, true}, {L"Haíssa", {L"Cauê", L"Raissa"}}}));
    CHECK(panes::press(L"Remover a variante Cauê") && holds({{L"Kauã", {L"Cauê"}, {}, true}, {L"Haíssa", {L"Raissa"}}}) && until([] { return there(L"“Cauê” removida"); }) && focused(variant));
    CHECK(panes::press(undo) && holds({{L"Kauã", {L"Cauê"}, {}, true}, {L"Haíssa", {L"Cauê", L"Raissa"}}}) && until([] { return there(L"Remover a variante Cauê"); }));
    // Remover o termo, com volta ao mesmo lugar.
    const auto two = terms();
    CHECK(open_term(L"Kauã") && panes::press(L"Remover") && holds({two[1]}) && until([] { return there(L"Kauã saiu do dicionário") && !there(spelling); }) && focused(hunt));
    CHECK(panes::press(undo) && holds(two) && listed(L"Kauã"));

    // Limpar tudo. O que entra depois não se perde ao desfazer.
    CHECK(panes::press(L"Limpar tudo") && holds({}) && until([] { return there(L"Dicionário limpo") && panes::says(L"Nenhum termo ainda"); }));
    CHECK(panes::press(new_word) && enter(spelling, L"Qwen") && holds({{L"Qwen"}}));
    CHECK(panes::press(undo) && holds({two[0], two[1], {L"Qwen"}}));

    // Uma frase de comando não pode ser um termo daqui.
    CHECK(panel(voicing) && add(L"Nova linha", L"qwen") && until([] { return panes::says(L"Esta palavra está no dicionário."); }) && !fs::exists(file(Store::phrases)));
    // Apagar tudo, em Privacidade, leva o dicionário.
    CHECK(panel(privately) && panes::press(L"Apagar tudo") && until([] { return panes::says(L"o dicionário inteiro, com 3 termos"); }) && holds({two[0], two[1], {L"Qwen"}}));
    return app.close();
}

// A busca, a ordem, os programas e o limite, com o arquivo cheio.
bool words_page_list() {
    CHECK(ready());
    const auto path = file(Store::dictionary);
    WordFile hand(path);
    const std::vector<Term> three{{L"Thayná", {L"Tainá"}, {}, false, 2}, {L"Ágata", {L"agata"}, L"Code", false, 30}, {L"Enuncy", {L"enunci", L"anúncio"}, {}, false, 9}, {L"GitHub", {}, {}, true, 9}};
    CHECK(hand.change([&](Words& now) { now = *Words::of(three); return true; }));
    const auto first = read_bytes(path);
    {
        Opened app;
        CHECK(up() && panel(lexicon) && shown({L"Ágata", L"Enuncy", L"GitHub", L"Thayná"}));
        CHECK(put(L"Ordem", L"De A a Z") && shown({L"Ágata", L"Enuncy", L"GitHub", L"Thayná"}) && put(L"Ordem", L"Mais usados"));
        // Sem acento e sem maiúscula, na grafia e nas variantes.
        CHECK(put(hunt, L"TAINA") && shown({L"Thayná"}) && put(hunt, L"agata") && shown({L"Ágata"}) && put(hunt, L"un") && shown({L"Enuncy"}));
        CHECK(put(hunt, L"xilofone") && until([] { return panes::says(L"Nada com “xilofone”"); }) && panes::press(L"Limpar a busca") && shown({L"Ágata", L"Enuncy", L"GitHub", L"Thayná"}) && focused(hunt));
        // O termo aberto continua à vista com uma grafia que a busca não acha. Procurar de novo o fecha.
        CHECK(put(hunt, L"enun") && shown({L"Enuncy"}) && open_term(L"Enuncy") && enter(spelling, L"Marca") && shown({L"Marca"}) && is_open(L"Marca"));
        CHECK(put(hunt, L"thay") && shown({L"Thayná"}) && !there(spelling) && put(hunt, L"") && open_term(L"Marca") && enter(spelling, L"Enuncy") && has(Store::dictionary, first));
        // Esc fecha o termo, depois limpa a busca, e só então fecha a janela.
        CHECK(put(hunt, L"enun") && shown({L"Enuncy"}) && open_term(L"Enuncy"));
        key(VK_ESCAPE);
        CHECK(until([] { return !there(spelling); }) && value(hunt) == L"enun");
        key(VK_ESCAPE);
        CHECK(until([] { return value(hunt).empty(); }) && panes::window());
        // Um programa só, entre os que já aparecem no dicionário.
        CHECK(open_term(L"Enuncy"));
        CHECK(value(scope) == L"Todos os programas");
        CHECK(put(scope, L"Code"));
        auto coded = three;
        coded[2].program = L"Code";
        CHECK(holds(coded) && until([] { return value(scope) == L"Code"; }));
        CHECK(put(scope, L"Todos os programas") && has(Store::dictionary, first));
        // Só olhar não muda um byte.
        CHECK(panel(destinies) && panel(lexicon) && app.close() && read_bytes(path) == first);
    }
    // Cheio.
    std::vector<Term> many;
    for (std::size_t i = 0; i < term_limit; ++i) many.push_back({L"Nome " + std::to_wstring(i)});
    CHECK(hand.reload() && hand.change([&](Words& now) { now = *Words::of(many); return true; }));
    Opened app;
    CHECK(up() && panel(lexicon) && until([] { return rows().size() == 100; }) && panes::says(L"Mostrando 100 de 5.000 termos.") && panes::says(L"5.000 de 5.000 termos. Remova algum para adicionar outro.") && !panes::enabled(new_word));
    CHECK(panes::press(L"Mostrar mais") && until([] { return rows().size() == 200; }) && put(hunt, L"nome 4999") && shown({L"Nome 4999"}));
    CHECK(open_term(L"Nome 4999") && panes::press(L"Remover") && holds({many.begin(), many.end() - 1}) && until([] { return panes::enabled(new_word); }));
    CHECK(panes::press(undo) && holds(many) && until([] { return !panes::enabled(new_word); }));
    return app.close();
}

// O que a pessoa escreve no arquivo, um arquivo que não se entende, o disco que recusa e o ditado.
bool words_page_file() {
    CHECK(ready());
    const auto path = file(Store::dictionary);
    const std::string mine = "{\"version\":1, \"terms\":[ {\"term\":\"Ibirapuera\"} ,\r\n{\"heard\":[\"ação\"],\"term\":\"Enuncy\"}]}";
    write_bytes(path, mine);
    {
        Opened app;
        CHECK(up() && panel(lexicon) && listed(L"Enuncy") && read_bytes(path) == mine);
        // A troca sai marcada, e o uso só vai para o arquivo depois do ditado.
        CHECK(dictate() && read_bytes(path) == mine);
        press(pause);
        CHECK(paused() && until([] { return scene().editable && scene().text.starts_with(L"Enuncy 16000"); }) && read_bytes(path) == mine);
        // Enquanto o ditado está aberto, a pessoa escreve no arquivo. O uso não apaga o que ela escreveu.
        write_bytes(path, R"({"version":1,"terms":[{"term":"Ibirapuera"},{"term":"Enuncy","heard":["ação"]},{"term":"De fora"}]})");
        press(cancel);
        CHECK(resting() && holds({{L"Ibirapuera"}, {L"Enuncy", {L"ação"}, {}, false, 1}, {L"De fora"}}) && listed(L"De fora") && until([] { return row(L"Enuncy").ends_with(L"1 uso"); }));
        // Uma mudança na página também não.
        write_bytes(path, R"({"version":1,"terms":[{"term":"Ibirapuera"},{"term":"Enuncy","heard":["ação"],"uses":1},{"term":"Outro de fora"}]})");
        CHECK(open_term(L"Enuncy") && panes::press(L"Pausar") && holds({{L"Ibirapuera"}, {L"Enuncy", {L"ação"}, {}, true, 1}, {L"Outro de fora"}}) && listed(L"Outro de fora"));
        // Pausado, ele não troca.
        CHECK(speaks() && terms()[1].uses == 1);
        // Um termo que saiu do arquivo com ele aberto não volta.
        write_bytes(path, R"({"version":1,"terms":[{"term":"Só este"}]})");
        CHECK(panes::press(L"Voltar a usar") && listed(L"Só este") && unlisted(L"Enuncy") && until([] { return !there(spelling); }) && terms() == std::vector<Term>{{L"Só este"}});
        // Estragado com a página aberta, ele não é alterado, por nenhum caminho.
        write_bytes(path, "{metade");
        CHECK(open_term(L"Só este") && panes::press(L"Remover") && until([] { return panes::says(locked_note + L"dictionary.json"s) && panes::says(L"Dicionário indisponível"); }) && read_bytes(path) == "{metade");
        for (const auto one : {PanelAct::add_word, PanelAct::create_word, PanelAct::pause_word, PanelAct::remove_word, PanelAct::clear_words, PanelAct::undo_change, PanelAct::save_again, PanelAct::wipe_all}) act(one);
        CHECK(speaks() && drawn() && panes::press(again) && drawn() && panes::says(locked_note) && app.close() && read_bytes(path) == "{metade");
    }
    write_bytes(path, mine);
    Opened app;
    CHECK(up() && panel(lexicon) && open_term(L"Enuncy"));
    // O disco recusa: vale até fechar, e tentar de novo grava.
    const auto held = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, 0, nullptr);
    CHECK(held != INVALID_HANDLE_VALUE && enter(variant, L"enunci") && until([] { return panes::says(unsaved) && there(L"Remover a variante enunci"); }) && read_bytes(path) == mine);
    CloseHandle(held);
    CHECK(panes::press(retry) && holds({{L"Ibirapuera"}, {L"Enuncy", {L"ação", L"enunci"}}}) && until([] { return !panes::says(unsaved); }));
    // Apagar tudo, em Privacidade, limpa o dicionário.
    CHECK(panel(privately) && panes::press(L"Apagar tudo") && until([] { return panes::says(L"o dicionário inteiro, com 2 termos"); }));
    // O botão da pergunta tem o mesmo nome do que a abriu, e vem depois.
    panes::ComPtr<IUIAutomationInvokePattern> sure;
    for (const auto& seen : panes::all()) if (seen.name == L"Apagar tudo" && seen.enabled) seen.element->GetCurrentPatternAs(UIA_InvokePatternId, IID_PPV_ARGS(&sure));
    CHECK(sure && SUCCEEDED(sure->Invoke()) && holds({}) && until([] { return !panes::says(L"Não há como desfazer"); }));
    CHECK( panel(lexicon) && until([] { return panes::says(L"Nenhum termo ainda"); }));
    return app.close();
}
