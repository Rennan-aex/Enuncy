// Janela dos painéis, menu da bandeja e ícone de F4. Tudo em uma área de trabalho própria, com pasta e registro do teste.
#include "aside.hpp"
#include "clipboard.hpp"
#include "narrator.hpp"
#include "opened.hpp"
#include "panel_window.hpp"
#include "tally_file.hpp"
#include "tray.hpp"
#include "typing.hpp"

#include <cmath>
#include <functional>
#include <shellapi.h>
#include <tlhelp32.h>

namespace {
namespace id = enuncy::tray;
constexpr auto general = L"Geral", star_row = L"A estrela da janela";
constexpr auto direct = L"Direto", rules = L"Regras locais", model = L"Regras e modelo, Experimental";
bool still_motion() { return false; }

std::string narrow(const std::wstring& text) {
    std::string bytes(WideCharToMultiByte(CP_UTF8, 0, text.data(), static_cast<int>(text.size()), nullptr, 0, nullptr, nullptr), '\0');
    WideCharToMultiByte(CP_UTF8, 0, text.data(), static_cast<int>(text.size()), bytes.data(), static_cast<int>(bytes.size()), nullptr, nullptr);
    return bytes;
}
std::wstring widen(const std::string& bytes) {
    std::wstring text(MultiByteToWideChar(CP_UTF8, 0, bytes.data(), static_cast<int>(bytes.size()), nullptr, 0), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, bytes.data(), static_cast<int>(bytes.size()), text.data(), static_cast<int>(text.size()));
    return text;
}

// ---------- as páginas ao lado do protótipo ----------

using Stand = FolderFacts::Stand;
// As mesmas cenas do protótipo, com os mesmos nomes.
void add_figures(PanelFacts& facts, const std::string& scene);
PanelFacts facts_of(const std::string& scene) {
    PanelFacts facts;
    facts.engine = {Stand::ready, L"C:\\Enuncy\\motor", 0, L"hoje às 14:20"};
    facts.reviewer = {Stand::ready, L"C:\\Enuncy\\revisor", 0, L"hoje às 14:21"};
    const auto has = [&](const char* part) { return scene.find(part) != scene.npos; };
    if (has("-first")) facts.engine = {};
    if (has("-check")) facts.engine = {Stand::checking, L"C:\\Enuncy\\motor", 44};
    if (has("-miss")) facts.engine = {Stand::absent, L"D:\\Enuncy\\motor"};
    if (has("-chg")) facts.engine.stand = Stand::changed;
    if (has("-regras")) facts.review = Reviewing::rules;
    if (has("-modelo") || has("-nof") || has("-mem") || has("-uso")) facts.review = Reviewing::model;
    if (has("-nof")) facts.reviewer = {};
    facts.cramped = has("-mem");
    facts.reviewing = has("-uso");
    facts.locked = has("-lock");
    facts.failed = has("-fail");
    facts.dictating = has("-live");
    auto& audio = facts.audio;
    audio.known = true;
    audio.microphones = {{{"usb", L"Microfone USB de mesa"}, {"note", L"Microfone embutido"}}, L"Fone Bluetooth", {}};
    if (has("-nomic")) {
        audio.chosen = "usb";
        audio.microphones.chosen = L"Microfone USB de mesa";
        audio.microphones.list.erase(audio.microphones.list.begin());
    }
    if (has("-test")) audio.testing = true, audio.left = 10;
    if (has("-cap") || has("-ocup")) audio.capturing = 0;
    if (has("-ocup")) audio.refused = L"Outro programa já usa Ctrl + Shift + M. A tecla de antes continua valendo.";
    if (has("-conf")) audio.capturing = 2, audio.refused = objection({0, VK_XBUTTON1}, 2, audio.keys, audio.starting);
    if (has("-hold")) audio.starting = Starting::hold;
    if (has("-dup")) audio.keys[0] = "F8", audio.starting = Starting::twice;
    // Aparência e sons.
    auto& look = facts.look.look;
    facts.look.locked = has("-lock");
    facts.look.listening = has("-live");
    if (has("visual-outro")) look.placing = Placing::field, look.opacity = 84, look.width = 380;
    if (has("stat-mudo")) look.notes = false;
    if (!has("visual-som")) look.sounds = false, look.groups = {};
    // Desempenho.
    auto& power = facts.power;
    Settings chosen;
    use_power(chosen, power.power = has("-eco") ? Power::economy : Power::balanced);
    if (has("-pers")) chosen.idle_seconds = 3600, chosen.preload = true, power.power = Power::custom;
    power.preload = chosen.preload, power.keep_reviewer = chosen.keep_reviewer, power.idle_seconds = chosen.idle_seconds;
    if (scene.starts_with("power")) facts.preview = chosen.preview;
    // Comandos de voz e Destinos.
    auto& voice = facts.voice;
    voice.locked = has("-lock");
    voice.on = has("voz-") && !has("-ok") && !has("-live") && !has("-lock") && !has("-fail");
    if (has("voz-varias")) {
        Phrases list = Phrases::standard();
        for (const auto* more : {L"pula linha", L"quebra de linha", L"próxima linha"}) list.add(more, Say::line);
        list.add(L"mais um item", Say::item);
        voice.phrases = list.written();
    }
    if (has("voz-vazia")) voice.adding = 0, voice.refused = L"A frase está vazia.";
    if (has("voz-nada")) std::erase_if(voice.phrases, [](const auto& one) { return one.say == Say::line; });
    if (has("voz-rep")) voice.adding = 1, voice.refused = L"“nova linha” já é de Nova linha.";
    if (has("voz-pont")) voice.adding = 1, voice.refused = L"Só letras, números e espaços. A pontuação vem do motor de fala.";
    facts.places.locked = has("-lock");
    if (has("dest-") && !has("-zero")) facts.places.list = {{L"Codex", false, {Act::send, has("-env") ? SendKey::ctrl_shift_enter : SendKey::ctrl_enter}}, {L"Claude Code", false, Act::insert},
        {L"keep.google.com", true, Act::copy}, {L"OpenCode", false, Act::copy, L"Este programa não deixa conferir o texto"}, {L"web.whatsapp.com", true, {Act::send, SendKey::enter}}};
    if (has("dest-env")) facts.places.list.erase(facts.places.list.begin() + 1, facts.places.list.begin() + 4);
    // Dicionário.
    if (scene.starts_with("dic")) {
        static const auto all = std::make_shared<const Words>(*Words::of({{L"Rennan", {L"Renan", L"Henan"}, {}, false, 41, 20799}, {L"Thayná", {L"Tainá", L"Tainara"}, {}, false, 23}, {L"Enuncy", {L"enunci", L"enúncio"}, {}, false, 19},
            {L"Claude Code", {L"cloud code", L"clod code"}, {}, false, 17}, {L"PostgreSQL", {L"postgre", L"post gre SQL"}, {}, false, 12}, {L"Kauê", {L"Cauê"}, {}, false, 9}, {L"Codex", {L"códex"}, {}, false, 8}, {L"Vila Aurora", {}, {}, false, 7},
            {L"TypeScript", {L"type script"}, {}, false, 7}, {L"Raíssa", {L"Raissa", L"Haíssa"}, {}, false, 6}, {L"NF-e", {L"nfe", L"ene efe e"}, L"Google Keep", false, 5}, {L"Marcenaria Teixeira", {L"marcenaria Texeira"}, {}, false, 4},
            {L"Wesley", {L"Uesley"}, {}, true, 3}, {L"GitHub", {L"guitar hub", L"git hub"}, {}, false, 3}, {L"Ibirapuera", {}, {}, false, 2}, {L"Qwen", {L"quem", L"kuen"}, L"Claude Code", false, 1}}));
        static const auto none = std::make_shared<const Words>();
        facts.words = {has("-lock"), has("-lock") ? nullptr : has("-zero") ? none : all, {L"Bloco de Notas", L"Claude Code", L"Google Keep"}, has("-edit"), 20813};
    }
    // Histórico e Privacidade.
    if (scene.starts_with("hist") || scene.starts_with("priv")) {
        // 26 de dezembro de 2026.
        constexpr int day = 20813;
        const auto kept = [&](int back, int hour, int minute, const wchar_t* program, const wchar_t* text) { return Entry{static_cast<Id>(1000 * (10 - back) + hour), day - back, hour * 60 + minute, program, text}; };
        History list;
        if (!has("-off") && !has("-zero")) list = {kept(0, 14, 32, L"Codex", L"Separa a tela de preferências em dois arquivos e mantém os nomes que já existem."),
            kept(0, 11, 8, L"Google Keep", L"Lista do mercado: arroz, café, tomate e duas caixas de leite."),
            kept(0, 9, 41, L"Bloco de Notas", L"Oi, Marina. Vi a planta da cozinha ontem à noite e a bancada ficou ótima. Precisamos decidir o piso ainda esta semana."),
            kept(1, 18, 20, L"Firefox", L"Chego às oito. Levo a sobremesa e o suco."), kept(1, 16, 2, L"Claude Code", L"Explica por que este teste falha só quando o computador está ocupado."),
            kept(2, 10, 15, L"Bloco de Notas", L"Medidas da estante: um metro e oitenta de altura por noventa de largura."), kept(2, 8, 50, L"Google Keep", L"Ligar para a Marcenaria Teixeira antes do almoço.")};
        // Um ponteiro por cena, porque cada leitura do disco é outra lista.
        static std::map<std::string, std::shared_ptr<const History>> lists;
        auto& held = lists[scene];
        if (!held) held = std::make_shared<const History>(std::move(list));
        facts.history = {!has("-off"), 30, held, day};
        auto& privacy = facts.privacy;
        for (const auto id : {Store::settings, Store::look, Store::profiles, Store::phrases, Store::dictionary}) privacy.sizes[id] = 900;
        privacy.terms = 16;
        if (has("priv-on") || has("-deslig") || has("-tudo") || has("-preso") || has("-est") || has("-novo") || has("-disco")) {
            privacy.on.fill(true);
            privacy.stock = {{{214, 0, 1258291}, {2, 0, 18432}, {1, 0, 6144}, {6, 0, 900}, {87660, 0, 2048}}};
            privacy.sizes[Store::history] = 1258291, privacy.sizes[Store::drafts] = 18432, privacy.sizes[Store::recovery] = 6144, privacy.sizes[Store::lessons] = 300, privacy.sizes[Store::terms] = 60, privacy.sizes[Store::statistics] = 2048;
        }
        if (has("-deslig")) privacy.on[0] = false, privacy.asking[0] = true;
        constexpr auto numbers = static_cast<std::size_t>(Keep::statistics);
        if (has("-est")) privacy.on[numbers] = false, privacy.asking[numbers] = true;
        if (has("-novo")) privacy.stock[numbers] = {0, 1, 2048};
        privacy.unsaved = has("-disco");
        if (has("-preso")) privacy.busy = {L"historico\\2026-12-24"};
    }
    // Importar e exportar.
    if (scene.starts_with("levar")) {
        auto& all = facts.transfer;
        using Stage = TransferFacts::Stage;
        all.terms = 16, all.places = 5;
        if (has("-nenhum")) all.chosen.fill(false);
        if (has("-exp")) all.saved = L"Salvo em Documentos\\enuncy-26-12.json, com 6 KB.";
        if (has("-prev") || has("-troca")) all.stage = Stage::preview, all.name = L"enuncy-notebook.json", all.replace = has("-troca");
        if (has("-prev")) all.rows = {L"Não mudam.", L"Entram 3 frases.", L"Entram 2 sites, com **Inserir**. O envio não é importado.", L"Entram 12 termos. 1 conflito: a variante **Tainá** já é de **Thayná**, e a sua fica."};
        if (has("-troca")) all.rows = {L"Tema, teclas e perfil de desempenho mudam.", L"As frases passam a ser as do arquivo.", L"Seus 5 saem. Entram 3, com **Inserir**. O envio não é importado.", L"Seus 16 termos saem. Entram 15."};
        if (has("-ruim")) all.stage = Stage::refused, all.title = L"Arquivo recusado", all.told = L"Ele foi feito por uma versão mais nova do Enuncy. Nada mudou aqui.";
        if (has("-fim")) all.stage = Stage::done, all.title = L"Importado", all.told = L"12 termos entraram e 3 frases mudaram. Comandos de voz e envio automático continuam desligados até você ligar.";
    }
    if (scene.starts_with("stat")) add_figures(facts, scene);
    power.loaded = !has("-frio"), power.loadable = true;
    const auto gigabytes = [](double n) { return static_cast<Id>(std::lround(n * 1024)); };
    power.memory = {Burden::Part{gigabytes(16), gigabytes(power.loaded ? 8.7 : 7.8), gigabytes(power.loaded ? 1.1 : .2)}, Burden::Part{gigabytes(8), gigabytes(power.loaded ? 3.2 : 1.3), gigabytes(power.loaded ? 1.9 : 0)}};
    return facts;
}
// Os números inventados do protótipo, até sábado, 26 de dezembro de 2026.
void add_figures(PanelFacts& facts, const std::string& scene) {
    constexpr int day = 20813;
    const auto has = [&](const char* part) { return scene.find(part) != scene.npos; };
    auto& shown = facts.figures;
    shown.today = day;
    shown.known = true;
    shown.stored = has("-mant") || has("-lock") || has("-zera");
    shown.on = !has("-off") && !has("-mant");
    shown.unsaved = has("-fail");
    facts.locked = facts.failed = false;
    // Quase um milhão, em quase três anos.
    const bool most = has("-mil") || has("-ano") || has("-conqm");
    const auto on = [](int year, unsigned month, unsigned at) { return static_cast<int>(std::chrono::sys_days(std::chrono::year(year) / static_cast<int>(month) / static_cast<int>(at)).time_since_epoch().count()); };
    std::vector<Term> terms;
    for (int i = 0; i < (most ? 120 : 16); ++i) terms.push_back({.spelling = L"termo" + std::to_wstring(i), .learned = i < 2 ? day : i < 6 ? day - 3 : !most ? day - 40 : i < 27 ? on(2026, 5, 6) : i < 79 ? on(2025, 6, 2) : on(2024, 6, 2)});
    facts.words.list = std::make_shared<const Words>(*Words::of(std::move(terms)));
    if (!shown.on || has("-lock") || has("-zera")) return;
    Figures f;
    if (!has("-zero")) {
        const bool begun = has("-tini"), long_ago = has("-tano");
        std::vector<std::uint64_t> weeks{640, 2310, 3180, 3620, 4100, 4780, 3260, 3950, 5120, 5640, 1480, 4890, 5730, 6240, 7380, 6020, 5460, 6190, 2800, 4870};
        if (long_ago) {
            weeks.clear();
            for (int i = 0; i < 70; ++i) weeks.push_back(i == 69 ? 4870 : static_cast<std::uint64_t>(std::lround((2600 + i * 38 + 1500 * std::sin(i * 1.7) + 900 * std::sin(i * .6)) / 10) * 10));
        }
        if (most) {
            weeks.clear();
            for (int i = 0; i < 148; ++i) weeks.push_back(i == 147 ? 4870 : static_cast<std::uint64_t>(std::lround((4300 + i * 26 + 2100 * std::sin(i * 1.7) + 1500 * std::sin(i * .31) + 700 * std::sin(i * 4.1)) / 10) * 10));
        }
        std::vector<std::uint64_t> days{640, 820, 310, 1240, 1110, 0, 750};
        if (begun) days = {60, 120, 240, 180, 0, 90, 210, 160, 120, 80, 640, 820, 310, 1240, 1110, 0, 750};
        for (std::size_t i = 0; i < days.size(); ++i) if (days[i]) f.days[day - static_cast<int>(days.size() - 1 - i)] = {days[i], 9, days[i] * 480, 0};
        f.days[day] = {750, 11, 351'500, 0};
        if (begun) for (const auto& [at, sum] : f.days) f.weeks[week_of(at)].words += sum.words;
        else for (std::size_t i = 0; i < weeks.size(); ++i) f.weeks[week_of(day) - 7 * static_cast<int>(weeks.size() - 1 - i)].words = weeks[i];
        auto& now = f.weeks[week_of(day)];
        now.dictations = 63, now.speech_ms = 2'337'000;
        if (most) for (auto& [at, sum] : f.weeks) sum.dictations = static_cast<std::uint64_t>(std::lround(static_cast<double>(sum.words) / 118)), sum.speech_ms = sum.words * 60'000 / 126;
        for (const auto& [at, sum] : f.weeks) f.total.words += sum.words, f.total.dictations += sum.dictations, f.total.speech_ms += sum.speech_ms;
        if (!most) f.total.dictations = begun || long_ago ? 84 : 1143;
        if (!most) f.total.speech_ms = begun || long_ago ? f.total.words * 60'000 / 125 : 42'480'000;
        f.since = begun ? day - 16 : long_ago ? 20325 : most ? on(2024, 3, 2) : day - 134;
        f.hours_day = day;
        for (const auto& [hour, words] : {std::pair{9, 96}, {10, 38}, {11, 142}, {14, 64}, {15, 185}, {16, 120}, {18, 71}, {19, 34}}) f.hours[hour] = words;
        f.longest = {612, day - 47}, f.fastest = {171, day - 24}, f.busiest = {1940, day - 38}, f.steady = {9, day - 3};
        f.reached = {{{Mark::first, 1}, day - 134}, {{Mark::thousand, 1000}, day - 115}, {{Mark::streak, 7}, day - 96}};
        const std::vector<int> usual{on(2026, 8, 14), on(2026, 8, 14), on(2026, 8, 15), on(2026, 8, 16), on(2026, 8, 17), on(2026, 8, 18), on(2026, 8, 24), on(2026, 9, 1), on(2026, 9, 10), on(2026, 10, 2), on(2026, 11, 8), on(2026, 3, 8)},
            older{on(2024, 3, 2), on(2024, 3, 2), on(2024, 3, 3), on(2024, 3, 3), on(2024, 3, 4), on(2024, 3, 4), on(2024, 3, 7), on(2024, 3, 11), on(2024, 3, 20), on(2024, 4, 14), on(2024, 6, 2), on(2024, 8, 8)};
        const auto goals = total_marks();
        for (std::size_t i = 0; i < goals.size() && goals[i] <= f.total.words; ++i) f.reached[{Mark::total, goals[i]}] = begun ? day - 2 : (most ? older : usual)[i];
        if (most) f.reached[{Mark::first, 1}] = older[0], f.reached[{Mark::thousand, 1000}] = on(2024, 3, 8), f.reached[{Mark::streak, 7}] = on(2024, 3, 19), f.reached[{Mark::terms, 100}] = on(2026, 5, 6);
    }
    // Digitando do primeiro dia até hoje, e a velocidade do último teste. Os minutos são os do protótipo.
    const bool invited = has("-dia") || has("-semana") || has("-total") || has("-zero") || has("-tpronto") || has("-tdurante") || has("-tfim") || has("-tcanc") || has("-tdit");
    if (!invited) f.typing = {has("-nulo") ? 112u : 42u, on(2026, 8, 30)};
    if (!f.days.empty()) f.days[day].effort_ms = 8 * 60'000, f.weeks[week_of(day)].effort_ms = 51 * 60'000, f.total.effort_ms = 947 * 60'000;
    if (most) {
        f.total.effort_ms = 0;
        for (auto& [at, sum] : f.weeks) f.total.effort_ms += sum.effort_ms = sum.words * 78'000 / 126;
    }
    if (f.typing.value && !has("-nulo") && !has("-tini")) f.reached[{Mark::hour, 1}] = most ? on(2024, 3, 9) : on(2026, 8, 30);
    shown.numbers = std::make_shared<const Figures>(std::move(f));
}
// O relógio do teste de digitação, em segundos.
double typing_clock = 0;
double stopped_clock() { return typing_clock; }
// O que está escrito no campo da frase nova.
void write_draft(PanelWindow& panel, const std::string& scene) {
    if (scene.starts_with("voz-rep")) panel.type(L"nova linha");
    if (scene.starts_with("voz-pont")) panel.type(L"outro parágrafo!");
    if (scene.starts_with("hist-busca")) panel.type(L"marina");
    if (scene.starts_with("hist-nada")) panel.type(L"xilofone");
    if (scene.starts_with("dic-busca")) panel.type(L"na");
    if (scene.starts_with("dic-nada")) panel.type(L"xilofone");
    if (scene.starts_with("dic-edit")) for (const auto& n : panel.nodes()) if (n.shown == L"Rennan") {
        SendMessageW(panel.window(), WM_APP + 2, n.id, 0);
        break;
    }
    if (scene.starts_with("stat-semana") || scene.starts_with("stat-oks")) SendMessageW(panel.window(), WM_APP + 2, static_cast<WPARAM>(PanelAct::period_week), 0);
    if (scene.starts_with("stat-total") || scene.starts_with("stat-okt") || scene.starts_with("stat-tini") || scene.starts_with("stat-tano") || scene.starts_with("stat-mil") || scene.starts_with("stat-ano") || scene.starts_with("stat-conq")) SendMessageW(panel.window(), WM_APP + 2, static_cast<WPARAM>(PanelAct::period_total), 0);
    if (scene.starts_with("stat-ano")) {
        int year = 0;
        for (const auto& n : panel.nodes()) if (n.name == L"2025") year = n.id;
        SendMessageW(panel.window(), WM_APP + 2, static_cast<WPARAM>(year), 0);
    }
    if (scene.starts_with("stat-conq")) SendMessageW(panel.window(), WM_APP + 2, static_cast<WPARAM>(PanelAct::see_prizes), 0);
    if (scene.starts_with("stat-zera")) SendMessageW(panel.window(), WM_APP + 2, static_cast<WPARAM>(PanelAct::ask_restart), 0);
    // O teste de digitação, com o relógio parado em cada ponto.
    if (scene.starts_with("stat-t") && !scene.starts_with("stat-to") && !scene.starts_with("stat-tini") && !scene.starts_with("stat-tano")) {
        const auto is = [&](const char* one) { return scene.starts_with(std::string("stat-t") + one); };
        const std::wstring sample(samples()[0]);
        const auto part = [&](std::size_t count) { return sample.substr(0, words_in(sample)[count - 1].end); };
        const auto without = [](std::wstring text, std::wstring_view from, std::wstring_view to) { return text.replace(text.find(from), from.size(), to); };
        const auto run = [&](const std::wstring& text, double seconds) {
            for (const auto c : text) SendMessageW(panel.window(), WM_CHAR, c, 1);
            typing_clock += seconds;
            SendMessageW(panel.window(), WM_TIMER, 0xF404, 0);
        };
        SendMessageW(panel.window(), WM_APP + 2, static_cast<WPARAM>(PanelAct::start_typing), 0);
        if (is("durante")) run(without(without(part(31), L"barracas", L"baracas"), L"quente ", L"") + L" ", 38);
        if (is("fim")) run(without(without(part(46), L"barracas", L"baracas"), L"quente", L"quemte"), 60);
        if (is("curto")) run(part(6), 60);
        // O último ponto acaba o teste, então ele entra depois do tempo.
        if (is("nada")) run(sample.substr(0, sample.size() - 5), 39), run(sample.substr(sample.size() - 5), 0);
        if (is("canc")) SendMessageW(panel.window(), WM_KEYDOWN, VK_ESCAPE, 1);
        if (is("dit")) {
            auto facts = facts_of(scene);
            facts.dictating = true;
            panel.show(facts);
            panel.show(facts_of(scene));
        }
    }
    if (scene.starts_with("priv-tudo")) panel.confirm(wipe_question(PanelAct::ask_all, facts_of(scene).privacy));
}
PanelPage page_of(const std::string& scene) { return scene.starts_with("stat") ? PanelPage::figures : scene.starts_with("geral") ? PanelPage::general : scene.starts_with("audio") ? PanelPage::audio : scene.starts_with("visual") ? PanelPage::look : scene.starts_with("power") ? PanelPage::power : scene.starts_with("voz") ? PanelPage::voice : scene.starts_with("dic") ? PanelPage::words : scene.starts_with("dest") ? PanelPage::places : scene.starts_with("levar") ? PanelPage::transfer : scene.starts_with("hist") ? PanelPage::history : scene.starts_with("priv") ? PanelPage::privacy : PanelPage::review; }
struct Measure { char kind; float x, y, w, h; std::wstring text; };
std::map<std::string, std::vector<Measure>> prototype(const wchar_t* path) {
    std::map<std::string, std::vector<Measure>> scenes;
    std::ifstream file{fs::path(path)};
    for (std::string line; std::getline(file, line);) {
        if (line.empty() || line[0] == '#') continue;
        std::vector<std::string> cut;
        for (std::size_t at = 0; cut.size() < 6; ) { const auto end = line.find('|', at); cut.push_back(line.substr(at, end - at)); at = end + 1; if (cut.size() == 6) cut.push_back(line.substr(at)); }
        scenes[cut[0]].push_back({cut[1][0], std::stof(cut[2]), std::stof(cut[3]), std::stof(cut[4]), std::stof(cut[5]), widen(cut[6])});
    }
    return scenes;
}
COLORREF pixel(const Image& image, float x, float y) {
    const auto* p = image.data.data() + (static_cast<std::size_t>(y) * image.width + static_cast<std::size_t>(x)) * 4;
    return RGB(p[2], p[1], p[0]);
}
bool near_to(COLORREF a, COLORREF b) {
    return std::abs(GetRValue(a) - GetRValue(b)) < 4 && std::abs(GetGValue(a) - GetGValue(b)) < 4 && std::abs(GetBValue(a) - GetBValue(b)) < 4;
}

// Pelo nome, porque a letra que entra no lugar pode ter quase a mesma largura em algumas frases.
bool has_font(const wchar_t* name) {
    ComPtr<IDWriteFactory> writing;
    ComPtr<IDWriteFontCollection> fonts;
    UINT32 at = 0;
    BOOL found = FALSE;
    return SUCCEEDED(DWriteCreateFactory(DWRITE_FACTORY_TYPE_SHARED, __uuidof(IDWriteFactory), reinterpret_cast<IUnknown**>(writing.GetAddressOf())))
        && SUCCEEDED(writing->GetSystemFontCollection(&fonts)) && SUCCEEDED(fonts->FindFamilyName(name, &at, &found)) && found;
}

bool pages(const wchar_t* path) {
    Kit kit;
    CHECK(kit.create());
    const auto scenes = prototype(path);
    CHECK(scenes.size() == 150);
    // Sem a fonte do protótipo, como em um Windows Server, os textos têm outra largura. As frases e a ordem continuam conferidas.
    const bool same_font = has_font(L"Segoe UI Variable Text");
    {
        // Maior que qualquer tela. A do CI é menor que as páginas, e o Windows cortava a janela ao criar.
        PanelWindow panel(kit);
        CHECK(panel.open(PanelPage::general, facts_of("geral-ok"), Theme::light, {false, 96, still_motion, SetForegroundWindow, light_palette(), {5000, 4000}}));
        Image image;
        CHECK(panel.still(image, nullptr) && image.width == 5000 && image.height == 4000);
    }
    bool good = true;
    if (!same_font) std::puts("sem a fonte do protótipo: medidas não comparadas");
    for (const auto& [scene, wanted] : scenes) for (const auto theme : {Theme::light, Theme::dark}) {
        PanelWindow panel(kit);
        const auto& frame = wanted.front();
        CHECK(panel.open(page_of(scene), facts_of(scene), theme, {false, 96, still_motion, SetForegroundWindow, theme == Theme::light ? light_palette() : dark_palette(), {static_cast<LONG>(frame.w), static_cast<LONG>(frame.h)}, stopped_clock}));
        // A busca escrita e a pergunta aberta fazem parte destas cenas.
        if (page_of(scene) >= PanelPage::history || page_of(scene) == PanelPage::words) write_draft(panel, scene);
        Image image;
        std::vector<PanelWindow::Said> said;
        CHECK(panel.still(image, &said) && image.width == static_cast<UINT>(frame.w) && image.height == static_cast<UINT>(frame.h));
        const auto wrong = [&](const Measure& m, const wchar_t* why, const Box& got) {
            std::printf("%s: %s: %s\n  protótipo %.1f %.1f %.1f %.1f, janela %.1f %.1f %.1f %.1f\n", scene.c_str(), narrow(why).c_str(), narrow(m.text).c_str(), m.x, m.y, m.w, m.h, got.x, got.y, got.w, got.h);
        };
        bool same = true;
        // Cada frase existe, no lugar em que o protótipo a mostra.
        std::vector<Measure> controls;
        for (const auto& m : wanted) {
            if (m.kind == 'C') controls.push_back(m);
            if (m.kind != 'T') continue;
            // O nome da página aparece duas vezes. Vale a mais perto.
            auto found = said.end();
            for (auto i = said.begin(); i != said.end(); ++i) if (i->text == m.text && (found == said.end() || std::abs(i->box.x - m.x) < std::abs(found->box.x - m.x))) found = i;
            if (found == said.end()) { wrong(m, L"frase ausente", {}); same = false; continue; }
            const auto& box = found->box;
            const float middle = box.y + box.h / 2, there = m.y + m.h / 2;
            const bool lines = !found->wrapped || std::abs(found->height - m.h) < 8;
            const float across = found->wrapped && m.h > 25 ? m.w : found->width;
            if (same_font && (std::abs(box.x - m.x) > 1 || std::abs(middle - there) > 1.6f || !lines || std::abs(across - m.w) > 1.5f)) {
                wrong(m, L"fora do lugar", {box.x, box.y, found->width, found->height});
                same = false;
            }
            said.erase(found);
        }
        // Nada a mais, fora do título da janela e dos nomes das páginas.
        for (const auto& s : said) if (s.text != L"Enuncy" && s.text != general && s.text != speaking && s.text != sounds && s.text != visuals && s.text != powers && s.text != voicing && s.text != destinies && s.text != lexicon && s.text != past && s.text != counted && s.text != privately && s.text != carrying) { wrong({'T', 0, 0, 0, 0, s.text}, L"frase a mais", s.box); same = false; }
        std::vector<Box> made;
        for (const auto& n : panel.nodes()) {
            if (n.kind == PanelWindow::Kind::radio || n.kind == PanelWindow::Kind::toggle || n.kind == PanelWindow::Kind::button || n.kind == PanelWindow::Kind::progress || n.kind == PanelWindow::Kind::image || n.kind == PanelWindow::Kind::slider || n.kind == PanelWindow::Kind::press || n.kind == PanelWindow::Kind::field || n.kind == PanelWindow::Kind::drawer || n.kind == PanelWindow::Kind::bar || (n.kind == PanelWindow::Kind::pages && n.flow)) made.push_back(panel.view(n.id));
        }
        CHECK(made.size() == controls.size());
        const auto order = [](const auto& a, const auto& b) { return std::abs(a.y - b.y) > 4 ? a.y < b.y : a.x < b.x; };
        std::ranges::sort(made, order);
        std::ranges::sort(controls, order);
        for (std::size_t i = 0; same_font && i < made.size(); ++i)
            if (std::abs(made[i].x - controls[i].x) > 1.5f || std::abs(made[i].y - controls[i].y) > 2 || std::abs(made[i].w - controls[i].w) > 2 || std::abs(made[i].h - controls[i].h) > 1.5f) {
                wrong(controls[i], L"controle fora do lugar", made[i]);
                same = false;
            }
        if (!same) { good = false; break; }
        // A pergunta fica no meio, sobre a página escurecida.
        if (const auto asked = std::ranges::find(wanted, 'D', &Measure::kind); asked != wanted.end()) {
            const auto box = panel.view(PanelWindow::question);
            CHECK(!same_font || (std::abs(box.x - asked->x) < 1 && std::abs(box.y - asked->y) < 1.5f && std::abs(box.w - asked->w) < 1 && std::abs(box.h - asked->h) < 1.5f));
            CHECK(GetRValue(pixel(image, 4, frame.h - 4)) < 0x90);
            continue;
        }
        // As cores do tema: fundo, coluna das páginas, marca vermelha e o controle ligado.
        const bool dark = theme == Theme::dark, thin = frame.w < 720;
        CHECK(near_to(pixel(image, frame.w - 14, frame.h - 4), dark ? RGB(0x14, 0x15, 0x17) : RGB(255, 255, 255)));
        CHECK(near_to(pixel(image, 300, 4), dark ? RGB(0x1a, 0x1c, 0x1f) : RGB(0xf5, 0xf6, 0xf8)));
        const auto live = (dark ? dark_palette() : light_palette()).live;
        CHECK(thin || (near_to(pixel(image, 100, frame.h - 4), dark ? RGB(0x1a, 0x1c, 0x1f) : RGB(0xf5, 0xf6, 0xf8)) && near_to(pixel(image, 29, 67.f + 38 * static_cast<float>(page_of(scene)) + (page_of(scene) >= PanelPage::voice ? 12 : 0) + (page_of(scene) >= PanelPage::history ? 12 : 0) + (page_of(scene) >= PanelPage::privacy ? 12 : 0)), live)));
    }
    CHECK(good);
    return true;
}
// Nada é cortado em outra escala, em janela estreita ou em alto contraste. São três partes, porque em um computador lento uma só passava do prazo.
bool fits_in(const wchar_t* path, std::size_t part) {
    Kit kit;
    CHECK(kit.create() && part < 3);
    const auto scenes = prototype(path);
    CHECK(scenes.size() == 150);
    std::size_t index = 0, tried = 0;
    for (const auto& [scene, ignored] : scenes) if (index++ % 3 == part && ++tried) for (const UINT dpi : {96u, 120u, 144u, 192u}) for (const LONG wide : {960L, 720L, 480L}) for (const bool contrast : {false, true}) {
        if (contrast && dpi != 96) continue;
        PanelWindow panel(kit);
        CHECK(panel.open(page_of(scene), facts_of(scene), Theme::light, {false, dpi, still_motion, SetForegroundWindow, contrast ? contrast_palette() : light_palette(), {wide, 1700}, stopped_clock}));
        write_draft(panel, scene);
        Image image;
        std::vector<PanelWindow::Said> said;
        CHECK(panel.still(image, &said));
        for (const auto& s : said) {
            const bool fits = (s.wrapped ? s.height <= s.box.h + .6f : s.width <= s.box.w + 1.1f) && s.box.x >= 0 && s.box.x + (std::min)(s.width, s.box.w) <= wide + 1.f;
            if (!fits) std::printf("%s, %u, %ld: cortado: %s (%.1f de %.1f)\n", scene.c_str(), dpi, wide, narrow(s.text).c_str(), s.width, s.box.w);
            CHECK(fits);
        }
        for (const auto& n : panel.nodes()) for (const auto& m : panel.nodes()) {
            using K = PanelWindow::Kind;
            const auto act = [](K k) { return k == K::button || k == K::toggle || k == K::radio || k == K::pages || k == K::slider || k == K::press || k == K::field || k == K::drawer || k == K::bar; };
            if (&n == &m || !act(n.kind) || !act(m.kind)) continue;
            const auto a = panel.view(n.id), b = panel.view(m.id);
            CHECK(a.x + a.w <= b.x + .5f || b.x + b.w <= a.x + .5f || a.y + a.h <= b.y + .5f || b.y + b.h <= a.y + .5f);
        }
    }
    CHECK(tried == 50);
    return true;
}
// Estatísticas, com os números e as datas mais largos que cabem na página, nos três períodos. Também as notas das barras.
bool figures() {
    Kit kit;
    CHECK(kit.create());
    auto facts = facts_of("stat-mil");
    Figures big = *facts.figures.numbers;
    const int day = facts.figures.today;
    big.total = {987'654'321, 1'234'567, 3'600'000ull * 98'765 + 47 * 60'000, 0};
    big.days[day] = big.weeks[week_of(day)] = {2'345'678, 1'234, 3'600'000ull * 23 + 59 * 60'000, 0};
    big.hours[0] = 1'234'567, big.hours[23] = 345'678;
    for (auto* best : {&big.longest, &big.fastest, &big.busiest, &big.steady}) *best = {1'234'567, day - 455};
    for (const auto mark : {Mark::first, Mark::thousand, Mark::streak, Mark::terms, Mark::million}) std::erase_if(big.reached, [&](const auto& one) { return one.first.first == mark; }), big.reached[{mark, 1}] = day - 455;
    facts.figures.numbers = std::make_shared<const Figures>(std::move(big));
    facts.figures.unsaved = true;
    int seen_bars = 0;
    for (const auto* which : {"stat-dia", "stat-semana", "stat-total", "stat-ano", "stat-conq", "stat-tini", "stat-off", "stat-mudo", "stat-lock", "stat-zera"}) for (const UINT dpi : {96u, 144u, 192u}) for (const LONG wide : {960L, 720L, 480L}) for (const auto& [theme, palette] : {std::pair{Theme::light, light_palette()}, {Theme::dark, dark_palette()}, {Theme::light, contrast_palette()}}) {
        const std::string scene = which;
        PanelWindow panel(kit);
        const auto shown = scene == "stat-dia" || scene == "stat-semana" || scene == "stat-total" || scene == "stat-ano" || scene == "stat-conq" ? facts : facts_of(scene);
        CHECK(panel.open(PanelPage::figures, shown, theme, {false, dpi, still_motion, SetForegroundWindow, palette, {wide, 1900}}));
        write_draft(panel, scene);
        Image image;
        std::vector<PanelWindow::Said> said;
        CHECK(panel.still(image, &said));
        for (const auto& s : said) {
            const bool fits = (s.wrapped ? s.height <= s.box.h + .6f : s.width <= s.box.w + 1.1f) && s.box.x >= 0 && s.box.x + (std::min)(s.width, s.box.w) <= wide + 1.f;
            if (!fits) std::printf("%s, %u, %ld: cortado: %s (%.1f de %.1f)\n", which, dpi, wide, narrow(s.text).c_str(), s.width, s.box.w);
            CHECK(fits);
        }
        // Dois textos da página nunca ficam um sobre o outro. A pergunta cobre a página de propósito.
        if (scene != "stat-zera") for (std::size_t i = 0; i < said.size(); ++i) for (std::size_t j = i + 1; j < said.size(); ++j) {
            const auto &a = said[i], &b = said[j];
            if (!a.flow || !b.flow) continue;
            const float across = (std::min)(a.box.x + (std::min)(a.width, a.box.w), b.box.x + (std::min)(b.width, b.box.w)) - (std::max)(a.box.x, b.box.x), down = (std::min)(a.box.y + a.height, b.box.y + b.height) - (std::max)(a.box.y, b.box.y);
            if (across > 1.5f && down > 2) std::printf("%s, %u, %ld: um sobre o outro: %s e %s\n", which, dpi, wide, narrow(a.text).c_str(), narrow(b.text).c_str());
            CHECK(across <= 1.5f || down <= 2);
        }
        for (const auto& n : panel.nodes()) if (n.kind == PanelWindow::Kind::bar) {
            ++seen_bars;
            CHECK(n.box.w > 3 && n.tip.x >= 0 && n.tip.x + n.tip.w <= wide && n.tip.y >= 0);
        }
    }
    CHECK(seen_bars > 1000);
    return true;
}
// As mesmas cenas em arquivos, para olhar lado a lado.
bool stills(const wchar_t* directory, const wchar_t* path) {
    Kit kit;
    CHECK(kit.create());
    fs::create_directories(directory);
    const auto save = [&](const Image& image, const std::string& name) {
        std::ofstream(fs::path(directory) / (name + "_" + std::to_string(image.width) + "_" + std::to_string(image.height) + "_.bgra"), std::ios::binary).write(reinterpret_cast<const char*>(image.data.data()), image.data.size());
    };
    for (const auto& [scene, wanted] : prototype(path)) for (const auto theme : {Theme::light, Theme::dark}) {
        PanelWindow panel(kit);
        Image image;
        const auto& frame = wanted.front();
        CHECK(panel.open(page_of(scene), facts_of(scene), theme, {false, 96, still_motion, SetForegroundWindow, theme == Theme::light ? light_palette() : dark_palette(), {static_cast<LONG>(frame.w), static_cast<LONG>(frame.h)}, stopped_clock}));
        if (page_of(scene) >= PanelPage::history || page_of(scene) == PanelPage::words) write_draft(panel, scene);
        CHECK(panel.still(image));
        save(image, scene + (theme == Theme::dark ? "-e" : ""));
        // A nota de uma barra, com o mouse em cima.
        std::vector<int> bars;
        for (const auto& n : panel.nodes()) if (n.kind == PanelWindow::Kind::bar) bars.push_back(n.id);
        if (bars.empty()) continue;
        const auto over = panel.view(bars[bars.size() * 2 / 3]);
        SendMessageW(panel.window(), WM_MOUSEMOVE, 0, MAKELPARAM(static_cast<int>(over.x + over.w / 2), static_cast<int>(over.y + 20)));
        CHECK(panel.still(image));
        save(image, scene + "-nota" + (theme == Theme::dark ? "-e" : ""));
    }
    std::vector<std::pair<std::string, TrayFacts>> menus;
    TrayFacts idle;
    idle.key = L"Ctrl + Mouse 4";
    idle.review = Reviewing::rules;
    idle.closed = idle.undoable = idle.loaded = true;
    menus.push_back({"parado", idle});
    auto next = idle;
    next.drafts = 2;
    menus.push_back({"rascunhos", next});
    next = idle;
    next.suspended = true, next.enabled = false;
    menus.push_back({"suspenso", next});
    next = idle;
    next.engine = Card{L"Motor não encontrado", L"Escolha a pasta nos Painéis", {}};
    menus.push_back({"erro", next});
    next = idle;
    next.active = next.recording = true, next.clock = L"0:12", next.place = L"Codex";
    menus.push_back({"gravando", next});
    next = idle;
    next.stuck = next.recoverable = true;
    menus.push_back({"trecho", next});
    for (const auto& [name, facts] : menus) for (const auto theme : {Theme::light, Theme::dark}) {
        Image image;
        TrayMenu menu(kit, compose_tray(facts), theme == Theme::light ? light_palette() : dark_palette(), 96);
        CHECK(menu.handle() && menu.still(image, id::begin));
        save(image, "menu-" + name + (theme == Theme::dark ? "-e" : ""));
    }
    for (int icon = 0; icon < tray_icons; ++icon) for (const int size : tray_sizes) for (const bool dark : {true, false}) {
        const auto made = make_tray_icon(kit, static_cast<TrayIcon>(icon), size, dark);
        CHECK(made);
        Image image{static_cast<UINT>(size), static_cast<UINT>(size), std::vector<BYTE>(size * size * 4)};
        ICONINFO info{};
        GetIconInfo(made, &info);
        BITMAPINFO layout{};
        layout.bmiHeader = {sizeof(layout.bmiHeader), size, -size, 1, 32, BI_RGB, 0, 0, 0, 0, 0};
        const auto dc = GetDC(nullptr);
        GetDIBits(dc, info.hbmColor, 0, size, image.data.data(), &layout, DIB_RGB_COLORS);
        ReleaseDC(nullptr, dc);
        DeleteObject(info.hbmColor), DeleteObject(info.hbmMask), DestroyIcon(made);
        save(image, "icone-" + std::to_string(icon) + "-" + std::to_string(size) + (dark ? "-e" : ""));
    }
    return true;
}

// ---------- o programa aberto ----------

const std::wstring said = L"Marque na terça, não, na quinta. Houveram problemas , viu.", ruled = L"Marque na quinta. Houve problemas, viu.";
std::string with(std::map<std::string, std::string> changed = {}) {
    changed.try_emplace("engine", json(folder->root / L"motor"));
    changed.try_emplace("reviewer", json(folder->root / L"revisor"));
    changed.try_emplace("idleSeconds", "-1");
    return third(changed);
}
Settings kept() { return on_disk(); }
bool ready() { return until([] { return shows(L"| Turbo |"); }) && resting(); }
bool text(const std::wstring& expected) { return until([&] { const auto now = scene(); return now.editable && now.text.starts_with(expected); }); }
bool gone() { return until([] { return !panes::window(); }); }
bool shut() { PostMessageW(panes::window(), WM_CLOSE, 0, 0); return gone(); }
void type(WPARAM key) { PostMessageW(panes::window(), WM_KEYDOWN, key, 1); }
// Gravações de settings.json desde a última conta. As outras passam pelo mesmo ponto com outro nome.
std::atomic<int> writes = 0;
void count(const char* step) { if (step == "registered"sv) ++writes; }

// Uma janela comum desta área de trabalho, no lugar do programa em que a pessoa estava.
struct Place {
    HWND window{};
    std::thread thread;
    explicit Place(const wchar_t* type = L"STATIC") {
        std::atomic<bool> made = false;
        thread = std::thread([&, type] {
            if (type != L"STATIC"sv) {
                WNDCLASSW own{};
                own.lpfnWndProc = DefWindowProcW;
                own.hInstance = GetModuleHandleW(nullptr);
                own.lpszClassName = type;
                RegisterClassW(&own);
            }
            window = CreateWindowExW(0, type, L"lugar", WS_POPUP, 0, 0, 10, 10, nullptr, nullptr, GetModuleHandleW(nullptr), nullptr);
            made = true;
            MSG message{};
            while (GetMessageW(&message, nullptr, 0, 0) > 0) DispatchMessageW(&message);
            DestroyWindow(window);
        });
        while (!made) Sleep(1);
    }
    ~Place() {
        PostThreadMessageW(GetThreadId(thread.native_handle()), WM_QUIT, 0, 0);
        thread.join();
    }
};

// Abre, passa pelas páginas, lê tudo como um leitor de tela e fecha, pelos dois caminhos. Nada do ditado pode mudar.
bool tour() {
    const auto file = folder->file(Store::settings);
    const int opens = device.opens, attempts = device.attempts;
    const auto processes = created();
    const auto bytes = read_bytes(file);
    // Uma fonte sem quadros novos é dada como parada, então a gravação continua chegando.
    device.flowing = !device.closed();
    const auto before = scene();
    const auto status = seen();
    const auto was = facing.load();
    for (const bool key : {false, true}) {
        CHECK(panel(general));
        facing = panes::window();
        CHECK(panel(speaking) && !panes::all().empty() && panel(general) && panel(sounds) && panel(visuals) && panel(powers) && panel(speaking));
        // Tempo para algo dar errado por trás.
        Sleep(120);
        if (key) type(VK_ESCAPE);
        CHECK(key ? gone() : shut());
        facing = was;
    }
    const auto now = scene();
    CHECK(device.opens == opens && device.attempts == attempts && created() == processes && read_bytes(file) == bytes);
    CHECK(now.generation == before.generation && now.dictation == before.dictation && now.mood == before.mood && (device.flowing || now.text == before.text) && now.review == before.review && now.drafts.size() == before.drafts.size());
    // Gravando, só o tempo e o nível mudam.
    CHECK(device.flowing ? shows(L"| Gravando |") : seen() == status);
    device.flowing = false;
    return true;
}
bool quiet() {
    const auto file = folder->file(Store::settings);
    // Sem motor escolhido, e com um arquivo que não se entende.
    {
        Opened app;
        CHECK(resting() && tour() && app.close());
    }
    write_bytes(file, "{metade");
    {
        Opened app;
        CHECK(resting() && tour() && app.close());
    }
    write_bytes(file, with({{"review", "\"model\""}}));
    write_bytes(folder->file(Store::look), R"({"version":1,"theme":"dark","compact":false,"width":660,"height":0,"review":true})");
    Opened app;
    CHECK(ready() && until([] { return !kept().engine.seal.empty() && !kept().reviewer.seal.empty(); }) && tour());
    // Suspenso.
    CHECK(choose(L's') && until([] { return shows(L"Atalhos suspensos"); }) && until([] { return kept().suspended; }) && tour());
    CHECK(choose(L'r') && resting() && until([] { return !kept().suspended; }));
    CHECK(!created() && !device.attempts);
    // Gravando: o microfone aberto continua aberto. Depois, em pausa, com texto e com um segundo rascunho guardado.
    CHECK(dictate() && until([] { return created(speech_exe) == 1; }) && tour() && !device.closed() && shows(L"| Gravando |"));
    press(pause);
    CHECK(paused() && until([] { return scene().mood == Mood::paused && !scene().text.empty(); }) && until([] { return created(review_exe) == 1; }));
    // O auxiliar da próxima fala também já abriu. As páginas não podem abrir outro.
    CHECK(until([] { return created(speech_exe) == 2; }));
    CHECK(until([] { return shows(L"| Pausa |"); }) && tour());
    press(cancel);
    CHECK(resting() && tour() && app.close());
    return true;
}

bool applied() {
    const auto file = folder->file(Store::settings);
    write_bytes(file, with());
    passing = count;
    auto expected = kept();
    struct Control { const wchar_t* page; const wchar_t* name; std::function<void(Settings&)> change; };
    const std::vector<Control> controls{
        {general, starting_up, [](Settings& s) { s.startup = !s.startup; }},
        {general, L"Suspender atalhos", [](Settings& s) { s.suspended = !s.suspended; }},
        {speaking, rules, [](Settings& s) { s.review = Reviewing::rules; }},
        {speaking, model, [](Settings& s) { s.review = Reviewing::model; }},
        {speaking, direct, [](Settings& s) { s.review = Reviewing::direct; }},
        {speaking, rules, [](Settings& s) { s.review = Reviewing::rules; }},
        {speaking, glimpse, [](Settings& s) { s.preview = !s.preview, s.power = Power::custom; }},
        {speaking, pausing, [](Settings& s) { s.require_pause = !s.require_pause; }}};
    {
        Opened app;
        CHECK(ready() && until([] { return !kept().engine.seal.empty(); }));
        expected = kept();
        CHECK(panel(general));
        const auto listener = panes::listen();
        CHECK(listener);
        for (const auto& control : controls) {
            CHECK(panel(control.page));
            const auto heard = listener->heard(L"Guardado");
            const bool was = panes::on(control.name);
            writes = 0;
            control.change(expected);
            const auto same = [&] { auto now = kept(); if (control.name == model) now.reviewer = expected.reviewer; return now == expected; };
            CHECK(panes::press(control.name) && until(same) && until([&] { return panes::on(control.name) != was; }));
            // Uma gravação só, e a página diz que guardou.
            // Com quem mostra e quem ouve no mesmo processo, o Windows entrega cada aviso duas vezes.
            CHECK(until([&] { return listener->heard(L"Guardado") > heard; }));
            Sleep(60);
            if (control.name != model) CHECK(writes == 1);
            // O revisor conferido pela primeira vez guarda a própria conferência depois.
            if (control.name == model) {
                CHECK(until([] { return !kept().reviewer.seal.empty(); }) && writes == 2);
                expected = kept();
                CHECK(expected.review == Reviewing::model);
            }
        }
        CHECK(app.close());
    }
    {
        Opened app;
        CHECK(until([] { return shows(L"Atalhos suspensos"); }) && kept() == expected);
        CHECK(panel(general) && panes::on(starting_up) && panes::on(L"Suspender atalhos") && panel(speaking) && panes::on(rules) && !panes::on(glimpse) && panes::on(pausing));
        CHECK(panel(general) && flip(L"Suspender atalhos") && resting() && flip(starting_up) && until([] { return !kept().suspended && !kept().startup; }));
        // Outra pasta, escolhida na janela do Windows. Desistir não muda nada.
        const auto other = folder->speech(L"outro motor");
        const int asked = picks;
        writes = 0;
        CHECK(panes::says(L"motor") && panes::press(L"Trocar pasta") && until([&] { return picks == asked + 1; }));
        Sleep(60);
        CHECK(!writes && kept().engine.path == folder->root / L"motor");
        picked = other;
        CHECK(panes::press(L"Trocar pasta") && until([&] { return fs::path(kept().engine.path) == other && !kept().engine.seal.empty(); }) && until([&] { return panes::says(L"outro motor"); }) && until([] { return panes::says(L"Conferida hoje às"); }));
        CHECK(speaks());
        // Uma pasta de rede é recusada, e a página diz por quê.
        picked = L"\\\\servidor\\motor";
        CHECK(panes::press(L"Trocar pasta") && until([] { return panes::says(L"Use uma pasta deste computador"); }));
        const int attempts = device.attempts;
        press(start);
        CHECK(until([] { return shows(L"Motor de fala ausente"); }) && device.attempts == attempts);
        press(cancel);
        picked = folder->root / L"motor";
        CHECK(resting() && panes::press(L"Escolher outra") && until([] { return panes::says(L"Conferida hoje às"); }));
        // A pasta de volta e já conferida. Antes disso, uma gravação ainda pode estar no meio.
        CHECK(until([] { const auto now = kept(); return now.engine.path == folder->root / L"motor" && !now.engine.seal.empty(); }));
        // Outro programa segura o arquivo: a mudança vale, a página diz que não foi guardada e tenta de novo a pedido.
        CHECK(panel(speaking));
        const auto before = read_bytes(file);
        const auto held = CreateFileW(file.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, 0, nullptr);
        CHECK(held != INVALID_HANDLE_VALUE && flip(pausing) && until([] { return panes::says(unsaved); }) && !panes::on(pausing) && read_bytes(file) == before && panes::enabled(L"Tentar de novo"));
        CloseHandle(held);
        CHECK(panes::press(L"Tentar de novo") && until([] { return !panes::says(unsaved); }) && until([] { return !kept().require_pause; }) && app.close());
    }
    // Uma conferência longa mostra o andamento e para a pedido. Os arquivos são grandes só no nome.
    // Sem conteúdo no disco. A conferência é cancelada no meio, e precisa durar mais do que a janela leva para abrir.
    constexpr auto huge = 16ll << 30;
    const auto large = folder->root / L"grande";
    fs::create_directories(large / L"cuda");
    fs::copy_file(folder->root / L"motor" / L"modelo.bin", large / L"modelo.bin");
    fs::copy_file(folder->root / L"motor" / L"vad.bin", large / L"vad.bin");
    for (const auto* name : {L"ggml-base.dll", L"ggml.dll", L"whisper.dll", L"ggml-cpu-haswell.dll", L"ggml-cuda.dll"}) {
        const auto one = CreateFileW((large / L"cuda" / name).c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, 0, nullptr);
        DWORD ignored = 0;
        FILE_END_OF_FILE_INFO end{};
        end.EndOfFile.QuadPart = huge;
        CHECK(DeviceIoControl(one, FSCTL_SET_SPARSE, nullptr, 0, nullptr, 0, &ignored, nullptr) && SetFileInformationByHandle(one, FileEndOfFileInfo, &end, sizeof end));
        CloseHandle(one);
    }
    SetEnvironmentVariableW(L"ENUNCY_FAKE_BYTES", std::to_wstring(huge).c_str());
    write_bytes(file, with({{"engine", json(large)}}));
    Opened app;
    CHECK(resting() && panel(general) && until([] { return panes::says(L"Conferindo os arquivos, "); }));
    CHECK(until([] { for (const auto& it : panes::all()) if (it.value && *it.value >= 1) return true; return false; }, 60000));
    const int attempts = device.attempts;
    CHECK(panes::press(L"Cancelar") && until([] { return panes::says(L"A conferência parou no meio"); }) && panes::enabled(L"Conferir agora") && kept().engine.seal.empty());
    Sleep(200);
    CHECK(panes::says(L"A conferência parou no meio") && device.attempts == attempts);
    CHECK(panes::press(L"Conferir agora") && until([] { return panes::says(L"Conferindo os arquivos, "); }) && panes::press(L"Cancelar") && until([] { return panes::says(L"A conferência parou no meio"); }) && app.close());
    return true;
}

bool reviewed() {
    const auto file = folder->file(Store::settings);
    SetEnvironmentVariableW(L"ENUNCY_FAKE", L"rules");
    SetEnvironmentVariableW(L"ENUNCY_LLAMA_ANSWER", ruled.c_str());
    const auto dictated = [](const std::wstring& expected) {
        if (!dictate()) return false;
        press(pause);
        // Sem o modelo, a pausa também diz por quê.
        return paused(L"| Pausa") && text(expected);
    };
    const auto over = [] { press(cancel); return resting(); };
    write_bytes(file, with({{"reviewer", "\"\""}}));
    Opened app;
    CHECK(ready() && panel(speaking) && panes::on(direct) && !panes::says(L"Pasta do revisor") && panes::says(L"Pode errar. Confira os destaques."));
    CHECK(dictated(said) && scene().marks.empty() && over());
    CHECK(panes::press(rules) && until([] { return panes::on(rules); }) && dictated(ruled) && scene().marks.size() == 2 && over() && !created(review_exe));
    // Sem pasta aceita, o modelo não trabalha. Valem as regras, e a página pede a pasta.
    CHECK(panes::press(model) && until([] { return panes::on(model) && panes::says(L"Nenhuma pasta escolhida. Até lá, valem as regras locais."); }));
    CHECK(dictated(ruled) && over() && !created(review_exe));
    picked = folder->root / L"motor";
    CHECK(panes::press(L"Escolher a pasta") && until([] { return panes::says(L"Falta um arquivo nesta pasta"); }) && dictated(ruled) && over() && !created(review_exe) && kept().reviewer.seal.empty());
    // Com a memória curta, o texto direto e as regras continuam, e a página explica.
    picked = folder->root / L"revisor";
    CHECK(panes::press(L"Escolher outra") && until([] { return panes::says(L"Conferida hoje às") && !kept().reviewer.seal.empty(); }));
    cramped = true;
    CHECK(dictated(ruled) && until([] { return panes::says(L"Sem memória livre na placa agora. O texto direto continua"); }) && !created(review_exe) && over());
    cramped = false;
    // Com memória e pasta aceita, os três trabalham.
    SetEnvironmentVariableW(L"ENUNCY_LLAMA", L"slow_load");
    CHECK(dictate());
    press(pause);
    CHECK(until([] { return panes::says(L"Em uso. Revisando a última fala."); }) && until([] { return created(review_exe) == 1; }) && text(ruled));
    SetEnvironmentVariableW(L"ENUNCY_LLAMA", nullptr);
    // Voltar ao texto direto solta o revisor.
    CHECK(panes::press(direct) && until([] { return panes::on(direct) && !panes::says(L"Pasta do revisor"); }) && until([] { return scene().mood == Mood::paused; }) && over());
    CHECK(dictated(said) && over());
    CHECK(panes::press(model) && until([] { return panes::on(model); }) && dictated(ruled) && until([] { return created(review_exe) == 2; }) && until([] { return scene().mood == Mood::paused; }) && over() && app.close());
    return true;
}

// O que os dois lugares e os dois arquivos dizem da revisão, sempre junto.
bool agrees(Reviewing mode, bool on) {
    const auto* name = mode == Reviewing::direct ? direct : mode == Reviewing::rules ? rules : model;
    const std::wstring star = L"Revisão: "s + mode_name(mode) + (mode == Reviewing::direct ? L"" : on ? L", ligada" : L", suspensa");
    CHECK(until([&] { return panes::on(name) && scene().review == on && panes::find(star, editor).has_value(); }));
    for (const auto* other : {direct, rules, model}) CHECK(panes::on(other) == (other == name));
    CHECK((panes::says(L"Suspendeu ") && panes::enabled(L"Religar")) == (mode != Reviewing::direct && !on) && panes::says(L"Suspende e religa ") == on);
    CHECK(until([&] { return kept().review == mode && LookFile(folder->file(Store::look)).current().review == on; }));
    return true;
}
bool star() {
    write_bytes(folder->file(Store::settings), with());
    SetEnvironmentVariableW(L"ENUNCY_FAKE", L"rules");
    {
        Opened app;
        CHECK(ready() && dictate());
        press(pause);
        // Em Direto, a estrela explica e leva ao lugar de escolher.
        CHECK(paused() && text(said) && panes::press(L"Revisão: Direto", editor) && until([] { return panes::find(L"Escolher modo", editor).has_value(); }));
        CHECK(!panes::window() && panes::press(L"Escolher modo", editor) && until([] { return panes::on(speaking); }) && agrees(Reviewing::direct, false));
        // Escolher um modo o liga. A estrela suspende e religa sem trocar o modo.
        CHECK(panes::press(rules) && agrees(Reviewing::rules, true));
        CHECK(panes::press(L"Revisão: Regras locais, ligada", editor) && agrees(Reviewing::rules, false));
        CHECK(panes::press(L"Revisão: Regras locais, suspensa", editor) && agrees(Reviewing::rules, true));
        CHECK(panes::press(model) && agrees(Reviewing::model, true));
        CHECK(panes::press(L"Revisão: Regras e modelo, ligada", editor) && agrees(Reviewing::model, false));
        CHECK(panes::press(L"Religar") && agrees(Reviewing::model, true));
        CHECK(panes::press(L"Revisão: Regras e modelo, ligada", editor) && agrees(Reviewing::model, false));
        // O modo marcado, escolhido de novo, também religa. Direto risca a estrela.
        CHECK(panes::press(model) && agrees(Reviewing::model, true) && panes::press(direct) && agrees(Reviewing::direct, false));
        CHECK(panes::press(rules) && agrees(Reviewing::rules, true) && panes::press(L"Revisão: Regras locais, ligada", editor) && agrees(Reviewing::rules, false));
        press(cancel);
        CHECK(resting() && app.close());
    }
    // Suspensa, continua suspensa ao abrir de novo, com o mesmo modo.
    Opened app;
    CHECK(ready() && panel(speaking) && panes::on(rules) && panes::says(L"Suspendeu Regras locais. Vale o texto direto até você religar.") && dictate());
    press(pause);
    CHECK(paused() && text(said) && agrees(Reviewing::rules, false) && app.close());
    return true;
}

bool offers(const Shown& shown, std::initializer_list<UINT> wanted) {
    std::set<UINT> all(wanted), got;
    for (const auto& [number, state] : shown.states) if (number != id::separator && !(state & MF_GRAYED)) got.insert(number);
    for (const UINT always : {id::toggle, id::panels, id::quit}) all.insert(always);
    if (got == all) return true;
    for (const auto one : all) if (!got.contains(one)) std::printf("falta %u\n", one);
    for (const auto one : got) if (!all.contains(one)) std::printf("sobra %u\n", one);
    return false;
}
bool items() {
    // Todas as combinações: cada letra vale para um item só, está no texto dele, e nada que não vale aparece.
    for (unsigned bits = 0; bits < 1u << 12; ++bits) {
        const auto bit = [&](int n) { return (bits >> n & 1) != 0; };
        TrayFacts f;
        f.active = bit(0), f.recording = bit(0) && bit(1), f.suspended = bit(2), f.enabled = !bit(2);
        if (bit(3)) f.engine = Card{L"Motor não encontrado", L"Escolha a pasta nos Painéis", {}};
        f.recoverable = bit(4), f.stuck = bit(5), f.drafts = bit(6) ? 2 : 0, f.closed = bit(7), f.undoable = bit(8), f.loaded = bit(9), f.loadable = bit(10), f.checking = bit(3) && bit(11);
        const auto made = compose_tray(f);
        std::set<wchar_t> letters;
        std::set<UINT> ids;
        for (std::size_t i = 0; i < made.items.size(); ++i) {
            const auto& item = made.items[i];
            if (item.id == id::separator) { CHECK(i && i + 1 < made.items.size() && made.items[i + 1].id != id::separator); continue; }
            CHECK(ids.insert(item.id).second && letters.insert(item.letter).second && !item.text.empty());
            auto lower = item.text;
            for (auto& c : lower) c = static_cast<wchar_t>(towlower(c));
            CHECK(lower.find(item.letter) != lower.npos);
        }
        const bool still = f.enabled && !f.recording;
        const auto one = [&](UINT number, bool wanted) { return ids.contains(number) == wanted; };
        CHECK(one(id::begin, still && !f.active && !f.engine) && one(id::blank, still && !f.active) && one(id::drafts, still && !f.active && f.drafts));
        CHECK(one(id::recover, f.recoverable) && one(id::discard, f.stuck) && one(id::reopen, still && f.closed) && one(id::erase, f.closed && !f.recording) && one(id::withdraw, still && f.undoable));
        CHECK(one(id::unload, f.loaded && !f.recording) && one(id::load, !f.loaded && f.loadable && !f.recording && !f.engine) && one(id::toggle, true) && one(id::panels, true) && one(id::quit, true));
        CHECK(made.icon == (f.recording ? TrayIcon::recording : f.suspended ? TrayIcon::suspended : TrayIcon::idle) && made.tip.starts_with(L"Enuncy. ") && !made.title.empty());
    }
    // Nada fica pronto depois da fala, para o menu oferecer sempre a mesma coisa.
    write_bytes(folder->file(Store::settings), with({{"idleSeconds", "0"}}));
    const Place place, other, bar(L"Shell_TrayWnd");
    facing = place.window;
    Opened app;
    CHECK(ready());
    // A barra de tarefas passa para a frente antes de o menu abrir.
    const auto at_bar = [&] { facing = bar.window; return look_at_menu(); };
    auto shown = at_bar();
    CHECK(offers(shown, {id::begin, id::blank, id::load}) && shown.has(L"Pronto. Texto direto") && shown.has(L"Iniciar ditado, Ctrl + Mouse 4") && !shown.has(L"Tema"));
    device.flowing = true;
    device.feed(40, {0.5f});
    raised = nullptr;
    CHECK(choose(L'i') && until([] { return device.opens == 1; }) && until([] { return scene().mood == Mood::recording; }) && raised == place.window);
    facing = bar.window;
    shown = look_at_menu();
    CHECK(offers(shown, {}) && shown.has(L"Gravando. 0:0") && shown.has(L", em panes_tests"));
    facing = place.window;
    press(pause);
    device.flowing = false;
    CHECK(paused() && until([] { return !scene().text.empty() && scene().mood == Mood::paused; }));
    // O ditado é daquela janela, não da barra nem de outra. Nelas, retomar não abre o microfone.
    for (const auto wrong : {bar.window, other.window}) {
        facing = wrong;
        press(pause);
        Sleep(80);
        CHECK(device.attempts == 1 && device.closed());
    }
    // Nem quando a pessoa volta à janela do ditado logo depois da tecla. Vale onde ela estava.
    for (int i = 0; i < 12; ++i) {
        facing = other.window;
        turning = place.window;
        press(pause);
        CHECK(until([] { return !turning; }) && caught_up());
        CHECK(device.attempts == 1 && device.closed());
    }
    facing = place.window;
    device.feed(40, {0.5f});
    // Sem quadros novos a gravação para sozinha, e um computador lento não a veria acontecer.
    device.flowing = true;
    press(pause);
    CHECK(until([] { return device.opens == 2; }) && until([] { return scene().mood == Mood::recording && device.drained(); }));
    press(pause);
    device.flowing = false;
    CHECK(paused() && until([] { return scene().mood == Mood::paused; }));
    shown = at_bar();
    CHECK(offers(shown, {id::load}) && shown.has(L"Ditado aberto"));
    facing = place.window;
    press(cancel);
    CHECK(resting());
    shown = at_bar();
    CHECK(offers(shown, {id::begin, id::blank, id::reopen, id::erase, id::load}));
    // O editor vazio abre sem microfone, e também é da janela de antes.
    const int attempts = device.attempts;
    raised = nullptr;
    CHECK(choose(L'v') && until([] { return scene().editable; }) && raised == place.window && device.attempts == attempts && device.closed() && scene().text.empty());
    Sleep(100);
    CHECK(device.attempts == attempts);
    facing = place.window;
    press(cancel);
    CHECK(resting());
    // Com a janela de antes já fechada, o menu não inventa outra.
    CHECK(choose(L's') && until([] { return shows(L"Atalhos suspensos"); }));
    shown = at_bar();
    CHECK(offers(shown, {id::erase, id::load}) && shown.has(L"Retomar atalhos") && shown.has(L"Mouse e teclado estão livres"));
    CHECK(choose(L'r') && resting() && choose(L'o') && until([] { return !look_at_menu().has(L"Apagar último"); }) && !look_at_menu().has(L"Reabrir"));
    CHECK(app.close());
    facing = reinterpret_cast<HWND>(42);
    // Sem motor, não há como iniciar nem carregar.
    write_bytes(folder->file(Store::settings), third());
    Opened again;
    CHECK(resting() && offers(look_at_menu(), {id::blank}) && again.close());
    return true;
}

bool models() {
    write_bytes(folder->file(Store::settings), with());
    Opened app;
    CHECK(ready() && !created() && look_at_menu().has(L"Carregar modelos"));
    CHECK(choose(L'c') && until([] { return created(speech_exe) == 1; }) && until([] { return look_at_menu().has(L"Liberar modelos"); }));
    CHECK(silent() && !device.attempts && resting() && !exited() && !look_at_menu().has(L"Carregar modelos"));
    CHECK(choose(L'l') && until(exited) && until([] { return look_at_menu().has(L"Carregar modelos"); }));
    // O ditado seguinte usa o que já está pronto, sem outra carga.
    CHECK(choose(L'c') && until([] { return created(speech_exe) == 2; }) && speaks() && until([] { return created(speech_exe) == 3; }));
    // No Equilibrado, outro fica pronto para a próxima fala até alguém liberar.
    CHECK(until([] { return look_at_menu().has(L"Liberar modelos"); }) && choose(L'l') && until(exited));
    // Com o revisor na memória e outra fala sendo transcrita, liberar não tira o texto nem fecha o ditado.
    SetEnvironmentVariableW(L"ENUNCY_LLAMA_ANSWER", L"");
    const auto name = L"Local\\Enuncy.Liberar." + std::to_wstring(GetCurrentProcessId());
    const auto gate = CreateEventW(nullptr, TRUE, FALSE, name.c_str());
    CHECK(gate && panel(speaking) && panes::press(model) && until([] { return !kept().reviewer.seal.empty(); }) && dictate() && until([] { return created(speech_exe) == 4; }));
    // O próximo auxiliar pode abrir logo depois desta fala, e é ele que espera a escolha.
    CHECK(SetEnvironmentVariableW(L"ENUNCY_GATE", name.c_str()));
    CHECK(!look_at_menu().has(L"Liberar modelos"));
    press(pause);
    CHECK(until([] { return created(review_exe) == 1; }) && until([] { return scene().mood == Mood::paused; }));
    const auto first = scene().text;
    CHECK(!first.empty() && look_at_menu().has(L"Liberar modelos") && dictate(pause));
    press(pause);
    CHECK(until([] { return device.closed() && scene().mood == Mood::transcribing; }) && until([] { return look_at_menu().has(L"Liberar modelos"); }));
    CHECK(choose(L'l') && scene().editable && scene().mood == Mood::transcribing && SetEvent(gate));
    CHECK(until([&] { return scene().mood == Mood::paused && scene().text.size() > first.size() && scene().text.starts_with(first); }, 20000));
    SetEnvironmentVariableW(L"ENUNCY_GATE", nullptr);
    CloseHandle(gate);
    // Quem pediu para liberar durante a fala não ganha outro auxiliar depois dela.
    CHECK(until([] { return look_at_menu().has(L"Carregar modelos"); }) && until(exited));
    Sleep(500);
    CHECK(created(speech_exe) == 5);
    press(cancel);
    CHECK(resting());
    // Sem memória para a fala, a pessoa fica sabendo na hora, e o próximo ditado tenta de novo.
    full = true;
    const auto told = announced();
    const auto before = created(), attempts = static_cast<std::size_t>(device.attempts);
    CHECK(choose(L'c') && until([&] { return announced() == told + 1; }) && balloon().title == L"Não deu para carregar os modelos");
    CHECK(created() == before && static_cast<std::size_t>(device.attempts) == attempts && look_at_menu().has(L"Carregar modelos"));
    full = false;
    CHECK(speaks() && app.close());
    return true;
}

bool icons() {
    Kit kit;
    CHECK(kit.create());
    for (const int size : tray_sizes) for (const bool dark : {false, true}) {
        std::vector<std::vector<BYTE>> shapes;
        for (int icon = 0; icon < tray_icons; ++icon) {
            const auto made = make_tray_icon(kit, static_cast<TrayIcon>(icon), size, dark);
            ICONINFO info{};
            BITMAP shape{};
            CHECK(made && GetIconInfo(made, &info) && GetObjectW(info.hbmColor, sizeof(shape), &shape) && shape.bmWidth == size && shape.bmHeight == size);
            std::vector<BYTE> bits(size * size * 4);
            BITMAPINFO layout{};
            layout.bmiHeader = {sizeof(layout.bmiHeader), size, -size, 1, 32, BI_RGB, 0, 0, 0, 0, 0};
            const auto dc = GetDC(nullptr);
            GetDIBits(dc, info.hbmColor, 0, size, bits.data(), &layout, DIB_RGB_COLORS);
            ReleaseDC(nullptr, dc);
            DeleteObject(info.hbmColor), DeleteObject(info.hbmMask), DestroyIcon(made);
            int solid = 0, red = 0;
            std::vector<BYTE> shape_only;
            for (int i = 0; i < size * size; ++i) {
                const auto* p = &bits[i * 4];
                shape_only.push_back(p[3] > 128);
                solid += p[3] > 128;
                red += p[3] > 200 && p[2] > p[1] + 90;
            }
            // O vermelho é só de quem grava. A cor de cada barra contrasta com ela.
            CHECK(solid > size && (red > size * size / 3) == (icon == int(TrayIcon::recording)) && (icon == int(TrayIcon::recording) || !red));
            if (icon != int(TrayIcon::recording)) for (int i = 0; i < size * size; ++i) if (bits[i * 4 + 3] > 200) CHECK((bits[i * 4 + 1] > 128) == dark);
            shapes.push_back(std::move(shape_only));
        }
        // Estados diferentes na forma, e não só na cor.
        for (int a = 0; a < tray_icons; ++a) for (int b = a + 1; b < tray_icons; ++b) {
            int apart = 0;
            for (int i = 0; i < size * size; ++i) apart += shapes[a][i] != shapes[b][i];
            CHECK(apart > size);
        }
    }
    write_bytes(folder->file(Store::settings), with());
    const auto tip = [](const wchar_t* expected) { return until([&] { std::lock_guard lock(text_mutex); return tooltip == expected; }); };
    const auto bits = [] { std::lock_guard lock(text_mutex); return badge_bits; };
    Opened app;
    CHECK(ready() && tip(L"Enuncy. Parado"));
    const auto idle = bits();
    CHECK(!idle.empty() && std::ranges::find(tray_sizes, badge_size) != std::end(tray_sizes));
    CHECK(dictate() && tip(L"Enuncy. Gravando"));
    const auto recording = bits();
    press(pause);
    CHECK(paused() && tip(L"Enuncy. Parado, com um ditado aberto") && bits() == idle && recording != idle);
    press(cancel);
    CHECK(resting() && choose(L's') && tip(L"Enuncy. Atalhos suspensos") && bits() != idle && bits() != recording);
    CHECK(choose(L'r') && tip(L"Enuncy. Parado") && bits() == idle && app.close());
    return true;
}

bool access() {
    write_bytes(folder->file(Store::settings), with({{"review", "\"model\""}}));
    write_bytes(folder->file(Store::look), R"({"version":1,"theme":"light","compact":false,"width":660,"height":0,"review":true})");
    Opened app;
    CHECK(ready() && until([] { return !kept().reviewer.seal.empty(); }) && panel(general));
    const auto window = panes::window();
    // Uma janela comum do Windows, com barra de título, que o Narrador lê com as setas.
    CHECK((GetWindowLongPtrW(window, GWL_STYLE) & WS_CAPTION) == WS_CAPTION && !(GetWindowLongPtrW(window, GWL_EXSTYLE) & (WS_EX_NOACTIVATE | WS_EX_TOOLWINDOW)));
    const auto focused = [] { for (const auto& it : panes::all()) if (it.focused) return it.name; return std::wstring{}; };
    for (const auto* page : {general, speaking, sounds, visuals, powers}) {
        CHECK(panel(page));
        std::set<std::wstring> wanted, reached;
        std::size_t options = 0, stops = 0;
        for (const auto& it : panes::all()) {
            CHECK(!it.name.empty() || it.type == UIA_GroupControlTypeId || it.type == UIA_PaneControlTypeId);
            if (it.type == UIA_RadioButtonControlTypeId) { ++options; if (!*it.on) continue; }
            if (it.type == UIA_TabItemControlTypeId && !*it.on) continue;
            if (it.reachable && it.enabled && it.type != UIA_WindowControlTypeId && it.type != UIA_TabControlTypeId) wanted.insert(it.name), ++stops;
        }
        CHECK(wanted.size() >= (page == general ? 5u : 7u) && options == (page == general ? 0u : page == visuals ? 13u : page == powers ? 3u : 3u));
        // Tab passa por todos e volta ao começo.
        for (std::size_t i = 0; i <= stops; ++i) {
            const auto before = focused();
            reached.insert(before);
            type(VK_TAB);
            CHECK(until([&] { return focused() != before; }));
        }
        for (const auto& name : wanted) if (!reached.contains(name)) std::printf("sem teclado: %s\n", narrow(name).c_str());
        CHECK(std::ranges::includes(reached, wanted) && reached.size() == wanted.size());
    }
    // Setas trocam a página e o modo. Espaço muda uma chave.
    const auto reach = [&](const wchar_t* name) {
        for (int i = 0; i < 24 && focused() != name; ++i) { const auto before = focused(); type(VK_TAB); if (!until([&] { return focused() != before; })) return false; }
        return focused() == name;
    };
    CHECK(panel(speaking) && reach(speaking));
    type(VK_UP);
    CHECK(until([] { return panes::on(general); }) && focused() == general);
    type(VK_DOWN);
    CHECK(until([] { return panes::on(speaking); }) && reach(model));
    type(VK_UP);
    CHECK(until([] { return panes::on(rules); }) && until([&] { return focused() == rules; }) && until([] { return kept().review == Reviewing::rules; }));
    CHECK(reach(pausing));
    type(VK_SPACE);
    CHECK(until([] { return panes::on(pausing); }) && until([] { return kept().require_pause; }));
    // Pedida de novo, por outro caminho e minimizada, vem a mesma janela.
    ShowWindow(window, SW_MINIMIZE);
    CHECK(until([&] { return IsIconic(window) != FALSE; }) && choose(L'p') && until([&] { return !IsIconic(window) && panes::on(general); }) && panes::window() == window);
    int count = 0;
    EnumWindows([](HWND w, LPARAM out) -> BOOL { wchar_t name[32]{}; GetClassNameW(w, name, 32); *reinterpret_cast<int*>(out) += !wcscmp(name, L"Enuncy.Paineis"); return TRUE; }, reinterpret_cast<LPARAM>(&count));
    CHECK(count == 1);
    // Os painéis nunca são o destino do ditado, e Esc é deles quando estão na frente.
    CHECK(dictate());
    facing = window;
    Sleep(60);
    CHECK(!scene().movable);
    PostMessageW(::tray, WM_HOTKEY, 4, MAKELPARAM(MOD_NOREPEAT, VK_ESCAPE));
    CHECK(gone() && shows(L"| Gravando |") && !device.closed());
    facing = reinterpret_cast<HWND>(42);
    press(cancel);
    CHECK(resting() && app.close());
    return true;
}
#include "panes_live.hpp"
} // namespace

int wmain(int argc, wchar_t** argv) {
    setvbuf(stdout, nullptr, _IONBF, 0);
    if (argc < 2) return 1;
    // Na tela em uso, só com autorização.
    if (argc == 4 && argv[1] == L"live"sv) {
        SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
        Folder mine;
        folder = &mine;
        return live::play(argv[2], argv[3]);
    }
    if (argv[1] != L"run"sv) {
        std::wstring line;
        for (int i = 1; i < argc; ++i) line += L"\""s + argv[i] + L"\" ";
        return aside(line);
    }
    if (argc < 3) return 1;
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    const std::wstring_view which = argv[2];
    if (which == L"pages" && argc == 4) return pages(argv[3]) ? 0 : 1;
    if (which == L"fits" && argc == 5) return fits_in(argv[3], argv[4][0] - L'0') ? 0 : 1;
    if (which == L"stills" && argc == 5) return stills(argv[3], argv[4]) ? 0 : 1;
    const std::pair<std::wstring_view, bool (*)()> scenarios[] = {{L"quiet", quiet}, {L"apply", applied}, {L"review", reviewed}, {L"star", star},
        {L"menu", items}, {L"models", models}, {L"icon", icons}, {L"access", access}, {L"figures", figures}};
    for (const auto& [key, scenario] : scenarios) if (key == which) {
        Folder mine;
        folder = &mine;
        const bool ok = scenario();
        passing = nullptr;
        const bool clean = until(exited);
        if (!clean) std::fprintf(stderr, "saída com processo\n");
        for (const auto child : children) CloseHandle(child);
        children.clear();
        return ok && clean ? 0 : 1;
    }
    return 1;
}
