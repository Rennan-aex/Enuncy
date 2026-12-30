// As notas e o som de conquista, de G6, para privacy.cpp. As contas são fictícias, e o motor falso diz sempre a mesma frase, de 11 palavras.
namespace prized {
using learning::bubble;
using learning::noted;
constexpr auto tell_key = L"Avisar conquistas";

// Uma conta com tantas palavras no total e hoje. O que ficou para trás já foi alcançado.
Record count(std::uint64_t total, std::uint64_t now = 0) {
    Record made;
    auto& f = made.figures;
    f.total = {total, 9, total * 450, total * 600};
    f.since = eve - 3;
    f.active_days = now ? 2 : 1, f.streak = 1, f.streak_day = now ? eve : eve - 3;
    if (now) f.days[eve] = {now, 1, now * 450, now * 600}, f.hours_day = eve, f.hours[9] = now;
    f.weeks[week_of(eve)] = f.total;
    f.longest = {40, eve - 3}, f.busiest = {(std::max)(total, std::uint64_t{1}), eve - 3}, f.steady = {1, eve - 3};
    f.reached[{Mark::first, 1}] = eve - 3;
    if (total > 100'000) f.reached[{Mark::thousand, 1000}] = eve - 3;
    for (const auto mark : total_marks()) if (mark <= total) f.reached[{Mark::total, mark}] = eve - 3;
    return made;
}
void put(const Record& record) { write_bytes(file(Store::statistics), encode_record(record)); }
std::string dressed(bool compact, bool audible = false, bool warnings = true, bool notes = true) {
    return std::format(R"({{"version":1,"theme":"system","compact":{},"width":660,"height":0,"openAsLeft":true{},"sounds":{},"soundDictation":true,"soundWindow":true,"soundWarnings":{},"soundPanels":true}})", compact, notes ? "" : R"(,"successNotes":false)", audible, warnings);
}
// Os sons que tocaram, na ordem, e se algum saiu com o microfone aberto.
std::mutex ringing;
std::vector<Cue> rung;
std::atomic<int> astray = 0;
bool ring(const BYTE* wave) {
    static const auto known = [] { std::vector<std::vector<BYTE>> all; for (int i = 0; i < cue_count; ++i) all.push_back(cue_wave(static_cast<Cue>(i))); return all; }();
    if (!wave) return true;
    for (int i = 0; i < cue_count; ++i) if (!std::memcmp(known[i].data(), wave, known[i].size())) {
        std::lock_guard lock(ringing);
        rung.push_back(static_cast<Cue>(i));
        if (rung.back() == Cue::achieved && !device.closed()) ++astray;
        break;
    }
    return true;
}
std::ptrdiff_t rang(Cue cue) { std::lock_guard lock(ringing); return std::ranges::count(rung, cue); }
void silence() { std::lock_guard lock(ringing); rung.clear(); }
// Toda nota à vista que não é o resultado da entrega.
std::set<std::wstring> others() {
    std::set<std::wstring> seen;
    bubble({}, &seen);
    // A janela que se fecha some aos poucos em outra, sem título. Uma nota sempre diz algo.
    std::erase_if(seen, [](const auto& one) { return one.empty() || one.starts_with(L"Inserido") || one.starts_with(L"Copiado") || one == L"Confirmado" || one == L"Ditado cancelado"; });
    return seen;
}
// Mais do que uma nota demoraria. Nenhuma outra aparece nesse tempo.
bool quiet(ULONGLONG ms = 1500) {
    const auto end = GetTickCount64() + ms;
    while (GetTickCount64() < end) {
        if (const auto seen = others(); !seen.empty()) { std::fprintf(stderr, "apareceu: %s\n", narrow(*seen.begin()).c_str()); return false; }
        Sleep(10);
    }
    return true;
}
unsigned given() { const auto now = stats::numbers(); return now ? now->given.count : 0; }
bool begin(const Record& record, const std::string& look, std::map<std::string, std::string> chosen = {}) {
    chosen["statistics"] = "true";
    today = eve;
    CHECK(learning::begin(chosen));
    adjust = [before = adjust](Shell& shell) { before(shell); shell.sound = ring; };
    write_bytes(file(Store::look), look);
    fs::remove(file(Store::dictionary));
    put(record);
    silence();
    astray = 0;
    return true;
}

// O que cada nota diz, sem janela.
bool texts() {
    const auto says = [](Prize prize, std::uint64_t words, std::uint64_t day, Glyph glyph, std::wstring_view title, std::wstring_view detail) {
        const auto note = prize_note(prize, words, day);
        if (note.glyph == glyph && note.title == title && note.detail == detail && note.button.empty() && note.fine && !note.attention) return true;
        std::fprintf(stderr, "%s / %s\n", narrow(note.title).c_str(), narrow(note.detail).c_str());
        return false;
    };
    CHECK(says({Mark::first, 1}, 11, 11, Glyph::medal, L"Seu primeiro ditado", L"11 palavras contadas") && says({Mark::first, 1}, 1, 1, Glyph::medal, L"Seu primeiro ditado", L"1 palavra contada"));
    CHECK(says({Mark::thousand, 1000}, 11, 1012, Glyph::medal, L"Primeiro dia com mil palavras", L"1.012 palavras hoje"));
    CHECK(says({Mark::streak, 7}, 11, 11, Glyph::calendar, L"Sete dias seguidos", L"Você ditou em todos eles"));
    CHECK(says({Mark::terms, 100}, 11, 11, Glyph::medal, L"Cem termos aprendidos", L"Todos estão no seu dicionário"));
    CHECK(says({Mark::hour, 1}, 11, 11, Glyph::medal, L"Primeira hora poupada", L"Em estimativa, pelo seu teste de digitação"));
    CHECK(says({Mark::million, 1'000'000}, 11, 11, Glyph::medal, L"Um milhão de palavras", L"Cerca de dez romances"));
    CHECK(says({Mark::record, 1240, 1105}, 11, 1240, Glyph::star, L"Novo recorde do dia", L"1.240 palavras. O anterior era 1.105"));
    CHECK(says({Mark::total, 5000}, 11, 11, Glyph::flag, L"5.000 palavras no total", L"Cerca de um conto curto") && says({Mark::day, 750}, 11, 755, Glyph::flag, L"750 palavras hoje", L"Cerca de um artigo de jornal"));
    for (const auto mark : total_marks()) if (mark < 1'000'000) CHECK(prize_note({Mark::total, mark}, 1, 1).detail.starts_with(L"Cerca de "));
    for (const auto mark : day_marks()) CHECK(prize_note({Mark::day, mark}, 1, 1).detail.starts_with(L"Cerca de "));
    return true;
}
struct Case { const wchar_t* title; Record before; bool lesson = false; };
std::vector<Case> cases() {
    auto week = count(300);
    week.figures.streak = 6, week.figures.streak_day = eve - 1, week.figures.active_days = 6;
    auto best = count(800, 95);
    best.figures.active_days = 8, best.figures.busiest = {100, eve - 1};
    auto hour = count(300);
    hour.figures.typing = {5, eve - 1}, hour.figures.total.effort_ms = 60'000;
    return {{L"Seu primeiro ditado", {}}, {L"50 palavras no total", count(45)}, {L"250 palavras hoje", count(300, 245)}, {L"Primeiro dia com mil palavras", count(3000, 995)}, {L"Sete dias seguidos", week},
        {L"Cem termos aprendidos", count(300), true}, {L"Primeira hora poupada", hour}, {L"Um milhão de palavras", count(999'995)}, {L"Novo recorde do dia", best}};
}
bool notes(bool compact) {
    CHECK(texts());
    learning::Place place;
    CHECK(place.good);
    for (const auto& one : cases()) {
        CHECK(begin(one.before, dressed(compact), {{"learning", "true"}}) && (one.before == Record{} || decode_record(encode_record(one.before))));
        // No modo pequeno não há como corrigir. Os cem já estão no dicionário, e qualquer ditado os conta.
        const bool teach = one.lesson && !compact;
        if (one.lesson) {
            std::vector<Term> many;
            for (int i = 0; i < 99 + compact; ++i) many.push_back({.spelling = L"Termo " + std::to_wstring(i), .learned = eve - 2});
            write_bytes(file(Store::dictionary), *encode_words(*Words::of(std::move(many))));
        }
        std::fprintf(stderr, "%s\n", narrow(one.title).c_str());
        Opened app;
        CHECK(up() && learning::talk() && (!teach || learning::fix(L"Cauê", L"Kauê")) && others().empty());
        for (int i = 0; i < 5; ++i) press(confirm);
        // Primeiro o resultado, e a nota perto de meio segundo depois.
        const auto result = [&] { return compact ? scene().rest && scene().note.has_value() : bubble(L"Inserido") != nullptr; };
        CHECK(until([&] { return result() || bubble(one.title); }) && !bubble(one.title));
        const auto from = GetTickCount64();
        CHECK(noted(one.title, 6000) && GetTickCount64() - from >= 400 && resting());
        // Uma vez só: outro ditado não a repete.
        CHECK(learning::talk(L"Falei com o") && confirmed() && until([] { return others().empty(); }) && quiet() && given() == 1 && app.close());
    }
    return true;
}
bool note() { return notes(false); }
bool note_small() { return notes(true); }

// Nada aparece fora da hora: parado, na virada do dia, com os painéis abertos ou com a chave desligada.
bool still() {
    learning::Place place;
    CHECK(place.good && begin(count(45), dressed(false, true)));
    {
        Opened app;
        CHECK(up() && quiet());
        today = eve + 1;
        PostMessageW(::tray, WM_TIMER, 8, 0);
        CHECK(quiet());
        today = eve;
        // Com os painéis abertos, a página mostra o marco, e nenhuma nota vem, nem depois de fechar.
        CHECK(panel(counted) && shown(L"45 palavras") && stats::one() && quiet() && shown(L"Próximo marco, 100 palavras") && given() == 0);
        PostMessageW(panes::window(), WM_CLOSE, 0, 0);
        CHECK(until([] { return !panes::window(); }) && stats::one() && quiet() && !rang(Cue::achieved) && app.close());
    }
    // A chave vale na hora, fica no arquivo e volta ligada.
    CHECK(begin(count(45), dressed(false, true)));
    {
        Opened app;
        CHECK(up() && panel(counted) && panes::on(tell_key) && flip(tell_key) && until([] { return !on_disk().prizes; }) && !panes::on(tell_key));
        PostMessageW(panes::window(), WM_CLOSE, 0, 0);
        CHECK(until([] { return !panes::window(); }) && stats::one() && quiet() && !rang(Cue::achieved) && given() == 0 && app.close());
    }
    put(count(45));
    {
        Opened app;
        CHECK(up() && stats::one() && quiet() && panel(counted) && !panes::on(tell_key) && flip(tell_key) && until([] { return on_disk().prizes; }) && read_bytes(file(Store::settings)).find("statisticsNotes") == std::string::npos && app.close());
    }
    // Sem os avisos de sucesso, só o leitor de tela diz. A página avisa disso e leva à outra chave.
    CHECK(begin(count(45), dressed(false, true, true, false)));
    Opened app;
    CHECK(up() && stats::one() && quiet() && !rang(Cue::achieved) && until([] { return given() == 1; }));
    CHECK(panel(counted) && click(L"Ver Aparência e sons") && until([] { return panes::on(visuals); }) && focused(L"Avisos de sucesso") && flip(L"Avisos de sucesso"));
    CHECK(panel(counted) && gone(L"Ver Aparência e sons"));
    return app.close();
}

// Com um microfone aberto, nem nota nem som. A cada abertura, o dispositivo falso confere que nenhuma está à vista.
bool microphone() {
    learning::Place place;
    CHECK(place.good);
    device.armed = [] { return !bubble(L"50 palavras no total"); };
    const bool good = [&] {
        for (const bool compact : {false, true}) {
            // Outro ditado começa no meio segundo de espera.
            CHECK(begin(count(45), dressed(compact, true)));
            Opened app;
            CHECK(up() && stats::one() && !bubble(L"50 palavras"));
            press(start);
            CHECK(quiet(2500) && !device.closed() && !rang(Cue::achieved));
            press(cancel);
            // Descartada, ela não volta, e a vez dela foi gasta.
            CHECK(resting() && quiet() && !rang(Cue::achieved) && until([] { return given() == 1; }) && app.close());
        }
        // À vista, ela sai antes de o microfone abrir, para ditar ou para o teste de nível.
        for (const bool level : {false, true}) {
            CHECK(begin(count(45), dressed(false, true)));
            Opened app;
            CHECK(up() && stats::one() && noted(L"50 palavras no total", 6000));
            // Na primeira vez o ditado começa junto com a nota. Na outra, com o som já tocando.
            if (level) CHECK(until([] { return rang(Cue::achieved) == 1; }));
            const int before = device.opens;
            if (level) CHECK(panel(sounds) && panes::press(L"Testar"));
            else press(start);
            CHECK(until([&] { return device.opens > before; }) && !bubble(L"50 palavras") && quiet(700));
            if (level) CHECK(panes::press(L"Parar o teste"));
            else press(cancel);
            CHECK(resting() && until([] { return device.closed(); }) && quiet());
            // O som que ainda não tinha começado a tocar fica sem tocar.
            CHECK(rang(Cue::achieved) <= 1 && !astray && !device.violations);
            CHECK(app.close());
        }
        return true;
    }();
    device.armed = [] { return true; };
    return good;
}

// Com uma palavra aprendida, a nota dela vem primeiro, com Desfazer, e toca um som só. Os dois desfazer continuam valendo.
bool pair() {
    learning::Place place;
    CHECK(place.good && begin(count(45), dressed(false, true), {{"learning", "true"}}));
    Opened app;
    CHECK(up() && learning::lesson(L"Cauê", L"Kauê") && until([] { const auto seen = others(); return !seen.empty(); }, 6000));
    CHECK(bubble(L"Kauê adicionado") && !bubble(L"50 palavras") && !rang(Cue::learned) && !rang(Cue::achieved));
    CHECK(noted(L"50 palavras no total", 3000) && until([] { return rang(Cue::achieved) == 1; }));
    Sleep(700);
    RECT word{}, prize{};
    CHECK(GetWindowRect(bubble(L"Kauê adicionado"), &word) && GetWindowRect(bubble(L"50 palavras"), &prize) && prize.top > word.top && prize.left == word.left);
    CHECK(rang(Cue::achieved) == 1 && !rang(Cue::learned) && rang(Cue::delivered) == 1);
    // O do dicionário não mexe na conquista.
    learning::click_note(bubble(L"Kauê adicionado"), 50);
    CHECK(learning::holds({}) && noted(L"Kauê saiu do dicionário", 5000) && bubble(L"50 palavras") && stats::holds(56, 10));
    // O da inserção tira as palavras e o marco, e diz isso a quem viu a nota.
    CHECK(stats::undo() && stats::holds(45, 9) && !stats::numbers()->figures.reached.contains({Mark::total, 50}) && !bubble(L"50 palavras") && noted(L"Inserção desfeita", 5000));
    // Confirmar de novo devolve o marco, sem repetir a nota nem o som.
    CHECK(confirmed() && stats::holds(56, 10) && stats::numbers()->figures.reached.contains({Mark::total, 50}));
    CHECK(until([] { return !bubble(L"50 palavras") && !bubble(L"Inserção"); }) && quiet() && rang(Cue::achieved) == 1 && given() == 1);
    // A palavra sozinha continua com o som dela.
    CHECK(learning::lesson(L"Raissa", L"Rayssa") && noted(L"Rayssa adicionado", 6000) && until([] { return rang(Cue::learned) == 1; }) && rang(Cue::achieved) == 1 && !astray);
    return app.close();
}

// Um por ditado e três por dia, também depois de fechar e abrir ou de mudar o arquivo à mão.
bool limit() {
    learning::Place place;
    CHECK(place.good);
    auto record = count(489, 228);
    record.figures.active_days = 8, record.figures.busiest = {260, eve - 1};
    // A primeira hora poupada só chega no quarto ditado.
    record.figures.typing = {5, eve - 1}, record.figures.total.effort_ms = 2'720'000;
    CHECK(begin(record, dressed(false)));
    {
        Opened app;
        CHECK(up() && stats::one() && noted(L"500 palavras no total", 6000) && stats::one() && noted(L"250 palavras hoje", 6000) && stats::holds(511, 11) && app.close() && given() == 2);
    }
    {
        Opened app;
        CHECK(up() && stats::one() && noted(L"Novo recorde do dia", 6000) && stats::holds(522, 12));
        // Trocar o que está no arquivo não devolve as vezes do dia.
        auto now = *stats::numbers();
        CHECK(now.given.count == 3);
        now.given = {};
        put(now);
        CHECK(until([] { return others().empty(); }, 12000) && stats::one() && quiet() && stats::holds(533, 13) && stats::numbers()->figures.reached.contains({Mark::hour, 1}) && given() == 3 && app.close());
    }
    auto tomorrow = *stats::numbers();
    tomorrow.figures.total.words = 745;
    put(tomorrow);
    {
        Opened app;
        today = eve + 1;
        CHECK(up() && stats::one() && noted(L"750 palavras no total", 6000) && until([] { return given() == 1; }) && app.close());
    }
    // Reaberto com mais fala, o mesmo ditado não avisa outra vez. O segundo marco fica na conta.
    CHECK(begin(count(489, 228), dressed(false)));
    Opened app;
    CHECK(up() && stats::one() && noted(L"500 palavras no total", 6000) && stats::reopen() && dictate(pause));
    press(pause);
    CHECK(paused() && waiting_text() && confirmed() && stats::holds(511, 10) && quiet() && stats::numbers()->figures.day(eve).words == 250 && given() == 1);
    return app.close();
}

// O som sai uma vez, junto com a nota, e só com a chave geral e o grupo Avisos ligados. A entrega continua com o dela.
bool sound() {
    learning::Place place;
    CHECK(place.good);
    struct Way { bool compact, sounds, warnings; };
    for (const auto& way : {Way{false, true, true}, Way{true, true, true}, Way{false, true, false}, Way{false, false, true}}) {
        CHECK(begin(count(45), dressed(way.compact, way.sounds, way.warnings)));
        Opened app;
        CHECK(up() && stats::one() && !rang(Cue::achieved) && noted(L"50 palavras no total", 6000));
        const std::ptrdiff_t wanted = way.sounds && way.warnings;
        CHECK(until([&] { return rang(Cue::achieved) == wanted; }));
        Sleep(1000);
        CHECK(rang(Cue::achieved) == wanted && rang(Cue::delivered) == std::ptrdiff_t{way.sounds} && !astray);
        if (wanted) { std::lock_guard lock(ringing); CHECK(std::ranges::find(rung, Cue::delivered) < std::ranges::find(rung, Cue::achieved)); }
        CHECK(app.close());
    }
    return true;
}
} // namespace prized
