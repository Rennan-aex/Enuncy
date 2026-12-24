#include "session.hpp"

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <map>
#include <random>
#include <set>
#include <string>
#include <string_view>
#include <vector>

namespace {
using namespace enuncy;

#define CHECK(condition) do { if (!(condition)) { \
    std::fprintf(stderr, "Falha na linha %d%s\n", __LINE__, context.c_str()); std::exit(1); \
} } while (false)

std::string context;

Document with(std::wstring_view text) {
    Document d;
    CHECK(d.replace({0, 0}, text));
    return d;
}

Id reserve(Document& d, Range range) {
    CHECK(d.select(range));
    return d.reserve();
}

// Um trecho pendente guarda o lugar, com edições antes, depois, encostadas e em volta.
void place() {
    auto d = with(L"um tres");
    const auto slot = reserve(d, {3, 3});
    CHECK(d.replace({0, 2}, L"primeiro") && d.replace({d.text().size(), d.text().size()}, L" quatro"));
    CHECK(d.reserved(slot) == (Range{9, 9}));
    CHECK(d.fill(slot, L"dois ") && d.text() == L"primeiro dois tres quatro");
    CHECK(!d.reserved(slot) && !d.fill(slot, L"dois ") && d.text() == L"primeiro dois tres quatro");

    // O que foi digitado no mesmo ponto veio depois da fala. O cursor continua após o digitado.
    d = with(L"ab");
    const auto same = reserve(d, {1, 1});
    CHECK(d.replace({1, 1}, L"x") && d.fill(same, L"--") && d.text() == L"a--xb");
    CHECK(d.selection() == (Range{4, 4}));

    // Apagar em volta não perde o ditado.
    d = with(L"abcdef");
    const auto inside = reserve(d, {3, 3});
    CHECK(d.replace({1, 5}, L"") && d.reserved(inside) == (Range{1, 1}));
    CHECK(d.undo() && d.reserved(inside) == (Range{3, 3}));
    CHECK(d.redo() && d.undo() && d.fill(inside, L"-") && d.text() == L"abc-def");

    // Três falas no mesmo ponto, com chegada fora de ordem.
    d = with(L"[]");
    const auto one = reserve(d, {1, 1}), two = reserve(d, {1, 1}), three = reserve(d, {1, 1});
    CHECK(d.fill(two, L"2") && d.fill(three, L"3") && d.fill(one, L"1") && d.text() == L"[123]");
    CHECK(d.selection() == (Range{4, 4}));

    // Falas em pontos trocados. A posição manda, não a chegada.
    d = with(L"abc");
    const auto late = reserve(d, {2, 2}), early = reserve(d, {1, 1});
    CHECK(d.replace({1, 2}, L"") && d.fill(late, L"L") && d.fill(early, L"E") && d.text() == L"aELc");

    // Texto que chega enquanto a pessoa digita em outro ponto.
    d = with(L"inicio fim");
    const auto behind = reserve(d, {7, 7});
    CHECK(d.replace({10, 10}, L" e m") && d.fill(behind, L"meio "));
    CHECK(d.replace(d.selection(), L"ais") && d.text() == L"inicio meio fim e mais");
    // Uma seleção feita à mão continua no mesmo texto.
    const auto before = reserve(d, {0, 0});
    CHECK(d.select({7, 11}) && d.fill(before, L"o ") && d.selection() == (Range{9, 13}));
}

// A seleção só some quando o texto chega. Uma edição nela prevalece.
void selection() {
    auto d = with(L"bom dia mundo");
    auto slot = reserve(d, {4, 7});
    CHECK(d.text() == L"bom dia mundo" && d.reserved(slot) == (Range{4, 7}));
    CHECK(d.fill(slot, L"tarde") && d.text() == L"bom tarde mundo" && d.selection() == (Range{9, 9}));
    CHECK(d.undo() && d.text() == L"bom dia mundo" && d.selection() == (Range{4, 7}));
    CHECK(d.redo() && d.text() == L"bom tarde mundo");

    // Encostar nas bordas não muda o que será substituído.
    d = with(L"a sel b");
    slot = reserve(d, {2, 5});
    CHECK(d.replace({2, 2}, L"<") && d.replace({6, 6}, L">") && d.reserved(slot) == (Range{3, 6}));
    CHECK(d.fill(slot, L"novo") && d.text() == L"a <novo> b");

    // Edição por dentro prevalece, e nada do que foi digitado some.
    d = with(L"a sel b");
    slot = reserve(d, {2, 5});
    CHECK(d.replace({3, 4}, L"EE") && d.reserved(slot) == (Range{2, 2}));
    CHECK(d.fill(slot, L"novo ") && d.text() == L"a novo sEEl b");
    // Desfazer a edição devolve também a seleção guardada.
    d = with(L"a sel b");
    slot = reserve(d, {2, 5});
    CHECK(d.replace({4, 7}, L"!") && d.undo() && d.fill(slot, L"novo") && d.text() == L"a novo b");

    // Duas falas sobre a mesma seleção a substituem uma vez, em qualquer ordem de chegada.
    for (bool swapped : {false, true}) {
        d = with(L"a sel b");
        const auto first = reserve(d, {2, 5}), second = reserve(d, {2, 5});
        CHECK(d.fill(swapped ? second : first, swapped ? L"2" : L"1"));
        CHECK(d.fill(swapped ? first : second, swapped ? L"1" : L"2"));
        CHECK(d.text() == L"a 12 b");
    }
}

// Falha ou silêncio no modelo. A sessão é coberta em failure.
void empty() {
    auto d = with(L"bom dia");
    const auto slot = reserve(d, {4, 7});
    CHECK(!d.fill(slot, L"") && d.reserved(slot) == (Range{4, 7}));
    CHECK(d.text() == L"bom dia" && d.selection() == (Range{4, 7}) && !d.can_redo());
    d.release(slot);
    CHECK(!d.fill(slot, L"tarde") && d.text() == L"bom dia" && d.selection() == (Range{4, 7}));
    CHECK(d.undo() && d.text().empty() && !d.can_undo());
}

// Editar dentro da sugestão remove o destaque e prevalece.
void override_() {
    const std::vector<std::pair<Range, std::wstring>> edits{
        {{3, 4}, L""}, {{4, 4}, L"x"}, {{2, 6}, L"meu"}, {{0, 3}, L""}, {{5, 8}, L"y"}, {{0, 8}, L"tudo"}};
    for (const auto& [range, text] : edits) {
        auto d = with(L"a pra b");
        const auto id = d.suggest({2, 5}, L"pra", L"para");
        CHECK(id && d.text() == L"a para b" && d.highlights().size() == 1);
        auto expected = d.text();
        expected.replace(range.begin, range.end - range.begin, text);
        CHECK(d.replace(range, text) && d.text() == expected && d.highlights().empty());
        CHECK(!d.restore(*id) && d.text() == expected);
        CHECK(d.undo() && d.text() == L"a para b" && d.highlights().size() == 1);
        CHECK(d.redo() && d.text() == expected && d.highlights().empty());
    }
    // Ditar dentro também é edição.
    auto d = with(L"a pra b");
    CHECK(d.suggest({2, 5}, L"pra", L"para"));
    CHECK(d.fill(reserve(d, {4, 4}), L"-") && d.text() == L"a pa-ra b" && d.highlights().empty());

    // Sugestão atrasada não passa por cima da edição, de outro destaque nem de um ditado pendente.
    d = with(L"a pra b");
    CHECK(d.replace({2, 5}, L"por") && !d.suggest({2, 5}, L"pra", L"para") && d.text() == L"a por b");
    CHECK(d.suggest({2, 5}, L"por", L"para") && !d.suggest({4, 7}, L"ra ", L"ro ") && d.text() == L"a para b");
    d = with(L"a pra b");
    const auto slot = reserve(d, {3, 3});
    CHECK(!d.suggest({2, 5}, L"pra", L"para") && d.reserved(slot) == (Range{3, 3}));
    CHECK(!d.suggest({0, 1}, L"a", L"a") && !d.suggest({0, 1}, L"a", L"") && !d.suggest({0, 0}, L"", L"a"));
}

// Restaurar devolve o original e desfazer devolve a sugestão, sem diferença alguma.
void restore() {
    const std::wstring original = L"vamo\x0301s \xD83D\xDE00\npra la\x0301", suggestion = L"Vamos \xD83D\xDE00 para l\x00E1.";
    auto d = with(L"antes " + original + L" depois");
    const auto id = d.suggest({6, 6 + original.size()}, original, suggestion);
    const auto suggested = d.text();
    const auto marks = d.highlights();
    CHECK(id && suggested == L"antes " + suggestion + L" depois" && marks.size() == 1);
    CHECK(marks[0].original == original && marks[0].suggestion == suggestion);
    for (int i = 0; i < 3; ++i) {
        CHECK(d.restore(*id) && d.text() == L"antes " + original + L" depois" && d.highlights().size() == 1);
        const auto& mark = d.highlights()[0];
        CHECK(mark.id == *id && mark.restored && mark.range == (Range{6, 6 + original.size()}) && mark.original == original && mark.suggestion == suggestion);
        // Usar a sugestão de novo é a mesma troca, na direção contrária.
        CHECK(d.restore(*id) && d.text() == suggested && d.highlights() == marks && d.undo() && d.highlights()[0].restored);
        CHECK(d.undo() && d.text() == suggested && d.highlights() == marks);
    }
    CHECK(d.redo() && d.text() == L"antes " + original + L" depois" && d.highlights()[0].restored);
    CHECK(d.undo() && d.undo() && d.text() == L"antes " + original + L" depois" && d.highlights().empty());
    CHECK(d.redo() && d.text() == suggested && d.highlights() == marks);
    // Vale também depois de editar em volta.
    CHECK(d.replace({0, 5}, L"ontem,") && d.restore(*id) && d.text() == L"ontem, " + original + L" depois");
    // Editar dentro do trecho restaurado encerra o destaque.
    CHECK(d.replace({8, 9}, L"") && d.highlights().empty() && !d.restore(*id) && d.undo() && d.highlights()[0].restored);
}

// O que veio da fala continua sendo da fala depois de corrigir, restaurar e desfazer. O digitado nunca é.
void spoken() {
    using Parts = std::vector<Range>;
    auto d = with(L"ab");
    CHECK(d.spoken().empty() && d.fill(reserve(d, {1, 1}), L" fala dita ") && d.text() == L"a fala dita b" && d.spoken() == (Parts{{1, 12}}));
    CHECK(d.replace({7, 7}, L"nova ") && d.spoken() == (Parts{{1, 7}, {12, 17}}));
    const auto id = d.suggest({2, 6}, L"fala", L"conversa");
    CHECK(id && d.spoken() == (Parts{{1, 11}, {16, 21}}) && d.restore(*id) && d.spoken() == (Parts{{1, 7}, {12, 17}}));
    CHECK(d.revise({{{2, 6}, L"voz", L""}, {{7, 11}, L"velha", L""}}) == false && d.undo() && d.undo());
    CHECK(d.revise({{{2, 6}, L"voz"}, {{7, 11}, L"velha"}}) && d.text() == L"a voz velha dita b" && d.spoken() == (Parts{{1, 6}, {12, 17}}));
    CHECK(d.undo() && d.undo() && d.spoken() == (Parts{{1, 12}}) && d.undo() && d.spoken().empty() && d.redo() && d.spoken() == (Parts{{1, 12}}));
    // Digitar e apagar letra por letra, em um só passo.
    for (const auto* c : {L"x", L"y", L"z"}) CHECK(d.replace({d.selection().end, d.selection().end}, c, true));
    CHECK(d.spoken().size() <= 2 && d.undo() && d.spoken() == (Parts{{1, 12}}));
    CHECK(d.select({11, 11}));
    for (std::size_t at = 11; at > 7; --at) CHECK(d.replace({at - 1, at}, L"", true));
    CHECK(d.spoken() == (Parts{{1, 8}}) && d.undo() && d.spoken() == (Parts{{1, 12}}) && d.text() == L"a fala dita b");
    CHECK(d.rewrite(L"outro") && d.spoken().empty() && d.undo() && d.spoken() == (Parts{{1, 12}}));
}

// Posições em UTF-16, com acento composto, emoji e quebra de linha.
void units() {
    auto d = with(L"e\x0301\xD83D\xDE00z");
    CHECK(d.text().size() == 5);
    const auto before = d.text();
    for (Range bad : {Range{3, 3}, Range{2, 3}, Range{3, 4}, Range{0, 6}, Range{6, 6}, Range{2, 1}}) {
        CHECK(!d.select(bad) && !d.replace(bad, L"x") && !d.suggest(bad, L"x", L"y") && d.text() == before);
    }
    CHECK(!d.replace({0, 0}, L"\xD83D") && !d.replace({0, 0}, L"\xDE00") && !d.replace({0, 0}, L"\xDE00\xD83D"));
    CHECK(!d.replace({1, 1}, L"") && d.text() == before);
    // O acento composto pode sair sozinho, como no campo do Windows. O emoji sai inteiro.
    CHECK(d.replace({1, 2}, L"") && d.text() == L"e\xD83D\xDE00z");
    CHECK(d.replace({1, 3}, L"") && d.text() == L"ez" && d.undo() && d.undo() && d.text() == before);
    // Família com junções e tom de pele continuam inteiros ao receber texto ao lado.
    const std::wstring family = L"\xD83D\xDC69\x200D\xD83D\xDC67\xD83D\xDC4B\xD83C\xDFFD";
    d = with(family);
    const auto slot = reserve(d, {family.size(), family.size()});
    CHECK(d.replace({0, 0}, L"\x00E3") && d.fill(slot, L"!") && d.text() == L"\x00E3" + family + L"!");
    CHECK(widen(narrow(d.text())) == d.text());

    // Toda quebra de linha ocupa uma posição.
    d = with(L"a\r\nb\rc\nd\r\n");
    CHECK(d.text() == L"a\nb\nc\nd\n");
    const auto line = reserve(d, {2, 2});
    CHECK(d.replace({1, 2}, L"\r\n\r\n") && d.fill(line, L"x\r\n") && d.text() == L"a\n\nx\nb\nc\nd\n");
    CHECK(d.suggest({4, 7}, L"\r\nb\r\n", L"\n- b\n") && d.text() == L"a\n\nx\n- b\nc\nd\n");
}

// Intervalos vizinhos não se misturam.
void adjacent() {
    auto d = with(L"abcdef");
    const auto left = d.suggest({0, 2}, L"ab", L"AAA"), right = d.suggest({3, 5}, L"cd", L"C");
    CHECK(left && right && d.text() == L"AAACef");
    // Entre os dois, nas bordas de ambos.
    CHECK(d.replace({3, 3}, L"-") && d.text() == L"AAA-Cef" && d.highlights().size() == 2);
    CHECK(d.highlights()[0].range == (Range{0, 3}) && d.highlights()[1].range == (Range{4, 5}));
    CHECK(d.replace({3, 4}, L"") && d.highlights().size() == 2);
    CHECK(d.fill(reserve(d, {3, 3}), L"+") && d.text() == L"AAA+Cef" && d.highlights().size() == 2);
    CHECK(d.undo() && d.text() == L"AAACef");
    CHECK(d.restore(*left) && d.text() == L"abCef" && d.highlights().size() == 2 && d.highlights()[0].range == (Range{0, 2}));
    CHECK(d.restore(*right) && d.text() == L"abcdef" && d.highlights()[0].restored && d.highlights()[1].restored && d.highlights()[1].range == (Range{2, 4}));
    CHECK(d.undo() && d.undo() && d.text() == L"AAACef" && d.highlights().size() == 2);
    // Seleções vizinhas guardadas por dois ditados.
    d = with(L"abcd");
    const auto first = reserve(d, {0, 2}), second = reserve(d, {2, 4});
    CHECK(d.fill(second, L"22") && d.reserved(first) == (Range{0, 2}) && d.fill(first, L"1") && d.text() == L"122");
}

void history() {
    Document d;
    CHECK(!d.undo() && !d.redo());
    std::vector<std::wstring> states{d.text()};
    for (auto text : {L"um", L" dois", L" tres"}) {
        CHECK(d.replace({d.text().size(), d.text().size()}, text));
        states.push_back(d.text());
    }
    const auto slot = reserve(d, {2, 2});
    CHECK(d.fill(slot, L",") && d.text() == L"um, dois tres");
    states.push_back(d.text());
    for (auto i = states.size() - 1; i--;) CHECK(d.undo() && d.text() == states[i]);
    CHECK(!d.undo());
    for (std::size_t i = 1; i < states.size(); ++i) CHECK(d.redo() && d.text() == states[i]);
    CHECK(!d.redo() && d.undo() && d.can_redo());
    // Uma edição nova encerra o que podia ser refeito.
    CHECK(d.replace({0, 0}, L"x") && !d.can_redo() && !d.redo());

    // Um ditado feito depois de uma edição sobrevive a desfazer e refazer essa edição.
    d = with(L"ab");
    CHECK(d.replace({1, 1}, L"xyz"));
    const auto kept = reserve(d, {3, 3});
    CHECK(d.undo() && d.reserved(kept) == (Range{1, 1}) && d.redo() && d.reserved(kept) == (Range{3, 3}));
    CHECK(d.undo() && d.fill(kept, L"-") && d.text() == L"a-b" && !d.can_redo());
}

struct Dictation {
    Session s{false};
    Id clock = 100;
    Dictation() { s.focus_changed(10); }
    void speak(bool voiced = true) {
        if (s.current().phase == Phase::idle) s.start(clock);
        else s.resume(clock);
        CHECK(s.current().phase == Phase::dictating);
        s.frame(voiced);
        clock += 100;
    }
    Task pause() {
        CHECK(s.pause(clock));
        return s.current().task.value();
    }
    Task dictate() {
        speak();
        return pause();
    }
};

// O modelo ligado à sessão, ainda sem tela.
void session() {
    Dictation x;
    auto& s = x.s;
    CHECK(!s.replace({0, 0}, L"x") && !s.undo());
    CHECK(!s.complete(x.dictate(), "bom dia mundo"));
    CHECK(s.select_text({4, 7}));
    x.speak();
    // Gravar não apaga a seleção. Escrever e desfazer não encerram a gravação.
    CHECK(s.current().editable == "bom dia mundo" && s.replace({0, 3}, L"boa") && s.current().phase == Phase::dictating && s.current().editable == "boa dia mundo");
    CHECK(s.undo() && s.current().phase == Phase::dictating && s.current().editable == "bom dia mundo");
    const auto task = x.pause();
    CHECK(s.current().editable == "bom dia mundo");
    const auto version = s.current().version;
    CHECK(s.replace({0, 3}, L"b\x00F4""a") && s.current().version == version + 1 && s.current().task == task);
    CHECK(s.replace({13, 13}, L"!") && !s.complete(task, "tarde"));
    CHECK(s.current().editable == "b\xC3\xB4""a tarde mundo!" && s.current().original == "bom dia mundotarde");
    CHECK(!s.complete(task, "tarde") && s.current().editable == "b\xC3\xB4""a tarde mundo!");
    CHECK(s.undo() && s.undo() && s.undo() && s.current().editable == "bom dia mundo");
    CHECK(s.redo() && s.redo() && s.redo() && s.current().editable == "b\xC3\xB4""a tarde mundo!");

    const auto id = s.suggest({4, 9}, L"tarde", L"noite");
    CHECK(id && s.current().editable == "b\xC3\xB4""a noite mundo!");
    CHECK(s.restore(*id) && s.current().editable == "b\xC3\xB4""a tarde mundo!" && s.undo());

    // Uma edição revoga a confirmação que esperava. A sugestão não entra depois do pedido.
    CHECK(s.select_text({15, 15}));
    const auto waiting = x.dictate();
    CHECK(!s.confirm(x.clock) && s.current().phase == Phase::pending);
    CHECK(!s.suggest({10, 15}, L"mundo", L"gente") && s.current().phase == Phase::pending);
    CHECK(s.replace({15, 16}, L".") && s.current().phase == Phase::editing);
    CHECK(!s.complete(waiting, " Fim"));
    const auto intent = s.confirm(x.clock);
    CHECK(intent && intent->text == "b\xC3\xB4""a noite mundo Fim.");
    // O histórico não passa para o próximo ditado.
    CHECK(s.current().document.text().empty() && !s.current().document.can_undo() && !s.undo());

    // Cada rascunho tem seu texto, seu histórico e seu lugar pendente.
    const auto one = x.dictate();
    CHECK(s.select(2));
    const auto two = x.dictate();
    CHECK(!s.complete(two, "dois") && !s.complete(one, "um") && s.current().editable == "dois");
    CHECK(s.replace({0, 0}, L"> ") && s.undo() && s.undo() && s.current().editable.empty());
    CHECK(s.select(1) && s.current().editable == "um" && s.undo() && s.current().editable.empty());
}

// Falha, silêncio, cancelamento e interrupção preservam a seleção e o texto.
void failure() {
    const auto selected = [](Dictation& x) {
        CHECK(!x.s.complete(x.dictate(), "bom dia mundo") && x.s.select_text({4, 7}));
    };
    const auto intact = [](const Session& s) {
        return s.current().editable == "bom dia mundo" && s.current().document.selection() == Range{4, 7};
    };
    for (auto result : {std::optional<std::string>{}, std::optional<std::string>{""}, std::optional<std::string>{" \n"}}) {
        Dictation x;
        selected(x);
        const auto task = x.dictate();
        CHECK(!x.s.complete(task, result) && intact(x.s));
        // A repetição ainda substitui a seleção original, mesmo com o cursor em outro lugar.
        CHECK(x.s.replace({0, 3}, L"boa") && x.s.retry(task.begin_ms, task.end_ms));
        CHECK(!x.s.complete(x.s.current().task.value(), "tarde") && x.s.current().editable == "boa tarde mundo");
    }
    Dictation quiet;
    selected(quiet);
    quiet.speak(false);
    CHECK(!quiet.s.pause(quiet.clock) && intact(quiet.s));
    Dictation dropped;
    selected(dropped);
    dropped.speak();
    dropped.s.abandon();
    CHECK(intact(dropped.s));
    Dictation stopped;
    selected(stopped);
    const auto lost = stopped.dictate();
    stopped.s.interrupt();
    CHECK(!stopped.s.complete(lost, "tarde") && intact(stopped.s));
    Dictation cancelled;
    selected(cancelled);
    const auto late = cancelled.dictate();
    cancelled.s.cancel();
    CHECK(!cancelled.s.complete(late, "tarde") && intact(cancelled.s));
}

// A troca integral, usada antes de existir edição por intervalo.
void whole() {
    Dictation x;
    auto& s = x.s;
    const auto one = x.dictate();
    s.edit("manual ");
    const auto two = x.dictate();
    CHECK(!s.complete(two, "dois") && !s.complete(one, "um ") && s.current().editable == "manual dois");
    CHECK(s.current().original == "um dois");

    // Desfazer a troca reabre o lugar do trecho que ainda espera.
    Dictation y;
    const auto task = y.dictate();
    y.s.edit("manual");
    CHECK(y.s.undo() && !y.s.complete(task, "um") && y.s.current().editable == "um");

    // Repetir reabre. Desfazer uma edição mais antiga não volta a fechar.
    Dictation z;
    const auto failed = z.dictate();
    CHECK(!z.s.complete(failed, std::nullopt));
    z.s.edit("manual ");
    CHECK(z.s.replace({0, 0}, L"x") && z.s.retry(failed.begin_ms, failed.end_ms) && z.s.undo());
    CHECK(!z.s.complete(z.s.current().task.value(), "um") && z.s.current().editable == "manual um");
}

// Referência independente. Cada unidade tem identidade própria, e o lugar reservado é um item da lista,
// sem conta de posição. Perda, duplicação ou troca de ordem aparece como lista diferente.
struct Cell {
    Id unit = 0;  // zero para um lugar reservado
    wchar_t c = 0;
    Id slot = 0;
};
using Units = std::vector<Id>;

struct Shadow {
    std::vector<Cell> cells;
    // Unidades que o ditado vai substituir. Vazio para um ponto.
    std::map<Id, Units> slots;
    struct Mark { Units units; std::wstring original, suggestion; bool restored = false; };
    std::map<Id, Mark> marks;
};

struct Model {
    Shadow now;
    std::vector<std::pair<Shadow, Shadow>> done, undone;
    Id next = 1;
    // Unidades que vieram da fala. Uma unidade nunca muda de origem.
    std::set<Id> voice;

    bool heard(const Units& units) const { return std::ranges::any_of(units, [&](Id unit) { return voice.contains(unit); }); }
    static bool whole(const std::vector<Cell>& cells, const Units& units) {
        Units seen;
        for (const auto& cell : cells) if (cell.unit) seen.push_back(cell.unit);
        return std::search(seen.begin(), seen.end(), units.begin(), units.end()) != seen.end();
    }
    std::wstring text() const {
        std::wstring result;
        for (const auto& cell : now.cells) if (cell.unit) result += cell.c;
        return result;
    }
    std::size_t length() const { return text().size(); }
    Units units(Range range) const {
        Units result;
        std::size_t p = 0;
        for (const auto& cell : now.cells) {
            if (!cell.unit) continue;
            if (p >= range.begin && p < range.end) result.push_back(cell.unit);
            ++p;
        }
        return result;
    }
    // Na mesma posição, os pontos ficam antes das seleções e a mais curta antes da mais longa.
    void settle() {
        std::erase_if(now.marks, [&](const auto& m) { return !whole(now.cells, m.second.units); });
        for (auto& [id, units] : now.slots) if (!whole(now.cells, units)) units.clear();
        for (auto it = now.cells.begin(); it != now.cells.end();) {
            auto end = std::find_if(it, now.cells.end(), [](const Cell& c) { return c.unit != 0; });
            std::stable_sort(it, end, [&](const Cell& a, const Cell& b) {
                return now.slots.at(a.slot).size() < now.slots.at(b.slot).size();
            });
            it = end == now.cells.end() ? end : end + 1;
        }
    }
    std::vector<Cell> fresh(std::wstring_view text) {
        std::vector<Cell> result;
        for (auto c : text) result.push_back({next++, c});
        return result;
    }
    // Remove o intervalo e insere depois dos pontos que estavam no início dele.
    void change(Range range, std::vector<Cell> added) {
        std::vector<Cell> result;
        std::size_t p = 0;
        bool in = false;
        const auto insert = [&] {
            if (!in) result.insert(result.end(), added.begin(), added.end());
            in = true;
        };
        for (const auto& cell : now.cells) {
            if (!cell.unit) {
                // Seleção intacta que começa aqui é empurrada por uma inserção.
                if (p == range.begin && range.empty() && !now.slots.at(cell.slot).empty()) insert();
                // Um lugar dentro do que foi removido fica no início.
                if (in && p > range.begin && p < range.end) {
                    const auto at = result.end() - static_cast<std::ptrdiff_t>(added.size());
                    result.insert(at, cell);
                } else result.push_back(cell);
                continue;
            }
            if (p == range.begin) insert();
            if (p < range.begin || p >= range.end) result.push_back(cell);
            ++p;
        }
        insert();
        now.cells = std::move(result);
        settle();
    }
    void record(Shadow before) {
        done.push_back({std::move(before), now});
        undone.clear();
    }
    void replace(Range range, std::wstring_view text) {
        auto before = now;
        change(range, fresh(text));
        record(std::move(before));
    }
    void reserve(Id slot, Range range) {
        const auto chosen = units(range);
        std::size_t p = 0;
        auto it = now.cells.begin();
        for (; it != now.cells.end(); ++it) {
            if (it->unit) {
                if (p == range.begin) break;
                ++p;
            }
        }
        now.cells.insert(it, Cell{0, 0, slot});
        now.slots[slot] = chosen;
        settle();
    }
    void drop(Id slot) {
        std::erase_if(now.cells, [&](const Cell& c) { return !c.unit && c.slot == slot; });
        now.slots.erase(slot);
    }
    void fill(Id slot, std::wstring_view text) {
        auto before = now;
        const auto gone = now.slots.at(slot);
        const auto added = fresh(text);
        for (const auto& cell : added) voice.insert(cell.unit);
        std::vector<Cell> result;
        // O texto entra no lugar do item. Itens entre as unidades trocadas ficam depois dele.
        for (const auto& cell : now.cells) {
            if (!cell.unit && cell.slot == slot) result.insert(result.end(), added.begin(), added.end());
            else if (!cell.unit || std::find(gone.begin(), gone.end(), cell.unit) == gone.end()) result.push_back(cell);
        }
        now.cells = std::move(result);
        now.slots.erase(slot);
        settle();
        record(std::move(before));
    }
    void suggest(Id id, Range range, std::wstring original, std::wstring suggestion, bool restored = false) {
        auto before = now;
        const bool said = heard(units(range));
        const auto added = fresh(restored ? original : suggestion);
        change(range, added);
        Units ids;
        for (const auto& cell : added) ids.push_back(cell.unit);
        if (said) voice.insert(ids.begin(), ids.end());
        now.marks[id] = {ids, original, suggestion, restored};
        record(std::move(before));
    }
    // Volta à cópia guardada. Descarta lugares já usados e transporta os criados depois.
    void travel(std::vector<std::pair<Shadow, Shadow>>& from, std::vector<std::pair<Shadow, Shadow>>& to, bool back) {
        auto entry = std::move(from.back());
        from.pop_back();
        auto& [before, after] = entry;
        auto& here = back ? after : before;
        const auto& there = back ? before : after;
        here = now;
        auto target = there;
        for (auto it = target.slots.begin(); it != target.slots.end();) {
            const auto id = it++->first;
            if (now.slots.contains(id)) continue;
            std::erase_if(target.cells, [&](const Cell& c) { return !c.unit && c.slot == id; });
            target.slots.erase(id);
        }
        const auto locate = [&](Id unit) {
            return std::find_if(target.cells.begin(), target.cells.end(), [&](const Cell& c) { return c.unit == unit; });
        };
        for (std::size_t i = 0; i < now.cells.size(); ++i) {
            const auto cell = now.cells[i];
            if (cell.unit || target.slots.contains(cell.slot)) continue;
            const auto& chosen = now.slots.at(cell.slot);
            // Vizinhas do lugar no texto atual, da mais próxima para a mais distante.
            Units left, right;
            for (auto j = i; j--;) if (now.cells[j].unit) left.push_back(now.cells[j].unit);
            for (auto j = i; j < now.cells.size(); ++j) if (now.cells[j].unit) right.push_back(now.cells[j].unit);
            auto at = target.cells.begin();
            if (!chosen.empty() && whole(target.cells, chosen)) at = locate(chosen.front());
            else if (!left.empty() && locate(left.front()) == target.cells.end() &&
                     (right.empty() || locate(right.front()) != target.cells.end())) {
                // Estava no fim do que mudou e continua no fim.
                at = right.empty() ? target.cells.end() : locate(right.front());
            } else {
                for (const auto unit : left) {
                    if (locate(unit) == target.cells.end()) continue;
                    at = locate(unit) + 1;
                    break;
                }
                while (at != target.cells.end() && !at->unit) ++at;
            }
            target.cells.insert(at, cell);
            target.slots[cell.slot] = chosen;
        }
        now = std::move(target);
        settle();
        to.push_back(std::move(entry));
    }
};

constexpr std::uint64_t base_seed = 20261223;
constexpr int sequences = 10'000, steps = 40;

struct Run {
    std::mt19937_64 random;
    Document d;
    Model m;
    std::vector<Id> slots;
    std::map<std::string, std::uint64_t>& count;

    // O resto da divisão repete a mesma sequência em qualquer biblioteca padrão.
    std::size_t pick(std::size_t n) { return static_cast<std::size_t>(random() % n); }

    std::wstring words() {
        static const std::wstring pieces[]{L"a", L"b", L" ", L"\n", L"\x00E7\x00E3o", L"e\x0301", L"\xD83D\xDE00",
                                           L"\xD83D\xDC69\x200D\xD83D\xDC67", L"\xD83D\xDC4B\xD83C\xDFFD", L"fim. "};
        std::wstring result;
        for (auto n = 1 + pick(3); n--;) result += pieces[pick(std::size(pieces))];
        return result;
    }
    Range range(std::size_t longest) {
        const auto size = d.text().size();
        const auto begin = pick(size + 1);
        return {begin, begin + pick(std::min(longest, size - begin) + 1)};
    }
    static bool splits(const std::wstring& text, Range r) {
        const auto cut = [&](std::size_t p) {
            return p && p < text.size() && text[p - 1] >= 0xD800 && text[p - 1] <= 0xDBFF;
        };
        return cut(r.begin) || cut(r.end);
    }

    void same() {
        CHECK(d.text() == m.text());
        CHECK(d.can_undo() == !m.done.empty() && d.can_redo() == !m.undone.empty());
        CHECK(d.selection().begin <= d.selection().end && d.selection().end <= d.text().size());
        CHECK(!splits(d.text(), d.selection()));
        CHECK(d.highlights().size() == m.now.marks.size());
        std::size_t end = 0;
        for (const auto& h : d.highlights()) {
            const auto& mark = m.now.marks.at(h.id);
            CHECK(h.range.begin >= end && h.original == mark.original && h.suggestion == mark.suggestion);
            CHECK(m.units(h.range) == mark.units);
            CHECK(h.restored == mark.restored && d.text().substr(h.range.begin, h.range.end - h.range.begin) == (h.restored ? h.original : h.suggestion));
            end = h.range.end;
        }
        std::vector<Range> said;
        std::size_t place = 0;
        for (const auto& cell : m.now.cells) {
            if (!cell.unit) continue;
            if (m.voice.contains(cell.unit)) {
                if (said.empty() || said.back().end != place) said.push_back({place, place});
                ++said.back().end;
            }
            ++place;
        }
        CHECK(d.spoken() == said);
        CHECK(slots.size() == m.now.slots.size());
        for (const auto id : slots) {
            const auto r = d.reserved(id);
            const auto& units = m.now.slots.at(id);
            CHECK(r && !splits(d.text(), *r) && r->end - r->begin == units.size());
            std::size_t p = 0;
            for (const auto& cell : m.now.cells) {
                if (!cell.unit && cell.slot == id) break;
                if (cell.unit) ++p;
            }
            CHECK(r->begin == p && m.units(*r) == units);
        }
    }

    void fill(std::size_t i) {
        const auto id = slots[i];
        const auto target = *d.reserved(id);
        const auto caret = d.selection();
        // A unidade à direita do cursor continua à direita dele.
        const auto right = m.units({caret.end, caret.end + 1});
        const auto text = words();
        CHECK(d.fill(id, text));
        m.fill(id, text);
        slots.erase(slots.begin() + static_cast<std::ptrdiff_t>(i));
        CHECK(!d.fill(id, text) && !d.reserved(id));
        if (caret.empty() && !right.empty() && (caret.end < target.begin || caret.end >= target.end))
            CHECK(m.units({d.selection().end, d.selection().end + 1}) == right);
        ++count["ditados"];
    }

    void step() {
        const auto action = pick(100);
        if (action < 30) {
            const auto r = pick(3) ? Range{d.selection()} : range(8);
            const auto text = pick(4) ? words() : std::wstring{};
            const bool valid = !splits(d.text(), r) && !(r.empty() && text.empty());
            CHECK(d.replace(r, text) == valid);
            if (valid) m.replace(r, text);
            ++count[valid ? "edições" : "recusas"];
        } else if (action < 45) {
            const auto r = pick(2) ? range(0) : range(8);
            CHECK(d.select(r) == !splits(d.text(), r));
        } else if (action < 60) {
            if (slots.size() == 4) return;
            const auto r = d.selection();
            const auto id = d.reserve();
            m.reserve(id, r);
            slots.push_back(id);
            ++count["reservas"];
        } else if (action < 72) {
            if (!slots.empty()) fill(pick(slots.size()));
        } else if (action < 75) {
            if (slots.empty()) return;
            const auto i = pick(slots.size());
            const auto before = d.selection();
            CHECK(!d.fill(slots[i], L"") && d.selection() == before);
            d.release(slots[i]);
            m.drop(slots[i]);
            slots.erase(slots.begin() + static_cast<std::ptrdiff_t>(i));
            CHECK(d.selection() == before);
            ++count["falhas"];
        } else if (action < 84) {
            const auto r = range(6);
            if (splits(d.text(), r) || r.empty()) return;
            const auto original = d.text().substr(r.begin, r.end - r.begin), suggestion = words();
            const auto id = d.suggest(r, original, suggestion);
            if (id) m.suggest(*id, r, original, suggestion);
            ++count[id ? "sugestões" : "recusas"];
        } else if (action < 89) {
            if (d.highlights().empty()) return;
            const auto h = d.highlights()[pick(d.highlights().size())];
            const auto before = d.text();
            CHECK(d.restore(h.id));
            m.suggest(h.id, h.range, h.original, h.suggestion, !h.restored);
            const auto& other = h.restored ? h.suggestion : h.original;
            CHECK(d.text().substr(h.range.begin, other.size()) == other);
            CHECK(d.undo() && d.text() == before && d.redo());
            ++count["restaurações"];
        } else if (action < 95) {
            CHECK(d.undo() == !m.done.empty());
            if (!m.done.empty()) m.travel(m.done, m.undone, true), ++count["desfazer"];
        } else {
            CHECK(d.redo() == !m.undone.empty());
            if (!m.undone.empty()) m.travel(m.undone, m.done, false), ++count["refazer"];
        }
    }

    void run() {
        for (int i = 0; i < steps; ++i) {
            step();
            same();
        }
        // Tudo que esperava chega. Depois, o histórico inteiro vai e volta.
        while (!slots.empty()) {
            fill(pick(slots.size()));
            same();
        }
        const auto text = d.text();
        const auto marks = d.highlights();
        std::size_t back = 0;
        for (; d.undo(); ++back) {
            m.travel(m.done, m.undone, true);
            same();
        }
        CHECK(d.text().empty() && d.highlights().empty());
        while (back--) CHECK(d.redo());
        CHECK(d.text() == text && d.highlights() == marks);
    }
};

// Teclas em sequência formam um passo por palavra. O mesmo texto digitado sem juntar serve de gabarito.
void typing() {
    const auto type = [](Document& d, std::wstring_view text) { for (const auto c : text) CHECK(d.replace(d.selection(), std::wstring(1, c), true)); };
    const auto erase = [](Document& d, bool back) {
        const auto at = d.selection().begin;
        CHECK(d.replace(back ? Range{at - 1, at} : Range{at, at + 1}, L"", true));
    };
    const auto steps_back = [](Document& d) {
        std::vector<std::wstring> texts;
        while (d.undo()) texts.push_back(d.text());
        return texts;
    };
    Document d;
    type(d, L"um dois  tres\nfim");
    CHECK((steps_back(d) == std::vector<std::wstring>{L"um dois  tres\n", L"um dois  tres", L"um dois  ", L"um ", L""}));
    while (d.redo()) {}
    CHECK(d.text() == L"um dois  tres\nfim" && d.selection() == (Range{17, 17}));

    // Apagar também se junta, para os dois lados. Digitar depois de apagar é outro passo.
    d = with(L"abc def");
    CHECK(d.select({7, 7}));
    for (int i = 0; i < 3; ++i) erase(d, true);
    type(d, L"x");
    CHECK(d.text() == L"abc x" && d.undo() && d.text() == L"abc " && d.undo() && d.text() == L"abc def" && d.selection() == (Range{7, 7}));
    CHECK(d.select({0, 0}));
    for (int i = 0; i < 3; ++i) erase(d, false);
    CHECK(d.text() == L" def" && d.undo() && d.text() == L"abc def" && d.selection() == (Range{0, 0}));

    // Mover o cursor, reservar um ditado, desfazer ou colar separam os passos.
    d = {};
    type(d, L"ab");
    CHECK(d.select({0, 0}) && d.select({2, 2}));
    type(d, L"c");
    const auto slot = d.reserve();
    type(d, L"d");
    CHECK(d.replace({4, 4}, L"efg", true));
    type(d, L"h");
    CHECK((steps_back(d) == std::vector<std::wstring>{L"abcdefg", L"abcd", L"abc", L"ab", L""}));
    while (d.redo()) {}
    CHECK(d.fill(slot, L"-") && d.text() == L"abc-defgh");

    // Uma chegada no meio da palavra não se perde ao desfazer.
    d = with(L"a b");
    const auto early = reserve(d, {1, 1});
    CHECK(d.select({3, 3}));
    type(d, L"cd");
    CHECK(d.fill(early, L"+"));
    type(d, L"ef");
    CHECK(d.text() == L"a+ bcdef" && d.undo() && d.text() == L"a+ bcd" && d.undo() && d.undo() && d.text() == L"a b");

    // Sequências aleatórias, com destaques e ditados pendentes. Cada passo junto é um estado do gabarito.
    std::uint64_t merged = 0, plain = 0;
    for (unsigned seed = 0; seed < 1500; ++seed) {
        context = " (semente " + std::to_string(seed) + ")";
        std::mt19937 dice(seed);
        const auto pick = [&](std::size_t n) { return std::uniform_int_distribution<std::size_t>(0, n - 1)(dice); };
        auto one = with(L"o pra ver a casa"), all = one;
        for (auto* each : {&one, &all}) CHECK(each->suggest({2, 5}, L"pra", L"para"));
        std::vector<std::uint64_t> slots;
        for (int i = 0; i < 40; ++i) {
            const auto size = one.text().size();
            const auto at = one.selection();
            const auto action = pick(20);
            if (action < 9) {
                const std::wstring key(1, L"ab \n"[pick(4)]);
                CHECK(one.replace(at, key, true) && all.replace(at, key));
            } else if (action < 15) {
                const bool back = action < 12;
                if (!at.empty() || (back ? !at.begin : at.begin == size)) continue;
                const auto gone = back ? Range{at.begin - 1, at.begin} : Range{at.begin, at.begin + 1};
                CHECK(one.replace(gone, L"", true) && all.replace(gone, L""));
            } else if (action < 17) {
                const auto place = pick(size + 1);
                CHECK(one.select({place, place}) && all.select({place, place}));
            } else if (action < 18 && slots.size() < 3) {
                const auto id = one.reserve();
                CHECK(all.reserve() == id);
                slots.push_back(id);
            } else if (action < 19 && !slots.empty()) {
                CHECK(one.fill(slots.back(), L"fala") && all.fill(slots.back(), L"fala"));
                slots.pop_back();
            }
            CHECK(one.text() == all.text() && one.selection() == all.selection() && one.highlights() == all.highlights());
        }
        const auto same = [&] {
            if (one.text() != all.text() || one.highlights() != all.highlights()) return false;
            for (const auto id : slots) if (one.reserved(id) != all.reserved(id)) return false;
            return true;
        };
        const auto last = one.text();
        std::size_t back = 0;
        for (; one.undo(); ++back) {
            CHECK(all.undo());
            ++plain;
            while (!same()) { CHECK(all.undo()); ++plain; }
        }
        merged += back;
        CHECK(one.text().empty());
        while (back--) CHECK(one.redo());
        CHECK(one.text() == last);
    }
    context.clear();
    std::printf("%llu passos juntos no lugar de %llu\n", static_cast<unsigned long long>(merged), static_cast<unsigned long long>(plain));
    CHECK(merged < plain);
}

void random(std::uint64_t first, int total) {
    const auto start = std::chrono::steady_clock::now();
    std::map<std::string, std::uint64_t> count;
    for (int i = 0; i < total; ++i) {
        const auto seed = first + static_cast<std::uint64_t>(i);
        context = " (semente " + std::to_string(seed) + ")";
        Run{std::mt19937_64(seed), {}, {}, {}, count}.run();
    }
    context.clear();
    std::printf("semente inicial %llu, %d sequencias de %d passos\n",
                static_cast<unsigned long long>(first), total, steps);
    for (const auto& [name, n] : count) std::printf("%s %llu\n", name.c_str(), static_cast<unsigned long long>(n));
    std::printf("%lld ms\n", static_cast<long long>(std::chrono::duration_cast<std::chrono::milliseconds>(
        std::chrono::steady_clock::now() - start).count()));
}
} // namespace

int main(int argc, char** argv) {
    if (argc < 2) return 2;
    const std::string_view scenario = argv[1];
    // document_tests random <semente> repete uma sequência que falhou.
    if (scenario == "random" && argc == 3) {
        random(std::strtoull(argv[2], nullptr, 10), 1);
        return 0;
    }
    if (argc != 2) return 2;
    if (scenario == "place") place();
    else if (scenario == "selection") selection();
    else if (scenario == "empty") empty();
    else if (scenario == "override") override_();
    else if (scenario == "restore") restore();
    else if (scenario == "spoken") spoken();
    else if (scenario == "units") units();
    else if (scenario == "adjacent") adjacent();
    else if (scenario == "history") history();
    else if (scenario == "session") session();
    else if (scenario == "failure") failure();
    else if (scenario == "whole") whole();
    else if (scenario == "typing") typing();
    else if (scenario == "random") random(base_seed, sequences);
    else return 2;
}
