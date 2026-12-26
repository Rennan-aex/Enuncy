// O filtro da sugestão, igual ao da versão em Python, e a entrada dela no texto.
#include "changes.hpp"
#include "pattern.hpp"
#include "session.hpp"

#include <algorithm>
#include <cstdio>
#include <fstream>
#include <sstream>
#include <stdexcept>

using namespace enuncy;
#define CHECK(expr) do { if (!(expr)) { \
    std::fprintf(stderr, "falha na linha %d: %s\n", __LINE__, #expr); return __LINE__; } } while (false)

namespace {
std::string plain(std::string_view text) {
    std::string result;
    for (std::size_t i = 0; i < text.size(); ++i) {
        if (text[i] != '\\') { result += text[i]; continue; }
        const char c = text[++i];
        result += c == 'n' ? '\n' : c == 'r' ? '\r' : c == 't' ? '\t' : c == '0' ? '\0' : c;
    }
    return result;
}

std::string escaped(std::string_view text) {
    std::string result;
    for (const char c : text) {
        const auto letter = c == '\\' ? '\\' : c == '\n' ? 'n' : c == '\r' ? 'r' : c == '\t' ? 't' : c == '\0' ? '0' : ' ';
        if (letter == ' ') result += c;
        else (result += '\\') += letter;
    }
    return result;
}

// Os campos de uma linha, separados por tabulação.
std::vector<std::string> split(std::string_view line) {
    if (line.ends_with('\r')) line.remove_suffix(1);
    std::vector<std::string> fields;
    for (std::size_t from = 0;;) {
        const auto tab = line.find('\t', from);
        fields.push_back(plain(line.substr(from, tab - from)));
        if (tab == line.npos) return fields;
        from = tab + 1;
    }
}

// Um campo por mudança, com intervalo, motivo e texto. "!" diz que a resposta inteira foi recusada.
std::vector<std::string> shown(const std::optional<std::vector<Revision>>& list) {
    if (!list) return {"!"};
    std::vector<std::string> fields;
    for (const auto& r : *list)
        fields.push_back(std::to_string(r.range.begin) + " " + std::to_string(r.range.end) + " " + narrow(r.reason) + "|" + narrow(r.text));
    return fields;
}

// Passa respostas já gravadas pelo filtro inteiro ou só pelo catálogo. Só os dois primeiros campos de cada linha são lidos.
int apply(const char* path, const char* output, bool catalog) {
    std::ifstream file(path, std::ios::binary);
    std::ofstream out(output, std::ios::binary);
    std::string line;
    int cases = 0;
    while (std::getline(file, line)) {
        const auto fields = split(line);
        CHECK(fields.size() >= 2);
        out << escaped(fields[0]) << '\t' << escaped(fields[1]);
        const auto text = widen(fields[0]), answer = widen(fields[1]);
        for (const auto& field : shown(catalog ? review_changes(text, answer) : accepted_changes(text, answer))) out << '\t' << escaped(field);
        out << '\n';
        ++cases;
    }
    std::printf("%d ditados\n", cases);
    CHECK(cases && out.flush());
    return 0;
}

int parity(const char* path) {
    std::ifstream file(path, std::ios::binary);
    std::string line;
    int cases = 0, wrong = 0, changed = 0, refused = 0;
    while (std::getline(file, line)) {
        const auto fields = split(line);
        const auto text = widen(fields[0]);
        const auto list = review_changes(text, widen(fields[1]));
        const auto got = shown(list);
        const std::vector<std::string> expected(fields.begin() + 2, fields.end());
        if (got != expected && ++wrong <= 10) {
            std::fprintf(stderr, "[%s]\n[%s]\n", fields[0].c_str(), fields[1].c_str());
            for (const auto& x : expected) std::fprintf(stderr, "  esperado %s\n", x.c_str());
            for (const auto& x : got) std::fprintf(stderr, "  veio     %s\n", x.c_str());
        }
        if (list) {
            // As cores seguem o motivo, e as mudanças sempre cabem no documento.
            for (const auto& r : *list) CHECK(r.attention == r.reason.starts_with(L"Atenção: "));
            Document d;
            d.replace({0, 0}, text);
            if (!list->empty() && text.find(L'\r') == text.npos) CHECK(d.revise(*list) && d.undo() && d.text() == text);
        }
        ++cases;
        changed += list && !list->empty();
        refused += !list;
    }
    std::printf("%d pares, %d com mudança, %d recusados, %d diferentes\n", cases, changed, refused, wrong);
    CHECK(cases > 500 && changed > 100 && refused > 50 && !wrong);
    return 0;
}

int pattern() {
    const Pattern words(U"\\w+");
    CHECK(words.all(U"ação é 2_a!").size() == 3);
    const Pattern lazy(U"(?<!\\.)[.!?](?=\\s|$)|\\n+");
    CHECK(lazy.all(U"a... b.c d.\n\ne?").size() == 3);
    const Pattern groups(U"^(a|ab)(c?)$");
    const auto found = groups.match(U"abc");
    CHECK(found && (*found)[1].end == 2 && (*found)[2].begin == 2 && (*found)[2].end == 3 && !groups.in(U"abcd"));
    CHECK(Pattern(U"(b+)(b)").replace(U"abbbc", U"<\\2\\1>") == U"a<bbb>c");
    CHECK(Pattern(U"não", Pattern::fold).in(U"NÃO") && !Pattern(U"não").in(U"NÃO"));
    CHECK(Pattern(U"^b", Pattern::lines).in(U"a\nb") && !Pattern(U"^b").in(U"a\nb"));
    // O que não é aceito não pode mudar de sentido em silêncio.
    for (const auto wrong : {U"a{3}", U"(a", U"a**", U"a+?", U"(?<=ab)c", U"(?P<x>a)", U"\\z", U"(ab)+", U"a.b"}) {
        bool refused = false;
        try { Pattern p(wrong); } catch (const std::exception&) { refused = true; }
        if (!refused) std::fprintf(stderr, "padrão aceito\n");
        CHECK(refused);
    }
    return 0;
}

struct Voice {
    Session s{false, true};
    Id now = 100;
    Voice() { s.focus_changed(7); }
    void say(const char* text) {
        if (s.current().phase == Phase::idle) s.start(now); else s.resume(now);
        s.frame(true);
        s.pause(now += 100);
        s.complete(*s.current().task, text);
    }
    void answer(std::string text) {
        const auto task = *s.current().task;
        s.complete(task, text, review_changes(widen(s.latest(task.draft)), widen(text)).value());
    }
};

int session() {
    Voice v;
    v.say("Primeiro trecho. ");
    CHECK(v.s.latest(1) == "Primeiro trecho. ");
    v.answer("Primeiro trecho.");
    CHECK(v.s.current().document.highlights().empty() && v.s.current().editable == "Primeiro trecho. ");
    // Só o último trecho muda, na posição dele, em um passo de desfazer.
    v.say("Houveram erros. Marque na terça, não, na quinta. ");
    CHECK(v.s.current().phase == Phase::reviewing);
    v.answer("Houve erros. Marque na quinta.");
    const auto& d = v.s.current();
    CHECK(d.phase == Phase::editing && d.editable == "Primeiro trecho. Houve erros. Marque na quinta. ");
    CHECK(d.original == "Primeiro trecho. Houveram erros. Marque na terça, não, na quinta. ");
    const auto marks = d.document.highlights();
    CHECK(marks.size() == 2 && marks[0].original == L"Houveram" && marks[0].reason == L"Concordância" && !marks[0].attention);
    CHECK(marks[1].attention && marks[1].reason == L"Atenção: correção falada" && marks[1].range.begin == 40);
    CHECK(v.s.restore(marks[0].id) && v.s.current().editable == "Primeiro trecho. Houveram erros. Marque na quinta. ");
    CHECK(v.s.undo() && v.s.undo() && v.s.current().editable == v.s.current().original && v.s.redo());
    CHECK(v.s.confirm(v.now)->text == "Primeiro trecho. Houve erros. Marque na quinta. ");

    // Editar durante a revisão a invalida. Mover o cursor, não.
    Voice e;
    e.say("Houveram erros. ");
    const auto late = *e.s.current().task;
    CHECK(e.s.select_text({3, 3}) && e.s.expects(late) && e.s.replace({0, 0}, L"Ah. "));
    CHECK(!e.s.complete(late, "Houve erros.", {{{0, 8}, L"Houve", L"Concordância"}}));
    CHECK(e.s.current().editable == "Ah. Houveram erros. " && e.s.current().document.highlights().empty());

    // Com as regras locais ligadas, o revisor lê o texto da tela e não mexe no que já espera decisão.
    Voice r;
    r.s.use_rules(true);
    r.say("Eu eu vou. Houveram erros. Os livros tá na mesa. ");
    CHECK(r.s.latest(1) == "Eu eu vou. Houve erros. Os livros tá na mesa. ");
    r.answer("Eu vou. Houve erros. Os livros estão na mesa.");
    const auto kept = r.s.current().document.highlights();
    CHECK(r.s.current().editable == "Eu vou. Houve erros. Os livros estão na mesa. " && kept.size() == 3);
    CHECK(kept[1].original == L"Houveram" && r.s.restore(kept[1].id) && r.s.current().editable == "Eu vou. Houveram erros. Os livros estão na mesa. ");

    // Uma mudança sobre um destaque que já espera decisão é descartada sozinha. As outras entram.
    Voice o;
    o.s.use_rules(true);
    o.say("Houveram erros. Os livros tá na mesa. ");
    CHECK(!o.s.complete(*o.s.current().task, "Existiram erros.", {{{0, 5}, L"Existiram", L"A"}, {{23, 25}, L"estão", L"Concordância"}}));
    CHECK(o.s.current().editable == "Houve erros. Os livros estão na mesa. " && o.s.current().document.highlights().size() == 2);
    CHECK(o.s.current().document.highlights()[0].original == L"Houveram");

    // Um trecho anterior repetido chega depois do último. Sem lugar certo para a sugestão, não há revisão.
    for (const bool twice : {false, true}) {
        Voice t;
        t.s.start(10);
        t.s.frame(true);
        t.s.pause(20);
        const auto first = *t.s.current().task;
        t.s.resume(30);
        t.s.frame(true);
        t.s.pause(40);
        t.s.complete(*t.s.current().task, "Houveram erros. ");
        t.s.complete(first, twice ? "Houveram erros. " : "Antes. ");
        CHECK(t.s.current().phase == (twice ? Phase::editing : Phase::reviewing));
        if (twice) continue;
        t.answer("Houve erros.");
        CHECK(t.s.current().editable == "Antes. Houve erros. ");
    }
    return 0;
}

int document() {
    // Um destaque entre duas mudanças continua, e o cursor fica na mesma letra.
    Document d;
    d.replace({0, 0}, L"um dois tres quatro cinco");
    const auto held = d.suggest({8, 12}, L"tres", L"três", L"Acento", true);
    CHECK(held && d.select({14, 16}));
    CHECK(d.revise({{{0, 2}, L"Um só", L"A"}, {{20, 25}, L"5", L"B"}}));
    CHECK(d.text() == L"Um só dois três quatro 5" && d.highlights().size() == 3 && (d.selection() == Range{17, 19}));
    CHECK(d.highlights()[1].id == *held && (d.highlights()[1].range == Range{11, 15}) && d.highlights()[1].attention);
    CHECK(d.undo() && d.text() == L"um dois três quatro cinco" && d.highlights().size() == 1 && d.highlights()[0].id == *held && (d.selection() == Range{14, 16}));
    CHECK(d.redo() && d.highlights().size() == 3 && d.restore(*held) && d.text() == L"Um só dois tres quatro 5" && d.highlights().size() == 3 && d.highlights()[1].restored);
    CHECK(!d.revise({{{6, 10}, L"2", L"A"}, {{11, 15}, L"3", L"B"}}));
    // Tocar em um destaque recusa tudo.
    const auto before = d.text();
    CHECK(!d.revise({{{6, 10}, L"2", L"A"}, {{23, 24}, L"cinco", L"B"}}) && d.text() == before && d.highlights().size() == 3);
    CHECK(d.select({8, 8}) && d.revise({{{6, 10}, L"2", L"A"}}) && (d.selection() == Range{7, 7}));
    return 0;
}
} // namespace

int main(int argc, char** argv) {
    const std::string_view mode = argc > 1 ? argv[1] : "";
    if (mode == "parity" && argc == 3) return parity(argv[2]) ? 1 : 0;
    if ((mode == "apply" || mode == "catalog") && argc == 4) return apply(argv[2], argv[3], mode == "catalog") ? 1 : 0;
    if (mode == "pattern") return pattern() ? 1 : 0;
    if (mode == "session") return session() ? 1 : 0;
    if (mode == "document") return document() ? 1 : 0;
    return 1;
}
