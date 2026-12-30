// O programa inteiro com o que a pessoa ligou, para privacy.cpp. O destino é a janela de outro processo.
constexpr auto general_page = L"Geral";
bool ready(const std::map<std::string, std::string>& chosen = {}) {
    auto fields = chosen;
    fields["engine"] = json(folder->root / L"motor");
    write_bytes(file(Store::settings), third(fields));
    adjust = [](Shell& shell) { shell.vault.clock = [] { return Moment{today, 600}; }; };
    return true;
}
bool up() { return until([] { return shows(L"| Turbo |"); }) && resting(); }
void ask_for(Command command, Id id) { PostMessageW(::tray, WM_APP + 3, static_cast<WPARAM>(command) | static_cast<WPARAM>(id) << 8, scene().generation); }
void letters(std::wstring_view text) { for (const auto c : text) PostMessageW(::editor, WM_CHAR, c, 1); }
bool waiting_text() { return until([] { return scene().editable && scene().mood == Mood::paused && scene().aim.checked; }); }
// Dita, pausa e completa à mão, para o texto ser reconhecível.
bool say(const wchar_t* extra, unsigned action = start) {
    if (!dictate(action)) return false;
    press(pause);
    if (!paused() || !waiting_text()) return false;
    letters(extra);
    return until([&] { return scene().text.find(extra) != std::wstring::npos; });
}
bool confirmed() {
    for (int i = 0; i < 5; ++i) press(confirm);
    if (until([] { return scene().note && scene().rest; }) && resting()) return true;
    const auto now = scene();
    std::fprintf(stderr, "não confirmou: situação %d, %s, %s, à vista: %s\n", static_cast<int>(now.mood), narrow(now.hint).c_str(), now.card ? narrow(now.card->title).c_str() : "sem cartão", narrow(now.text).c_str());
    return false;
}
std::set<Store> kept_kinds() {
    std::set<Store> all;
    for (const auto& [name, bytes] : disk()) if (const auto id = recognize(name); id && *id >= Store::history && *id <= Store::statistics) all.insert(*id);
    return all;
}

namespace learning { bool fix(std::wstring_view said, std::wstring_view fixed); }
// Tudo desligado, uma sessão inteira não grava conteúdo.
bool untouched() {
    CHECK(ready());
    Outside outside;
    CHECK(outside.window && outside.focus(101));
    facing = outside.window;
    const auto before = disk();
    Opened app;
    CHECK(up() && say(L" jabuticaba") && confirmed());
    CHECK(outside.text(101).find(L"jabuticaba") != std::wstring::npos || !scene().note->title.empty());
    CHECK(say(L" pitanga"));
    ask_for(Command::add, 0);
    CHECK(until([] { return scene().drafts.size() == 2; }));
    letters(L"carambola");
    CHECK(until([] { return scene().text == L"carambola"; }));
    // Mais que o intervalo entre duas gravações.
    Sleep(1500);
    CHECK(kept_kinds().empty() && !legible(L"jabuticaba") && !legible(L"pitanga") && !legible(L"carambola"));
    CHECK(app.close());
    for (const auto& [name, bytes] : disk()) CHECK(before.contains(name) || name == L"editor.json" || name == L"settings.json");
    CHECK(kept_kinds().empty() && !fs::exists(home() / L"prazos") && !legible(L"jabuticaba"));
    return true;
}

// As estatísticas alternam, ligadas e desligadas com cada uma das outras chaves. As dezesseis combinações gravam só o que está ligado, durante o uso e depois de sair.
bool each() {
    Outside outside;
    CHECK(outside.window);
    for (int mix = 0; mix < 16; ++mix) {
        const bool history = mix & 1, drafts = mix & 2, recovery = mix & 4, learning = mix & 8, numbers = std::popcount(static_cast<unsigned>(mix)) & 1;
        fs::remove_all(home());
        fs::create_directories(home());
        std::map<std::string, std::string> chosen;
        if (history) chosen["history"] = "true";
        if (drafts) chosen["drafts"] = "true";
        if (recovery) chosen["recovery"] = "true";
        if (learning) chosen["learning"] = "true";
        if (numbers) chosen["statistics"] = "true";
        CHECK(ready(chosen) && outside.focus(101));
        facing = outside.window;
        Opened app;
        CHECK(up() && say(L" jabuticaba"));
        // Uma dúvida, que só pode ir para a contagem.
        CHECK(learning::fix(L"ação", L"nação") && confirmed());
        CHECK(!learning || until([] { return stowed(Keep::learning).size() == 1; }));
        CHECK(!history || until([] { return filed().size() == 1; }));
        CHECK(!numbers || until([] { return fs::exists(file(Store::statistics)); }));
        // Um posto de lado, e outro em curso.
        CHECK(say(L" pitanga"));
        ask_for(Command::add, 0);
        CHECK(until([] { return scene().drafts.size() == 2; }));
        letters(L"carambola");
        CHECK(until([] { return scene().text == L"carambola"; }));
        const auto has = [](Keep kind, const wchar_t* text) { const auto list = stowed(kind); return std::ranges::count_if(list, [&](const auto& t) { return t.find(text) != t.npos; }) == 1; };
        CHECK(!recovery || until([&] { return has(Keep::recovery, L"carambola") && has(Keep::recovery, L"pitanga") == !drafts; }));
        CHECK(!drafts || until([&] { return has(Keep::drafts, L"pitanga") && !has(Keep::drafts, L"carambola"); }));
        Sleep(300);
        std::set<Store> wanted;
        if (history) wanted.insert(Store::history);
        if (drafts) wanted.insert(Store::drafts);
        if (recovery) wanted.insert(Store::recovery);
        if (learning) wanted.insert(Store::lessons);
        if (numbers) wanted.insert(Store::statistics);
        CHECK(kept_kinds() == wanted);
        CHECK(app.close());
        // Sair guarda os dois rascunhos, e a recuperação termina com o programa.
        wanted.erase(Store::recovery);
        CHECK(kept_kinds() == wanted && (!drafts || (has(Keep::drafts, L"pitanga") && has(Keep::drafts, L"carambola"))));
        for (const auto* text : {L"jabuticaba", L"pitanga", L"carambola", L"destination_tests", L"nação"}) CHECK(!legible(text));
        if (history) {
            Vault vault(home(), timed());
            const auto list = vault.list();
            CHECK(list.size() == 1 && list[0].text.ends_with(L" jabuticaba") && list[0].program == L"destination_tests" && list[0].day == today && list[0].minute == 600);
        }
    }
    return true;
}

// Um ditado cujo campo é de senha nunca vai para o disco, nem o que virou senha no meio.
bool secrets() {
    CHECK(ready({{"history", "true"}, {"drafts", "true"}, {"recovery", "true"}}));
    Outside outside;
    CHECK(outside.window && outside.focus(103));
    facing = outside.window;
    Opened app;
    CHECK(up() && say(L" segredo") && until([] { return scene().aim.barrier == Barrier::secret; }));
    Sleep(1300);
    CHECK(kept_kinds().empty());
    CHECK(confirmed() && scene().note->title.find(L"opiado") != std::wstring::npos);
    // Posto de lado, também não.
    CHECK(say(L" outro segredo"));
    ask_for(Command::add, 0);
    CHECK(until([] { return scene().drafts.size() == 2; }));
    Sleep(1300);
    CHECK(kept_kinds().empty() && app.close() && kept_kinds().empty());

    // Começou em um campo comum e já estava guardado. Ao passar para o de senha, sai do disco e não volta.
    CHECK(outside.focus(101));
    Opened later;
    CHECK(up() && say(L" comum") && until([] { return stowed(Keep::recovery).size() == 1; }));
    CHECK(outside.focus(103) && until([] { return kept_kinds().empty(); }));
    CHECK(outside.focus(101) && until([] { return scene().aim.barrier != Barrier::secret; }));
    letters(L" e mais");
    CHECK(until([] { return scene().text.find(L"comum e mais") != std::wstring::npos; }));
    Sleep(1300);
    CHECK(kept_kinds().empty() && confirmed());
    Sleep(300);
    CHECK(kept_kinds().empty() && later.close() && kept_kinds().empty());
    // Uma janela que não diz se o campo é de senha. Na dúvida, nada vai para o disco.
    facing = reinterpret_cast<HWND>(42);
    Opened third_one;
    CHECK(up() && say(L" sem saber"));
    Sleep(1300);
    CHECK(kept_kinds().empty() && confirmed());
    Sleep(500);
    CHECK(kept_kinds().empty() && third_one.close() && kept_kinds().empty());
    return true;
}

// Uma queda é o disco como estava naquele instante, sem a saída do programa.
bool crashed() {
    CHECK(ready({{"history", "true"}, {"drafts", "true"}, {"recovery", "true"}}));
    Outside outside;
    CHECK(outside.window && outside.focus(101));
    facing = outside.window;
    std::map<std::wstring, std::string> fallen;
    std::wstring first, second;
    {
        Opened app;
        CHECK(up() && say(L" pitanga"));
        first = scene().text;
        CHECK(until([&] { return stowed(Keep::recovery) == Texts{first}; }));
        // Ao passar da recuperação para os rascunhos, o texto está em um dos dois a cada passo no disco.
        static std::wstring moving;
        static std::atomic<int> steps, lost;
        moving = first, steps = 0, lost = 0;
        passing = [](const char*) { ++steps; lost += stowed(Keep::recovery) != Texts{moving} && stowed(Keep::drafts) != Texts{moving}; };
        ask_for(Command::add, 0);
        CHECK(until([] { return stowed(Keep::drafts) == Texts{moving} && stowed(Keep::recovery).empty(); }));
        passing = nullptr;
        CHECK(steps && !lost);
        CHECK(until([] { return scene().drafts.size() == 2; }) && say(L" carambola", pause));
        second = scene().text;
        CHECK(until([&] { return stowed(Keep::recovery) == Texts{second} && stowed(Keep::drafts) == Texts{first}; }));
        fallen = disk();
        CHECK(app.close());
    }
    const auto written = outside.text(101);
    copied.clear();
    for (const bool only_recovery : {false, true}) {
        restore(fallen);
        if (only_recovery) CHECK(ready({{"recovery", "true"}}));
        Opened app;
        CHECK(up());
        // Nada aparece, abre o microfone, confirma ou escreve sozinho.
        Sleep(300);
        CHECK(scene().rest && !scene().closed && device.closed() && copied.empty() && outside.text(101) == written && filed().empty());
        CHECK(look_at_menu().has(only_recovery ? L"Abrir rascunhos (1)" : L"Abrir rascunhos (2)"));
        CHECK(choose(L'u') && until([] { return !scene().rest && scene().editable; }));
        CHECK(only_recovery ? scene().text == second : until([] { return scene().drafts.size() == 2; }));
        // O texto volta inteiro, sem o destino antigo: vale a janela em que a pessoa está.
        CHECK(until([] { return scene().aim.name == L"destination_tests" && scene().aim.checked; }));
        if (!only_recovery) {
            const auto other = scene().text == first ? second : first;
            const auto at = scene().draft ? 0 : 1;
            ask_for(Command::open, scene().drafts[at].id);
            CHECK(until([&] { return scene().text == other; }));
        }
        CHECK(outside.text(101) == written);
        // Sem abrir de novo, o que voltou de uma queda não se perde ao sair.
        CHECK(app.close());
        CHECK(only_recovery ? !on_paper(Store::recovery) : stowed(Keep::drafts).size() == 2 && !on_paper(Store::recovery));
    }
    // Recuperado e nunca aberto: sair do programa não o apaga.
    restore(fallen);
    CHECK(ready({{"recovery", "true"}}));
    for (int i = 0; i < 2; ++i) {
        Opened app;
        CHECK(up() && app.close() && stowed(Keep::recovery) == Texts{second});
    }
    // Descartado, sai do disco.
    Opened app;
    CHECK(up() && choose(L'u') && until([] { return !scene().rest; }));
    press(cancel);
    CHECK(until([] { return !on_paper(Store::recovery); }) && app.close());
    return true;
}

// ---------- as páginas ----------

constexpr auto ask_field = L"Buscar no histórico";
constexpr const wchar_t* keys[]{L"Guardar histórico", L"Guardar rascunhos", L"Guardar recuperação"};
bool drawn() { DWORD_PTR reply = 0; return caught_up() && SendMessageTimeoutW(panes::window(), WM_NULL, 0, 0, SMTO_NORMAL, 10000, &reply); }
bool there(std::wstring_view name) { return panes::find(name).has_value(); }
bool gone(std::wstring_view name) { return until([&] { return !there(name); }); }
bool shown(std::wstring_view part) {
    if (until([&] { return panes::says(part); })) return true;
    for (const auto& one : panes::all()) std::printf("  %ls\n", one.name.c_str());
    return false;
}
// Como com o teclado ou o mouse, que levam o foco junto.
bool click(std::wstring_view name) {
    const auto one = panes::find(name);
    return one && SUCCEEDED(one->element->SetFocus()) && panes::press(name);
}
bool focused(std::wstring_view name) { return until([&] { const auto one = panes::find(name); return one && one->focused; }); }
std::wstring value(std::wstring_view name) {
    panes::ComPtr<IUIAutomationValuePattern> made;
    BSTR text = nullptr;
    const auto one = panes::find(name);
    if (one && SUCCEEDED(one->element->GetCurrentPatternAs(UIA_ValuePatternId, IID_PPV_ARGS(&made))) && made) made->get_CurrentValue(&text);
    std::wstring got(text ? text : L"");
    SysFreeString(text);
    return got;
}
bool put(std::wstring_view name, const wchar_t* text) {
    panes::ComPtr<IUIAutomationValuePattern> made;
    const auto one = panes::find(name);
    const auto wide = SysAllocString(text);
    const bool ok = one && SUCCEEDED(one->element->GetCurrentPatternAs(UIA_ValuePatternId, IID_PPV_ARGS(&made))) && made && SUCCEEDED(made->SetValue(wide));
    SysFreeString(wide);
    return ok;
}
void key(WPARAM code) { PostMessageW(panes::window(), WM_KEYDOWN, code, 1); }
// Guarda ditados como se tivessem sido confirmados.
bool fill(std::initializer_list<Entry> list) {
    Vault vault(home(), timed());
    vault.allow(keeping(true, true, true, 0));
    vault.sweep();
    return std::ranges::all_of(list, [&](const Entry& one) { return vault.add(one); });
}

// As chaves, a pergunta ao desligar, o prazo menor e o que apaga, com a pergunta que começa em Cancelar.
bool switches() {
    CHECK(ready());
    Outside outside;
    CHECK(outside.window && outside.focus(101));
    facing = outside.window;
    Opened app;
    CHECK(up() && panel(privately));
    for (const auto* one : keys) CHECK(there(one) && !panes::on(one));
    CHECK(!panes::enabled(L"Apagar tudo"));
    CHECK(!there(L"Prazo do histórico"));
    CHECK(kept_kinds().empty());
    CHECK(!fs::exists(home() / L"prazos"));
    CHECK(flip(keys[0]) && until([] { return on_disk().history; }) && value(L"Prazo do histórico") == L"30 dias" && kept_kinds().empty());
    CHECK(flip(keys[1]) && flip(keys[2]) && until([] { return on_disk().drafts && on_disk().recovery; }) && kept_kinds().empty());
    // Desligar sem nada guardado não pergunta.
    CHECK(flip(keys[1]) && !there(L"Apagar agora") && flip(keys[1]));
    CHECK(say(L" jabuticaba") && confirmed() && shown(L"Guardado: 1 ditado, 1 KB."));
    // Com algo guardado, pergunta. Manter não muda nada, e apagar apaga.
    CHECK(flip(keys[0]) && shown(L"Desligado. O que já existe continua guardado: 1 ditado, 1 KB.") && filed().size() == 1);
    CHECK(click(L"Manter guardado") && gone(L"Manter guardado") && filed().size() == 1 && focused(keys[0]));
    CHECK(say(L" pitanga") && confirmed());
    Sleep(300);
    CHECK(filed().size() == 1 && flip(keys[0]) && flip(keys[0]) && click(L"Apagar agora") && until([] { return !on_paper(Store::history); }) && gone(L"Apagar agora"));

    // A pergunta começa em Cancelar, prende o teclado e o leitor de tela, e Esc desiste.
    CHECK(flip(keys[0]) && say(L" carambola") && confirmed() && until([] { return there(L"Apagar o histórico guardado"); }));
    CHECK(click(L"Apagar o histórico guardado") && focused(L"Cancelar") && there(L"Apagar o histórico?") && !there(keys[0]));
    key(VK_TAB);
    CHECK(focused(L"Apagar"));
    key(VK_TAB);
    CHECK(focused(L"Cancelar"));
    key(VK_ESCAPE);
    CHECK(gone(L"Cancelar") && focused(L"Apagar o histórico guardado") && filed().size() == 1 && panes::window());
    CHECK(click(L"Apagar o histórico guardado") && focused(L"Cancelar"));
    key(VK_RETURN);
    CHECK(gone(L"Cancelar") && filed().size() == 1);
    CHECK(click(L"Apagar o histórico guardado") && focused(L"Cancelar") && click(L"Apagar") && until([] { return !on_paper(Store::history); }) && focused(keys[0]) && on_disk().history);

    // Um prazo menor que deixa ditados de fora pergunta antes.
    CHECK(app.close() && fill({entry(today, 500, L"de hoje"), entry(today - 1, 500, L"de ontem")}));
    for (int i = 1; i <= 10; ++i) { today = eve + i; Vault vault(home(), timed()); vault.allow(keeping(true, true, true, 30)); vault.sweep(); }
    Opened later;
    CHECK(up() && panel(privately) && until([] { return there(L"Prazo do histórico"); }));
    CHECK(put(L"Prazo do histórico", L"90 dias") && until([] { return on_disk().history_days == 90; }) && !later.shell().vault.key.empty());
    CHECK(put(L"Prazo do histórico", L"7 dias") && focused(L"Cancelar") && there(L"Guardar só os últimos 7 dias?") && click(L"Cancelar") && gone(L"Cancelar") && on_disk().history_days == 90 && filed().size() == 2);
    CHECK(put(L"Prazo do histórico", L"7 dias") && focused(L"Cancelar") && click(L"Apagar e mudar") && until([] { return on_disk().history_days == 7 && !on_paper(Store::history); }));
    today = eve;
    return later.close();
}

// Apagar nas páginas: um ditado, um dia, um tipo e tudo, com um arquivo preso por outro programa.
bool wiped() {
    CHECK(ready({{"history", "true"}, {"drafts", "true"}, {"recovery", "true"}}));
    Outside outside;
    CHECK(outside.window && outside.focus(101));
    facing = outside.window;
    CHECK(fill({entry(today - 1, 480, L"ontem um"), entry(today - 1, 560, L"ontem dois"), entry(today, 500, L"hoje um"), entry(today, 501, L"hoje dois"), entry(today, 502, L"hoje três")}));
    Opened app;
    CHECK(up() && panel(past) && shown(L"hoje três"));
    // Um ditado sai da lista na hora, e do disco só quando Desfazer deixa de valer.
    CHECK(click(L"Apagar o ditado das 08:21") && gone(L"Apagar o ditado das 08:21") && shown(L"Ditado apagado") && focused(L"Copiar o ditado das 08:20") && filed().size() == 5);
    CHECK(click(L"Desfazer") && until([] { return there(L"Apagar o ditado das 08:21"); }) && gone(L"Desfazer"));
    Sleep(200);
    CHECK(filed().size() == 5);
    const auto pressed = GetTickCount64();
    CHECK(panes::press(L"Apagar o ditado das 08:21") && until([] { return filed().size() == 4; }, 12000) && GetTickCount64() - pressed >= 6900 && gone(L"Desfazer") && !panes::says(L"hoje dois") && panes::says(L"hoje um"));
    // Outro antes do fim: o primeiro sai logo, e Desfazer vale para o segundo.
    CHECK(panes::press(L"Apagar o ditado das 08:20"));
 CHECK(gone(L"Apagar o ditado das 08:20"));
    CHECK(panes::press(L"Apagar o ditado das 08:22"));
    CHECK(until([] { return filed().size() == 3; }));
    CHECK(gone(L"Apagar o ditado das 08:22"));
    CHECK(panes::press(L"Desfazer") && until([] { return there(L"Apagar o ditado das 08:22"); }) && !there(L"Apagar o ditado das 08:20") && filed().size() == 3);
    // O dia pergunta com dois ícones. Esc e o × desistem.
    const auto yes = L"Confirmar, apagar o dia: Ontem, 23 de dezembro", no = L"Desistir de apagar o dia: Ontem, 23 de dezembro", whole = L"Apagar o dia: Ontem, 23 de dezembro";
    CHECK(click(whole) && until([&] { return there(yes) && there(no) && !there(whole); }) && focused(no));
    key(VK_ESCAPE);
    CHECK(until([&] { return there(whole) && !there(yes); }) && focused(whole) && click(whole) && until([&] { return there(no); }) && click(no) && until([&] { return there(whole); }) && filed().size() == 3);
    CHECK(click(whole) && until([&] { return there(yes); }) && click(yes) && until([] { return !panes::says(L"Ontem"); }) && shown(L"Dia apagado") && filed().size() == 3);
    CHECK(panes::press(L"Desfazer") && until([&] { return there(whole); }) && filed().size() == 3);
    // Sair da página vale como o fim do prazo.
    CHECK(click(whole) && until([&] { return there(yes); }) && click(yes) && until([] { return !panes::says(L"Ontem"); }) && filed().size() == 3 && panel(privately) && until([] { return filed().size() == 1; }) && gone(L"Desfazer") && panel(past) && !panes::says(L"Ontem"));
    // O que chega depois do pedido não vai junto com o dia. Fechar os painéis também encerra o prazo.
    const auto today_yes = L"Confirmar, apagar o dia: Hoje, 24 de dezembro";
    CHECK(say(L" jabuticaba") && confirmed() && shown(L"jabuticaba") && click(L"Apagar o dia: Hoje, 24 de dezembro") && until([&] { return there(today_yes); }) && click(today_yes) && until([] { return !panes::says(L"jabuticaba"); }));
    CHECK(say(L" pitomba") && confirmed() && shown(L"pitomba") && !panes::says(L"jabuticaba"));
    PostMessageW(panes::window(), WM_CLOSE, 0, 0);
    CHECK(until([] { return filed().size() == 1; }) && filed().front().ends_with(L"pitomba") && panel(past) && shown(L"pitomba") && !panes::says(L"hoje três"));

    // Tudo, com o dia preso por outro programa. O que saiu, saiu, e o que ficou é dito.
    CHECK(say(L" pitanga"));
    ask_for(Command::add, 0);
    CHECK(until([] { return stowed(Keep::drafts).size() == 1; }));
    letters(L"carambola");
    CHECK(until([] { return stowed(Keep::recovery) == Texts{L"carambola"}; }));
    const auto held = hold(home() / L"historico\\2026-12-24");
    CHECK(panel(privately) && until([] { return panes::enabled(L"Apagar tudo"); }) && click(L"Apagar tudo") && focused(L"Cancelar") && panes::says(L"1 ditado") && panes::says(L"1 rascunho guardado e 1 ditado de recuperação"));
    CHECK(click(L"Cancelar") && gone(L"Cancelar") && filed().size() == 1 && click(L"Apagar tudo") && focused(L"Cancelar"));
    // O botão da pergunta tem o mesmo nome do da página, que agora não responde.
    key(VK_TAB);
    key(VK_RETURN);
    CHECK(shown(L"Outro programa está usando o histórico de 24 de dezembro. O resto foi apagado.") && !on_paper(Store::drafts) && !on_paper(Store::recovery) && on_paper(Store::history));
    // O aviso já estava na página, então só o fim da tentativa diz que ela falhou. Solto antes disso, o arquivo sairia nela.
    static std::atomic<bool> stuck;
    stuck = false;
    passing = [](const char* step) { if (step == "stuck"sv) stuck = true; };
    CHECK(click(L"Tentar de novo") && until([] { return stuck.load(); }) && shown(L"Um arquivo não foi apagado") && there(L"Tentar de novo"));
    passing = nullptr;
    CloseHandle(held);
    CHECK(click(L"Tentar de novo") && gone(L"Tentar de novo") && kept_kinds().empty());
    // Os rascunhos continuam na tela, e o que foi apagado não volta sozinho ao disco.
    CHECK(scene().drafts.size() == 2 && scene().text == L"carambola");
    Sleep(1300);
    CHECK(kept_kinds().empty() && app.close());
    return true;
}

// Dez mil ditados: buscar, copiar e reabrir em até 200 ms, sem confirmar nem enviar nada.
bool searched() {
    CHECK(ready({{"history", "true"}, {"historyDays", "0"}}));
    constexpr int days = 100, each_day = 100;
    {
        Vault vault(home(), timed());
        vault.allow(keeping(true, false, false, 0));
        vault.sweep();
        // Um arquivo por dia, escrito de uma vez para o teste não demorar.
        const wchar_t* words[]{L"estante", L"cozinha", L"piso", L"bancada", L"orçamento", L"entrega", L"medida", L"parede", L"tomada", L"prazo"};
        for (int d = 0; d < days; ++d) {
            History page;
            for (int i = 0; i < each_day; ++i) {
                std::wstring text = L"Ditado fictício " + std::to_wstring(d * each_day + i) + L" sobre";
                for (int k = 0; k < 24; ++k) text += L" "s + words[(d * 7 + i * 3 + k * k) % 10];
                page.push_back(entry(today - d, 400 + i, text.c_str()));
            }
            if (d == 70) page[5].text += L" com a Órion na Conceição";
            CHECK(vault.fill(page));
        }
    }
    Outside outside;
    CHECK(outside.window && outside.focus(101));
    facing = outside.window;
    Opened app;
    CHECK(up() && panel(past) && until([] { return there(ask_field); }) && shown(L"Mostrando 100 de 10.000 ditados."));
    double worst = 0;
    const auto timed_by = [&](auto&& work) {
        const auto from = std::chrono::steady_clock::now();
        work();
        const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - from).count();
        worst = (std::max)(worst, ms);
        std::printf("%.1f ms\n", ms);
    };
    const auto panel_window = panes::window();
    CHECK(panes::find(ask_field) && SUCCEEDED(panes::find(ask_field)->element->SetFocus()) && focused(ask_field));
    // Cada letra refaz a lista antes de a mensagem voltar. Sem maiúsculas nem acentos.
    for (const auto c : L"orion na conceicao"s) timed_by([&] { SendMessageW(panel_window, WM_CHAR, c, 1); UpdateWindow(panel_window); });
    CHECK(shown(L"Órion na Conceição") && !panes::says(L"Mostrando") && value(ask_field) == L"orion na conceicao");
    // O mesmo ditado, achado pelo programa também.
    CHECK(put(ask_field, L"BLOCO de notas") && shown(L"Mostrando 100 de 10.000 ditados.") && click(L"Mostrar mais") && shown(L"Mostrando 200 de 10.000 ditados."));
    CHECK(put(ask_field, L"xilofone") && shown(L"Nada com “xilofone”") && click(L"Limpar a busca") && shown(L"Mostrando 100 de 10.000") && focused(ask_field));
    CHECK(put(ask_field, L"Órion") && shown(L"com a Órion na Conceição") && there(L"Copiar o ditado das 06:45"));

    const auto written = outside.text(101);
    copied.clear();
    timed_by([&] { panes::press(L"Copiar o ditado das 06:45"); until([] { return !copied.empty(); }); });
    CHECK(copied.ends_with(L"com a Órion na Conceição"));
    const auto text = copied;
    copied.clear();
    timed_by([&] { panes::press(L"Reabrir o ditado das 06:45"); until([&] { return scene().text == text; }); });
    // Aberto como rascunho novo, com o texto inteiro. Nada foi confirmado, inserido, copiado ou enviado, e desfazer não o esvazia.
    CHECK(scene().text == text && until([] { return scene().aim.name == L"destination_tests"; }));
    Sleep(300);
    CHECK(!scene().rest && !scene().note && copied.empty() && outside.text(101) == written && device.closed() && filed().size() == static_cast<std::size_t>(days * each_day));
    ask(Command::undo);
    Sleep(200);
    CHECK(scene().text == text);
    std::printf("pior caso: %.1f ms\n", worst);
#ifdef NDEBUG
    CHECK(worst < 200);
#else
    // Sem otimização, o mesmo trabalho leva várias vezes mais.
    CHECK(worst < 1000);
#endif
    press(cancel);
    return resting() && app.close() && filed().size() == static_cast<std::size_t>(days * each_day);
}

// Tudo o que o Enuncy põe na pasta tem uma linha na página, com nome, função e tamanho.
bool listed_files() {
    CHECK(ready({{"history", "true"}, {"drafts", "true"}, {"recovery", "true"}, {"learning", "true"}, {"statistics", "true"}}));
    write_bytes(file(Store::previous), "{}");
    Outside outside;
    CHECK(outside.window && outside.focus(101));
    facing = outside.window;
    Opened app;
    CHECK(up() && say(L" jabuticaba") && learning::fix(L"ação", L"nação") && confirmed() && say(L" pitanga"));
    ask_for(Command::add, 0);
    letters(L"carambola");
    CHECK(until([] { return stowed(Keep::recovery) == Texts{L"carambola"} && stowed(Keep::drafts).size() == 1 && filed().size() == 1 && fs::exists(file(Store::statistics)); }));
    // Mexe em cada página que grava, para todos os arquivos existirem.
    CHECK(panel(voicing) && click(L"Remover a frase nova linha") && panel(visuals) && click(L"Escuro") && panel(general_page) && flip(starting_up));
    CHECK(until([] { return fs::exists(file(Store::phrases)) && fs::exists(file(Store::look)); }));
    write_bytes(file(Store::dictionary), R"({"version":1,"terms":[{"term":"Kauê"}]})");
    write_bytes(file(Store::profiles), "{\"version\":2,\"programs\":{},\"sites\":{}}\n");
    // Só existe no meio de uma importação.
    write_bytes(file(Store::transfer), "cópia");
    CHECK(panel(privately) && shown(L"historico. "));
    std::map<Store, std::uint64_t> sizes;
    for (const auto& [name, bytes] : disk()) {
        const auto id = recognize(name);
        if (!id) std::fprintf(stderr, "arquivo sem linha: %ls\n", name.c_str());
        CHECK(id);
        sizes[*id] += bytes.size();
    }
    CHECK(sizes.size() == local_files().size());
    std::set<std::wstring> lines;
    for (const auto& one : local_files()) {
        CHECK(*one.name && *one.purpose && lines.insert(one.name).second);
        const auto row = std::wstring(one.name) + L". " + one.purpose + L". " + std::to_wstring((std::max<std::uint64_t>)(1, (sizes[one.id] + 512) / 1024)) + L" KB";
        if (!shown(row)) std::fprintf(stderr, "sem a linha: %ls\n", row.c_str());
        CHECK(panes::says(row));
    }
    CHECK(panes::says(L"Apagar não garante a remoção física em um SSD") && panes::says(L"não contra um programa aberto na sua conta") && app.close());
    return true;
}

// Arquivos de outra conta: a página diz quantos são, os deixa como estão e só os apaga a pedido.
bool foreign() {
    CHECK(ready({{"history", "true"}}));
    Outside outside;
    CHECK(outside.window && outside.focus(101));
    facing = outside.window;
    {
        Vault other(home(), timed("outra conta"));
        other.allow(keeping(true, true, true));
        CHECK(other.add(entry(today, 500, L"de outra conta")) && other.write(Keep::drafts, {{1, 1, L"também"}}));
    }
    const auto before = disk();
    Opened app;
    CHECK(up() && panel(past) && shown(L"1 arquivo não abre nesta conta do Windows.") && panes::says(L"Nenhum ditado guardado"));
    CHECK(say(L" jabuticaba") && confirmed() && shown(L"jabuticaba") && filed().size() == 1);
    for (const auto* name : {L"historico\\2026-12-24", L"rascunhos"}) CHECK(disk().at(name) == before.at(name));
    CHECK(panel(privately) && shown(L"Apagar também o remove.") && flip(keys[1]) && until([] { return on_disk().drafts; }) && disk().at(L"rascunhos") == before.at(L"rascunhos"));
    CHECK(click(L"Apagar o histórico guardado") && focused(L"Cancelar") && click(L"Apagar") && until([] { return !on_paper(Store::history); }) && disk().at(L"rascunhos") == before.at(L"rascunhos"));
    return app.close();
}

// Com settings.json incompreensível, nada é gravado nem apagado, e a página fica bloqueada.
bool locked_out() {
    CHECK(fill({entry(today, 500, L"continua aqui")}));
    ready();
    write_bytes(file(Store::settings), "{ quebrado");
    const auto before = disk();
    Opened app;
    CHECK(until([] { return shows(L"nada é enviado"); }) && panel(past) && shown(L"Histórico indisponível") && !panes::says(L"continua aqui") && panel(privately) && !panes::enabled(keys[0]) && !panes::enabled(L"Apagar tudo"));
    CHECK(app.close() && disk() == before);
    return true;
}
