// A página Estatísticas, de G4, para privacy.cpp. As contas são fictícias, e o motor falso diz sempre a mesma frase, de 11 palavras.
namespace figured {
constexpr auto start_counting = L"Ligar estatísticas", look_there = L"Ver Privacidade", today_tab = L"Hoje", week_tab = L"Semana", total_tab = L"Total", restart = L"Apagar e recomeçar";
using Kind = PanelBlock::Kind;

PanelFacts facts_with(Figures figures, int day = eve) {
    PanelFacts facts;
    facts.figures = {.on = true, .numbers = std::make_shared<const Figures>(std::move(figures)), .today = day, .known = true};
    facts.words.list = std::make_shared<const Words>();
    return facts;
}
std::vector<PanelBlock> composed(const PanelFacts& facts, FiguresView view = {}) { return compose_page(PanelPage::figures, facts, {}, {}, view); }
std::vector<PanelBlock> composed(const PanelFacts& facts, Period period) { return composed(facts, FiguresView{.period = period}); }
const PanelBlock* block(const std::vector<PanelBlock>& page, Kind kind, int which = 0) {
    for (const auto& one : page) if (one.kind == kind && !which--) return &one;
    return nullptr;
}
// O próximo marco, que é sempre o último dos dois.
const PanelPrize* coming(const std::vector<PanelBlock>& page) { const auto* one = block(page, Kind::marks); return one && one->prizes.back().state == PanelPrize::State::next ? &one->prizes.back() : nullptr; }
std::wstring dots(std::uint64_t n) {
    auto text = std::to_wstring(n);
    for (int at = static_cast<int>(text.size()) - 3; at > 0; at -= 3) text.insert(static_cast<std::size_t>(at), 1, L'.');
    return text;
}
std::wstring metrics_of(const std::vector<PanelBlock>& page) {
    std::wstring all;
    if (const auto* one = block(page, Kind::metrics)) for (const auto& [value, name] : one->pairs) all += (all.empty() ? L"" : L"; ") + value + L" " + name;
    return all;
}
bool offers(const std::vector<PanelBlock>& page, PanelAct act) { return std::ranges::any_of(page, [&](const auto& one) { return std::ranges::any_of(one.buttons, [&](const auto& b) { return b.act == act; }); }); }

// Cada estado da página, e os números como a pessoa os lê.
bool page() {
    // Desligada, sem números, com números e com um arquivo que não se entende. Antes de o disco responder, nada é afirmado.
    PanelFacts facts;
    facts.figures = {.today = eve};
    CHECK(composed(facts).empty());
    facts.figures.known = true;
    auto now = composed(facts);
    CHECK(now[0].title == L"As estatísticas estão desligadas" && now[0].detail == L"Nada é contado. Ligadas, elas somam as palavras que você ditar daqui para a frente." && offers(now, PanelAct::figures_on) && offers(now, PanelAct::see_keeping) && block(now, Kind::table));
    facts.figures.stored = true;
    now = composed(facts);
    CHECK(now.size() == 1 && now[0].detail == L"Nada novo é contado. Os números de antes continuam guardados e voltam a aparecer quando você ligar." && offers(now, PanelAct::figures_on));
    facts.figures.shut = true;
    now = composed(facts);
    CHECK(now.size() == 1 && now[0].detail == L"Nada é contado. O arquivo de antes continua na pasta, mas o Enuncy não o entendeu.");
    facts.figures = {.on = true, .today = eve, .known = true};
    now = composed(facts);
    CHECK(now.size() == 2 && now[0].title == L"O Enuncy não entendeu statistics.json" && offers(now, PanelAct::open_folder) && offers(now, PanelAct::read_again) && offers(now, PanelAct::ask_restart) && !offers(now, PanelAct::figures_on));
    // Ligada, sem nenhum ditado.
    facts = facts_with({});
    now = composed(facts);
    CHECK(now[0].title == L"Ainda sem números" && !block(now, Kind::chart) && !block(now, Kind::records));
    facts.figures.unsaved = true;
    CHECK(composed(facts)[0].title == L"Não deu para guardar" && offers(composed(facts), PanelAct::keep_again));
    // Sem o teste de digitação, só o convite dele, e nenhum tempo poupado. Nada de um atalho para apagar tudo.
    for (const auto period : {Period::today, Period::week, Period::total}) for (const auto& one : composed(facts_with(stats::sample(1'234'567).figures), period)) {
        for (const auto* part : {L"Apagar tudo", L"poupado"}) CHECK((one.title.find(part) == one.title.npos && one.detail.find(part) == one.detail.npos) || (one.title == L"Faça o teste para estimar o tempo poupado" && one.kind == Kind::row));
        CHECK(!std::ranges::any_of(one.buttons, [](const auto& b) { return b.act == PanelAct::ask_all || b.act == PanelAct::wipe_statistics; }));
    }

    // Singular e plural, milhares e horas.
    Figures f;
    f.total = {1, 1, 60'000, 60'000};
    f.days[eve] = f.weeks[week_of(eve)] = f.total;
    f.hours[10] = 1, f.hours_day = f.since = eve;
    f.longest = f.busiest = f.fastest = f.steady = {1, eve};
    f.reached = {{{Mark::first, 1}, eve}};
    facts = facts_with(f);
    facts.words.list = std::make_shared<const Words>(*Words::of({{.spelling = L"Kauê", .learned = eve}, {.spelling = L"Raíssa", .learned = eve - 30}, {.spelling = L"Enuncy"}}));
    now = composed(facts);
    CHECK(block(now, Kind::big)->title == L"1" && block(now, Kind::big)->detail == L"palavra hoje." && metrics_of(now) == L"1 min falando; 1 palavra por minuto; 1 ditado; 1 termo aprendido");
    CHECK(block(now, Kind::records)->rows == (decltype(PanelBlock::rows){{L"Maior ditado", L"1 palavra", L"24 de dezembro"}, {L"Maior velocidade", L"1 palavra por minuto", L"24 de dezembro"}, {L"Melhor dia", L"1 palavra", L"24 de dezembro"}, {L"Dias seguidos", L"1 dia", L"até 24 de dezembro"}}));
    CHECK(block(now, Kind::marks)->prizes.size() == 1 && coming(now)->title == L"50 palavras" && coming(now)->note == L"Faltam 49" && coming(now)->percent == 2u);
    CHECK(metrics_of(composed(facts, Period::total)) == L"1 min falando; 1 palavra por minuto; 1 ditado; 2 termos aprendidos");
    // Um dia sem ditado, com números de antes.
    facts.figures.today = eve + 1;
    now = composed(facts);
    CHECK(block(now, Kind::big)->title == L"0" && block(now, Kind::big)->detail == L"palavras hoje." && metrics_of(now) == L"0 s falando; 0 ditados; 0 termos aprendidos" && std::ranges::all_of(block(now, Kind::chart)->bars, [](const auto& bar) { return !bar.words; }));
    const std::tuple<std::uint64_t, Id, const wchar_t*, const wchar_t*, unsigned> cases[]{
        {49, 59'999, L"59 s", L"50 palavras: Falta 1", 98}, {50, 60'000, L"1 min", L"100 palavras: Faltam 50", 50}, {999, 3'569'999, L"59 min", L"1.000 palavras: Falta 1", 99}, {1000, 3'600'000, L"1 h", L"2.500 palavras: Faltam 1.500", 40},
        {87'660, 42'480'000, L"11 h 48 min", L"100.000 palavras: Faltam 12.340", 88}, {999'999, 3'600'000ull * 1234 + 5 * 60'000, L"1.234 h 05 min", L"1 milhão de palavras: Falta 1", 99}};
    for (const auto& [words, ms, span, left, percent] : cases) {
        f.total = {words, 1234, ms, ms};
        now = composed(facts_with(f), Period::total);
        const auto* next = coming(now);
        CHECK(block(now, Kind::metrics)->pairs[0][0] == span && next && next->title + L": " + next->note == left && next->percent == percent);
        CHECK(metrics_of(now).find(L"1.234 ditados") != std::wstring::npos);
    }
    f.total.words = 1'000'000;
    now = composed(facts_with(f), Period::total);
    CHECK(!coming(now) && block(now, Kind::marks)->prizes.size() == 1 && block(now, Kind::marks)->prizes[0].title == L"1 milhão de palavras" && block(now, Kind::marks)->prizes[0].note == L"Último marco" && block(now, Kind::big)->title == L"1.000.000" && block(now, Kind::big)->detail == L"palavras desde dezembro. Cerca de dez romances, em comparação aproximada.");
    // Datas de outro ano levam o ano.
    f.since = f.longest.day = eve - 400;
    now = composed(facts_with(f), Period::total);
    CHECK(block(now, Kind::big)->detail.starts_with(L"palavras desde novembro de 2025.") && block(now, Kind::records)->rows[0][2] == L"19 de novembro de 2025");
    // Um ditado fora do horário comum alarga o desenho, sem esconder os outros.
    CHECK(block(composed(facts_with(stats::sample().figures)), Kind::chart)->bars.size() == 14);
    f.hours = {}, f.hours[2] = 3, f.hours[23] = 4;
    now = composed(facts_with(f));
    CHECK(block(now, Kind::chart)->bars.size() == 22 && block(now, Kind::chart)->bars.front().when == L"2h" && block(now, Kind::chart)->bars.back().words == 4);
    return true;
}

// O último marco e o próximo, e a tela com todas as conquistas.
bool prizes() {
    using State = PanelPrize::State;
    const auto goals = total_marks();
    Figures f;
    f.since = eve - 30, f.hours_day = eve;
    f.reached = {{{Mark::first, 1}, eve - 30}, {{Mark::streak, 7}, eve - 400}};
    for (std::size_t i = 0; i < goals.size(); ++i) f.reached[{Mark::total, goals[i]}] = eve - 20 + static_cast<int>(i);
    // Em cada marco, uma palavra antes e na conta exata.
    for (std::size_t i = 0; i < goals.size(); ++i) for (const std::uint64_t words : {goals[i] - 1, goals[i]}) {
        f.total = {words, 9, words * 480, 0};
        const auto got = i + (words == goals[i]);
        const auto page = composed(facts_with(f)), all = composed(facts_with(f), FiguresView{.prizes = true});
        const auto& two = block(page, Kind::marks)->prizes;
        const auto& list = block(all, Kind::prizes)->prizes;
        CHECK(two.size() == (got > 0) + (got < goals.size()) && list.size() == goals.size());
        for (std::size_t k = 0; k < list.size(); ++k) CHECK(list[k].state == (k < got ? State::got : k == got ? State::next : State::later) && !list[k].detail.empty() && !list[k].note.empty());
        if (got) CHECK(two[0].state == State::got && two[0].note == L"Último marco, em " + list[got - 1].note && two[0].title.starts_with(list[got - 1].title) && two[0].glyph == list[got - 1].glyph);
        if (got < goals.size()) CHECK(two.back().state == State::next && two.back().note == (goals[got] - words == 1 ? L"Falta 1" : L"Faltam " + dots(goals[got] - words)) && two.back().percent < 100);
        const auto count = std::to_wstring(got + 2) + L" de 18";
        CHECK(std::ranges::any_of(page, [&](const auto& one) { return !one.buttons.empty() && one.buttons[0].act == PanelAct::see_prizes && one.buttons[0].text == L"Ver conquistas, " + count; }));
        CHECK(all[0].kind == Kind::prizes_top && all[0].title == count + L" conquistas" && all[0].buttons[0].act == PanelAct::leave_prizes);
        const auto& firsts = block(all, Kind::prizes, 1)->prizes;
        CHECK(firsts.size() == 5 && firsts[0].state == State::got && firsts[1].note == L"Ainda não" && firsts[2].note == L"19 de novembro de 2025" && firsts[3].state == State::later && firsts[3].note == L"Precisa do teste de digitação" && firsts[4].state == State::later);
    }
    // Um arquivo mudado à mão pode não ter a data.
    std::erase_if(f.reached, [](const auto& one) { return one.first.first == Mark::total; });
    f.total.words = 60;
    CHECK(block(composed(facts_with(f)), Kind::marks)->prizes[0].note == L"Último marco" && block(composed(facts_with(f), FiguresView{.prizes = true}), Kind::prizes)->prizes[0].note.empty());
    return true;
}

// O desenho do Total, do primeiro dia a mais de dez anos, com palavras sorteadas.
bool total() {
    std::uint64_t seed = 20261229;
    const auto roll = [&](std::uint64_t most) { seed = seed * 6364136223846793005ull + 1442695040888963407ull; return (seed >> 33) % most; };
    constexpr const wchar_t* months[]{L"jan", L"fev", L"mar", L"abr", L"mai", L"jun", L"jul", L"ago", L"set", L"out", L"nov", L"dez"};
    int by_day = 0, by_week = 0, by_group = 0, with_years = 0;
    for (int back = 0; back < 4000; back += back < 420 ? 1 : 13) {
        const int since = eve - back;
        Figures f;
        f.since = since;
        for (int day = since; day <= eve; ++day) {
            const auto words = day == since ? 1 + roll(900) : roll(4) ? roll(2000) : 0;
            f.total.words += words;
            f.weeks[week_of(day)].words += words;
            if (day > eve - 56 && words) f.days[day].words = words;
        }
        const auto now = composed(facts_with(f), Period::total);
        const auto* chart = block(now, Kind::chart);
        CHECK(chart && !chart->bars.empty());
        std::uint64_t sum = 0;
        for (const auto& bar : chart->bars) sum += bar.words;
        const int weeks = (week_of(eve) - week_of(since)) / 7 + 1, count = static_cast<int>(chart->bars.size());
        CHECK(sum == f.total.words && chart->places >= count);
        // Onde cada barra começa e termina, contado por fora.
        int first = since, step = 1;
        if (back < 56) {
            ++by_day;
            CHECK(count == back + 1 && chart->title == L"Palavras por dia");
        } else if (weeks <= 53) {
            ++by_week, first = week_of(since), step = 7;
            CHECK(count == weeks && chart->title == L"Palavras por semana");
        } else {
            ++by_group;
            const int group = (weeks + 52) / 53;
            first = week_of(since), step = 7 * group;
            CHECK(count == (weeks + group - 1) / group && count <= 53 && count > 26 && chart->title == L"Palavras a cada " + std::to_wstring(group) + L" semanas");
        }
        for (int i = 0; i < count; ++i) {
            std::uint64_t there = 0;
            for (int day = first + i * step; day < first + (i + 1) * step; ++day) {
                if (back < 56) there += f.day(day).words;
                else if (!date_of(day).weekday && f.weeks.contains(day)) there += f.weeks[day].words;
            }
            CHECK(chart->bars[i].words == there);
        }
        // Os meses: cada nome fica na barra que tem o dia 1º dele, ou na primeira. Os anos, na barra em que o ano muda.
        int at = -1;
        CHECK(!chart->ticks.empty());
        for (const auto& [index, name] : chart->ticks) {
            CHECK(index > at && index < count);
            at = index;
            if (name.empty()) continue;
            const int from = first + index * step, to = from + step - 1;
            if (back < 56) { const auto date = date_of(from); CHECK((!date.weekday || (!index && chart->ticks.size() == 1 && back < 7)) && name == std::to_wstring(date.day) + L" " + months[date.month - 1]); continue; }
            const auto ends = date_of(to);
            const auto year = std::to_wstring(ends.year);
            auto month = std::wstring(months[ends.month - 1]);
            month[0] = static_cast<wchar_t>(towupper(month[0]));
            CHECK(name == year || (name == month && ends.month != 1));
            CHECK(!index || date_of(from - 1).month != ends.month || date_of(from - 1).year != ends.year);
        }
        // Cada ano aberto sozinho soma só as semanas que terminam nele, e os anos juntos dão o Total.
        const auto* list = block(now, Kind::years);
        std::set<int> ended;
        for (const auto& [week, part] : f.weeks) if (part.words) ended.insert(date_of(week + 6).year);
        CHECK((list != nullptr) == (back >= 56 && ended.size() > 1) && !block(composed(facts_with(f)), Kind::years) && !block(composed(facts_with(f), Period::week), Kind::years));
        if (list) {
            ++with_years;
            CHECK(list->years.size() == ended.size() + 1 && !list->years[0] && std::equal(list->years.begin() + 1, list->years.end(), ended.begin(), ended.end()));
            std::uint64_t together = 0;
            for (const int year : ended) {
                const auto one = composed(facts_with(f), FiguresView{.period = Period::total, .year = year});
                const auto* inside = block(one, Kind::chart);
                CHECK((inside->places == 52 || inside->places == 53) && inside->ticks.size() == 12 && inside->ticks.front().second == L"Jan" && inside->ticks.back().second == L"Dez" && block(one, Kind::years)->day == year);
                std::uint64_t there = 0;
                for (const auto& bar : inside->bars) {
                    const int week = std::stoi(bar.key.substr(bar.key.find(L'.') + 1));
                    CHECK(date_of(week + 6).year == year && !date_of(week).weekday && week <= eve && bar.words == f.week(week).words);
                    there += bar.words;
                }
                CHECK(block(one, Kind::big)->title == dots(there) && block(one, Kind::big)->detail.find(L" em " + std::to_wstring(year) + L".") != std::wstring::npos);
                together += there;
            }
            CHECK(together == f.total.words);
            // Um ano que não existe mais mostra todos.
            CHECK(block(composed(facts_with(f), FiguresView{.period = Period::total, .year = 1999}), Kind::big)->title == block(now, Kind::big)->title);
        }
        // Só o que saiu pelo prazo faz a soma ser menor.
        if (weeks > 60) {
            auto shorter = f;
            shorter.weeks.erase(shorter.weeks.begin(), std::next(shorter.weeks.begin(), weeks - 52));
            const auto left = composed(facts_with(shorter), Period::total);
            const auto* drawn_one = block(left, Kind::chart);
            CHECK(drawn_one->bars.size() == 52 && block(left, Kind::big)->title == block(now, Kind::big)->title);
        }
    }
    // Na semana em que o ano vira, 2027 só aparece no dia 1º. Antes dele, a semana conta em 2026.
    Figures turn;
    for (int back = 0; back < 100; ++back) turn.weeks[week_of(eve + 3) - 7 * back].words = 10, turn.total.words += 10;
    turn.since = week_of(eve + 3) - 7 * 99;
    for (const int day : {eve + 5, eve + 7, eve + 8, eve + 9}) {
        const bool turned = date_of(day).year == 2027;
        CHECK(turned == (day >= eve + 8));
        const auto all = composed(facts_with(turn, day), Period::total), one = composed(facts_with(turn, day), FiguresView{.period = Period::total, .year = 2026});
        CHECK((block(all, Kind::years)->years.back() == 2027) == turned && std::ranges::any_of(block(all, Kind::chart)->ticks, [](const auto& tick) { return tick.second == L"2027"; }) == turned);
        CHECK(block(one, Kind::chart)->ticks.size() == 12 && block(one, Kind::chart)->bars.back().when == (turned ? L"De 20 a 26 de dezembro" : L"De 27 de dezembro a 2 de janeiro"));
        if (turned) CHECK(block(composed(facts_with(turn, day), FiguresView{.period = Period::total, .year = 2027}), Kind::big)->title == L"10");
    }
    std::printf("por dia %d, por semana %d, em grupos %d\n", by_day, by_week, by_group);
    CHECK(by_day == 56 && by_week > 250 && by_group > 200 && with_years > 300);
    return true;
}

bool begin_with(const Record& record, const std::map<std::string, std::string>& chosen = stats::on) {
    CHECK(stats::begin(chosen));
    write_bytes(file(Store::statistics), encode_record(record));
    return true;
}
long where(std::wstring_view name) {
    RECT r{};
    const auto one = panes::find(name);
    return one && SUCCEEDED(one->element->get_CurrentBoundingRectangle(&r)) ? r.top : -1;
}
bool on_bar(std::wstring_view name) {
    if (until([&] { const auto one = panes::find(name, panes::window(), UIA_DataItemControlTypeId); return one && one->focused; })) return true;
    for (const auto& one : panes::all()) if (one.type == UIA_DataItemControlTypeId || one.focused) std::fprintf(stderr, "%s%s\n", narrow(one.name).c_str(), one.focused ? " (foco)" : "");
    return false;
}

// Um ditado confirmado com a página aberta muda os números, sem mexer no foco nem na rolagem. À meia-noite, o dia vira.
bool live() {
    CHECK(begin_with(stats::sample()));
    learning::Place place;
    CHECK(place.good);
    Opened app;
    CHECK(up() && panel(counted) && shown(L"100 palavras hoje.") && there(L"10h: 100 palavras"));
    SetWindowPos(panes::window(), nullptr, 0, 0, 760, 420, SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE);
    CHECK(drawn() && SUCCEEDED(panes::find(L"10h: 100 palavras")->element->SetFocus()) && on_bar(L"10h: 100 palavras"));
    key(VK_NEXT);
    CHECK(drawn());
    const auto at = where(L"Recordes");
    CHECK(at != -1 && at != where(L"Marcos"));
    CHECK(stats::one() && shown(L"111 palavras hoje.") && on_bar(L"10h: 111 palavras") && where(L"Recordes") == at && panes::on(today_tab));
    CHECK(stats::undo() && shown(L"100 palavras hoje.") && on_bar(L"10h: 100 palavras") && confirmed() && shown(L"111 palavras hoje.") && where(L"Recordes") == at);
    // O período continua escolhido.
    CHECK(click(week_tab) && focused(week_tab) && shown(L"1.611 palavras nesta semana.") && there(L"Quinta, hoje: 111 palavras") && stats::one() && shown(L"1.622 palavras nesta semana.") && panes::on(week_tab) && focused(week_tab));
    CHECK(click(total_tab) && shown(L"1.622 palavras desde dezembro.") && there(L"24 de dezembro: 122 palavras") && click(today_tab) && shown(L"122 palavras hoje."));
    // A meia-noite, com o foco em uma barra. A de ontem sai, e o foco continua no desenho.
    CHECK(click(week_tab) && SUCCEEDED(panes::find(L"Quinta, hoje: 122 palavras")->element->SetFocus()) && on_bar(L"Quinta, hoje: 122 palavras"));
    today = eve + 1;
    PostMessageW(::tray, WM_TIMER, 8, 0);
    CHECK(on_bar(L"Quinta: 122 palavras") && there(L"Sexta, hoje: 0 palavras") && click(today_tab) && shown(L"0 palavras hoje.") && there(L"10h: 0 palavras"));
    CHECK(stats::one() && shown(L"11 palavras hoje.") && click(week_tab) && shown(L"1.633 palavras nesta semana."));
    // No domingo, a semana recomeça. O total não muda.
    CHECK(SUCCEEDED(panes::find(L"Quinta: 122 palavras")->element->SetFocus()));
    today = eve + 3;
    PostMessageW(::tray, WM_TIMER, 8, 0);
    CHECK(shown(L"0 palavras nesta semana.") && until([] { return std::ranges::any_of(panes::all(), [](const auto& one) { return one.focused; }); }) && click(total_tab) && shown(L"1.633 palavras desde dezembro."));
    return app.close();
}

// Um leitor de tela recebe cada barra e o progresso, e o teclado chega a tudo.
bool reader() {
    CHECK(begin_with(stats::sample()));
    Opened app;
    CHECK(up() && panel(counted) && shown(L"100 palavras hoje."));
    const auto focus_now = [] { for (const auto& one : panes::all()) if (one.focused) return one.name; return std::wstring{}; };
    const auto bars = [] { std::vector<panes::Seen> all; for (auto& one : panes::all()) if (one.type == UIA_DataItemControlTypeId) all.push_back(std::move(one)); return all; };
    const std::tuple<const wchar_t*, const wchar_t*, std::size_t, const wchar_t*, const wchar_t*> periods[]{{today_tab, L"Palavras por hora", 14, L"7h: 0 palavras", L"20h: 0 palavras"}, {week_tab, L"Palavras por dia", 7, L"Domingo: 0 palavras", L"Sábado: 0 palavras"}, {total_tab, L"Palavras por dia", 4, L"21 de dezembro: 1.500 palavras", L"24 de dezembro: 100 palavras"}};
    for (const auto& [period, chart, count, first, final_one] : periods) {
        CHECK(click(period) && until([&] { return panes::on(period) && bars().size() == count; }));
        const auto all = bars();
        CHECK(panes::find(chart, panes::window(), UIA_GroupControlTypeId) && all.front().name == first && all.back().name == final_one && std::ranges::all_of(all, [](const auto& one) { return one.enabled && one.reachable; }));
        VARIANT place{}, size{};
        CHECK(SUCCEEDED(all.back().element->GetCurrentPropertyValue(UIA_PositionInSetPropertyId, &place)) && SUCCEEDED(all.back().element->GetCurrentPropertyValue(UIA_SizeOfSetPropertyId, &size)) && place.lVal == static_cast<long>(count) && size.lVal == static_cast<long>(count));
        // Tab passa por tudo e volta ao começo. As barras são uma parada só, e as setas passam por todas.
        CHECK(focused(period));
        std::set<std::wstring> reached;
        for (int i = 0; i < 12; ++i) {
            const auto before = focus_now();
            CHECK(reached.insert(before).second || before == period || i > 3);
            key(VK_TAB);
            CHECK(until([&] { return focus_now() != before; }));
        }
        CHECK(reached.contains(counted) && reached.contains(L"Guardar e apagar, em Privacidade") && reached.contains(period) && std::ranges::count_if(all, [&](const auto& one) { return reached.contains(one.name); }) == 1);
        CHECK(SUCCEEDED(all.front().element->SetFocus()) && on_bar(first));
        for (std::size_t i = 1; i <= count; ++i) { key(VK_RIGHT); CHECK(on_bar(all[i % count].name)); }
        key(VK_LEFT);
        CHECK(on_bar(final_one));
        key(VK_HOME);
        CHECK(on_bar(first));
        key(VK_END);
        CHECK(on_bar(final_one));
        // Depois de sair e voltar, vale a última barra.
        key(VK_TAB);
        CHECK(focused(L"Fazer o teste"));
        key(VK_TAB);
        CHECK(focused(L"Ver conquistas, 8 de 18"));
        key(VK_TAB);
        CHECK(focused(L"Avisar conquistas"));
        key(VK_TAB);
        CHECK(focused(L"Guardar e apagar, em Privacidade"));
    }
    const auto progress = [] { for (const auto& one : panes::all()) if (one.type == UIA_ProgressBarControlTypeId) return one; return panes::Seen{}; }();
    CHECK(progress.name == L"64% do caminho até 2.500 palavras" && progress.value == 64. && panes::says(L"Próximo marco, 2.500 palavras. Faltam 900"));
    CHECK(panes::says(L"Maior ditado. ") && panes::says(L"1.000 palavras. Último marco"));
    for (const auto& one : panes::all()) CHECK(!one.name.empty() || one.type == UIA_GroupControlTypeId || one.type == UIA_PaneControlTypeId);
    return app.close();
}

// Um ano aberto sozinho e a tela de conquistas, pelo teclado, pelo mouse e pelo leitor de tela.
bool years() {
    auto record = stats::sample();
    auto& f = record.figures;
    // Três anos, com uma semana a cada quatro.
    for (int back = 0; back < 120; back += 4) f.weeks[week_of(eve) - 7 * back].words += 1000, f.total.words += 1000;
    f.since = week_of(eve) - 7 * 116;
    for (const auto goal : total_marks()) if (goal <= f.total.words) f.reached[{Mark::total, goal}] = eve - 5;
    CHECK(begin_with(record));
    learning::Place place;
    CHECK(place.good);
    Opened app;
    const auto bars = [] { return std::ranges::count_if(panes::all(), [](const auto& one) { return one.type == UIA_DataItemControlTypeId; }); };
    CHECK(up() && panel(counted) && shown(L"palavras hoje.") && !there(L"Todos os anos") && click(total_tab) && until([] { return panes::on(L"Todos os anos"); }));
    CHECK(panes::find(L"Período do desenho", panes::window(), UIA_GroupControlTypeId) && click(L"2025") && until([] { return panes::on(L"2025"); }) && shown(L"palavras em 2025.") && focused(L"2025") && until([&] { return bars() == 52; }));
    // As setas trocam de ano, como em qualquer grupo de opções.
    key(VK_RIGHT);
    CHECK(until([] { return panes::on(L"2026"); }) && shown(L"palavras em 2026.") && focused(L"2026"));
    // O ano aberto continua aberto depois de um ditado, e soma.
    CHECK(stats::one() && until([] { return panes::on(L"2026"); }) && shown(L"palavras em 2026."));
    key(VK_RIGHT);
    CHECK(until([] { return panes::on(L"Todos os anos"); }) && shown(L" desde "));
    // Trocar de período ou de página volta a mostrar todos.
    CHECK(click(L"2025") && shown(L"palavras em 2025.") && click(today_tab) && click(total_tab) && until([] { return panes::on(L"Todos os anos"); }));
    // Conquistas, e a volta por Voltar, por Esc e pela lista de páginas, sempre com o foco no botão que abriu.
    const auto button = [] { for (const auto& one : panes::all()) if (one.name.starts_with(L"Ver conquistas, ")) return one.name; return std::wstring{}; }();
    CHECK(!button.empty() && click(button) && focused(L"Voltar") && until([] { return panes::find(L"Conquistas", panes::window(), UIA_TextControlTypeId) || there(L"Conquistas"); }) && !there(total_tab));
    CHECK(panes::says(L"50 palavras. Um bilhete. ") && panes::says(L"50.000 palavras. Um romance curto. Faltam ") && panes::says(L"100.000 palavras. Um romance. Ainda não") && panes::says(L"Cem termos aprendidos. Ainda não") && bars() == 0);
    // Um ditado com a tela aberta não sai dela.
    CHECK(stats::one() && there(L"Voltar"));
    CHECK(click(L"Voltar") && focused(button) && panes::on(total_tab) && click(button) && focused(L"Voltar"));
    key(VK_ESCAPE);
    CHECK(focused(button) && panes::window() && click(button) && focused(L"Voltar") && panel(general_page) && panel(counted) && shown(L"palavras") && !there(L"Voltar"));
    return app.close();
}

// Os botões de cada estado fazem o que dizem.
bool states() {
    CHECK(stats::begin({}));
    learning::Place place;
    CHECK(place.good);
    Opened app;
    CHECK(up() && panel(counted) && shown(L"As estatísticas estão desligadas") && click(look_there) && until([] { return panes::on(privately); }) && focused(stats::key_name));
    CHECK(panel(counted) && click(start_counting) && until([] { return on_disk().statistics; }) && shown(L"Ainda sem números") && stats::still_nothing());
    CHECK(stats::one() && shown(L"11 palavras hoje.") && stats::holds(stats::said, 1));
    // Com um ditado aberto e a contagem ligada, a página não tem aviso.
    CHECK(learning::talk() && !panes::says(L"Há um ditado em curso"));
    press(cancel);
    CHECK(resting());
    // Desligada, com os números guardados. O arquivo não muda.
    CHECK(panel(privately) && flip(stats::key_name) && click(L"Manter guardado"));
    const auto kept = stats::bytes_now();
    CHECK(panel(counted) && shown(L"Os números de antes continuam guardados") && !there(L"Recordes") && stats::one());
    CHECK(learning::talk() && shown(L"Ligadas agora, as estatísticas contam a partir do próximo ditado."));
    press(cancel);
    CHECK(resting() && stats::bytes_now() == kept && click(start_counting) && shown(L"11 palavras hoje.") && stats::bytes_now() == kept);
    // Um arquivo que não se entende. Ler de novo diz o que achou, e nada é gravado por cima.
    write_bytes(file(Store::statistics), "{\"version\":9}");
    CHECK(panel(general_page) && panel(counted) && stats::one());
    CHECK(shown(L"O Enuncy não entendeu statistics.json") && there(L"Abrir a pasta"));
    const int folders = browsed;
    const auto listener = panes::listen();
    CHECK(listener && click(L"Abrir a pasta") && until([&] { return browsed == folders + 1; }));
    // O Windows pode entregar o mesmo aviso mais de uma vez a quem ouve.
    CHECK(click(L"Ler de novo") && until([&] { return listener->heard(L"O arquivo ainda não foi entendido") > 0; }) && !listener->heard(L"Arquivo lido") && stats::bytes_now() == "{\"version\":9}");
    // Desistir não apaga.
    CHECK(click(restart) && focused(L"Cancelar") && panes::says(L"Não há como desfazer.") && click(L"Cancelar") && gone(L"Cancelar") && focused(restart) && stats::bytes_now() == "{\"version\":9}");
    // Corrigido à mão, volta a valer.
    write_bytes(file(Store::statistics), kept);
    CHECK(click(L"Ler de novo") && until([&] { return listener->heard(L"Arquivo lido") > 0; }) && shown(L"palavras hoje."));
    write_bytes(file(Store::statistics), "{\"version\":9}");
    CHECK(stats::one() && shown(L"O Enuncy não entendeu statistics.json") && click(restart) && focused(L"Cancelar"));
    key(VK_TAB);
    key(VK_RETURN);
    CHECK(shown(L"Ainda sem números") && until(stats::nothing) && on_disk().statistics && stats::one() && shown(L"11 palavras hoje.") && stats::holds(stats::said, 1));
    CHECK(click(L"Guardar e apagar, em Privacidade") && focused(stats::key_name));
    return app.close();
}

// Abrir não liga o microfone, não inicia um processo e não grava. Fechada, ou em outra página, não resta timer.
bool idle() {
    CHECK(begin_with(stats::sample()));
    static std::atomic<int> asked, minute;
    asked = 0, minute = 600;
    adjust = [](Shell& shell) { shell.vault.clock = [] { ++asked; return Moment{today, minute}; }; };
    Opened app;
    CHECK(up());
    const auto processes = created();
    const int opens = device.opens, attempts = device.attempts;
    const auto bytes = stats::bytes_now();
    // Quantas vezes o programa olha o relógio enquanto a pessoa não faz nada. No último minuto do dia, o prazo até a virada é mínimo e se repete.
    const auto looks_in = [&](int ms) { caught_up(); Sleep(200); const int before = asked; Sleep(ms); return asked - before; };
    // A página lê a pasta ao abrir e se atualiza uma vez quando a leitura termina, o que um disco lento atrasa. Um relógio que se repete nunca deixa um segundo e meio quieto.
    CHECK(panel(counted) && shown(L"100 palavras hoje.") && until([&] { return looks_in(1500) == 0; }));
    minute = 1440;
    CHECK(panel(general_page) && looks_in(1000) == 0 && panel(counted) && looks_in(1000) > 5);
    CHECK(panel(general_page) && looks_in(1000) == 0 && panel(counted) && looks_in(1000) > 5);
    PostMessageW(panes::window(), WM_CLOSE, 0, 0);
    CHECK(until([] { return !panes::window(); }) && looks_in(1500) == 0);
    for (const auto* period : {week_tab, total_tab, today_tab}) { minute = 600; CHECK(panel(counted) && click(period)); }
    CHECK(device.opens == opens && device.attempts == attempts && device.closed() && created() == processes && stats::bytes_now() == bytes && scene().rest);
    return app.close();
}
} // namespace figured
