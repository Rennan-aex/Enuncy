// O teste de digitação e o tempo poupado, de G5, para privacy.cpp. O esperado da conta está no Resultado de G5 em docs/plans/g0.md, escrito antes do código.
// O que se digita aqui sai dos textos para copiar ou é inventado.
namespace typed {
using figured::block;
using figured::composed;
using figured::facts_with;
using figured::Kind;
using Stage = Trial::Stage;
constexpr auto row_new = L"Fazer o teste", row_again = L"Refazer o teste", give_up = L"Cancelar", copy_name = L"Digite aqui o texto acima", see_all = L"Ver estatísticas";
const std::wstring twelve = L"A feira da praça começa cedo. Às seis da manhã, as barracas";
std::wstring first_words(std::size_t count, std::wstring_view text) { return std::wstring(text.substr(0, words_in(text)[count - 1].end)); }
std::wstring changed(std::wstring text, std::wstring_view from, std::wstring_view to) {
    const auto at = text.find(from);
    return at == text.npos ? L"" : text.replace(at, from.size(), to);
}
// O teste inteiro de uma vez, com este tempo no fim.
Trial after(const std::wstring& text, std::uint64_t ms) {
    Trial trial;
    trial.begin();
    trial.write(text.substr(0, 1), 1000);
    if (!trial.write(text, 1000 + (std::min)(ms, std::uint64_t{59'999}))) trial.tick(1000 + ms);
    return trial;
}

bool score() {
    const auto sample = std::wstring(samples()[0]);
    CHECK(samples().size() == 3 && words_in(samples()[0]).size() == 73 && words_in(samples()[1]).size() == 70 && words_in(samples()[2]).size() == 66 && first_words(12, sample) == twelve);
    // Cada acento em duas partes.
    std::wstring apart(200, L'\0');
    apart.resize(static_cast<std::size_t>((std::max)(0, NormalizeString(NormalizationD, twelve.data(), static_cast<int>(twelve.size()), apart.data(), 200))));
    CHECK(apart.size() > twelve.size());
    const struct { std::wstring text; std::size_t right, wrong; std::uint64_t speed; } table[]{
        {twelve, 12, 0, 12},
        {L"a feira da praça começa cedo. às seis da manhã, as barracas", 12, 0, 12}, {L"A feira da praça começa cedo Às seis da manhã as barracas", 10, 2, 10}, {changed(twelve, L"cedo. ", L"cedo , "), 11, 1, 11}, {changed(twelve, L"feira", L"feira,"), 11, 1, 11}, {L"  " + changed(twelve, L"praça ", L"praça \t ") + L" ", 12, 0, 12}, {apart, 12, 0, 12},
        {L"A feira da praca comeca cedo. As seis da manha, as barracas", 8, 4, 0},
        {changed(changed(twelve, L"feira", L"fera"), L"cedo", L"sedo"), 10, 2, 10},
        {changed(twelve, L"feira da ", L"feira ") + L" já", 12, 0, 12},
        {changed(twelve, L"feira da ", L"feira da da "), 12, 1, 12},
        {L"A feira da praça começa cedo. já estão montadas e o cheiro", 12, 0, 12},
        {twelve + L" j", 12, 0, 12}, {twelve + L" j ", 12, 1, 12},
        {first_words(9, sample), 9, 0, 0}, {first_words(10, sample), 10, 0, 10}, {L"", 0, 0, 0}, {L"x", 0, 0, 0}};
    for (const auto& one : table) {
        const auto got = compare_copy(one.text, sample);
        if (got.correct != one.right || got.wrong() != one.wrong) { std::fprintf(stderr, "%s: %zu certas e %zu erradas\n", narrow(one.text).c_str(), got.correct, got.wrong()); return false; }
        CHECK(static_cast<std::size_t>(std::ranges::count(got.right, true)) == one.right);
        if (one.text.empty()) continue;
        const auto trial = after(one.text, 60'000);
        CHECK(trial.stage() == (one.speed ? Stage::done : Stage::short_one) && trial.speed() == one.speed && trial.copied() == got);
    }
    // Quem termina antes é medido pelo tempo que usou.
    CHECK(after(sample, 45'000).speed() == 97 && after(sample, 45'000).copied().correct == 73);
    auto nearly = changed(sample, L"feira", L"fera");
    CHECK(after(nearly, 45'000).speed() == 96 && after(nearly, 45'000).copied().wrong() == 1);
    nearly.back() = L' ';
    CHECK(after(nearly, 45'000).speed() == 95 && after(nearly, 45'000).copied().wrong() == 2);
    // Sem o ponto final, o texto ainda não acabou.
    CHECK(!compare_copy(sample.substr(0, sample.size() - 1), sample).whole() && !compare_copy(sample.substr(0, sample.size() - 1), sample).wrong());
    // A última palavra errada só fecha o texto com um espaço depois dela.
    CHECK(!compare_copy(changed(sample, L"casa.", L"cassa"), sample).whole() && compare_copy(changed(sample, L"casa.", L"cassa "), sample).whole());
    // Um erro, uma palavra pulada ou repetida em qualquer lugar não muda as outras. Cada tecla do caminho tem uma palavra de agora que faz sentido.
    for (const auto text : samples()) {
        const auto words = words_in(text);
        for (std::size_t i = 0; i < words.size(); ++i) {
            const auto [begin, end] = words[i];
            const std::wstring whole(text);
            const auto wrong = compare_copy(whole.substr(0, begin) + L"xyz" + whole.substr(end) + L" ", text);
            CHECK(wrong.correct == words.size() - 1 && wrong.wrong() == 1 && !wrong.right[i] && wrong.whole());
            const auto skipped = compare_copy(whole.substr(0, begin) + whole.substr((std::min)(end + 1, whole.size())), text);
            CHECK(skipped.correct == words.size() - 1 && skipped.wrong() == 0);
            const auto twice = compare_copy(whole.substr(0, end) + L" " + whole.substr(begin) + L" ", text);
            CHECK(twice.correct == words.size() && twice.wrong() == 1);
            // A palavra que se escreve agora, no começo e pela metade dela.
            CHECK(compare_copy(whole.substr(0, begin), text).at == i && compare_copy(whole.substr(0, begin + 1), text).at == i);
        }
    }
    return true;
}

bool limits() {
    Trial trial;
    CHECK(trial.stage() == Stage::none && !trial.open() && !trial.write(L"a", 1) && !trial.tick(99'999'999) && trial.stage() == Stage::none);
    trial.begin();
    // O minuto só começa na primeira tecla.
    CHECK(trial.stage() == Stage::ready && trial.sample() == samples()[0] && !trial.tick(10'000'000) && trial.stage() == Stage::ready && trial.seconds_left() == 60 && trial.copied().at == 0);
    CHECK(!trial.write(L"", 10'000'000) && trial.stage() == Stage::ready);
    CHECK(!trial.write(L"A", 20'000'000) && trial.stage() == Stage::running && trial.seconds_left() == 60);
    // Apagar tudo não para o relógio.
    CHECK(!trial.write(L"", 20'010'000) && trial.stage() == Stage::running && trial.seconds_left() == 50);
    CHECK(!trial.write(twelve, 20'059'000) && !trial.tick(20'059'999) && trial.seconds_left() == 1 && trial.tick(20'060'000) && trial.stage() == Stage::done && trial.speed() == 12 && trial.seconds_left() == 0);
    // Uma tecla depois do minuto acaba o teste, e não conta.
    trial.begin();
    CHECK(trial.sample() == samples()[1] && trial.stage() == Stage::ready && !trial.speed());
    const auto ten = first_words(10, samples()[1]), eleven = first_words(11, samples()[1]);
    CHECK(!trial.write(ten, 1) && trial.write(eleven, 60'001) && trial.speed() == 10 && trial.copied().correct == 10);
    // Com menos de dez, nada vale.
    trial.begin();
    CHECK(trial.sample() == samples()[2] && !trial.write(first_words(9, samples()[2]), 1) && trial.tick(60'001) && trial.stage() == Stage::short_one && !trial.speed() && trial.copied().correct == 9);
    trial.begin();
    CHECK(trial.sample() == samples()[0]);
    // Colar não entra, não começa o minuto, e o aviso sai com a tecla seguinte.
    trial.refuse_paste();
    CHECK(trial.pasted() && trial.stage() == Stage::ready && !trial.write(L"A", 5) && !trial.pasted());
    // Parar vale em qualquer ponto, e só nele.
    for (const auto why : {Trial::Stopped::person, Trial::Stopped::dictation}) for (const bool running : {false, true}) {
        trial.begin();
        if (running) trial.write(twelve, 1);
        const auto text = trial.sample();
        trial.stop(why);
        CHECK(trial.stage() == Stage::none && trial.stopped() == why && !trial.speed() && !trial.copied().correct && !trial.tick(99'999'999));
        trial.refuse_paste();
        CHECK(!trial.pasted());
        trial.begin();
        CHECK(trial.sample() != text && trial.stopped() == Trial::Stopped::no);
    }
    auto done = after(twelve, 60'000);
    done.stop(Trial::Stopped::dictation);
    CHECK(done.stage() == Stage::done && done.speed() == 12);
    // O texto inteiro de uma vez vale um segundo, e um relógio que voltou não quebra a conta.
    CHECK(after(std::wstring(samples()[0]), 0).speed() == 73 * 60);
    trial.begin();
    trial.write(L"A", 50'000);
    CHECK(!trial.tick(10) && trial.seconds_left() == 60);
    // Um campo cheio de repetições não trava.
    std::wstring crowded;
    while (crowded.size() < PanelWindow::longest_copy) crowded += L"a ";
    const auto from = GetTickCount64();
    for (int i = 0; i < 100; ++i) compare_copy(crowded, samples()[0]);
    CHECK(GetTickCount64() - from < 5000);
    return true;
}

Sum minutes(std::uint64_t words, std::uint64_t effort) { return {words, 1, effort * 30'000, effort * 60'000}; }
bool gain() {
    CHECK(!saved_ms(minutes(750, 8), 0) && saved_ms(minutes(400, 4), 40) == 6 * 60'000);
    const std::tuple<std::uint64_t, std::uint64_t, std::uint64_t, const wchar_t*> table[]{{750, 8, 0, nullptr}, {750, 8, 42, L"10 min"}, {4870, 51, 42, L"1 h 05 min"}, {87'660, 947, 42, L"19 h"}, {87'660, 947, 44, L"17 h"}, {87'660, 947, 112, L""},
        // As beiradas do arredondamento e do ganho.
        {40, 0, 40, L"1 min"}, {39, 0, 40, L""}, {40, 1, 40, L""}, {360, 0, 40, L"9 min"}, {440, 0, 40, L"10 min"}, {2300, 0, 40, L"1 h"}, {2440, 0, 40, L"1 h"}, {23'800, 0, 40, L"9 h 55 min"}, {24'000, 0, 40, L"10 h"}, {4'000'000, 0, 40, L"1.667 h"}};
    for (const auto& [words, effort, speed, wanted] : table) {
        Figures f;
        f.total = minutes(words, effort);
        f.days[eve] = f.weeks[week_of(eve)] = f.total;
        f.hours_day = f.since = eve;
        if (speed) f.typing = {speed, eve - 40};
        for (const auto period : {Period::today, Period::week, Period::total}) {
            const auto now = composed(facts_with(f), period);
            const auto& pairs = block(now, Kind::metrics)->pairs;
            const auto found = std::ranges::find(pairs, L"poupados, em estimativa", [](const auto& pair) { return pair[1]; });
            const bool gained = wanted && *wanted;
            if (gained != (found != pairs.end()) || (gained && (*found)[0] != wanted)) { std::fprintf(stderr, "%llu palavras a %llu: %s\n", words, speed, found == pairs.end() ? "nada" : narrow((*found)[0]).c_str()); return false; }
            // Sempre como estimativa. Sem ganho, a página diz isso, e sem teste só há o convite.
            CHECK(std::ranges::any_of(now, [](const auto& one) { return one.detail.find(L"É uma estimativa.") != one.detail.npos; }) == gained && (block(now, Kind::no_gain) != nullptr) == (wanted && !*wanted));
            const auto* row = block(now, Kind::row);
            CHECK(row && row->buttons.size() == 1 && row->buttons[0].act == PanelAct::start_typing && row->buttons[0].enabled && row->note.empty());
            if (speed) CHECK(row->title == L"Teste de digitação" && row->detail == figured::dots(speed) + L" palavras por minuto, em 14 de novembro. Vale o último teste." && row->buttons[0].text == row_again);
            else CHECK(row->title == L"Faça o teste para estimar o tempo poupado" && row->buttons[0].text == row_new);
        }
    }
    // Refazer muda toda a estimativa de uma vez, e um período sem palavras não afirma nada.
    Figures f;
    f.total = minutes(4870, 51), f.weeks[week_of(eve)] = f.total, f.hours_day = f.since = eve, f.typing = {1, eve};
    auto now = composed(facts_with(f));
    CHECK(!block(now, Kind::no_gain) && block(now, Kind::metrics)->pairs.size() == 3 && block(now, Kind::row)->detail == L"1 palavra por minuto, hoje. Vale o último teste.");
    // Um ano sozinho usa o tempo só dele.
    f = {};
    f.since = eve - 700, f.hours_day = eve, f.typing = {42, eve};
    f.weeks[week_of(eve - 700)] = minutes(4200, 40), f.weeks[week_of(eve - 300)] = minutes(8400, 90), f.weeks[week_of(eve)] = minutes(420, 4);
    f.total = minutes(13'020, 134);
    const auto years = block(composed(facts_with(f), Period::total), Kind::years)->years;
    CHECK(years.size() >= 3);
    const auto one_year = composed(facts_with(f), FiguresView{.period = Period::total, .year = date_of(eve - 700).year});
    CHECK(block(one_year, Kind::metrics)->pairs.size() >= 3 && std::ranges::any_of(block(one_year, Kind::metrics)->pairs, [](const auto& pair) { return pair[0] == L"1 h" && pair[1] == L"poupados, em estimativa"; }));

    // Com um ditado aberto ou o microfone em uso, o teste não começa.
    for (const bool dictating : {true, false}) {
        auto taken = facts_with(f);
        (dictating ? taken.dictating : taken.look.listening) = true;
        CHECK(!block(composed(taken), Kind::row)->buttons[0].enabled);
    }
    // Sem nenhum ditado, o convite continua lá.
    CHECK(block(composed(facts_with({})), Kind::row)->buttons[0].text == row_new);

    // A página do resultado, com e sem ganho, sem ditados, curto demais e com o anterior.
    const auto page_of = [&](const Trial& trial, const Figures& figures) {
        std::wstring all;
        for (const auto& one : composed(facts_with(figures), FiguresView{.trial = trial})) { all += one.title + L" " + one.detail + L" "; for (const auto& b : one.buttons) all += L"[" + b.text + L"] "; }
        return all;
    };
    f = {};
    f.total = minutes(87'660, 947);
    const auto has = [](const std::wstring& all, std::initializer_list<const wchar_t*> parts) { return std::ranges::all_of(parts, [&](const auto* part) { return all.find(part) != all.npos; }); };
    const auto good = after(changed(changed(first_words(46, samples()[0]), L"feira", L"fera"), L"cedo", L"sedo"), 60'000);
    CHECK(good.speed() == 44 && has(page_of(good, f), {L"44 palavras certas por minuto.", L"2 palavras com erro ficaram fora da conta. Vale o último teste, e o que você digitou já sumiu.", L"Cerca de 17 h poupados até agora, em estimativa.", L"[Ver estatísticas] [Refazer o teste]"}));
    CHECK(has(page_of(after(std::wstring(samples()[0]), 39'000), f), {L"112 palavras certas", L"Nenhuma palavra com erro.", L"Ainda sem tempo poupado. Pela estimativa, digitar nessa velocidade teria levado o mesmo tempo que ditar, ou menos."}));
    CHECK(has(page_of(good, {}), {L"A estimativa do tempo poupado aparece depois do primeiro ditado."}) && !has(page_of(good, {}), {L"Cerca de"}));
    const auto few = after(first_words(6, samples()[0]), 60'000);
    CHECK(has(page_of(few, f), {L"Poucas palavras para medir", L"6 palavras saíram certas, e o teste precisa de pelo menos dez. Nada foi guardado.", L"[Refazer o teste] [Voltar]"}) && !has(page_of(few, f), {L"anterior"}));
    f.typing = {42, eve};
    CHECK(has(page_of(few, f), {L"O resultado anterior, de 42 palavras por minuto, continua valendo."}) && has(page_of(after(L"A", 60'000), f), {L"Uma palavra saiu certa,"}) && has(page_of(after(L"x", 60'000), f), {L"Nenhuma palavra saiu certa,"}));

    // A primeira hora poupada, uma palavra antes, na conta exata, e a 18ª conquista.
    const auto hour_of = [&](const Figures& figures) { const auto all = composed(facts_with(figures), FiguresView{.prizes = true}); return block(all, Kind::prizes, 1)->prizes[3]; };
    for (const std::uint64_t words : {2399u, 2400u}) {
        Tally tally;
        Around around{.now = {eve - 2, 600}, .effort_ms = 0, .count = 1};
        tally.settle({.order = 1, .act = Act::insert, .outcome = Outcome::inserted}, {1, words, 60'000}, around);
        CHECK(hour_of(tally.figures()).title == L"Primeira hora poupada" && hour_of(tally.figures()).note == L"Precisa do teste de digitação");
        tally.test({40, eve});
        CHECK(tally.figures().reached.contains({Mark::hour, 1}) == (words == 2400));
        if (words == 2400) CHECK(hour_of(tally.figures()).state == PanelPrize::State::got && hour_of(tally.figures()).detail == L"Em estimativa" && hour_of(tally.figures()).note == L"24 de dezembro");
        else CHECK(hour_of(tally.figures()).state == PanelPrize::State::later && hour_of(tally.figures()).note == L"Ainda não");
        // O que já veio não sai com um teste mais rápido.
        tally.test({400, eve + 1});
        CHECK(tally.figures().reached.contains({Mark::hour, 1}) == (words == 2400) && tally.figures().typing == (Best{400, eve + 1}));
    }
    return true;
}

// A velocidade na conta e no arquivo. Ela nunca muda os outros números, e eles nunca a tiram.
bool records() {
    const auto without = [](Figures f) { f.typing = {}; f.reached.erase({Mark::hour, 1}); return f; };
    Tally tally;
    Around around{.now = {eve, 600}, .effort_ms = 60'000, .count = 1};
    const auto settle = [&](Id serial, std::uint64_t words, Act act = Act::insert) { around.typing = tally.figures().typing.value; tally.settle({.order = serial * 10 + static_cast<Id>(act), .act = act, .outcome = Outcome::inserted}, {serial, words, 30'000}, around); };
    settle(1, 5000);
    const auto before = tally.figures();
    const auto step = tally.step();
    tally.test({0, eve}), tally.test({40, 0});
    CHECK(tally.figures() == before && tally.step() == step);
    tally.test({40, eve});
    CHECK(tally.step() != step && tally.figures().typing == (Best{40, eve}) && tally.figures().reached.contains({Mark::hour, 1}) && without(tally.figures()) == before);
    settle(2, 70);
    CHECK(tally.figures().total.words == 5070 && tally.figures().typing == (Best{40, eve}));
    // O arquivo guarda tudo, e um de G3, sem o campo, continua valendo.
    const Record record{tally.figures(), tally.given()};
    const auto text = encode_record(record);
    CHECK(decode_record(text) == record && text.find("\"typing\":{\"speed\":40,\"day\":\"2026-12-24\"}") != text.npos);
    const auto older = encode_record({without(tally.figures()), tally.given()});
    CHECK(older.find("typing") == older.npos && decode_record(older) == Record(without(tally.figures()), tally.given()));
    for (const auto* bad : {"{}", "{\"speed\":40}", "{\"day\":\"2026-12-24\"}", "{\"speed\":0,\"day\":\"2026-12-24\"}", "{\"speed\":10001,\"day\":\"2026-12-24\"}", "{\"speed\":\"40\",\"day\":\"2026-12-24\"}", "{\"speed\":40,\"day\":\"2026-13-24\"}",
        "{\"speed\":40,\"day\":\"2026-12-24\",\"text\":\"a\"}", "{\"speed\":40,\"speed\":41,\"day\":\"2026-12-24\"}", "40", "[40]"}) CHECK(!decode_record(stats::replaced(text, "{\"speed\":40,\"day\":\"2026-12-24\"}", bad)));
    // O disco mudou por fora. O que já tinha ido para lá vale como está escrito, e o que não foi continua valendo.
    const auto now = tally.figures();
    tally.wrote(tally.step());
    auto outside = now;
    outside.typing = {55, eve - 1}, outside.total.words += 1000;
    tally.rebase(outside, tally.given());
    CHECK(tally.figures().typing == (Best{55, eve - 1}) && tally.figures().total.words == now.total.words + 1000);
    tally.test({60, eve});
    outside.typing = {70, eve - 1};
    tally.rebase(outside, tally.given());
    CHECK(tally.figures().typing == (Best{60, eve}) && tally.figures().total.words == now.total.words + 1000);
    settle(3, 30);
    CHECK(tally.figures().typing == (Best{60, eve}) && tally.figures().total.words == now.total.words + 1030);
    // O arquivo sumiu: o teste que não tinha ido fica, e o que já tinha ido sai com ele.
    tally.lose();
    CHECK(tally.figures().typing == (Best{60, eve}) && tally.figures().total.words == 30);
    tally.wrote(tally.step());
    tally.lose();
    CHECK(tally.figures().typing == Best{} && !tally.figures().total.words);
    tally.test({60, eve});
    tally.clear();
    CHECK(tally.figures() == Figures{});
    return true;
}

// ---------- com a janela ----------

void write_out(std::wstring_view text) { for (const auto c : text) PostMessageW(panes::window(), WM_CHAR, c, 1); }
bool started(const wchar_t* button) { return click(button) && focused(copy_name) && value(copy_name).empty(); }
bool wrote_down(std::wstring_view text) { write_out(text); return until([&] { return value(copy_name) == text; }); }
// O texto inteiro acaba o teste antes do minuto.
bool whole_test(const wchar_t* button, std::size_t sample) { if (!started(button)) return false; write_out(samples()[sample]); return shown(L"palavras certas por minuto."); }

// O que foi digitado não vai para o disco, a página ou a memória do leitor de tela, e o teste não abre o microfone.
bool secret() {
    CHECK(figured::begin_with(stats::sample()));
    learning::Place place;
    CHECK(place.good);
    Opened app;
    const auto invented = L"bergamota zepelim";
    CHECK(up() && panel(counted) && there(row_new));
    const int opens = device.opens, attempts = device.attempts;
    const auto bytes = stats::bytes_now();
    const auto files = disk().size();
    const auto clean = [&] { return stats::bytes_now() == bytes && disk().size() == files && !legible(L"bergamota") && !legible(L"zepelim") && !panes::says(L"bergamota"); };
    // Desistir, por Esc e pelo botão.
    CHECK(started(row_new) && panes::says(L"O tempo ainda não começou, 1:00") && wrote_down(invented) && until([] { return panes::says(L"Tempo restante, "); }) && !legible(L"bergamota"));
    key(VK_ESCAPE);
    CHECK(shown(L"Teste cancelado. Nada foi guardado.") && focused(row_new) && clean());
    CHECK(started(row_new) && panes::says(L"O trem para a serra") && wrote_down(invented) && click(give_up) && shown(L"Teste cancelado. Nada foi guardado.") && clean());
    // Colar pelo leitor de tela não entra.
    CHECK(started(row_new) && panes::says(L"Na oficina do bairro") && !put(copy_name, invented) && shown(L"Colar não vale. O teste mede a sua digitação.") && value(copy_name).empty() && panes::says(L"O tempo ainda não começou"));
    // Trocar de página.
    CHECK(wrote_down(invented) && panel(general_page) && panel(counted) && there(row_new) && !panes::says(L"cancelado") && clean());
    // Fechar a janela.
    CHECK(started(row_new) && wrote_down(invented));
    PostMessageW(panes::window(), WM_CLOSE, 0, 0);
    CHECK(until([] { return !panes::window(); }) && panel(counted) && there(row_new) && !panes::says(L"cancelado") && clean());
    CHECK(device.opens == opens && device.attempts == attempts && device.closed());
    // Começar um ditado. Enquanto ele está aberto, o teste não começa.
    CHECK(started(row_new) && wrote_down(invented) && learning::talk() && shown(L"Um ditado começou, e o teste foi cancelado. Nada foi guardado.") && !panes::enabled(row_new) && clean());
    press(cancel);
    CHECK(resting() && until([] { return panes::enabled(row_new); }) && clean());
    // Do começo ao fim. No arquivo entram só a velocidade e a data.
    const int now_open = device.opens;
    CHECK(whole_test(row_new, 2) && until([] { const auto now = stats::numbers(); return now && now->figures.typing.value; }) && device.opens == now_open);
    auto left = stats::numbers()->figures;
    CHECK(left.typing.day == eve && left.typing.value >= 66 && left.typing.value <= 66 * 60 && stats::bytes_now().find("typing") != std::string::npos);
    left.typing = {}, left.reached.erase({Mark::hour, 1});
    CHECK(left == stats::sample().figures && disk().size() == files);
    for (const auto* part : {L"martelo", L"parafusos", L"cadeiras"}) CHECK(!legible(part) && !panes::says(part));
    return app.close();
}

// Guardar a velocidade não perde nada do que já existe, com o arquivo livre, preso, mudado por fora ou apagado.
bool kept() {
    CHECK(figured::begin_with(stats::sample()));
    learning::Place place;
    CHECK(place.good);
    const auto typing = [] { const auto now = stats::numbers(); return now ? now->figures.typing : Best{}; };
    {
        Opened app;
        CHECK(up() && panel(counted) && stats::one() && stats::holds(1611, 3));
        const auto listener = panes::listen();
        CHECK(listener && whole_test(row_new, 0) && until([&] { return typing().value > 0; }) && stats::holds(1611, 3));
        CHECK(click(see_all) && there(row_again) && panes::says(L" palavras por minuto, hoje. Vale o último teste."));
        CHECK(stats::one() && stats::holds(1622, 4) && stats::undo() && stats::holds(1611, 3) && typing().value && confirmed() && stats::holds(1622, 4));
        // Preso por outro programa: a página diz, e o teste e o ditado chegam ao disco quando ele sair.
        const auto first = typing();
        const auto before = stats::bytes_now();
        const auto by = hold(file(Store::statistics));
        CHECK(by != INVALID_HANDLE_VALUE);
        Sleep(20);
        CHECK(whole_test(row_again, 1) && shown(L"Não deu para guardar") && stats::one() && stats::bytes_now() == before);
        CloseHandle(by);
        CHECK(click(L"Tentar de novo") && stats::holds(1633, 5) && until([&] { return typing() != first && typing().value; }));
        const auto second = typing();
        // Mudado à mão: vale o que a pessoa escreveu, e o próximo teste só troca a velocidade.
        write_bytes(file(Store::statistics), stats::replaced(stats::bytes_now(), "\"words\":1633,\"dictations\":5", "\"words\":2633,\"dictations\":5"));
        CHECK(click(see_all) && whole_test(row_again, 2) && until([&] { return typing() != second && typing().value; }) && stats::holds(2633, 5));
        CHECK(app.close() && stats::holds(2633, 5, 0));
    }
    const auto latest = typing();
    {
        // Sair logo depois do resultado também guarda.
        Opened app;
        CHECK(up() && panel(counted) && shown(L" palavras por minuto, hoje. Vale o último teste.") && stats::holds(2633, 5, 0) && typing() == latest);
        CHECK(whole_test(row_again, 0) && app.close());
    }
    CHECK(typing().value && stats::holds(2633, 5, 0));
    {
        // Desligar e manter não muda nada. Apagar em Privacidade tira também a velocidade.
        Opened app;
        CHECK(up() && panel(privately) && flip(stats::key_name) && click(L"Manter guardado") && gone(L"Manter guardado") && typing().value && flip(stats::key_name));
        CHECK(panel(counted) && there(row_again) && panel(privately) && until([] { return there(stats::erase_name); }) && click(stats::erase_name) && focused(L"Cancelar") && click(L"Apagar") && until(stats::nothing));
        CHECK(panel(counted) && there(row_new) && panes::says(L"Ainda sem números"));
        // Sem nenhum ditado, o teste já vale.
        CHECK(whole_test(row_new, 0) && panes::says(L"A estimativa do tempo poupado aparece depois do primeiro ditado.") && until([&] { return typing().value > 0; }) && stats::one() && stats::holds(stats::said, 1) && typing().value && app.close());
    }
    return true;
}

// O minuto inteiro na página, com o relógio do teste. A janela não aparece.
double clock_now = 0;
bool page() {
    Kit kit;
    CHECK(kit.create());
    PanelWindow panel(kit);
    std::vector<std::uint64_t> speeds;
    panel.typed_speed = [&](std::uint64_t speed) { speeds.push_back(speed); };
    clock_now = 100;
    Figures f;
    f.total = minutes(87'660, 947), f.days[eve] = f.weeks[week_of(eve)] = minutes(750, 8), f.hours_day = f.since = eve;
    auto facts = facts_with(f);
    CHECK(panel.open(PanelPage::figures, facts, Theme::light, {.screen = false, .dpi = 96, .colors = light_palette(), .size = {960, 680}, .clock = [] { return clock_now; }}));
    const auto send = [&](UINT message, WPARAM w) { SendMessageW(panel.window(), message, w, 1); };
    const auto act = [&](PanelAct one) { send(WM_APP + 2, static_cast<WPARAM>(one)); };
    const auto write = [&](std::wstring_view text) { for (const auto c : text) send(WM_CHAR, c); };
    const auto tick = [&] { send(WM_TIMER, 0xF404); };
    const auto says = [&](std::wstring_view part) { return std::ranges::any_of(panel.nodes(), [&](const auto& n) { return n.name.find(part) != n.name.npos; }); };
    const auto held = [](int code, bool on, auto&& go) { BYTE board[256]{}; GetKeyboardState(board); board[code] = on ? 0x80 : 0; SetKeyboardState(board); go(); board[code] = 0; SetKeyboardState(board); };
    const auto calm = [] { Sleep(850); };

    act(PanelAct::start_typing);
    CHECK(panel.trial().stage() == Stage::ready && panel.focused() == PanelWindow::copy_field && says(L"O tempo ainda não começou, 1:00"));
    clock_now = 500;
    tick();
    CHECK(panel.trial().stage() == Stage::ready);
    // Da área de transferência nada entra, e para ela nada sai.
    const auto sequence = GetClipboardSequenceNumber();
    held(VK_CONTROL, true, [&] { send(WM_KEYDOWN, 'V'); });
    CHECK(panel.typed().empty() && panel.trial().stage() == Stage::ready && says(L"Colar não vale."));
    write(L"A feira");
    CHECK(panel.typed() == L"A feira" && !says(L"Colar não vale.") && says(L"Tempo restante, 1:00"));
    held(VK_SHIFT, true, [&] { send(WM_KEYDOWN, VK_INSERT); });
    CHECK(panel.typed() == L"A feira" && says(L"Colar não vale."));
    held(VK_CONTROL, true, [&] { for (const WPARAM code : {'A', 'C', 'X', 'Z'}) send(WM_KEYDOWN, code); });
    held(VK_SHIFT, true, [&] { send(WM_KEYDOWN, VK_DELETE); });
    CHECK(GetClipboardSequenceNumber() == sequence && panel.typed().empty() && panel.trial().stage() == Stage::running);
    // As teclas de edição. Enter vale um espaço.
    write(L"A feira");
    send(WM_KEYDOWN, VK_RETURN);
    write(L"dx");
    send(WM_KEYDOWN, VK_BACK);
    write(L"a praça");
    CHECK(panel.typed() == L"A feira da praça");
    send(WM_KEYDOWN, VK_HOME);
    CHECK(panel.typing() == Range{});
    send(WM_KEYDOWN, VK_DELETE);
    write(L"A");
    send(WM_KEYDOWN, VK_END);
    CHECK((panel.typed() == L"A feira da praça" && panel.typing() == Range{16, 16}));
    // O tempo anda, e a página acompanha.
    clock_now = 538;
    tick();
    CHECK(says(L"Tempo restante, 0:22") && panel.trial().seconds_left() == 22);
    // O texto passa do campo, e o cursor sobe e desce por ele.
    write(L" começa cedo. Às seis da manhã, as barracas já estão montadas e o cheiro de pão quente chega até a esquina. Marina compra tomate, queijo e um maço de coentro. Depois senta no banco perto da fonte e toma");
    const auto end = panel.typing().begin;
    send(WM_KEYDOWN, VK_UP);
    const auto above = panel.typing().begin;
    CHECK(above < end && above > 20);
    send(WM_KEYDOWN, VK_DOWN);
    CHECK(panel.typing().begin > above && panel.typing().begin <= end);
    Image image;
    CHECK(panel.still(image));
    // Uma tecla depois do minuto acaba o teste. O texto some, e quem ainda digita não aperta o botão.
    send(WM_KEYDOWN, VK_END);
    const auto counted_words = panel.trial().copied().correct;
    clock_now = 560.5;
    write(L" u");
    CHECK(panel.trial().stage() == Stage::done && speeds == std::vector<std::uint64_t>{counted_words} && counted_words == 43 && panel.typed().empty());
    CHECK(panel.focused() == static_cast<int>(PanelAct::leave_typing) && says(L"43 palavras certas por minuto.") && !says(L"coentro"));
    send(WM_KEYDOWN, VK_SPACE), send(WM_KEYDOWN, VK_RETURN);
    CHECK(panel.trial().stage() == Stage::done);
    calm();
    send(WM_KEYDOWN, VK_RETURN);
    CHECK(panel.trial().stage() == Stage::none && speeds.size() == 1 && panel.focused() == static_cast<int>(PanelAct::period_today));

    // Curto demais: nada é entregue, e Esc volta para a página antes de fechar a janela.
    act(PanelAct::start_typing);
    write(L"O trem");
    clock_now += 60;
    tick();
    CHECK(panel.trial().stage() == Stage::short_one && speeds.size() == 1 && says(L"2 palavras saíram certas") && panel.focused() == static_cast<int>(PanelAct::start_typing) && panel.typed().empty());
    send(WM_KEYDOWN, VK_ESCAPE);
    CHECK(panel.window() && panel.trial().stage() == Stage::none && !says(L"Nada foi guardado"));
    // Cada jeito de parar.
    const auto open_again = [&] { act(PanelAct::start_typing); write(L"zepelim"); return panel.trial().stage() == Stage::running && panel.typed() == L"zepelim"; };
    const auto stopped = [&] { return !panel.trial().open() && panel.typed().empty() && speeds.size() == 1 && !says(L"zepelim"); };
    CHECK(open_again());
    send(WM_KEYDOWN, VK_ESCAPE);
    CHECK(panel.window() && stopped() && says(L"Teste cancelado.") && panel.focused() == static_cast<int>(PanelAct::start_typing));
    CHECK(open_again());
    act(static_cast<PanelAct>(PanelWindow::tab0 + static_cast<int>(PanelPage::figures)));
    CHECK(stopped() && says(L"Teste cancelado."));
    CHECK(open_again());
    panel.go(PanelPage::general);
    CHECK(stopped());
    panel.go(PanelPage::figures);
    CHECK(!says(L"cancelado"));
    for (const int which : {0, 1, 2, 3}) {
        CHECK(open_again());
        auto next = facts;
        if (which == 0) next.dictating = true;
        if (which == 1) next.look.listening = true;
        if (which == 2) next.figures.on = false;
        if (which == 3) next.figures.numbers = nullptr;
        panel.show(next);
        CHECK(stopped() && says(L"Um ditado começou, e o teste foi cancelado.") == (which < 2));
        act(PanelAct::start_typing);
        CHECK(!panel.trial().open());
        panel.show(facts);
    }
    // Um ditado contado no meio não acontece, mas outra mudança da página não mexe no teste.
    CHECK(open_again());
    auto next = facts;
    next.startup = !next.startup, next.figures.unsaved = true;
    panel.show(next);
    CHECK(panel.trial().stage() == Stage::running && panel.typed() == L"zepelim" && panel.focused() == PanelWindow::copy_field && !says(L"Não deu para guardar"));
    // O campo tem um limite, e o texto cheio cabe na conta.
    for (std::size_t i = 0; i < PanelWindow::longest_copy + 50; ++i) send(WM_CHAR, i % 40 ? L'a' : L' ');
    CHECK(panel.typed().size() == PanelWindow::longest_copy && panel.still(image));
    panel.close();
    CHECK(panel.typed().empty() && speeds.size() == 1);
    return true;
}
} // namespace typed
