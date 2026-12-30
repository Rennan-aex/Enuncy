// Importar e exportar de F12, sem janela: o arquivo, a conta da prévia, o que nunca é ligado e a volta ao estado anterior.
#include "disk.hpp"
#include "transfer.hpp"

#include <crtdbg.h>
#include <algorithm>
#include <cstdio>
#include <format>
#include <fstream>
#include <iterator>
#include <map>
#include <random>

using namespace enuncy;
using namespace std::literals;
namespace fs = std::filesystem;
#define CHECK(expr) do { if (!(expr)) { std::fprintf(stderr, "falha na linha %d: %s\n", __LINE__, #expr); return false; } } while (false)

namespace {
using Files = std::map<Store, std::string>;
using State = Change::State;
// Um texto de teste que não serve. Sem a janela que o abort de Debug abre.
[[noreturn]] void give_up(int line) { std::fprintf(stderr, "o próprio teste não serve, linha %d\n", line); std::exit(4); }
constexpr std::array<bool, cargo_count> every{true, true, true, true};
constexpr Store mine[]{Store::settings, Store::look, Store::phrases, Store::profiles, Store::dictionary};

std::string bytes_of(const fs::path& path) {
    std::ifstream in(path, std::ios::binary);
    return {std::istreambuf_iterator<char>(in), {}};
}
void put(const fs::path& path, std::string_view bytes) { std::ofstream(path, std::ios::binary) << bytes; }
std::string utf8(std::wstring_view text) {
    std::string out(text.size() * 3 + 1, '\0');
    out.resize(WideCharToMultiByte(CP_UTF8, 0, text.data(), static_cast<int>(text.size()), out.data(), static_cast<int>(out.size()), nullptr, nullptr));
    return out;
}
struct Home {
    fs::path root = fs::temp_directory_path() / (L"Enuncy F12 ação " + std::to_wstring(GetCurrentProcessId()));
    Home() { std::error_code e; fs::remove_all(root, e); fs::create_directories(root); }
    ~Home() { std::error_code e; fs::remove_all(root, e); }
    fs::path at(Store id) const { return local_file({root, L""}, id); }
    // Os cinco arquivos que uma importação toca, e nada além deles.
    Files files() const {
        Files all;
        for (const auto id : mine) if (fs::exists(at(id))) all[id] = bytes_of(at(id));
        return all;
    }
    std::size_t count() const { return static_cast<std::size_t>(std::distance(fs::directory_iterator(root), fs::directory_iterator{})); }
    void fill(const Files& files) const {
        std::error_code e;
        for (const auto& one : fs::directory_iterator(root)) fs::remove_all(one, e);
        for (const auto& [id, bytes] : files) put(at(id), bytes);
    }
    Belongings read() const {
        Belongings here;
        auto flaw = Phrases::Flaw::none;
        const Preferences settings({root, L"Software\\Enuncy F12 que não existe"});
        if (settings.writable()) here.settings = settings.current();
        const LookFile look(at(Store::look));
        if (look.writable()) here.look = look.current();
        here.phrases = read_phrases(at(Store::phrases), flaw);
        const Profiles places(at(Store::profiles));
        if (places.readable()) here.places = places.places();
        here.words = WordFile(at(Store::dictionary)).current();
        return here;
    }
};
std::shared_ptr<const Words> words(std::vector<Term> list) {
    auto made = Words::of(std::move(list));
    if (!made) give_up(__LINE__);
    return std::make_shared<const Words>(std::move(*made));
}
Phrases phrases(std::initializer_list<std::pair<const wchar_t*, Say>> more, Phrases list = Phrases::standard()) {
    for (const auto& [text, say] : more) if (list.add(text, say) != Phrases::Flaw::none) give_up(__LINE__);
    return list;
}
// Um computador novo, como na primeira abertura.
Belongings fresh() { return {Settings{}, Look{}, Phrases::standard(), std::vector<Profiles::Place>{}, words({})}; }
// Um computador em uso, com tudo mudado e tudo ligado.
Belongings lived() {
    Belongings all;
    Settings s;
    s.shortcuts = {"F8", "Ctrl+Shift+P", "Ctrl+Shift+M", "Esc"};
    s.starting = Starting::hold;
    s.require_pause = s.suspended = s.startup = s.history = s.drafts = s.recovery = s.learning = s.statistics = true;
    s.history_days = 7;
    s.statistics_days = 365;
    s.prizes = false;
    s.microphone = "{0.0.1.00000000}.{aparelho-ficticio}";
    s.review = Reviewing::model;
    use_power(s, Power::economy);
    s.engine = {L"C:\\Motores\\fala de ação", std::string(64, 'a')};
    s.reviewer = {L"C:\\Motores\\revisor", std::string(64, 'b')};
    Look look;
    look.theme = Theme::dark;
    look.compact = look.as_left = look.review = look.voice = look.still = look.sounds = true;
    look.notes = false;
    look.anchor = {{-1200, 340}};
    look.width = 480;
    look.opacity = 70;
    look.placing = Placing::pointer;
    look.groups = {true, false, true, true};
    all.settings = s;
    all.look = look;
    all.phrases = phrases({{L"pula linha", Say::line}, {L"mais um item", Say::item}});
    all.places = std::vector<Profiles::Place>{{L"Code", false, {Act::send, SendKey::ctrl_enter}}, {L"notepad", false, Act::copy}, {L"keep.google.com", true, Act::copy}, {L"web.whatsapp.com", true, {Act::send, SendKey::enter}}};
    all.words = words({{L"Thayná", {L"Tainá", L"Tainara"}, {}, false, 23}, {L"Kauê", {L"Cauê"}, L"notepad", false, 2, 20800}, {L"Vila Aurora", {}, {}, true}});
    return all;
}
bool same_words(const Belongings& a, const Belongings& b) { return a.words && b.words && *a.words == *b.words; }
Files files_of(const Plan& plan, Files old = {}) {
    for (const auto& [id, bytes] : plan.files) old[id] = bytes;
    return old;
}

// Vai de um computador a outro e volta igual, inteiro ou em partes. O que é de cada computador fica nele.
bool round() {
    const auto from = lived();
    const auto file = pack(from, every);
    CHECK(file && file->size() < 4096);
    auto why = Refused::broken;
    const auto read = unpack(*file, why);
    CHECK(read && why == Refused::none && *read->phrases == *from.phrases && same_words(*read, from) && read->places->size() == 4);
    CHECK(unpack("\xEF\xBB\xBF" + *file, why));

    Home home;
    for (const auto& start : {fresh(), lived()}) {
        home.fill({});
        const auto plan = plan_import(*read, start, true);
        CHECK(carry_out(home.root, plan.files) == Carried::done && home.count() == plan.files.size());
        const auto now = home.read();
        if (plan.files.size() == 5) {
            CHECK(now.settings->shortcuts == from.settings->shortcuts && now.settings->starting == Starting::hold && now.settings->require_pause && now.settings->power == Power::economy);
            CHECK(power_of(*now.settings) == Power::economy && now.look->theme == Theme::dark && now.look->width == 480 && now.look->opacity == 70 && now.look->groups == from.look->groups && !now.look->notes && now.look->still && now.look->compact);
            CHECK(*now.phrases == *from.phrases && same_words(now, from));
            CHECK(now.settings->microphone.empty() && !now.look->anchor && now.settings->history_days == 30 && !now.settings->suspended);
        }
    }
    // O mesmo arquivo outra vez não muda nada.
    auto once = fresh();
    for (const bool replace : {true, false}) {
        home.fill({});
        CHECK(carry_out(home.root, plan_import(*read, fresh(), replace).files) == Carried::done);
        once = home.read();
        const auto twice = plan_import(*read, once, replace);
        CHECK(twice.files.empty());
        for (std::size_t i = 0; i < cargo_count; ++i) CHECK(twice.changes[i].state == State::same);
        CHECK(plan_import(*read, once, false).files.empty());
    }
    // Só o que a pessoa escolheu, em todas as combinações.
    for (unsigned bits = 0; bits < 16; ++bits) {
        const std::array<bool, cargo_count> chosen{(bits & 1) != 0, (bits & 2) != 0, (bits & 4) != 0, (bits & 8) != 0};
        const auto part = pack(from, chosen);
        CHECK(part.has_value() == (bits != 0));
        if (!part) continue;
        const auto back = unpack(*part, why);
        CHECK(back);
        for (std::size_t i = 0; i < cargo_count; ++i) CHECK(back->has(static_cast<Cargo>(i)) == chosen[i]);
        CHECK((part->find("Tainá") != part->npos) == chosen[3] && (part->find("whatsapp") != part->npos) == chosen[2] && (part->find("pula linha") != part->npos) == chosen[1] && (part->find("Ctrl+Shift+P") != part->npos) == chosen[0]);
        const auto plan = plan_import(*back, fresh(), true);
        for (std::size_t i = 0; i < cargo_count; ++i) CHECK((plan.changes[i].state == State::absent) == !chosen[i]);
    }
    // O que não foi entendido aqui não vai.
    auto broken = from;
    broken.look.reset();
    broken.words.reset();
    const auto rest = pack(broken, every);
    CHECK(rest && rest->find("\"settings\"") == rest->npos && rest->find("\"dictionary\"") == rest->npos && rest->find("\"commands\"") != rest->npos);
    // Um dicionário que não caberia do outro lado não é salvo pela metade.
    std::vector<Term> large;
    for (int i = 0; i < 5000; ++i) {
        Term one{std::format(L"{:04}", i) + std::wstring(60, L'ç')};
        for (int k = 0; k < 10; ++k) one.heard.push_back(std::format(L"{:04}{}", i, k) + std::wstring(59, L'é'));
        large.push_back(std::move(one));
    }
    auto heavy = fresh();
    heavy.words = words(std::move(large));
    CHECK(!pack(heavy, every) && pack(heavy, {true, true, true, false}));
    return true;
}

// A prévia diz o que entra, o que sai e o que conflita, e é só uma conta.
bool preview() {
    auto here = fresh();
    here.phrases = phrases({{L"pula linha", Say::item}});
    here.places = std::vector<Profiles::Place>{{L"Code", false, {Act::send, SendKey::enter}}, {L"notepad", false, Act::copy}};
    here.words = words({{L"Thayná", {L"Tainá"}, {}, false, 5}, {L"Codex", {L"códex"}, L"Code"}, {L"Renan"}, {L"Qwen", {}, {}, true}, {L"sobe tela"}});
    Belongings theirs;
    theirs.phrases = phrases({{L"pula linha", Say::line}, {L"outra linha", Say::line}, {L"sobe tela", Say::line}, {L"parágrafo novo", Say::paragraph}});
    theirs.places = std::vector<Profiles::Place>{{L"CODE", false, Act::copy}, {L"Notepad", false, Act::copy}, {L"keep.google.com", true, Act::insert}, {L"web.whatsapp.com", true, {Act::send, SendKey::enter}}};
    theirs.words = words({{L"Tainara", {L"Tainá", L"Tay nara"}}, {L"thayná", {L"Tainah"}, {}, false, 90}, {L"Codex", {L"códeques"}}, {L"Rennan", {L"Renan", L"Henan"}}, {L"Tainá Lima"}, {L"Qwen", {L"kuen"}}, {L"outra linha"}, {L"Kauê", {L"parágrafo novo", L"Cauê"}}});
    const auto plan = plan_import(theirs, here, false);
    using K = Clash::Kind;
    CHECK(plan.of(Cargo::preferences).state == State::absent && describe(plan, Cargo::preferences) == L"Não está no arquivo.");
    const auto& commands = plan.of(Cargo::commands);
    CHECK(commands.in == 2 && commands.clashes == (std::vector<Clash>{{K::action, L"pula linha", say_name(Say::item)}, {K::term, L"sobe tela"}}));
    CHECK(describe(plan, Cargo::commands) == L"Entram 2 frases. 2 conflitos, e o que já é seu fica: a frase **pula linha** já é de **Novo item**; a frase **sobe tela** está no seu dicionário.");
    const auto& places = plan.of(Cargo::places);
    CHECK(places.in == 2 && places.sites == 2 && places.inserts && places.sends && places.clashes == (std::vector<Clash>{{K::place, L"CODE"}}));
    CHECK(describe(plan, Cargo::places) == L"Entram 2 sites, com **Inserir**. O envio não é importado. 1 conflito: **CODE** já tem outra escolha, e a sua fica.");
    const auto& terms = plan.of(Cargo::dictionary);
    CHECK(terms.in == 4 && terms.more == 2);
    CHECK(terms.clashes == (std::vector<Clash>{{K::taken, L"Tainá", L"Thayná"}, {K::scope, L"Codex", L"Code"}, {K::taken, L"Renan", L"Renan"}, {K::command, L"outra linha"}, {K::command, L"parágrafo novo"}}));
    CHECK(describe(plan, Cargo::dictionary).starts_with(L"Entram 4 termos. 2 termos seus ganham variantes. 5 conflitos, e o que já é seu fica: a variante **Tainá** já é de **Thayná**; ") && describe(plan, Cargo::dictionary).ends_with(L"; e mais 2."));
    const auto after = files_of(plan);
    const auto joined = decode_words(after.at(Store::dictionary));
    CHECK(joined && joined->list() == (std::vector<Term>{{L"Thayná", {L"Tainá", L"Tainah"}, {}, false, 5}, {L"Codex", {L"códex"}, L"Code"}, {L"Renan"}, {L"Qwen", {L"kuen"}, {}, true}, {L"sobe tela"}, {L"Tainara", {L"Tay nara"}}, {L"Rennan", {L"Henan"}}, {L"Tainá Lima"}, {L"Kauê", {L"Cauê"}}}));
    CHECK(Profiles::parse(after.at(Store::profiles)) == (std::vector<Profiles::Place>{{L"Code", false, {Act::send, SendKey::enter}}, {L"notepad", false, Act::copy}, {L"keep.google.com", true, Act::insert}, {L"web.whatsapp.com", true, Act::insert}}));

    // Um conflito só, com as palavras do protótipo.
    auto one = fresh(), other = fresh();
    one.words = words({{L"Thayná", {L"Tainá"}}});
    other.words = words({{L"Tainara", {L"Tainá"}}});
    CHECK(describe(plan_import(other, one, false), Cargo::dictionary) == L"Entra 1 termo. 1 conflito: a variante **Tainá** já é de **Thayná**, e a sua fica.");
    CHECK(describe(plan_import(other, one, false), Cargo::preferences) == L"Não mudam.");
    // O termo cuja grafia já é variante de outro não entra. Um termo pausado não disputa, e um de outro programa também não.
    other.words = words({{L"Tainá", {L"Taináh"}}});
    CHECK(plan_import(other, one, false).of(Cargo::dictionary).clashes == (std::vector<Clash>{{K::whole, L"Tainá", L"Thayná"}}) && plan_import(other, one, false).files.empty());
    for (const auto& calm : {Term{L"Thayná", {L"Tainá"}, {}, true}, Term{L"Thayná", {L"Tainá"}, L"Code"}}) {
        one.words = words({calm});
        other.words = words({{L"Tainá", {}, L"notepad"}});
        CHECK(plan_import(other, one, false).of(Cargo::dictionary).in == 1);
    }
    // As variantes têm limite, e a contagem diz quando ele chega.
    std::vector<std::wstring> ten, more;
    for (int i = 0; i < 10; ++i) ten.push_back(std::format(L"a{}", i)), more.push_back(std::format(L"b{}", i));
    one.words = words({{L"Cheio", {ten.begin(), ten.end() - 1}}});
    other.words = words({{L"Cheio", more}});
    const auto crowded = plan_import(other, one, false);
    CHECK(crowded.of(Cargo::dictionary).more == 1 && crowded.of(Cargo::dictionary).clashes == (std::vector<Clash>{{K::crowded, L"b1", L"Cheio"}}) && decode_words(files_of(crowded).at(Store::dictionary))->list()[0].heard.size() == 10);

    // Substituir deixa só o que veio, e a frase continua valendo mais que o termo.
    const auto swap = plan_import(theirs, here, true);
    CHECK(swap.of(Cargo::dictionary).out == 5 && swap.of(Cargo::dictionary).in == 7 && swap.of(Cargo::places).out == 2 && swap.of(Cargo::places).in == 4);
    CHECK(describe(swap, Cargo::dictionary).starts_with(L"Seus 5 termos saem. Entram 7. 2 conflitos") && describe(swap, Cargo::commands) == L"As frases passam a ser as do arquivo.");
    CHECK(Profiles::parse(files_of(swap).at(Store::profiles))->front() == (Profiles::Place{L"CODE", false, Act::copy}));
    // As frases daqui seguram os termos do arquivo quando ele não traz frases.
    Belongings only;
    only.words = words({{L"pula linha"}, {L"Kauê", {L"Cauê"}}});
    CHECK(plan_import(only, here, true).of(Cargo::dictionary).clashes == (std::vector<Clash>{{K::command, L"pula linha"}}));

    // Tema, teclas e desempenho, só em Substituir, e nas palavras do protótipo.
    auto desk = fresh();
    desk.settings->shortcuts[0] = "F8";
    desk.look->theme = Theme::dark;
    use_power(*desk.settings, Power::economy);
    CHECK(describe(plan_import(desk, fresh(), true), Cargo::preferences) == L"Tema, teclas e perfil de desempenho mudam." && plan_import(desk, fresh(), false).files.empty());

    // 5.000 termos cabem. Com mais um, a lista inteira fica como está e o resto entra.
    std::vector<Term> many;
    for (int i = 0; i < 4999; ++i) many.push_back({std::format(L"Termo {}", i)});
    one = fresh();
    one.words = words(many);
    other = fresh();
    other.words = words({{L"Termo 7"}, {L"Kauê"}});
    other.phrases = phrases({{L"pula linha", Say::line}});
    CHECK(plan_import(other, one, false).of(Cargo::dictionary).state == State::changes);
    other.words = words({{L"Termo 7"}, {L"Kauê"}, {L"Raíssa"}});
    const auto full = plan_import(other, one, false);
    CHECK(full.of(Cargo::dictionary).state == State::full && describe(full, Cargo::dictionary) == L"Não muda. Juntos seriam 5.001 termos, e o limite é 5.000." && full.files.size() == 1 && full.files[0].first == Store::phrases);
    CHECK(plan_import(other, one, true).of(Cargo::dictionary).state == State::changes);

    // O arquivo daqui que não se entende fica de fora nos dois modos.
    for (const bool replace : {false, true}) for (std::size_t i = 0; i < cargo_count; ++i) {
        auto torn = lived();
        if (i == 0) torn.settings.reset();
        if (i == 1) torn.phrases.reset();
        if (i == 2) torn.places.reset();
        if (i == 3) torn.words.reset();
        const auto left = plan_import(lived(), torn, replace);
        CHECK(left.changes[i].state == State::locked && describe(left, static_cast<Cargo>(i)) == L"Não muda. O arquivo daqui não foi entendido e fica como está.");
        constexpr Store owner[]{Store::settings, Store::phrases, Store::profiles, Store::dictionary};
        CHECK(std::ranges::none_of(left.files, [&](const auto& f) { return f.first == owner[i] || (i == 0 && f.first == Store::look); }));
    }
    CHECK(conclude(plan) == L"4 termos entraram, 2 termos ganharam variantes, 2 frases mudaram e 2 destinos entraram. Comandos de voz e envio automático continuam desligados até você ligar.");
    CHECK(conclude(swap) == L"Os itens do arquivo ficaram no lugar dos seus. Comandos de voz e envio automático continuam desligados até você ligar.");
    return true;
}

// Um arquivo com tudo ligado não liga nada aqui, e um com tudo desligado não desliga.
bool safe() {
    const auto on = lived();
    for (const bool replace : {false, true}) {
        const auto start = fresh();
        const auto plan = plan_import(on, start, replace);
        CHECK(plan.resting == (std::vector<Resting>{Resting::voice, Resting::send, Resting::review, Resting::history, Resting::drafts, Resting::recovery, Resting::learning, Resting::statistics, Resting::startup}));
        CHECK(conclude(plan).ends_with(L"Comandos de voz, envio automático, revisor, histórico, rascunhos, recuperação, aprendizado, estatísticas e início com o Windows continuam desligados até você ligar."));
        Home home;
        CHECK(carry_out(home.root, plan.files) == Carried::done);
        const auto now = home.read();
        const auto& s = *now.settings;
        CHECK(s.review == Reviewing::direct && !s.history && !s.drafts && !s.recovery && !s.learning && !s.statistics && s.prizes && !s.startup && !now.look->review && !now.look->voice);
        CHECK(now.places->size() == 4 && std::ranges::none_of(*now.places, [](const auto& p) { return p.wish.act == Act::send; }));
        auto calm = fresh();
        calm.settings->shortcuts[0] = "F9";
        const auto back = plan_import(calm, on, replace);
        CHECK(back.resting.empty());
        home.fill({{Store::settings, write_settings(*on.settings)}, {Store::look, write_look(*on.look)}, {Store::profiles, *Profiles::write(*on.places)}});
        CHECK(carry_out(home.root, back.files) == Carried::done);
        const auto still = home.read();
        CHECK(still.settings->review == Reviewing::model && still.settings->history && still.settings->drafts && still.settings->recovery && still.settings->learning && still.settings->statistics && still.settings->startup && still.look->review && still.look->voice);
        CHECK(still.settings->history_days == 7 && still.settings->statistics_days == 365 && !still.settings->prizes && still.settings->suspended && still.settings->microphone == on.settings->microphone && still.look->anchor == on.look->anchor);
        // Em Juntar, o envio que a pessoa já escolheu aqui continua.
        CHECK(replace || *still.places == *on.places);
    }
    return true;
}

// Pastas dos motores não saem. As que alguém escrever no arquivo são ignoradas.
bool folders() {
    const auto from = lived();
    const auto file = pack(from, every);
    CHECK(file);
    for (const auto* part : {"Motores", "aaaaaaaa", "bbbbbbbb", "aparelho-ficticio", "-1200"}) CHECK(file->find(part) == file->npos);
    auto text = *file;
    const auto swap = [&](std::string_view a, std::string_view b) {
        const auto at = text.find(a);
        if (at == text.npos) return false;
        text.replace(at, a.size(), b);
        return true;
    };
    CHECK(swap(R"("engine":"")", R"("engine":"C:/Outra/fala")") && swap(R"("reviewer":"")", R"("reviewer":"C:/Outra/revisor")") && swap(R"("microphone":"")", R"("microphone":"outro")"));
    auto why = Refused::broken;
    const auto theirs = unpack(text, why);
    CHECK(theirs && theirs->settings->engine.path.empty() && theirs->settings->reviewer.path.empty() && theirs->settings->microphone.empty());
    Home home;
    for (const auto& start : {fresh(), lived()}) for (const bool replace : {false, true}) {
        home.fill({{Store::settings, write_settings(*start.settings)}});
        CHECK(carry_out(home.root, plan_import(*theirs, start, replace).files) == Carried::done);
        const auto now = *home.read().settings;
        CHECK(now.engine == start.settings->engine && now.reviewer == start.settings->reviewer && now.microphone == start.settings->microphone);
        for (const auto& [id, bytes] : home.files()) CHECK(bytes.find("Outra") == bytes.npos);
    }
    return true;
}

// Um arquivo estranho é recusado inteiro. As dez mil variações saem sempre as mesmas.
bool hostile() {
    const auto good = *pack(lived(), every);
    auto why = Refused::none;
    const auto refused = [&](std::string_view text, Refused reason = Refused::broken) {
        const bool ok = !unpack(text, why) && why == reason;
        if (!ok) std::fprintf(stderr, "aceito, ou com outro motivo (%d): %.200s\n", static_cast<int>(why), std::string(text).c_str());
        return ok;
    };
    const auto with = [&](std::string_view a, std::string_view b) {
        auto text = good;
        const auto at = text.find(a);
        if (at == text.npos) give_up(__LINE__);
        return text.replace(at, a.size(), b);
    };
    // Cortado em qualquer ponto.
    for (std::size_t n = 0; n < good.size() - 2; ++n) CHECK(refused(std::string_view(good).substr(0, n)));
    CHECK(refused(good + "x") && refused(good + good) && refused("null") && refused("{}") && refused(R"({"enuncy":"transfer","version":1})"));
    // De outra versão, de outro programa, e com os campos repetidos ou a mais.
    CHECK(refused(with(R"("version":1)", R"("version":2)"), Refused::newer) && refused(R"({"enuncy":"transfer","version":7,"novo":[1,{"a":true}]})", Refused::newer));
    for (const auto* version : {"0", "01", "-1", "1.0", "\"1\"", "null", "1e0", "9999999999"}) CHECK(refused(with(R"("version":1)", R"("version":)"s + version)));
    CHECK(refused(with(R"("transfer")", R"("outro")")) && refused(with(R"("commands")", R"("history")")) && refused(with(R"("commands")", R"("engine")")));
    for (const auto* field : {"settings", "look", "commands", "places", "dictionary"}) {
        const auto name = std::format("\n\"{}\":", field);
        const auto at = good.find(name), end = std::min(good.find(",\n\"", at + 1), good.size() - 2);
        const auto part = good.substr(at, end - at);
        auto twice = good;
        twice.insert(at, part + ",");
        CHECK(refused(twice));
        // As preferências são dois campos, e um sem o outro não vale.
        auto without = good;
        without.erase(at - 1, end - at + 1);
        CHECK(unpack(without, why).has_value() == (field != "settings"s && field != "look"s));
    }
    // Fundo demais, em um campo novo ou dentro de um conhecido.
    for (const int deep : {7, 1000, 1000000}) CHECK(refused(with("\n\"places\":", "\n\"places\":" + std::string(deep, '[') + std::string(deep, ']') + ",\"places\":")) && refused(R"({"enuncy":"transfer","version":1,"dictionary":)" + std::string(deep, '{')));
    // Texto de controle, escrito ou escondido em um código, e bytes que não são texto.
    for (const auto* bad : {"\x01", "\x7f", "\xC2\x85", "\xE2\x80\xAE", "\xE2\x81\xA6", "\xE2\x80\xA8", "\xEF\xBB\xBF", "\\u0000", "\\u0007", "\\u202e", "\\u2028", "\\ud800", "\n", "\t", "\xff", "\xC0\x80"}) CHECK(refused(with("Vila Aurora", "Vila "s + bad + "Aurora")));
    CHECK(refused(good.substr(0, 40) + std::string(1, '\0') + good.substr(40)));
    // O limite de 5 MiB vale antes de ler.
    CHECK(refused(good + std::string(transfer_limit - good.size() + 1, ' '), Refused::large) && unpack(good + std::string(transfer_limit - good.size(), ' '), why));
    // Um termo com a grafia de outro, uma frase em duas ações e uma tecla repetida.
    CHECK(refused(with("Cauê", "Tainá")));
    CHECK(refused(with("Vila Aurora", "THAYNÁ")) && refused(with("\"pula linha\"", "\"mais um item\"")) && refused(with("Ctrl+Shift+P", "F8")) && refused(with("Ctrl+Shift+P", "Tecla")));

    Home home;
    const Files start{{Store::settings, write_settings(*lived().settings)}, {Store::dictionary, *encode_words(*lived().words)}};
    home.fill(start);
    // Também no nome de um programa, onde a página o mostraria.
    for (const auto* bad : {"\x7f", "\xC2\x85", "\xE2\x80\xAE", "\xE2\x81\xA6", "\xE2\x80\xA8", "\xEF\xBB\xBF"}) CHECK(refused(with("\"programs\":{\"", "\"programs\":{\""s + bad)));
    constexpr unsigned seed = 20261228;
    std::mt19937 dice(seed);
    const auto roll = [&](std::size_t n) { return static_cast<std::size_t>(dice() % n); };
    const std::string_view bits[]{"\"", "{", "}", "[", "]", ",", ":", "\\", "\\u0000", "\\ud83d", "null", "true", "false", "-1", "1e9", "\"startup\":true", "\"engine\":\"C:/x\"", "\"voice\":true", "\"send\"", "\n", "\x02", "\xff", "\xE2\x80\xAE", "\"version\":2", "\"enuncy\"", "nova linha", "Tainá"};
    int taken = 0, turned_away = 0;
    for (int i = 0; i < 10000; ++i) {
        auto text = good;
        for (auto times = 1 + roll(4); times--;) {
            const auto at = roll(text.size() + 1);
            switch (roll(6)) {
            case 0: text.resize(at); break;
            case 1: text.erase(at, roll(40)); break;
            case 2: text.insert(at, bits[roll(std::size(bits))]); break;
            case 3: if (at < text.size()) text[at] = static_cast<char>(roll(256)); break;
            case 4: text.insert(at, text.substr(roll(text.size() + 1), roll(200))); break;
            default: if (at < text.size()) text[at] ^= static_cast<char>(1 << roll(8));
            }
        }
        const auto theirs = unpack(text, why);
        CHECK(theirs.has_value() == (why == Refused::none));
        if (!theirs) { ++turned_away; continue; }
        ++taken;
        // O que passou ainda é um arquivo inteiro, e continua sem poder ligar nada nem trazer pasta.
        CHECK(!theirs->settings || (theirs->settings->engine == EngineFolder{} && theirs->settings->reviewer == EngineFolder{} && theirs->settings->microphone.empty()));
        for (const bool replace : {false, true}) {
            const auto plan = plan_import(*theirs, fresh(), replace);
            for (const auto& [id, bytes] : plan.files) {
                auto flaw = Phrases::Flaw::none;
                if (id == Store::settings) { const auto s = parse_settings(bytes); CHECK(s && !s->startup && !s->history && !s->drafts && !s->recovery && !s->learning && s->review == Reviewing::direct); }
                if (id == Store::look) { const auto l = parse_look(bytes); CHECK(l && !l->review && !l->voice); }
                if (id == Store::phrases) CHECK(parse_phrases(bytes, flaw));
                if (id == Store::profiles) { const auto p = Profiles::parse(bytes); CHECK(p && std::ranges::none_of(*p, [](const auto& one) { return one.wish.act == Act::send; })); }
                if (id == Store::dictionary) CHECK(decode_words(bytes));
            }
        }
    }
    CHECK(home.files() == start && home.count() == 2);
    std::printf("semente %u: %d variações, %d recusadas, %d ainda válidas\n", seed, taken + turned_away, turned_away, taken);
    CHECK(turned_away > 5000 && taken > 100);
    // Pelo disco, com o motivo certo.
    const auto path = home.root / L"trazido.json";
    CHECK(!unpack_file(path, why) && why == Refused::unread);
    put(path, good + std::string(transfer_limit, ' '));
    CHECK(!unpack_file(path, why) && why == Refused::large);
    put(path, good);
    CHECK(unpack_file(path, why) && why == Refused::none);
    return true;
}

// ---------- tudo ou nada ----------

struct Fall {};
int steps_left = -1;
int steps_seen = 0;
// Com o rascunho ainda aberto, só um processo encerrado de verdade serve. Isso fica com crash.
void fall(const char* step) { if (step == "opened"sv) return; ++steps_seen; if (steps_left >= 0 && !steps_left--) throw Fall{}; }

// Uma falha ou uma queda em cada passo deixa os cinco arquivos como antes, ou os cinco como depois.
bool atomic() {
    Home home;
    const auto plan = plan_import(lived(), fresh(), true);
    CHECK(plan.files.size() == 5);
    auto older = fresh();
    older.words = words({{L"Antigo"}});
    const Files whole{{Store::settings, write_settings(*older.settings)}, {Store::look, write_look(*older.look)}, {Store::phrases, *write_phrases(phrases({{L"de antes", Say::line}}))}, {Store::profiles, *Profiles::write({{L"antes", false, Act::copy}})}, {Store::dictionary, *encode_words(*older.words)}};
    // Todos existiam, nenhum existia, ou só alguns, um deles vazio.
    Files some{{Store::look, whole.at(Store::look)}, {Store::dictionary, ""}};
    for (const auto& before : {whole, Files{}, some}) {
        const auto after = files_of(plan, before);
        int fell = 0, kept = 0;
        for (int step = 0;; ++step) {
            home.fill(before);
            steps_left = step;
            passing = fall;
            bool finished = false;
            try { finished = carry_out(home.root, plan.files) == Carried::done; } catch (const Fall&) {}
            passing = nullptr;
            if (finished) { CHECK(home.files() == after && home.count() == 5); break; }
            ++fell;
            // A queda também pode acontecer durante a volta, em cada passo dela.
            const auto torn = home.files();
            const bool there = fs::exists(home.at(Store::transfer));
            const auto journal = there ? bytes_of(home.at(Store::transfer)) : std::string();
            for (int back = 0;; ++back) {
                home.fill(torn);
                if (there) put(home.at(Store::transfer), journal);
                steps_left = back;
                passing = fall;
                bool returned = false;
                try { returned = recover_import(home.root); } catch (const Fall&) {}
                passing = nullptr;
                if (!returned) CHECK(recover_import(home.root));
                const auto now = home.files();
                CHECK(now == before || (!there && now == after));
                CHECK(!fs::exists(home.at(Store::transfer)));
                if (returned) break;
                CHECK(back < 40);
            }
            kept += home.files() == after;
            CHECK(step < 60);
        }
        // Só a queda depois do último passo deixa a importação feita.
        CHECK(fell == 13 && kept == 1);
    }

    // Outro programa segura cada arquivo, um por vez. A gravação falha no meio e volta tudo na mesma hora.
    for (const auto& before : {whole, some}) for (const auto& [id, ignored] : before) {
        home.fill(before);
        const auto held = CreateFileW(home.at(id).c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, 0, nullptr);
        const auto result = carry_out(home.root, plan.files);
        CloseHandle(held);
        CHECK(result == Carried::undone && home.files() == before && home.count() == before.size());
    }
    // Um deles nem pode ser lido. Nada começa.
    home.fill(whole);
    const auto shut = CreateFileW(home.at(Store::profiles).c_str(), GENERIC_READ, 0, nullptr, OPEN_EXISTING, 0, nullptr);
    CHECK(carry_out(home.root, plan.files) == Carried::undone);
    CloseHandle(shut);
    CHECK(home.files() == whole && home.count() == 5);

    // Os que ainda não tinham sido trocados, e o que a pessoa mudou à mão depois da queda, ficam como estão.
    home.fill(whole);
    steps_left = 7;
    passing = fall;
    try { (void)carry_out(home.root, plan.files); } catch (const Fall&) {}
    passing = nullptr;
    const auto torn = home.files();
    CHECK(fs::exists(home.at(Store::transfer)) && torn != whole && torn != files_of(plan, whole));
    Store changed = Store::settings;
    for (const auto id : mine) if (torn.at(id) != whole.at(id)) changed = id;
    put(home.at(changed), "à mão");
    // Enquanto a cópia existe, outra importação não começa.
    CHECK(carry_out(home.root, plan.files) == Carried::stuck);
    CHECK(recover_import(home.root));
    auto expected = whole;
    expected[changed] = "à mão";
    CHECK(home.files() == expected && home.count() == 5);
    // Uma cópia cortada ou trocada não é usada, e nada é tocado.
    for (const auto* bad : {"", "enuncy importacao 1\n", "enuncy importacao 1\n0 3 4 5\nabcfim 1", "outra coisa"}) {
        put(home.at(Store::transfer), bad);
        CHECK(!recover_import(home.root) && home.files() == expected && bytes_of(home.at(Store::transfer)) == bad);
    }
    fs::remove(home.at(Store::transfer));
    CHECK(recover_import(home.root) && recover_import({}) && carry_out(home.root, {}) == Carried::done);
    // Só os cinco arquivos daqui podem ser trocados.
    CHECK(carry_out(home.root, {{Store::history, "x"}}) == Carried::undone && home.files() == expected);
    return true;
}

// Uma queda de verdade, com o processo encerrado em cada passo.
int doomed(const wchar_t* directory, const wchar_t* step) {
    steps_left = std::stoi(step);
    passing = [](const char*) { if (!steps_left--) TerminateProcess(GetCurrentProcess(), 77); };
    return carry_out(directory, plan_import(lived(), fresh(), true).files) == Carried::done ? 0 : 3;
}
bool crash() {
    Home home;
    wchar_t self[32768];
    GetModuleFileNameW(nullptr, self, 32768);
    const Files before{{Store::look, write_look(Look{})}, {Store::dictionary, *encode_words(*words({{L"Antigo"}}))}};
    const auto after = files_of(plan_import(lived(), fresh(), true), before);
    int fell = 0;
    for (DWORD code = 77; code; ++fell) {
        CHECK(fell < 60);
        home.fill(before);
        auto line = std::format(L"\"{}\" doomed \"{}\" {}", self, home.root.wstring(), fell);
        STARTUPINFOW info{sizeof info};
        PROCESS_INFORMATION child{};
        CHECK(CreateProcessW(self, line.data(), nullptr, nullptr, FALSE, 0, nullptr, nullptr, &info, &child));
        WaitForSingleObject(child.hProcess, INFINITE);
        GetExitCodeProcess(child.hProcess, &code);
        CloseHandle(child.hThread);
        CloseHandle(child.hProcess);
        CHECK(code == 0 || code == 77);
        const bool there = fs::exists(home.at(Store::transfer));
        CHECK(recover_import(home.root) && !fs::exists(home.at(Store::transfer)));
        const auto now = home.files();
        CHECK(there ? now == before : now == before || now == after);
        CHECK(code || now == after);
    }
    CHECK(fell > 15);
    return true;
}

// O histórico em texto, e onde um arquivo pode ser salvo.
bool text() {
    Home home;
    const History list{{3, 20815, 14 * 60 + 5, L"Bloco de Notas", L"Primeira linha.\nSegunda, com ação."}, {2, 20815, 9, L"", L"Sem programa."}, {1, 20814, 600, L"Código", L"Ontem."}};
    const auto a = date_of(20815), b = date_of(20814);
    const auto day = [](const auto& d) { return std::format(L"{:02}/{:02}/{:04}", d.day, d.month, d.year); };
    CHECK(history_text(list) == utf8(L"\uFEFFHistórico do Enuncy\r\n\r\n" + day(a) + L"\r\n\r\n14:05, Bloco de Notas\r\nPrimeira linha.\r\nSegunda, com ação.\r\n\r\n00:09\r\nSem programa.\r\n\r\n" + day(b) + L"\r\n\r\n10:00, Código\r\nOntem.\r\n"));
    const auto folder = home.root / L"Enuncy", other = home.root / L"Documentos";
    fs::create_directories(folder);
    fs::create_directories(other);
    for (const auto* name : {L"settings.json", L"DICTIONARY.json", L"editor.json", L"importacao", L"rascunhos"}) CHECK(!save_file(folder / name, "x", folder) && !fs::exists(folder / name) && save_file(other / name, "x", folder));
    CHECK(save_file(folder / L"enuncy-28-12.json", "novo", folder) && save_file(folder / L"enuncy-28-12.json", "de novo", folder) && bytes_of(folder / L"enuncy-28-12.json") == "de novo");
    CHECK(!save_file({}, "x", folder) && !save_file(other / L"a|b.json", "x", folder));
    put(other / L"preso.json", "antes");
    const auto held = CreateFileW((other / L"preso.json").c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, 0, nullptr);
    const bool kept = !save_file(other / L"preso.json", "depois", folder);
    CloseHandle(held);
    CHECK(kept && bytes_of(other / L"preso.json") == "antes" && std::distance(fs::directory_iterator(other), fs::directory_iterator{}) == 6);
    return true;
}
} // namespace

int wmain(int argc, wchar_t** argv) {
    // Um valor vazio usado por engano encerra o teste, em vez de abrir uma janela.
    _CrtSetReportMode(_CRT_ASSERT, _CRTDBG_MODE_FILE);
    _CrtSetReportFile(_CRT_ASSERT, _CRTDBG_FILE_STDERR);
    _CrtSetReportMode(_CRT_ERROR, _CRTDBG_MODE_FILE);
    _CrtSetReportFile(_CRT_ERROR, _CRTDBG_FILE_STDERR);
    _set_abort_behavior(0, _WRITE_ABORT_MSG | _CALL_REPORTFAULT);
    setvbuf(stdout, nullptr, _IONBF, 0);
    if (argc == 4 && argv[1] == L"doomed"sv) return doomed(argv[2], argv[3]);
    if (argc != 2) return 1;
    const std::pair<std::wstring_view, bool (*)()> scenarios[]{{L"round", round}, {L"preview", preview}, {L"safe", safe}, {L"folders", folders}, {L"hostile", hostile}, {L"atomic", atomic}, {L"crash", crash}, {L"text", text}};
    for (const auto& [name, scenario] : scenarios) if (name == argv[1]) return scenario() ? 0 : 1;
    return 1;
}
