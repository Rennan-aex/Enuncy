// Os números das estatísticas no disco e a chave em Privacidade, de G3, para privacy.cpp. As frases são fictícias, e o destino é a janela de outro processo.
// O motor falso diz sempre a mesma frase, de 11 palavras.
namespace stats {
constexpr auto key_name = L"Guardar estatísticas", erase_name = L"Apagar as estatísticas", term_name = L"Prazo do resumo de cada semana";
constexpr std::uint64_t said = 11;

const std::map<std::string, std::string> on{{"statistics", "true"}};
Settings counting(int days = 0) { Settings s; s.statistics = true; s.statistics_days = days; return s; }
// Lê sem segurar o arquivo: quem lê no meio de uma troca a faria falhar.
std::string bytes_now() {
    const auto file_now = CreateFileW(file(Store::statistics).c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING, 0, nullptr);
    if (file_now == INVALID_HANDLE_VALUE) return {};
    std::string text(1 << 21, '\0');
    DWORD size = 0;
    ReadFile(file_now, text.data(), static_cast<DWORD>(text.size()), &size, nullptr);
    CloseHandle(file_now);
    text.resize(size);
    return text;
}
std::optional<Record> numbers() { return decode_record(bytes_now()); }
bool holds(std::uint64_t words, std::uint64_t dictations, ULONGLONG limit = 10000) {
    const auto end = GetTickCount64() + limit;
    do {
        if (const auto now = numbers(); now && now->figures.total.words == words && now->figures.total.dictations == dictations) return true;
        Sleep(20);
    } while (GetTickCount64() < end);
    std::fprintf(stderr, "em statistics.json: %s\n", bytes_now().c_str());
    return false;
}
// Enquanto o Windows apaga o arquivo, consultar por ele é recusado, e fs::exists sem o erro lançaria uma exceção.
bool nothing() { std::error_code refused; return !fs::exists(file(Store::statistics), refused) && !refused; }
// Mais que o intervalo entre duas gravações.
bool still_nothing() { Sleep(1500); return nothing(); }
bool begin(const std::map<std::string, std::string>& chosen = on) { return learning::begin(chosen); }
bool one() { return learning::talk() && confirmed(); }
// Desfaz a última inserção, e o ditado volta para a janela.
bool undo() {
    PostMessageW(::tray, WM_APP + 3, static_cast<WPARAM>(Command::withdraw) | static_cast<WPARAM>(scene().closed) << 8, 0);
    return until([] { return !scene().rest && scene().editable; });
}
bool reopen() {
    PostMessageW(::tray, WM_APP + 3, static_cast<WPARAM>(Command::reopen) | static_cast<WPARAM>(scene().closed) << 8, 0);
    return until([] { return !scene().rest && scene().editable; });
}
std::string replaced(std::string text, std::string_view from, std::string_view to) {
    const auto at = text.find(from);
    return at == text.npos ? std::string() : text.replace(at, from.size(), to);
}
// Uma conta fictícia, com um pouco de tudo.
Record sample(std::uint64_t words = 1600) {
    Tally tally;
    Around around{.now = {eve - 3, 600}, .effort_ms = 90'000, .count = 1};
    tally.settle({.order = 1, .act = Act::insert, .outcome = Outcome::inserted}, {1, words - 100, 600'000}, around);
    around.now = {eve, 630}, around.count = 4;
    tally.settle({.order = 2, .act = Act::insert, .outcome = Outcome::inserted}, {2, 100, 40'000}, around);
    // As quedas também passam por guardar a velocidade de um teste de digitação, e outra por cima.
    if (words == 1700 || words == 1800) tally.test({words / 40, eve});
    return {tally.figures(), tally.given()};
}

// Desligada, nada é medido, contado ou gravado, e um settings.json de antes continua igual. Ligada no meio de um ditado, vale a partir do próximo.
bool off() {
    const auto older = write_settings(*parse_settings(third({{"history", "true"}, {"historyDays", "7"}, {"learning", "true"}})));
    const auto read = parse_settings(older);
    CHECK(read && !read->statistics && !read->statistics_days && older.find("statistics") == older.npos && write_settings(*read) == older);
    CHECK(parse_settings(third({{"statistics", "true"}, {"statisticsDays", "365"}})) && !parse_settings(third({{"statisticsDays", "30"}})) && !parse_settings(third({{"statistics", "1"}})));
    // A chave dos avisos só entra no arquivo desligada.
    CHECK(read->prizes && older.find("statisticsNotes") == older.npos && !parse_settings(third({{"statisticsNotes", "1"}})));
    auto untold = *read;
    untold.prizes = false;
    CHECK(write_settings(untold).find("\"statisticsNotes\":false") != std::string::npos && parse_settings(write_settings(untold)) == untold);
    CHECK(begin({}));
    learning::Place place;
    CHECK(place.good);
    Opened app;
    CHECK(up() && one() && undo() && confirmed() && still_nothing() && !fs::exists(home() / L"prazos"));
    CHECK(panel(privately) && there(key_name) && !panes::on(key_name) && !there(term_name) && !there(erase_name));
    CHECK(panes::says(L"Quantas palavras você dita, por quanto tempo, os recordes e os marcos. Só números e datas. Fica legível no arquivo.") && !panes::says(L"O prazo escolhido vale"));
    // O ditado aberto e o que acabou de terminar são de antes da chave, mesmo reabertos.
    CHECK(learning::talk() && flip(key_name) && until([] { return on_disk().statistics; }) && value(term_name) == L"Até eu apagar" && panes::says(L"O total e os recordes ficam até você apagar."));
    CHECK(confirmed() && reopen() && dictate(pause));
    press(pause);
    CHECK(paused() && waiting_text() && confirmed() && still_nothing());
    CHECK(one() && holds(said, 1));
    // Desligada de novo, sem apagar, o arquivo fica como está.
    CHECK(flip(key_name) && click(L"Manter guardado") && gone(L"Manter guardado"));
    const auto kept = bytes_now();
    CHECK(one());
    Sleep(1500);
    CHECK(bytes_now() == kept && app.close() && bytes_now() == kept);
    return true;
}

// Fechar e abrir devolve os mesmos números, e o arquivo só tem números, datas e os nomes dos campos.
bool kept() {
    for (const auto& record : {Record{}, sample()}) CHECK(decode_record(encode_record(record)) == record);
    CHECK(begin());
    learning::Place place;
    CHECK(place.good);
    {
        Opened app;
        CHECK(up() && still_nothing() && one() && holds(said, 1));
        // Desfazer tira, confirmar de novo devolve, e reabrir sem ditar mais não soma.
        CHECK(undo() && holds(0, 0) && confirmed() && holds(said, 1) && reopen() && confirmed());
        Sleep(1300);
        CHECK(holds(said, 1) && one() && holds(2 * said, 2) && app.close());
    }
    const auto first = numbers();
    CHECK(first);
    const auto& f = first->figures;
    CHECK(f.since == eve && f.active_days == 1 && f.streak == 1 && f.longest == (Best{said, eve}) && f.day(eve) == f.total && f.week(eve) == f.total && f.hours_of(eve)[10] == 2 * said);
    CHECK(f.total.speech_ms > 0 && f.total.effort_ms > 0 && f.reached.at({Mark::first, 1}) == eve);
    static const std::set<std::string> names{"version", "since", "words", "dictations", "speechMs", "effortMs", "activeDays", "streak", "days", "day", "records", "longest", "fastest", "busiest", "steady", "value",
        "typing", "speed", "firsts", "first", "marks", "50", "notices", "count", "today", "hours", "weeks"};
    const auto text = bytes_now();
    for (std::size_t at = 0; (at = text.find('"', at)) != text.npos;) {
        const auto end = text.find('"', at + 1);
        const auto word = text.substr(at + 1, end - at - 1);
        CHECK(names.contains(word) || word == "2026-12-24" || word == "2026-12-20");
        at = end + 1;
    }
    for (const auto* part : {L"Falei", L"Cau", L"git", L"destination_tests"}) CHECK(!legible(part));
    {
        Opened app;
        CHECK(up());
        Sleep(300);
        // Sair com uma gravação ainda no meio não perde o ditado que veio depois dela.
        static std::atomic<bool> writing;
        writing = false;
        passing = [](const char* step) { if (step == "written"sv && !writing.exchange(true)) Sleep(3000); };
        CHECK(numbers() == first && one() && until([] { return writing.load(); }) && one() && app.close());
        passing = nullptr;
    }
    CHECK(holds(4 * said, 4, 0));
    {
        Opened app;
        CHECK(up());
        CHECK(one() && holds(5 * said, 5) && undo() && holds(4 * said, 4));
        press(cancel);
        CHECK(resting() && numbers()->figures.longest == f.longest && numbers()->figures.active_days == 1);
        // Mudado à mão com o programa aberto: vale o que a pessoa escreveu, o próximo ditado soma por cima, e Desfazer tira só o dele.
        CHECK(one() && holds(5 * said, 5));
        write_bytes(file(Store::statistics), replaced(bytes_now(), "\"words\":55,\"dictations\":5", "\"words\":1055,\"dictations\":5"));
        CHECK(numbers()->figures.total.words == 1055 && undo() && holds(1044, 4) && confirmed() && holds(1055, 5) && one() && holds(1066, 6) && undo() && holds(1055, 5));
        press(cancel);
        CHECK(resting());
        // Apagado à mão, ele só volta com o próximo ditado, do zero.
        fs::remove(file(Store::statistics));
        CHECK(still_nothing() && one() && holds(said, 1) && app.close());
    }
    // Rascunho que voltou do disco: o texto antigo não conta outra vez.
    return holds(said, 1);
}

// O que não se entende fica como está, e a contagem para.
bool foreign() {
    const auto good = encode_record(sample());
    const std::string bad[]{"", "{", good.substr(0, good.size() / 2), good.substr(0, good.size() - 2), good + "x", replaced(good, "\"version\":1", "\"version\":2"), replaced(good, "\"words\":1600", "\"words\":-1600"),
        replaced(good, "\"words\":1600", "\"words\":99999999999999"), replaced(good, "\"words\":1600", "\"words\":1.5"), replaced(good, "\"words\":1600,", ""), replaced(good, "\"words\":1600", "\"words\":1600,\"words\":1600"),
        replaced(good, "\"since\"", "\"note\":\"texto\",\"since\""), replaced(good, "{\"day\":\"2026-12-24\"", "{\"text\":\"x\",\"day\":\"2026-12-24\""), replaced(good, "2026-12-21", "2026-13-21"),
        replaced(good, "\"weeks\":[\n{\"day\":\"2026-12-20\"", "\"weeks\":[\n{\"day\":\"2026-12-21\""), replaced(good, "\"100\":", "\"101\":"), good + std::string(record_limit, ' ')};
    today = eve;
    for (const auto& one : bad) {
        CHECK(&one == bad || !one.empty());
        write_bytes(file(Store::statistics), one);
        Vault vault(home(), timed());
        vault.allow(counting(365));
        vault.sweep();
        const auto next = sample(200);
        CHECK(vault.numbers(nullptr).kept == Vault::Kept::foreign && vault.numbers(&next).kept == Vault::Kept::foreign && vault.stock(Keep::statistics).shut == 1 && read_bytes(file(Store::statistics)) == one);
    }
    CHECK(begin());
    learning::Place place;
    CHECK(place.good);
    write_bytes(file(Store::statistics), bad[5]);
    Opened app;
    CHECK(up() && one());
    Sleep(1500);
    CHECK(bytes_now() == bad[5] && panel(privately) && shown(L"O Enuncy não entendeu statistics.json, e a contagem parou. Apagar também o remove.") && panes::says(L"Guardado: 1 KB."));
    // Corrigido, ele volta a valer. O que foi ditado com a contagem parada não entra.
    write_bytes(file(Store::statistics), good);
    CHECK(panel(general_page) && panel(privately) && shown(L"Guardado: 1.600 palavras somadas, 1 KB.") && one() && holds(1600 + said, 3));
    // Estragado com o programa aberto, também fica como está, e apagar recomeça.
    write_bytes(file(Store::statistics), bad[2]);
    CHECK(one());
    Sleep(1500);
    CHECK(bytes_now() == bad[2] && panel(general_page) && panel(privately) && shown(L"a contagem parou") && click(erase_name) && focused(L"Cancelar") && click(L"Apagar") && until(nothing) && on_disk().statistics);
    CHECK(one() && holds(said, 1) && app.close());
    return true;
}

// Uma queda em cada passo de gravar, apagar e gravar de novo.
int fall(int argc, wchar_t** argv) {
    if (argc < 5) return 1;
    steps_left = _wtoi(argv[3]);
    today = eve;
    Vault vault(argv[4], timed());
    vault.allow(counting());
    vault.sweep();
    if (vault.numbers(nullptr).kept != Vault::Kept::changed) return 1;
    passing = [](const char*) { if (!steps_left--) TerminateProcess(GetCurrentProcess(), 77); };
    bool ok = true;
    for (const int words : {1700, 1800}) {
        const auto next = sample(words);
        ok &= vault.numbers(&next).kept == Vault::Kept::wrote;
        passing("");
    }
    ok &= vault.erase(Keep::statistics).empty();
    passing("");
    const auto recent = sample(200);
    ok &= vault.numbers(&recent).kept == Vault::Kept::wrote;
    return ok ? 0 : 1;
}
bool falls() {
    today = eve;
    {
        Vault vault(home(), timed());
        vault.allow(counting());
        const auto first = sample();
        CHECK(vault.numbers(&first).kept == Vault::Kept::changed && vault.numbers(&first).kept == Vault::Kept::wrote);
    }
    const auto start_at = disk();
    wchar_t self[32768];
    GetModuleFileNameW(nullptr, self, 32768);
    std::set<std::uint64_t> seen_words;
    int step = 0;
    for (bool finished = false; !finished; ++step) {
        CHECK(step < 60);
        restore(start_at);
        auto line = L"\"" + std::wstring(self) + L"\" fall-numbers x " + std::to_wstring(step) + L" \"" + home().wstring() + L"\"";
        STARTUPINFOW info{sizeof(info)};
        PROCESS_INFORMATION child{};
        CHECK(CreateProcessW(nullptr, line.data(), nullptr, nullptr, FALSE, CREATE_NO_WINDOW, nullptr, nullptr, &info, &child));
        WaitForSingleObject(child.hProcess, INFINITE);
        DWORD code = 0;
        GetExitCodeProcess(child.hProcess, &code);
        CloseHandle(child.hThread);
        CloseHandle(child.hProcess);
        CHECK(code == 0 || code == 77);
        finished = code == 0;
        // O arquivo antigo ou o novo, inteiro. Só some depois de apagado.
        const auto left = read_bytes(file(Store::statistics));
        const auto now = decode_record(left);
        CHECK(now || left.empty());
        const auto words = now ? now->figures.total.words : 0;
        seen_words.insert(words);
        CHECK(!now || *now == sample(words));
        Vault vault(home(), timed());
        vault.allow(counting());
        vault.sweep();
        for (const auto& [name, bytes] : disk()) CHECK(recognize(name) && !name.ends_with(L".tmp"));
        // A próxima abertura parte do que ficou, sem contar de novo.
        const auto found = vault.numbers(nullptr);
        CHECK(found.kept == Vault::Kept::changed && (found.found ? found.found->figures.total.words : 0) == words);
    }
    std::printf("%d passos\n", step);
    CHECK((seen_words == std::set<std::uint64_t>{0, 200, 1600, 1700, 1800}) && step >= 9);

    // O programa inteiro: cai depois de entregar e contar, com o texto ainda na recuperação. Ele volta, é confirmado de novo e não conta outra vez.
    fs::remove_all(home());
    fs::create_directories(home());
    CHECK(begin({{"statistics", "true"}, {"recovery", "true"}}));
    learning::Place place;
    CHECK(place.good);
    std::map<std::wstring, std::string> fallen;
    {
        Opened app;
        CHECK(up() && learning::talk() && until([] { return stowed(Keep::recovery).size() == 1; }));
        fallen = disk();
        CHECK(confirmed() && holds(said, 1) && app.close());
    }
    fallen[L"statistics.json"] = bytes_now();
    restore(fallen);
    Opened app;
    CHECK(up() && choose(L'u') && until([] { return !scene().rest && scene().editable; }));
    CHECK(until([] { return scene().text.starts_with(learning::heard_text); }) && waiting_text() && confirmed());
    Sleep(1500);
    CHECK(holds(said, 1) && one() && holds(2 * said, 2) && app.close());
    return true;
}

// Preso por outro programa, a entrega sai no mesmo tempo, e o número vai para o disco depois.
bool held() {
    CHECK(begin());
    learning::Place place;
    CHECK(place.good);
    Opened app;
    CHECK(up() && panel(privately));
    const auto timed_one = [&]() -> ULONGLONG {
        if (!learning::talk()) return ~0ull;
        const auto before = place.outside.text(101);
        const auto from = GetTickCount64();
        press(confirm);
        return until([&] { return place.outside.text(101) != before && scene().note; }) && resting() ? GetTickCount64() - from : ~0ull;
    };
    const auto usual = timed_one();
    CHECK(usual < 10000 && holds(said, 1));
    const auto by = hold(file(Store::statistics));
    CHECK(by != INVALID_HANDLE_VALUE);
    const auto busy_one = timed_one();
    std::printf("entrega: %llu ms, e %llu ms com o arquivo preso\n", usual, busy_one);
    CHECK(busy_one < usual + 500 && shown(L"Não deu para guardar os números") && panes::says(L"O disco recusou a gravação. Eles valem até o Enuncy fechar."));
    const auto third_one = timed_one();
    CHECK(third_one < usual + 500 && numbers()->figures.total.words == said);
    CloseHandle(by);
    CHECK(click(L"Tentar de novo") && holds(3 * said, 3) && until([] { return !panes::says(L"Não deu para guardar os números"); }));
    // Sem ninguém pedir, ele tenta de novo sozinho.
    const auto again = hold(file(Store::statistics));
    CHECK(timed_one() < usual + 500 && shown(L"Não deu para guardar os números"));
    CloseHandle(again);
    CHECK(holds(4 * said, 4, 12000) && until([] { return !panes::says(L"Não deu para guardar os números"); }));
    // Um disco lento também não segura o programa: a entrega e o ditado seguinte saem com a gravação ainda no meio.
    static std::atomic<int> slow;
    slow = 0;
    passing = [](const char* step) { if (step == "written"sv && !slow.fetch_add(1)) { Sleep(3000); slow = 100; } };
    const auto lagging = timed_one();
    CHECK(until([] { return slow.load() > 0; }));
    const auto beside = timed_one();
    const bool midway = slow < 100;
    std::printf("com o disco lento: %llu ms e %llu ms\n", lagging, beside);
    CHECK(lagging < usual + 500 && beside < usual + 500 && midway && holds(6 * said, 6, 15000));
    passing = nullptr;
    CHECK(app.close());
    return true;
}

// Um ditado que vai, ou já foi, para um campo de senha não soma. Um campo que ninguém consegue conferir soma depois da espera.
bool secret() {
    CHECK(begin());
    learning::Place place(103);
    CHECK(place.good);
    {
        Opened app;
        CHECK(up() && learning::talk() && until([] { return scene().aim.barrier == Barrier::secret; }) && confirmed() && still_nothing());
        // Começou no campo comum e passou pelo de senha.
        CHECK(place.outside.focus(101) && learning::talk() && place.outside.focus(103) && until([] { return scene().aim.barrier == Barrier::secret; }) && place.outside.focus(101) &&
            until([] { return scene().aim.barrier != Barrier::secret; }) && confirmed() && still_nothing());
        CHECK(one() && holds(said, 1) && app.close());
    }
    facing = reinterpret_cast<HWND>(42);
    Opened app;
    CHECK(up() && learning::talk() && confirmed());
    Sleep(2000);
    CHECK(numbers()->figures.total.words == said && holds(2 * said, 2, 15000) && app.close());
    return true;
}

// O arquivo chega ao disco antes de a página saber. Só depois disto os botões dela valem.
bool told(std::uint64_t words) { return holds(words, words / said) && shown(L"Guardado: " + std::to_wstring(words) + L" palavras somadas"); }

// Apagar leva o arquivo e as sobras, e nada o traz de volta. A chave continua ligada, e a conta recomeça no próximo ditado.
bool erased() {
    CHECK(begin());
    learning::Place place;
    CHECK(place.good);
    Opened app;
    CHECK(up() && panel(privately) && !panes::enabled(L"Apagar tudo") && one() && shown(L"Guardado: 11 palavras somadas, 1 KB."));
    // As duas respostas ao desligar.
    CHECK(flip(key_name) && shown(L"Desligado. O que já existe continua guardado: 11 palavras somadas, 1 KB.") && click(L"Manter guardado") && gone(L"Manter guardado") && holds(said, 1) && focused(key_name));
    CHECK(flip(key_name) && one() && holds(2 * said, 2) && flip(key_name) && until([] { return there(L"Apagar agora"); }) && click(L"Apagar agora") && until(nothing) && gone(L"Apagar agora") && still_nothing() && !on_disk().statistics);
    // Na linha, com a pergunta. Reabrir o que já tinha contado não conta outra vez.
    CHECK(flip(key_name) && one() && told(said));
    write_bytes(file(Store::statistics) += L".99999999.tmp", "metade");
    CHECK(click(erase_name) && focused(L"Cancelar") && there(L"Apagar as estatísticas?") && panes::says(L"Saem o total, os recordes, os marcos e o resultado do teste de digitação. A chave continua ligada, e a conta recomeça do zero no próximo ditado. Não há como desfazer."));
    CHECK(click(L"Apagar") && until([] { return !on_paper(Store::statistics); }) && focused(key_name) && on_disk().statistics && reopen() && confirmed() && still_nothing());
    // Uma gravação que já estava a caminho quando a pessoa mandou apagar.
    CHECK(one() && told(said));
    static std::atomic<bool> writing;
    writing = false;
    passing = [](const char* step) { if (step == "written"sv && !writing.exchange(true)) Sleep(1500); };
    CHECK(one() && until([] { return writing.load(); }) && click(erase_name) && focused(L"Cancelar") && click(L"Apagar") && until([] { return !on_paper(Store::statistics); }) && still_nothing());
    passing = nullptr;

    // Preso por outro programa: é dito, e o que vier depois espera ele sair.
    CHECK(one() && told(said));
    const auto by = hold(file(Store::statistics));
    CHECK(click(L"Apagar tudo") && focused(L"Cancelar") && panes::says(L"as estatísticas, com 11 palavras somadas"));
    key(VK_TAB);
    key(VK_RETURN);
    CHECK(shown(L"Outro programa está usando os números das estatísticas. O resto foi apagado.") && one());
    Sleep(1500);
    CHECK(numbers()->figures.total.words == said && numbers()->figures.total.dictations == 1);
    CloseHandle(by);
    CHECK(click(L"Tentar de novo") && gone(L"Tentar de novo") && holds(said, 1) && numbers()->figures.active_days == 1);
    // Tudo.
    CHECK(until([] { return panes::enabled(L"Apagar tudo"); }) && click(L"Apagar tudo") && focused(L"Cancelar"));
    key(VK_TAB);
    key(VK_RETURN);
    CHECK(until(nothing) && still_nothing() && on_disk().statistics && app.close() && nothing());
    return true;
}

// As horas saem quando o dia vira, os dias em 8 semanas, e as semanas no prazo escolhido. O total fica, e um salto do relógio não apaga o que ainda vale.
bool expired() {
    const auto live = [](int day, int weeks, bool dictated) {
        today = day;
        Vault vault(home(), timed());
        vault.allow(counting(weeks));
        const auto count = vault.sweep();
        const auto found = vault.numbers(nullptr).found;
        if (!dictated) return true;
        Tally tally(found ? found->figures : Figures{}, found ? found->given : Given{});
        tally.expire(count, day, weeks);
        tally.settle({.order = 1, .act = Act::insert, .outcome = Outcome::inserted}, {1, 10, 5'000}, {.now = {day, 600}, .effort_ms = 8'000, .count = count});
        const Record next{tally.figures(), tally.given()};
        return vault.numbers(&next).kept == Vault::Kept::wrote;
    };
    const auto clear = [] { fs::remove_all(home()); fs::create_directories(home()); };
    for (const int weeks : {0, 365}) {
        clear();
        constexpr int span = 420;
        for (int i = 0; i < span; ++i) CHECK(live(eve + i, weeks, true));
        auto now = numbers();
        CHECK(now && now->figures.total == (Sum{10 * span, span, 5'000 * span, 8'000 * span}) && now->figures.active_days == span && now->figures.since == eve && now->figures.streak == span);
        CHECK(now->figures.days.size() == 56 && now->figures.days.begin()->first == eve + span - 56 && now->figures.hours_of(eve + span - 1)[10] == 10);
        // Uma semana dura o prazo desde a última soma, que é no sábado.
        CHECK(now->figures.weeks.begin()->first == (weeks ? week_of(eve + span - 365) : week_of(eve)) && now->figures.reached.contains({Mark::total, 2500}));
        // Sem ditar, a virada do dia tira só as horas.
        const auto before = now->figures;
        CHECK(live(eve + span, weeks, false) && (now = numbers()) && !now->figures.hours_day && now->figures.hours == decltype(before.hours){} && now->figures.total == before.total && now->figures.days.size() == 55);
    }
    // Desligada, o que ficou guardado também segue o prazo.
    clear();
    CHECK(live(eve, 0, true));
    for (int i = 1; i <= 56; ++i) { today = eve + i; Vault vault(home(), timed()); vault.allow({}); vault.sweep(); }
    CHECK(numbers()->figures.days.empty() && numbers()->figures.weeks.size() == 1 && numbers()->figures.total.words == 10);
    clear();
    CHECK(live(eve, 365, true));
    auto resting_days = counting(365);
    resting_days.statistics = false;
    const auto idle_until = [&](int from, int to) { for (int i = from; i <= to; ++i) { today = eve + i; Vault vault(home(), timed()); vault.allow(resting_days); vault.sweep(); } };
    idle_until(1, 364);
    CHECK(numbers()->figures.weeks.size() == 1);
    idle_until(365, 366);
    CHECK(numbers()->figures.weeks.empty() && numbers()->figures.total.words == 10);
    // Relógio adiantado por engano e corrigido. O dia errado fica na semana dele, e nada do que valia sai.
    clear();
    CHECK(live(eve, 365, true) && live(eve + 1, 365, true) && live(eve + 4000, 365, true) && live(eve + 2, 365, true) && live(eve + 3, 365, true));
    CHECK(numbers()->figures.days.size() == 5 && numbers()->figures.weeks.contains(week_of(eve)) && numbers()->figures.total.words == 50);
    // Sem a contagem de dias, ela recomeça pelo que há de mais novo, e nada sai antes nem depois da hora.
    fs::remove(home() / L"prazos");
    CHECK(live(eve + 4, 365, false) && numbers()->figures.days.size() == 5 && fs::exists(home() / L"prazos"));
    for (int i = 5; i <= 80; ++i) CHECK(live(eve + i, 365, false));
    CHECK(numbers()->figures.days.empty() && !numbers()->figures.weeks.empty() && numbers()->figures.total.words == 50);

    // No programa: escolher 12 meses não pergunta, tira as semanas antigas do arquivo e deixa o total.
    clear();
    for (int i = 0; i < 400; i += i < 390 ? 1 : 3) CHECK(live(eve + i, 0, i < 10 || i > 380));
    const auto total = numbers()->figures.total;
    const auto weeks_before = numbers()->figures.weeks.size();
    CHECK(begin());
    learning::Place place;
    CHECK(place.good);
    Opened app;
    CHECK(up() && panel(privately) && until([] { return there(term_name); }) && put(term_name, L"12 meses") && until([] { return on_disk().statistics_days == 365; }) && shown(L"Semanas com mais de um ano saem do desenho. O total não muda"));
    CHECK(until([&] { const auto now = numbers(); return now && now->figures.weeks.size() < weeks_before; }) && numbers()->figures.total == total);
    CHECK(put(term_name, L"Até eu apagar") && until([] { return !on_disk().statistics_days && !panes::says(L"Semanas com mais de um ano"); }) && app.close() && numbers()->figures.total == total);
    today = eve;
    return true;
}

// O arquivo exportado não leva os números, e um recebido não liga a chave nem muda os que há aqui.
bool carried() {
    namespace over = carrying_over;
    // Como F12 e F13 o faziam, sem o campo novo.
    auto theirs = over::other();
    theirs.settings->statistics = false;
    const auto old = pack(theirs, {true, true, true, true});
    CHECK(old && old->find("statistics") == old->npos);
    theirs.settings->statistics = true;
    CHECK(pack(theirs, {true, true, true, true}));
    for (const bool ligada : {false, true}) for (const bool replace : {false, true}) {
        fs::remove_all(home());
        fs::create_directories(home());
        CHECK(over::begin(ligada ? on : std::map<std::string, std::string>{}));
        write_bytes(file(Store::statistics), encode_record(sample()));
        const auto before = bytes_now();
        Opened app;
        CHECK(up() && panel(carrying) && shown(L"Pastas dos motores e os números das estatísticas nunca vão no arquivo."));
        over::outgoing = folder->root / L"levado.json";
        CHECK(click(over::save_button) && until([] { return fs::exists(*over::outgoing); }));
        const auto out = read_bytes(*over::outgoing);
        CHECK(out.find("1600") == out.npos && out.find("speechMs") == out.npos && out.find("2026-12-2") == out.npos);
        fs::remove(*over::outgoing);
        over::incoming = folder->root / L"trazido.json";
        for (const auto& bytes : {*old, *pack(theirs, {true, true, true, true})}) {
            write_bytes(*over::incoming, bytes);
            CHECK(click(over::offers(over::open_button) ? over::open_button : L"Escolher outro") && shown(L"trazido.json. Nada muda até você confirmar.") && over::picked(over::join) && panes::says(L"aprendizado, estatísticas e início com o Windows."));
            if (replace) CHECK(click(over::swap) && over::picked(over::swap) && drawn());
            if (over::offers(replace ? over::swap : over::join)) CHECK(over::confirm_button(replace ? over::swap : over::join) && until([] { return over::offers(L"Certo"); }) && click(L"Certo"));
            else CHECK(click(over::give_up));
            CHECK(until([] { return over::offers(over::open_button); }) && on_disk().statistics == ligada && bytes_now() == before);
        }
        CHECK(panel(privately) && panes::on(key_name) == ligada && app.close() && bytes_now() == before);
    }
    return true;
}
} // namespace stats
