// Os movimentos das estatísticas e dos painéis, para looks.cpp. A janela não aparece, e o relógio das animações é do teste.
namespace move {
double at_time = 0;
using Pane = PanelWindow;
constexpr int moving_today = 20811; // 24 de dezembro de 2026.
struct Page {
    Kit kit;
    Pane panel{kit};
    bool ready = false;
    Page(PanelPage page, const PanelFacts& facts, bool moves = true) {
        ready = kit.create() && panel.open(page, facts, Theme::light, {.screen = false, .dpi = 96, .motion = moves ? moving : motionless, .colors = light_palette(), .size = {960, 900}, .time = [] { return at_time; }});
    }
    void act(int id) { SendMessageW(panel.window(), WM_APP + 2, static_cast<WPARAM>(id), 0); }
    int id_of(std::wstring_view name, Pane::Kind kind) const {
        for (const auto& n : panel.nodes()) if (n.kind == kind && n.name == name) return n.id;
        return 0;
    }
    bool pick(std::wstring_view name) { const int id = id_of(name, Pane::Kind::radio); if (id) act(id); return id != 0; }
    std::vector<std::wstring> names() const { std::vector<std::wstring> all; for (const auto& n : panel.nodes()) all.push_back(n.name + (n.on ? L" *" : L"")); return all; }
    std::vector<BYTE> picture() { Image image; return panel.still(image) ? image.data : std::vector<BYTE>{}; }
    // Tudo está onde o clique vale.
    bool settled() const { return std::ranges::all_of(panel.nodes(), [&](const auto& n) { const auto a = panel.shown(n.id), b = panel.view(n.id); return n.kind == Pane::Kind::tabs || (std::abs(a.x - b.x) < .01f && std::abs(a.y - b.y) < .01f); }) && !panel.stirring(at_time); }
};
// Três anos, com uma barra diferente por semana.
PanelFacts three_years() {
    Figures f;
    const int now = week_of(moving_today);
    for (int i = 0; i < 145; ++i) {
        const Sum sum{static_cast<std::uint64_t>(400 + i * 37 % 1900), 3, 180'000, 180'000};
        f.weeks[now - i * 7] = sum;
        f.total.words += sum.words, f.total.dictations += 3, f.total.speech_ms += sum.speech_ms, f.total.effort_ms += sum.effort_ms;
    }
    f.days[moving_today] = f.weeks[now];
    f.since = f.weeks.begin()->first, f.hours_day = moving_today;
    f.hours[9] = 200, f.hours[14] = 120;
    PanelFacts facts;
    facts.figures = {.on = true, .numbers = std::make_shared<const Figures>(std::move(f)), .today = moving_today, .known = true};
    facts.words.list = std::make_shared<const Words>();
    return facts;
}
using Bars = std::vector<std::pair<float, float>>;
bool alike(const Bars& a, const Bars& b, float slack) {
    if (a.size() != b.size()) { std::printf("%zu e %zu barras\n", a.size(), b.size()); return false; }
    for (std::size_t i = 0; i < a.size(); ++i) if (std::abs(a[i].first - b[i].first) > slack || std::abs(a[i].second - b[i].second) > slack) {
        std::printf("barra %zu: %.2f %.2f e %.2f %.2f\n", i, a[i].first, a[i].second, b[i].first, b[i].second);
        return false;
    }
    return true;
}
bool chart() {
    const auto facts = three_years();
    // Como cada escolha termina, sem animação.
    const auto ended = [&](const wchar_t* year) {
        at_time = 1000;
        Page plain(PanelPage::figures, facts, false);
        plain.act(static_cast<int>(PanelAct::period_total));
        plain.pick(year);
        return std::tuple{plain.panel.drawn_bars(), plain.names(), plain.picture()};
    };
    const std::vector<const wchar_t*> choices{L"Todos os anos", L"2026", L"2025", L"2024"};
    std::map<std::wstring, decltype(ended(L""))> ends;
    for (const auto* one : choices) ends[one] = ended(one);
    CHECK(std::get<0>(ends[L"Todos os anos"]).size() > 40 && std::get<0>(ends[L"2025"]).size() == 52);
    at_time = 1000;
    Page page(PanelPage::figures, facts);
    CHECK(page.ready);
    page.act(static_cast<int>(PanelAct::period_total));
    at_time += 2;
    CHECK(alike(page.panel.drawn_bars(), std::get<0>(ends[L"Todos os anos"]), .01f));
    std::wstring now = L"Todos os anos";
    // De cada um para os outros, ida e volta.
    for (const auto* next : {L"2025", L"Todos os anos", L"2024", L"2026", L"2025", L"2024", L"Todos os anos", L"2026", L"Todos os anos"}) {
        CHECK(page.pick(next));
        // Os números e o leitor de tela já são os finais.
        CHECK(page.names() == std::get<1>(ends[next]));
        const auto& from = std::get<0>(ends[now]);
        const auto first = page.panel.drawn_bars();
        for (const auto& [x, h] : from) if (!std::ranges::any_of(first, [&, x = x, h = h](const auto& one) { return std::abs(one.first - x) < .1f && std::abs(one.second - h) < 1.1f; })) { std::printf("%ls para %ls: a barra em %.1f pulou\n", now.c_str(), next, x); return false; }
        for (int i = 0; i < 50; ++i) {
            at_time += .01;
            const auto box = page.panel.view(Pane::chart_group);
            // Só meses e anos andam com as barras. A frase de baixo passaria por cima deles.
            for (const auto& name : page.panel.moving_names()) CHECK(name.size() <= 4);
            for (const auto& [x, h] : page.panel.drawn_bars()) CHECK(x >= box.x - 20.1f && x <= box.x + box.w + 20.1f && h >= 2 && h <= 2 * 120);
            if (i % 12 == 0) CHECK(!page.picture().empty());
        }
        // Perto do fim, as barras já estão onde vão ficar.
        at_time += .5;
        CHECK(alike(page.panel.drawn_bars(), std::get<0>(ends[next]), .01f) && page.settled());
        CHECK(page.picture() == std::get<2>(ends[next]));
        now = next;
    }
    // Trocar no meio parte de onde está e termina no último pedido.
    for (const double wait : {.03, .1, .25}) {
        CHECK(page.pick(L"2024"));
        at_time += wait;
        CHECK(page.pick(L"2026"));
        at_time += wait;
        const auto here = page.panel.drawn_bars();
        CHECK(page.pick(L"Todos os anos"));
        const auto next = page.panel.drawn_bars();
        for (const auto& [x, h] : here) CHECK(std::ranges::any_of(next, [&, x = x, h = h](const auto& one) { return std::abs(one.first - x) < .1f && std::abs(one.second - h) < .1f; }));
        at_time += 2;
        CHECK(page.settled() && page.picture() == std::get<2>(ends[L"Todos os anos"]));
    }
    // De um período para outro, as barras sobem da linha.
    for (const auto act : {PanelAct::period_today, PanelAct::period_week, PanelAct::period_total}) {
        page.act(static_cast<int>(act));
        for (const auto& [x, h] : page.panel.drawn_bars()) CHECK(h <= 2);
        at_time += 2;
        CHECK(page.settled());
        Page plain(PanelPage::figures, facts, false);
        plain.act(static_cast<int>(act));
        CHECK(alike(page.panel.drawn_bars(), plain.panel.drawn_bars(), .01f) && page.names() == plain.names() && page.picture() == plain.picture());
    }
    return true;
}
bool panels() {
    std::vector<Term> list;
    for (const auto* one : {L"Aurora", L"Bancada", L"Cuba", L"Enuncy", L"Marina", L"Porcelanato"}) list.push_back({.spelling = one});
    const auto with = [&](std::vector<Term> words) { PanelFacts facts; facts.words.list = std::make_shared<const Words>(*Words::of(std::move(words))); facts.words.today = moving_today; return facts; };
    const auto whole = with(list);
    auto fewer = list;
    fewer.erase(fewer.begin() + 1);
    const auto less = with(fewer);
    const auto rows = [](const Page& page) { std::vector<int> all; for (const auto& n : page.panel.nodes()) if (n.kind == Pane::Kind::drawer) all.push_back(n.id); return all; };
    const auto same_end = [&](Page& page, const PanelFacts& facts) {
        at_time += 2;
        Page plain(PanelPage::words, facts, false);
        CHECK(page.settled() && page.names() == plain.names() && page.picture() == plain.picture());
        return true;
    };
    at_time = 1000;
    Page page(PanelPage::words, whole);
    CHECK(page.ready && rows(page).size() == 6);
    const auto before = rows(page);
    const auto old_y = page.panel.view(before[3]).y;
    page.panel.show(less);
    CHECK(rows(page).size() == 5);
    // Parte de onde estava, e anda sempre para o lugar novo.
    const int moved = before[3];
    const auto goal = page.panel.view(moved).y;
    float latest = page.panel.shown(moved).y;
    CHECK(goal < old_y - 10 && std::abs(latest - old_y) < .1f);
    for (int i = 0; i < 8; ++i) {
        at_time += .01;
        const float y = page.panel.shown(moved).y;
        CHECK(y <= latest + .01f && y >= goal - .01f && !page.picture().empty());
        latest = y;
    }
    CHECK(latest > goal + .05f);
    // O clique vale no que está à vista, e não no lugar final.
    const auto here = page.panel.shown(moved);
    const auto spot = MAKELPARAM(static_cast<int>(here.x + 40), static_cast<int>(here.y + here.h / 2));
    SendMessageW(page.panel.window(), WM_LBUTTONDOWN, MK_LBUTTON, spot);
    SendMessageW(page.panel.window(), WM_LBUTTONUP, 0, spot);
    CHECK(std::ranges::any_of(page.panel.nodes(), [&](const auto& n) { return n.id == moved && n.on; }));
    at_time += 2;
    CHECK(page.settled());
    // A lista volta, com o aviso no meio do caminho.
    {
        Page again(PanelPage::words, whole);
        again.panel.show(less);
        at_time += .05;
        again.panel.toast(L"Bancada saiu do dicionário", PanelAct::undo_change);
        at_time += .1;
        CHECK(!again.picture().empty());
        again.panel.show(whole);
        at_time += .02;
        again.panel.untoast();
        at_time += .1;
        CHECK(!again.picture().empty() && same_end(again, whole));
        again.panel.show(less);
        CHECK(same_end(again, less));
    }
    // Opções, chaves e tema terminam no mesmo desenho.
    for (const auto page_id : {PanelPage::audio, PanelPage::look, PanelPage::power}) {
        PanelFacts from = whole, to = whole;
        to.audio.starting = Starting::hold, to.look.look.as_left = !from.look.look.as_left, to.look.look.notes = !from.look.look.notes, to.power.power = Power::economy;
        Page one(page_id, from);
        one.panel.show(to);
        at_time += .07;
        CHECK(!one.picture().empty());
        at_time += 2;
        Page plain(page_id, to, false);
        CHECK(one.settled() && one.names() == plain.names() && one.picture() == plain.picture());
    }
    return true;
}
} // namespace move
