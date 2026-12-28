// O dicionário no texto e no arquivo, sem janela. Só textos fictícios. words.txt foi escrito antes do código.
#include "changes.hpp"
#include "rules.hpp"
#include "session.hpp"
#include "word_file.hpp"
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <sstream>

using namespace enuncy;
namespace fs = std::filesystem;
using namespace std::string_literals;
#define CHECK(expr) do { if (!(expr)) { std::fprintf(stderr, "falha na linha %d: %s\n", __LINE__, #expr); return false; } } while (false)

namespace {
std::vector<std::wstring> split(std::wstring_view text, wchar_t at) {
    std::vector<std::wstring> list{L""};
    for (const auto c : text) if (c == at) list.emplace_back(); else list.back() += c;
    return list;
}
Words made(std::vector<Term> list) { return Words::of(std::move(list)).value(); }
Words sample() {
    return made({{L"Thayná", {L"Tainá", L"Tainara"}}, {L"Kauê", {L"Cauê"}}, {L"Weslley", {L"Wesley"}}, {L"Weslley Prado", {L"Wesley Prato"}}, {L"GitHub", {L"git hub"}}});
}
std::string bytes(const fs::path& path) {
    std::ifstream file(path, std::ios::binary);
    return {std::istreambuf_iterator<char>(file), {}};
}
void put(const fs::path& path, std::string_view text) { std::ofstream(path, std::ios::binary | std::ios::trunc) << text; }
struct Folder {
    fs::path root = fs::temp_directory_path() / (L"enuncy-palavras-" + std::to_wstring(GetCurrentProcessId()));
    Folder() { fs::remove_all(root); fs::create_directories(root); }
    ~Folder() { std::error_code error; fs::remove_all(root, error); }
    std::size_t files() const { return static_cast<std::size_t>(std::distance(fs::directory_iterator(root), {})); }
};

// Uma sessão como a da janela.
struct Talk {
    Session s;
    Id now = 0;
    std::wstring program = L"notepad";
    std::vector<std::wstring> used;
    explicit Talk(std::optional<Words> words = sample(), bool review = false, bool rules = false) : s(false, review, true) {
        s.use_rules(rules);
        if (words) use(*words);
        s.focus_changed(42);
    }
    void use(const Words& words) {
        s.use_words({std::make_shared<const Speller>(words), [this](Id) { return program; }, [this](const auto& list) { used.insert(used.end(), list.begin(), list.end()); }});
    }
    Task say() {
        if (s.current().phase == Phase::idle) s.start(++now);
        else s.resume(++now);
        s.frame(true);
        s.pause(++now);
        return *s.current().task;
    }
    bool hear(std::wstring_view text) { return !s.complete(say(), " " + narrow(text)); }
    const std::wstring& text() const { return s.current().document.text(); }
    const std::vector<Highlight>& marks() const { return s.current().document.highlights(); }
};

// ---------- as falas ----------

bool apply(const fs::path& path) {
    std::ifstream file(path, std::ios::binary);
    CHECK(file);
    std::vector<Term> terms;
    std::size_t swaps = 0, stills = 0, wrong = 0;
    std::shared_ptr<const Speller> speller;
    for (std::string line; std::getline(file, line);) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        if (line.empty() || line.front() == '#') continue;
        const auto field = split(widen(line), L'\t');
        CHECK(field.size() == 3);
        if (field[0] == L"termo") {
            terms.push_back({field[1], field[2].empty() ? std::vector<std::wstring>{} : split(field[2], L'|')});
            continue;
        }
        if (!speller) {
            const auto words = Words::of(terms);
            CHECK(words);
            speller = std::make_shared<const Speller>(*words);
        }
        auto text = field[1];
        Range part{0, text.size()};
        if (const auto open = text.find(L'['); open != text.npos) {
            text.erase(open, 1);
            const auto close = text.find(L']');
            text.erase(close, 1);
            part = {open, close};
        }
        const bool still = field[0] == L"igual";
        CHECK(still || field[0] == L"troca");
        const auto wanted = still ? text : field[2];
        (still ? stills : swaps)++;
        Document d;
        CHECK(d.replace({0, 0}, text));
        std::vector<Revision> list;
        for (auto& one : speller->spot(text, part, L"")) {
            CHECK(one.range.begin >= part.begin && one.range.end <= part.end);
            if (one.swap) list.push_back({one.range, one.spelling, L"Dicionário"});
        }
        if (!list.empty()) CHECK(d.revise(list) && d.highlights().size() == list.size());
        const bool bad = d.text() != wanted || (still && !list.empty());
        if (bad) ++wrong, std::fprintf(stderr, "[%s]\n  veio     [%s]\n  esperado [%s]\n", line.c_str(), narrow(d.text()).c_str(), narrow(wanted).c_str());
        // Digitado, nada muda. Falado, a sessão faz o mesmo e avisa quantas foram.
        Talk typed(Words::of(terms)), said(Words::of(terms));
        CHECK(typed.s.create(42) && typed.s.replace({0, 0}, text) && typed.text() == text && typed.marks().empty());
        if (part == Range{0, text.size()}) {
            CHECK(said.hear(text));
            if (said.text() != wanted || said.used.size() != list.size()) ++wrong, std::fprintf(stderr, "na sessão: [%s]\n", narrow(said.text()).c_str());
        }
    }
    std::printf("%zu com troca, %zu sem, %zu erradas\n", swaps, stills, wrong);
    CHECK(!wrong && swaps >= 40 && stills >= 40);

    // Só a fala que chegou muda, também entre o que foi digitado antes e depois.
    Talk t;
    CHECK(t.s.create(42) && t.s.replace({0, 0}, L"Cauê digitou. Cauê saiu.") && t.s.select_text({13, 13}));
    CHECK(t.hear(L"O Cauê falou.") && t.text() == L"Cauê digitou. O Kauê falou. Cauê saiu." && t.marks().size() == 1);
    CHECK(t.hear(L"Wesley.") && t.used == (std::vector<std::wstring>{L"Kauê", L"Weslley"}));
    // Quem confirmou antes de o texto chegar leva o texto direto, porque não veria a troca.
    Talk p;
    const auto late = p.say();
    CHECK(!p.s.confirm(++p.now) && p.s.current().phase == Phase::pending);
    const auto sent = p.s.complete(late, " O Cauê saiu.");
    CHECK(sent && sent->text == "O Cauê saiu." && p.used.empty());
    return true;
}

bool undo() {
    Talk t(sample(), false, true);
    const auto raw = L"O Cauê e a Tainá. Houveram erros com o Cauê."s, done = L"O Kauê e a Thayná. Houve erros com o Kauê."s;
    CHECK(t.hear(raw) && t.text() == done && t.marks().size() == 4);
    const auto& one = t.marks()[1];
    CHECK(one.original == L"Tainá" && one.suggestion == L"Thayná" && one.reason == L"Dicionário" && !one.attention);
    CHECK(t.s.current().original == narrow(L" " + raw));
    // Primeiro saem as regras locais, depois o dicionário, em um passo cada, e a fala.
    CHECK(t.s.undo() && t.text() == L"O Kauê e a Thayná. Houveram erros com o Kauê." && t.marks().size() == 3);
    CHECK(t.s.undo() && t.text() == raw && t.marks().empty() && t.s.undo() && t.text().empty());
    CHECK(t.s.redo() && t.text() == raw && t.s.redo() && t.s.redo() && t.text() == done && t.marks().size() == 4 && !t.s.redo());
    // Restaurar uma deixa as outras, e a segunda vez traz a troca de volta.
    const auto id = t.marks()[0].id;
    CHECK(t.s.restore(id) && t.text() == L"O Cauê e a Thayná. Houve erros com o Kauê." && t.marks()[0].restored);
    CHECK(t.s.restore(id) && t.text() == done && t.s.undo() && t.s.undo() && t.text() == done && t.s.current().original == narrow(L" " + raw));
    for (const auto& mark : std::vector(t.marks())) CHECK(t.s.restore(mark.id));
    CHECK(t.text() == raw);
    return true;
}

bool command() {
    const auto phrases = Phrases::standard();
    // O dicionário fica antes dos comandos, e nunca estraga um deles nem uma citação ditada.
    Talk t(made({{L"Linha Norte", {L"linha"}}, {L"Kauê", {L"Cauê"}}, {L"Novo Mundo", {L"novo"}}}));
    t.s.use_commands(phrases);
    CHECK(t.hear(L"Cauê chegou. Nova linha. Cauê saiu.") && t.text() == L"Kauê chegou.\nKauê saiu." && t.marks().size() == 2 && t.s.current().echo.list == std::vector{Say::line});
    CHECK(t.hear(L"Novo parágrafo.") && t.text() == L"Kauê chegou.\nKauê saiu.\n\n");
    Talk q(made({{L"Kauê", {L"Cauê"}}}));
    q.s.use_commands(phrases);
    CHECK(q.hear(L"Cauê disse, abre aspas, sou o Cauê, fecha aspas, e o Cauê saiu.") && q.text() == L"Kauê disse \"sou o Cauê\" e o Kauê saiu.");
    // A mesma fala, com os comandos desligados, é texto comum.
    Talk off(made({{L"Linha Norte", {L"linha"}}}));
    CHECK(off.hear(L"Pegue a nova linha.") && off.text() == L"Pegue a nova Linha Norte.");
    // Um termo que virou frase de comando depois não troca nada, com os comandos ligados.
    Talk own(made({{L"NOVA LINHA", {L"nova lina"}}}));
    own.s.use_commands(phrases);
    CHECK(own.hear(L"Pegue a nova lina.") && own.text() == L"Pegue a nova lina.");
    CHECK(phrases.reserves(L"Nova  linha") && phrases.reserves(L"NOVO PARAGRAFO") && phrases.reserves(L"literalmente") && !phrases.reserves(L"linha") && !phrases.reserves(L"Kauê"));
    return true;
}

bool review(const fs::path& recorded) {
    Talk t(sample(), true);
    // Vem certa, vem trocada e vem restaurada: nenhuma muda. O resto da revisão entra.
    CHECK(t.hear(L"O Kauê e o Cauê foi ao git hub.") && t.s.current().phase == Phase::reviewing && t.text() == L"O Kauê e o Kauê foi ao GitHub.");
    CHECK(!t.s.complete(*t.s.current().task, "x", {{{2, 6}, L"Cauã", L"Nome"}, {{11, 15}, L"Caio", L"Nome"}, {{16, 19}, L"foram", L"Concordância"}, {{20, 29}, L"no GitHub", L"A"}}));
    CHECK(t.text() == L"O Kauê e o Kauê foram ao GitHub." && t.marks().size() == 3);
    // Sem o dicionário, a mesma revisão entra inteira.
    Talk free({}, true);
    CHECK(free.hear(L"O Kauê saiu.") && !free.s.complete(*free.s.current().task, "x", {{{2, 6}, L"Cauã", L"Nome"}}) && free.text() == L"O Cauã saiu.");
    // As regras locais também não mexem em um termo.
    Talk rule(made({{L"Houveram", {L"ouveram"}}}), false, true), plain({}, false, true);
    CHECK(rule.hear(L"Houveram erros.") && rule.text() == L"Houveram erros." && rule.marks().empty() && plain.hear(L"Houveram erros.") && plain.text() == L"Houve erros.");
    CHECK(rule.hear(L"Ouveram problemas.") && rule.text() == L"Houveram erros. Houveram problemas." && rule.marks().size() == 1);
    // Com as frases gravadas do filtro, um dicionário vazio não muda um byte, e um cheio só descarta.
    std::ifstream file(recorded, std::ios::binary);
    CHECK(file);
    std::size_t cases = 0, dropped = 0;
    for (std::string line; std::getline(file, line);) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        const auto field = split(widen(line), L'\t');
        CHECK(field.size() == 2);
        if (field[0].find(L'\\') != std::wstring::npos) continue;
        const auto run = [&](std::optional<Words> words, bool rules) {
            Talk one(std::move(words), true, rules);
            one.hear(field[0]);
            const auto shown = one.text();
            std::size_t size = 0;
            if (const auto list = accepted_changes(shown, field[1]); one.s.current().phase == Phase::reviewing) {
                if (list) one.s.complete(*one.s.current().task, "x", *list);
                size = one.marks().size();
            }
            return std::pair(one.text(), size);
        };
        for (const bool rules : {false, true}) CHECK(run({}, rules) == run(Words(), rules));
        // Uma palavra da própria frase, que já está certa.
        const auto word = field[0].substr(0, field[0].find_first_of(L" ,.?!\""));
        const auto held = Words::of({{word}});
        if (!held) continue;
        const auto [text, size] = run(held, false);
        CHECK(text.starts_with(word));
        dropped += size < run({}, false).second;
        ++cases;
    }
    std::printf("%zu frases gravadas, %zu com mudança descartada\n", cases, dropped);
    CHECK(cases > 20 && dropped);
    return true;
}

bool scope() {
    const auto words = made({{L"Kauê", {L"Cauê"}, L"Code"}, {L"Cauã", {L"Cauê"}, L"notepad"}, {L"Thayná", {L"Tainá"}}, {L"GitHub", {L"git hub"}, L"Code", true}});
    const std::pair<const wchar_t*, const wchar_t*> cases[]{{L"Code", L"Kauê e Thayná no git hub."}, {L"CODE", L"Kauê e Thayná no git hub."}, {L"notepad", L"Cauã e Thayná no git hub."}, {L"chrome", L"Cauê e Thayná no git hub."}, {L"", L"Cauê e Thayná no git hub."}};
    for (const auto& [program, wanted] : cases) {
        Talk t(words);
        t.program = program;
        CHECK(t.hear(L"Cauê e Tainá no git hub.") && t.text() == wanted);
    }
    // Uma variante só é disputada entre termos ativos que valem juntos em algum programa.
    using Flaw = Words::Flaw;
    Words list;
    std::wstring rival;
    CHECK(list.put({}, {L"Kauê", {L"Cauê"}}) == Flaw::none && list.put({}, {L"Cauã", {L"cauê"}}, &rival) == Flaw::taken && rival == L"Kauê");
    CHECK(list.put({}, {L"Cauã", {L"Cauê"}, L"Code"}) == Flaw::taken && list.put({}, {L"Cauê"}) == Flaw::taken);
    CHECK(list.put(0, {L"Kauê", {L"Cauê"}, L"notepad"}) == Flaw::none && list.put({}, {L"Cauã", {L"Cauê"}, L"Code"}) == Flaw::none);
    CHECK(list.put(1, {L"Cauã", {L"Cauê"}}) == Flaw::taken && list.put(1, {L"Cauã", {L"Cauê"}, L"NOTEPAD"}) == Flaw::taken && list.put(1, {L"Cauã", {L"Cauê"}, L"", true}) == Flaw::none);
    CHECK(list.put(1, {L"Cauã", {L"Cauê"}}, &rival) == Flaw::taken && rival == L"Kauê" && list.list()[1].paused && list.find(L"KAUÊ") == 0 && !list.find(L"Kaue"));
    return true;
}

bool file() {
    using Flaw = Words::Flaw;
    Folder folder;
    const auto path = folder.root / L"dictionary.json";
    {
        // Ausente, é um dicionário vazio, e olhar não cria nada.
        WordFile none(path);
        CHECK(none.current() && none.current()->list().empty() && none.reload() && none.save() && !fs::exists(path));
        none.used({L"Kauê"});
        none.settle();
        CHECK(!fs::exists(path) && !none.owing());
        CHECK(none.change([](Words& w) { return w.put({}, {L"Kauê", {L"Cauê", L"C\\auê"}}) == Flaw::none; }) && none.lasting());
        CHECK(bytes(path) == narrow(L"{\"version\":1,\"terms\":[\n{\"term\":\"Kauê\",\"heard\":[\"Cauê\",\"C\\\\auê\"]}\n]}\n") && folder.files() == 1);
        // Escrito à mão com o programa aberto, com espaços, outra ordem, códigos e a marca do UTF-8. Nada se perde.
        put(path, narrow(L"\uFEFF{ \"version\" : 1,\r\n \"terms\" : [ {\"uses\":7, \"heard\":[], \"term\":\"D\\u00e9bora\"} , {\"term\":\"Kauê\",\"paused\":false,\"program\":\"Code\"} ] }\r\n"));
        none.used({L"Kauê", L"débora", L"Débora", L"Sumiu"});
        CHECK(none.change([](Words& w) { return w.put({}, {L"Bia", {}, L"", true}) == Flaw::none; }));
        const auto& list = none.current()->list();
        CHECK(list.size() == 3 && list[0] == (Term{L"Débora", {}, L"", false, 9}) && list[1] == (Term{L"Kauê", {}, L"Code", false, 1}) && list[2].paused && !none.owing());
        CHECK(*WordFile(path).current() == *none.current());
        // Uma mudança recusada não toca no arquivo.
        const auto kept = bytes(path);
        CHECK(!none.change([](Words& w) { w.clear(); return false; }) && none.current()->list().size() == 3 && bytes(path) == kept);
        // As trocas feitas entram sozinhas, por cima do que foi escrito à mão.
        put(path, R"({"version":1,"terms":[{"term":"Bia","uses":1},{"term":"Novo"}]})");
        none.used({L"Bia", L"Bia"});
        none.settle();
        CHECK(none.current()->list().size() == 2 && none.current()->list()[0].uses == 3 && WordFile(path).current()->list()[0].uses == 3 && !none.owing());
    }
    // Um arquivo que não se entende fica como está, por qualquer caminho.
    const std::string long_term = "{\"version\":1,\"terms\":[{\"term\":\"" + std::string(65, 'a') + "\"}]}", good = R"({"version":1,"terms":[{"term":"Bia","heard":["Bea"]}]})";
    std::string crowded = R"({"version":1,"terms":[{"term":"Bia","heard":["a0")";
    for (int i = 1; i < 11; ++i) crowded += ",\"a" + std::to_string(i) + "\"";
    crowded += "]}]}";
    for (const std::string& bad : {""s, "{metade"s, R"({"version":2,"terms":[]})"s, R"({"version":1,"terms":[]} x)"s, R"({"version":1,"terms":[{"term":"Bia","outro":1}]})"s, R"({"version":1,"terms":[{"heard":["Bea"]}]})"s,
             R"({"version":1,"terms":[{"term":"Bia"},{"term":"BIA"}]})"s, R"({"version":1,"terms":[{"term":"Bia","heard":["Bea"]},{"term":"Bea"}]})"s, R"({"version":1,"terms":[{"term":"Bia","heard":["bia"]}]})"s,
             R"({"version":1,"terms":[{"term":"Bia","term":"Bea"}]})"s, R"({"version":1,"terms":[{"term":"Bia","uses":-1}]})"s, R"({"version":1,"terms":[{"term":"Bia","uses":01}]})"s, R"({"version":1,"terms":[{"term":"Bia","paused":1}]})"s,
             R"({"version":1,"terms":[{"term":"B\nia"}]})"s, R"({"version":1,"terms":[{"term":"B\"ia"}]})"s, R"({"version":1,"terms":[{"term":"\ud800"}]})"s, "{\"version\":1,\"terms\":[{\"term\":\"B\xFFia\"}]}"s, R"({"version":1,"terms":[{"term":"..."}]})"s, long_term, crowded}) {
        put(path, good);
        WordFile words(path);
        CHECK(words.current() && words.current()->list().size() == 1);
        put(path, bad);
        words.used({L"Bia"});
        words.settle();
        if (words.current()) { std::fprintf(stderr, "aceito: %s\n", bad.c_str()); return false; }
        CHECK(!words.change([](Words& w) { w.clear(); return true; }) && !words.save() && !words.speller() && bytes(path) == bad && folder.files() == 1);
        CHECK(!WordFile(path).current() && bytes(path) == bad);
        put(path, good);
        CHECK(words.reload() && words.current()->list().size() == 1 && words.lasting() && bytes(path) == good);
    }
    // O disco recusa: vale até fechar, e tentar de novo grava. Se a pessoa escreveu depois, o dela fica.
    {
        WordFile words(path);
        const auto add = [](const wchar_t* text) { return [text](Words& w) { return w.put({}, {text}) == Flaw::none; }; };
        auto held = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, 0, nullptr);
        CHECK(held != INVALID_HANDLE_VALUE && words.change(add(L"Um")) && !words.lasting() && words.change(add(L"Dois")) && !words.save() && words.current()->list().size() == 3 && bytes(path) == good);
        CloseHandle(held);
        CHECK(words.reload() && words.current()->list().size() == 3 && words.save() && words.lasting() && WordFile(path).current()->list().size() == 3 && folder.files() == 1);
        held = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, 0, nullptr);
        CHECK(words.change(add(L"Três")) && !words.lasting());
        // As trocas feitas esperam o disco, sem aviso.
        words.used({L"Um"});
        words.settle();
        CHECK(words.owing());
        CloseHandle(held);
        put(path, good);
        CHECK(words.change(add(L"Quatro")) && words.lasting() && words.current()->list().size() == 2 && WordFile(path).current()->list()[1].spelling == L"Quatro");
        // Sem poder ler, também não grava.
        held = CreateFileW(path.c_str(), GENERIC_READ, 0, nullptr, OPEN_EXISTING, 0, nullptr);
        CHECK(held != INVALID_HANDLE_VALUE && !words.change(add(L"Cinco")) && !words.current());
        CloseHandle(held);
        CHECK(words.reload() && words.current()->list().size() == 2);
    }
    // Os limites, com o motivo de cada recusa.
    std::vector<Term> many;
    for (std::size_t i = 0; i < term_limit; ++i) many.push_back({L"Termo " + std::to_wstring(i)});
    auto full = Words::of(many);
    CHECK(full && full->put({}, {L"Mais um"}) == Flaw::full && full->put(4999, {L"Outro", {L"otro"}}) == Flaw::none);
    many.push_back({L"Mais um"});
    CHECK(!Words::of(many));
    Words w;
    Term ten{L"Bia"};
    for (int i = 0; i < 10; ++i) ten.heard.push_back(L"Bia " + std::to_wstring(i));
    CHECK(w.put({}, ten) == Flaw::none);
    ten.heard.push_back(L"Bia 10");
    CHECK(w.put(0, ten) == Flaw::crowded && w.list()[0].heard.size() == 10);
    CHECK(w.put({}, {std::wstring(64, L'a')}) == Flaw::none && w.put({}, {std::wstring(65, L'b')}) == Flaw::longer && w.put({}, {L"Lia", {std::wstring(65, L'b')}}) == Flaw::longer);
    CHECK(w.put({}, {L""}) == Flaw::empty && w.put({}, {L" , "}) == Flaw::empty && w.put({}, {L"Lia", {L"."}}) == Flaw::empty && w.put({}, {L"L\"ia"}) == Flaw::marks && w.put({}, {L"L\nia"}) == Flaw::marks);
    CHECK(w.put({}, {L"BIA"}) == Flaw::known && w.put({}, {L"Lia", {L"lia"}}) == Flaw::repeated && w.put({}, {L"Lia", {L"Lya", L"LYA"}}) == Flaw::repeated && w.list().size() == 2);
    // Um arquivo com um termo a mais não é lido pela metade.
    std::string beyond = R"({"version":1,"terms":[)";
    for (std::size_t i = 0; i <= term_limit; ++i) beyond += (i ? ",{\"term\":\"T " : "{\"term\":\"T ") + std::to_string(i) + "\"}";
    beyond += "]}";
    CHECK(!decode_words(beyond));
    // Um arquivo no limite é lido e gravado inteiro.
    many.pop_back();
    for (std::size_t i = 0; i < many.size(); ++i) for (int j = 0; j < 10; ++j) many[i].heard.push_back(std::wstring(50, L'ã') + std::to_wstring(i * 10 + j));
    const auto huge = Words::of(many);
    CHECK(huge);
    fs::remove(path);
    WordFile large(path);
    CHECK(large.change([&](Words& now) { now = *huge; return true; }) && large.lasting() && *WordFile(path).current() == *huge);
    return true;
}

bool speed() {
    // Metade começa igual, que é o pior caso da procura.
    std::vector<Term> terms;
    for (std::size_t i = 0; i < term_limit; ++i) {
        const auto n = std::to_wstring(i);
        terms.push_back({i % 2 ? L"Projeto Ágata " + n : L"Nome" + n, {i % 2 ? L"projeto agata " + n : L"nomi" + n, L"variante comum " + n}});
    }
    const auto words = made(terms);
    const auto now = [] { return std::chrono::steady_clock::now(); };
    const auto ms = [](auto from, auto to) { return std::chrono::duration<double, std::milli>(to - from).count(); };
    const auto before = now();
    const Speller speller(words);
    const auto ready = ms(before, now());
    std::wstring text;
    for (int i = 0; i < 500; ++i) text += i % 10 ? L"O projeto agata segue. " : L"O projeto agata " + std::to_wstring(i * 2 + 1) + L" segue. ";
    CHECK(std::ranges::count(text, L' ') >= 2000);
    std::vector<double> took;
    std::size_t swaps = 0;
    for (int i = 0; i < 200; ++i) {
        const auto start = now();
        const auto found = speller.spot(text, {0, text.size()}, L"Code");
        took.push_back(ms(start, now()));
        swaps = found.size();
    }
    std::ranges::sort(took);
    std::printf("%zu trocas. p50 %.2f ms, p95 %.2f ms. Montar: %.1f ms\n", swaps, took[100], took[190], ready);
    CHECK(swaps == 50 && took[190] <= 20);
    return true;
}

bool empty() {
    const std::wstring lines[]{L"O Cauê e a Tainá. Houveram erros , viu.", L"Marque na terça, não, na quinta.", L"Nova linha. Abre aspas, bom dia, fecha aspas.", L"Apagar frase.", L"Desfazer.", L"github e postgre"};
    for (const bool rules : {false, true}) for (const bool commands : {false, true}) {
        Talk none({}, false, rules), blank(Words(), false, rules), paused(made({{L"Kauê", {L"Cauê"}, L"", true}}), false, rules);
        for (auto* t : {&none, &blank, &paused}) if (commands) t->s.use_commands(Phrases::standard());
        for (const auto& line : lines) {
            for (auto* t : {&none, &blank, &paused}) CHECK(t->hear(line));
            for (auto* t : {&blank, &paused}) CHECK(t->text() == none.text() && t->marks() == none.marks() && t->s.current().original == none.s.current().original && t->used.empty());
        }
        while (none.s.undo()) for (auto* t : {&blank, &paused}) CHECK(t->s.undo() && t->text() == none.text());
        CHECK(!blank.s.undo() && !paused.s.undo());
    }
    return true;
}
} // namespace

int wmain(int argc, wchar_t** argv) {
    const std::wstring_view mode = argc > 1 ? argv[1] : L"";
    if (mode == L"apply" && argc == 3) return apply(argv[2]) ? 0 : 1;
    if (mode == L"review" && argc == 3) return review(argv[2]) ? 0 : 1;
    const std::pair<std::wstring_view, bool (*)()> scenarios[]{{L"undo", undo}, {L"command", command}, {L"scope", scope}, {L"file", file}, {L"speed", speed}, {L"empty", empty}};
    for (const auto& [name, run] : scenarios) if (name == mode) return run() ? 0 : 1;
    return 1;
}
