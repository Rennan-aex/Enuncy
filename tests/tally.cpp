// A contagem das estatísticas, sem janela nem disco. Só textos fictícios.
// Os números esperados foram escritos antes do código, a partir das tabelas de docs/plans/g0.md.
#include "tally.hpp"
#include "words.hpp"

#include <algorithm>
#include <cstdio>
#include <functional>
#include <memory>
#include <random>

using namespace enuncy;
#define CHECK(...) do { if (!(__VA_ARGS__)) { std::fprintf(stderr, "falha na linha %d: %s\n", __LINE__, #__VA_ARGS__); return false; } } while (false)

namespace {
constexpr unsigned seed = 20261229;
// Segunda-feira, 28/12/2026. O domingo da semana é o dia anterior.
constexpr int monday = 20815;
constexpr int sunday = monday - 1;

// Uma pessoa que dita, escreve e confirma, com a contagem ligada.
struct Desk {
    Session s{false, false, true};
    Tally tally;
    Around around{.now = {monday, 9 * 60}};
    Id now = 0;
    std::optional<Prize> prize;

    explicit Desk(Figures base = {}) : tally(std::move(base)) { s.focus_changed(42); }
    // Um segundo por palavra, a não ser que ms diga outra coisa.
    bool hear(std::wstring_view text, Id ms = 1000) {
        if (s.current().phase == Phase::idle) s.start(++now);
        else s.resume(++now);
        s.frame(true);
        s.pause(now += ms);
        return !s.complete(*s.current().task, " " + narrow(text));
    }
    const std::wstring& text() const { return s.current().document.text(); }
    Range at(std::wstring_view word) const { const auto i = text().find(word); return {i, i + word.size()}; }
    Range end() const { return {text().size(), text().size()}; }
    // Tecla por tecla, como o controle da janela.
    bool type(Range over, std::wstring_view text) {
        if (text.empty()) return s.replace(over, L"", true);
        for (const auto c : text) {
            if (!s.replace(over, std::wstring_view(&c, 1), true)) return false;
            over = {over.begin + 1, over.begin + 1};
        }
        return true;
    }
    bool confirm(Outcome outcome = Outcome::inserted, Act act = Act::insert) {
        s.deliver(act, {.hold = Barrier::none});
        s.confirm(++now);
        return finish(outcome);
    }
    // Reabre o último e tira do destino.
    bool undo(Outcome outcome = Outcome::undone) { return s.reopen() && s.withdraw() && finish(outcome); }
    bool finish(Outcome outcome) {
        if (!s.order()) return false;
        const Receipt receipt{s.order()->number, s.order()->act, outcome};
        const auto serial = s.order()->serial;
        if (!s.settle(receipt)) return false;
        const auto& draft = s.closed() && s.closed()->draft.serial == serial ? s.closed()->draft : s.current();
        if (draft.serial != serial) return false;
        prize = tally.settle(receipt, spoken_in(draft), around);
        return true;
    }
    std::uint64_t words() const { return tally.figures().total.words; }
    std::uint64_t dictations() const { return tally.figures().total.dictations; }
};

// Direto na contagem, sem texto.
struct Counter {
    Tally tally;
    Id serial = 0;
    explicit Counter(Figures base = {}, Given given = {}) : tally(std::move(base), given) {}
    std::optional<Prize> add(int day, std::uint64_t words, Around more = {}, Id speech_ms = 60'000) {
        more.now.day = day;
        return tally.settle({1, Act::insert, Outcome::inserted}, {++serial, words, speech_ms}, more);
    }
    std::optional<Prize> more(Id which, int day, std::uint64_t words) {
        return tally.settle({1, Act::insert, Outcome::inserted}, {which, words, 60'000}, {.now = {day, 0}});
    }
    void undo(Id which, int day) { tally.settle({1, Act::undo, Outcome::undone}, {which, 0, 0}, {.now = {day, 0}}); }
    const Figures& f() const { return tally.figures(); }
};

// ---------- cada linha de "O que conta" ----------

bool once() {
    // Inserir, inserir e enviar, copiar e Não conferido.
    for (const auto& [act, outcome] : {std::pair{Act::insert, Outcome::inserted}, {Act::send, Outcome::inserted}, {Act::copy, Outcome::copied}, {Act::insert, Outcome::uncertain}}) {
        Desk d;
        CHECK(d.hear(L"Bom dia a todos.") && d.words() == 0 && d.confirm(outcome, act));
        CHECK(d.words() == 4 && d.dictations() == 1);
        CHECK(d.tally.figures().day(monday).words == 4 && d.tally.figures().hours_of(monday)[9] == 4 && d.tally.figures().week(monday).words == 4);
    }
    {
        // Prévia, cancelado, descartado e recusado. Copiar um trecho não chega à contagem.
        Desk d;
        d.s.start(++d.now);
        d.s.frame(true);
        d.s.pause(++d.now);
        CHECK(!d.confirm() && d.words() == 0);
        d.s.cancel();
        Desk e;
        CHECK(e.hear(L"Bom dia a todos.") && e.s.shelve(false) && e.words() == 0);
        CHECK(e.s.reopen() && e.s.discard(e.s.draft()) && e.words() == 0);
        Desk f;
        CHECK(f.hear(L"Bom dia a todos.") && f.confirm(Outcome::refused) && f.words() == 0 && f.dictations() == 0);
        // A recusa não impede a próxima.
        CHECK(f.confirm() && f.words() == 4 && f.dictations() == 1);
    }
    {
        // Digitada e colada não contam. Só com elas, não há ditado.
        Desk d;
        CHECK(d.hear(L"Bom dia a todos.") && d.type(d.end(), L" Muito obrigado") && d.s.replace(d.end(), L" por tudo isso") && d.confirm());
        CHECK(d.words() == 4 && d.dictations() == 1);
        Desk e;
        CHECK(e.s.create(42) && e.type({0, 0}, L"Tudo escrito") && e.confirm() && e.words() == 0 && e.dictations() == 0 && e.tally.figures() == Figures{});
        // Uma palavra ditada encostada em outra digitada é uma palavra só. Pontuação sozinha não é nenhuma.
        Desk f;
        CHECK(f.hear(L"Bom dia") && f.type(f.end(), L",todos -") && f.confirm() && f.words() == 2);
        Desk g;
        CHECK(g.hear(L"...") && g.confirm() && g.words() == 0 && g.dictations() == 0);
    }
    {
        // Ditada e apagada.
        Desk d;
        CHECK(d.hear(L"Bom dia a todos.") && d.type(d.at(L"dia "), L"") && d.confirm() && d.words() == 3);
        // Frases de comando.
        Desk e;
        e.s.use_commands(Phrases::standard());
        CHECK(e.hear(L"Comprei arroz. Nova linha. Comprei feijão.") && e.text() == L"Comprei arroz.\nComprei feijão." && e.confirm() && e.words() == 4);
        Desk f;
        f.s.use_commands(Phrases::standard());
        CHECK(f.hear(L"Lista de compras. Novo item. Arroz. Novo item. Feijão.") && f.confirm() && f.words() == 5);
        // Um comando ditado depois de um texto digitado não transforma o texto em fala.
        Desk g;
        g.s.use_commands(Phrases::standard());
        CHECK(g.s.create(42) && g.type({0, 0}, L"Ele disse \"vou") && g.hear(L"Fecha aspas.") && g.text() == L"Ele disse \"vou\"." && g.confirm() && g.words() == 0);
        // As próprias palavras, com "literalmente".
        Desk h;
        h.s.use_commands(Phrases::standard());
        CHECK(h.hear(L"Literalmente nova linha.") && h.text() == L"Nova linha." && h.confirm() && h.words() == 2);
        // Apagar a frase tira o que ela tinha.
        Desk i;
        i.s.use_commands(Phrases::standard());
        CHECK(i.hear(L"Bom dia. Até logo mais.") && i.hear(L"Apagar frase.") && i.confirm() && i.words() == 2);
    }
    {
        // Dicionário, regras locais e revisor: vale o texto final.
        Words words;
        CHECK(words.put({}, {L"Casa Azul", {L"Casazul"}}) == Words::Flaw::none);
        Desk d;
        d.s.use_words({std::make_shared<const Speller>(words)});
        CHECK(d.hear(L"Fui na Casazul ontem") && d.text() == L"Fui na Casa Azul ontem" && d.confirm() && d.words() == 5);
        Desk e;
        e.s.use_rules(true);
        CHECK(e.hear(L"Viajo na quarta, não, na sexta.") && e.text() == L"Viajo na sexta." && e.confirm() && e.words() == 3);
        Desk f;
        f.s.use_review(true);
        CHECK(f.hear(L"Concerteza ele vem") && f.s.current().phase == Phase::reviewing);
        f.s.complete(*f.s.current().task, "Com certeza ele vem", {{{0, 10}, L"Com certeza", L"Ortografia"}});
        CHECK(f.text() == L"Com certeza ele vem" && f.confirm() && f.words() == 4);
    }
    {
        // Desfazer tira do dia e da hora em que entrou. Sem conferência, ou recusado, nada muda.
        Desk d;
        CHECK(d.hear(L"Bom dia a todos.") && d.confirm());
        d.around.now = {monday + 1, 14 * 60};
        CHECK(d.undo(Outcome::refused) && d.words() == 4);
        CHECK(d.s.withdraw() && d.finish(Outcome::undone) && d.tally.figures() == Figures{});
        Desk e;
        CHECK(e.hear(L"Bom dia a todos.") && e.confirm() && e.undo(Outcome::uncertain) && e.words() == 4);
    }
    {
        // Rascunho do disco ou do histórico: só o que for ditado a mais.
        Desk d;
        const auto serial = d.s.revive(L"Texto que já estava guardado.");
        CHECK(serial && d.s.select(d.s.drafts().rbegin()->first) && d.s.move(42));
        CHECK(d.s.select_text(d.end()) && d.hear(L"Mais duas.") && d.confirm() && d.words() == 2 && d.dictations() == 1);
        Desk e;
        CHECK(e.s.revive(L"Texto que já estava guardado.") && e.s.select(e.s.drafts().rbegin()->first) && e.s.move(42) && e.confirm() && e.words() == 0);
    }
    {
        // Campo de senha, nunca. O campo que não deixa conferir é o Não conferido, lá em cima.
        Desk d;
        d.around.secret = true;
        CHECK(d.hear(L"Bom dia a todos.") && d.confirm() && d.tally.figures() == Figures{} && !d.prize);
    }
    return true;
}

// ---------- desfazer, reabrir e ditar mais ----------

bool reopen() {
    {
        // confirmar 4, reabrir igual, ditar 2, apagar 3, ditar 1, ditar 2
        Desk d;
        CHECK(d.hear(L"Bom dia a todos.") && d.confirm() && d.words() == 4);
        CHECK(d.s.reopen() && d.confirm() && d.words() == 4 && d.dictations() == 1);
        CHECK(d.s.reopen() && d.hear(L"Muito obrigado.") && d.confirm() && d.words() == 6 && d.dictations() == 1);
        CHECK(d.s.reopen() && d.type(d.at(L"Bom dia a "), L"") && d.confirm() && d.words() == 6);
        // O texto tem 4 e já contou 6.
        CHECK(d.s.reopen() && d.s.select_text(d.end()) && d.hear(L"Abraços.") && d.confirm() && d.words() == 6);
        CHECK(d.s.reopen() && d.hear(L"Até amanhã, pessoal querido.") && d.confirm() && d.words() == 8 && d.dictations() == 1);
    }
    {
        // Desfazer e confirmar de novo, com e sem fala nova, em dias diferentes.
        Desk d;
        CHECK(d.hear(L"Bom dia a todos.") && d.confirm() && d.words() == 4);
        CHECK(d.undo() && d.words() == 0 && d.dictations() == 0);
        d.around.now = {monday + 1, 10 * 60};
        CHECK(d.confirm() && d.words() == 4 && d.dictations() == 1);
        CHECK(d.tally.figures().day(monday) == Sum{} && d.tally.figures().day(monday + 1).words == 4 && d.tally.figures().hours_of(monday + 1)[10] == 4);
        CHECK(d.undo() && d.words() == 0 && d.hear(L"Tchau.") && d.confirm() && d.words() == 5 && d.dictations() == 1);
    }
    {
        // Ditar a mais em outro dia e desfazer tudo: cada parte sai de onde entrou.
        Desk d;
        CHECK(d.hear(L"Bom dia a todos.") && d.confirm());
        d.around.now = {monday + 1, 10 * 60};
        CHECK(d.s.reopen() && d.hear(L"Muito obrigado.") && d.confirm() && d.words() == 6);
        CHECK(d.tally.figures().day(monday).words == 4 && d.tally.figures().day(monday + 1).words == 2 && d.tally.figures().day(monday + 1).dictations == 0);
        CHECK(d.undo() && d.tally.figures() == Figures{});
        CHECK(d.confirm() && d.words() == 6 && d.tally.figures().day(monday + 1).words == 6 && d.dictations() == 1);
    }
    {
        // Outro ditado no meio continua contado.
        Desk d;
        CHECK(d.hear(L"Bom dia a todos.") && d.confirm() && d.hear(L"Outro texto aqui.") && d.confirm() && d.words() == 7 && d.dictations() == 2);
        CHECK(d.undo() && d.words() == 4 && d.dictations() == 1);
        CHECK(d.confirm(Outcome::copied, Act::copy) && d.words() == 7 && d.dictations() == 2);
    }
    {
        // Reaberto e recusado, ou cancelado, continua com o que tinha.
        Desk d;
        CHECK(d.hear(L"Bom dia a todos.") && d.confirm() && d.s.reopen() && d.hear(L"Mais isto.") && d.confirm(Outcome::refused) && d.words() == 4);
        CHECK(d.s.shelve(false) && d.words() == 4 && d.s.reopen() && d.confirm() && d.words() == 6);
        // O mesmo resultado entregue duas vezes conta uma.
        const auto spoken = spoken_in(d.s.closed()->draft);
        CHECK(!d.tally.settle({1, Act::insert, Outcome::inserted}, spoken, d.around) && d.words() == 6 && d.dictations() == 1);
    }
    return true;
}

// ---------- corrigida, digitada e colada ----------

bool corrected() {
    const auto count = [](const std::function<bool(Desk&)>& change, std::wstring_view said = L"Falei com Renan ontem") -> std::optional<std::uint64_t> {
        Desk d;
        if (!d.hear(said) || !change(d) || !d.confirm()) return {};
        return d.words();
    };
    // Uma letra, a palavra inteira selecionada, apagada antes de escrever e apagada letra por letra.
    CHECK(count([](Desk& d) { return d.type({12, 12}, L"n"); }) == 4);
    CHECK(count([](Desk& d) { return d.type(d.at(L"Renan"), L"Rennan"); }) == 4);
    CHECK(count([](Desk& d) { return d.type(d.at(L"Renan"), L"") && d.type({10, 10}, L"Rennan"); }) == 4);
    CHECK(count([](Desk& d) { for (std::size_t i = 15; i > 10; --i) if (!d.type({i - 1, i}, L"")) return false; return d.type({10, 10}, L"Rennan"); }) == 4);
    // Apagada, e escrita só depois de a pessoa mexer em outro lugar.
    CHECK(count([](Desk& d) { return d.type(d.at(L"Renan"), L"") && d.type({5, 5}, L"o") && d.type({11, 11}, L"Rennan") && d.text() == L"Falei" L"o com Rennan ontem"; }) == 4);
    // Apagada, ditada de novo no lugar e então corrigida.
    CHECK(count([](Desk& d) { return d.type(d.at(L"Renan"), L"") && d.s.select_text({10, 10}) && d.hear(L"Renan") && d.type(d.at(L"Renan"), L"Rennan"); }) == 4);
    // Uma letra digitada, e depois a palavra inteira.
    CHECK(count([](Desk& d) { return d.type({15, 15}, L"s") && d.type(d.at(L"Renans"), L"Rennan"); }) == 4);
    // Todas as palavras, uma de cada vez.
    CHECK(count([](Desk& d) { return d.type(d.at(L"Falei"), L"Fale") && d.type(d.at(L"com"), L"para") && d.type(d.at(L"Renan"), L"Rennan") && d.type(d.at(L"ontem"), L"hoje") && d.text() == L"Fale para Rennan hoje"; }) == 4);
    // Corrigida e escrita mais uma ao lado.
    CHECK(count([](Desk& d) { return d.type(d.at(L"Renan"), L"Rennan Lima"); }) == 4);
    // Digitada do zero e colada, inclusive no lugar de uma ditada.
    CHECK(count([](Desk& d) { return d.type(d.end(), L" cedo"); }) == 4);
    CHECK(count([](Desk& d) { return d.s.replace(d.at(L"Renan"), L"Rennan"); }) == 3);
    CHECK(count([](Desk& d) { return d.s.replace({0, 0}, L"Eu também falei e "); }) == 4);
    CHECK(count([](Desk& d) { return d.type({0, d.text().size()}, L"") && d.type({0, 0}, L"Escrevi outra coisa"); }) == 0);
    // Uma palavra ditada que a pessoa partiu continua uma. Duas que ela juntou viram uma.
    CHECK(count([](Desk& d) { return d.type({2, 2}, L" ") && d.text() == L"De repente ele veio"; }, L"Derepente ele veio") == 3);
    CHECK(count([](Desk& d) { return d.type({5, 6}, L"") && d.text() == L"Falarei com ele"; }, L"Falar ei com ele") == 3);
    // Duas falas separadas por um espaço digitado são duas.
    CHECK(count([](Desk& d) { return d.type(d.end(), L" ") && d.hear(L"cedo") && d.text() == L"Falei com Renan ontem cedo"; }) == 5);
    // Ditada no meio de outra palavra, e ditada por cima de uma escolhida.
    CHECK(count([](Desk& d) { return d.s.select_text({2, 2}) && d.hear(L"nova"); }, L"Casa grande") == 3);
    CHECK(count([](Desk& d) { return d.s.select_text(d.at(L"Renan")) && d.hear(L"Rennan Lima"); }) == 5);
    // Desfazer e refazer no texto.
    CHECK(count([](Desk& d) { return d.type(d.at(L"Renan "), L"") && d.s.undo(); }) == 4);
    CHECK(count([](Desk& d) { return d.type(d.at(L"Renan "), L"") && d.s.undo() && d.s.redo(); }) == 3);
    {
        // Pelo dicionário, com a troca mantida, desfeita, e corrigida por cima, em uma letra e por inteiro.
        Words words;
        CHECK(words.put({}, {L"Rennan", {L"Renan"}}) == Words::Flaw::none);
        for (int way = 0; way < 4; ++way) {
            Desk d;
            d.s.use_words({std::make_shared<const Speller>(words)});
            CHECK(d.hear(L"Falei com Renan ontem") && d.text() == L"Falei com Rennan ontem");
            if (way == 1) CHECK(d.s.restore(d.s.current().document.highlights().front().id) && d.text() == L"Falei com Renan ontem");
            if (way == 2) CHECK(d.type({16, 16}, L"a"));
            if (way == 3) CHECK(d.type(d.at(L"Rennan"), L"Renata"));
            CHECK(d.confirm() && d.words() == 4);
        }
    }
    {
        // Pelo revisor, com e sem voltar atrás.
        for (const bool back : {false, true}) {
            Desk d;
            d.s.use_review(true);
            CHECK(d.hear(L"Eles foi ontem"));
            d.s.complete(*d.s.current().task, "Eles foram ontem", {{{5, 8}, L"foram", L"Concordância"}});
            CHECK(d.text() == L"Eles foram ontem");
            if (back) CHECK(d.s.restore(d.s.current().document.highlights().front().id));
            CHECK(d.confirm() && d.words() == 3);
        }
    }
    return true;
}

// ---------- tempo e velocidade ----------

bool time() {
    {
        Effort e;
        // Escrever antes de abrir o microfone não conta.
        e.act(500, false);
        CHECK(e.total() == 0);
        e.act(1'000, true);
        // 10 s de fala, 4 s de espera, uma parada de 90 s que vale 30, e 2 s até o resultado.
        e.act(11'000, false);
        e.act(15'000, false);
        e.act(105'000, false);
        e.stop(107'000);
        CHECK(e.total() == 46'000);
        // Fechado, o tempo não corre. Reaberto dez minutos depois, com 5 s de edição.
        e.act(707'000, false);
        e.stop(712'000);
        CHECK(e.total() == 51'000);
        // Uma parada de 30 s conta inteira, e uma de 30,001 s conta 30.
        Effort f;
        f.act(0, true);
        f.act(0, false);
        f.act(30'000, false);
        f.stop(60'001);
        CHECK(f.total() == 60'000);
        // Com o microfone aberto, dois minutos são dois minutos.
        Effort g;
        g.act(0, true);
        g.act(120'000, false);
        CHECK(g.total() == 120'000);
        // Um aviso atrasado não anda para trás nem conta duas vezes.
        g.act(110'000, false);
        g.stop(121'000);
        CHECK(g.total() == 121'000);
    }
    {
        // 12 s e 3 s de fala com texto. Os 7 s sem texto ficam de fora.
        Desk d;
        CHECK(d.hear(L"Bom dia a todos.", 12'000));
        d.s.resume(++d.now);
        d.s.frame(true);
        d.s.pause(d.now += 7'000);
        d.s.complete(*d.s.current().task, std::nullopt);
        CHECK(d.hear(L"Até logo, pessoal.", 3'000));
        d.around.effort_ms = 40'000;
        CHECK(d.confirm() && d.tally.figures().total == Sum{7, 1, 15'000, 40'000});
        // Reabrir soma só a diferença. Sem palavra nova, nenhum tempo entra.
        d.around.effort_ms = 45'000;
        CHECK(d.s.reopen() && d.confirm() && d.tally.figures().total == Sum{7, 1, 15'000, 40'000});
        d.around.effort_ms = 60'000;
        CHECK(d.s.reopen() && d.hear(L"Agora sim.", 5'000) && d.confirm() && d.tally.figures().total == Sum{9, 1, 20'000, 60'000});
        CHECK(d.undo() && d.tally.figures().total == Sum{});
    }
    // 30 palavras em 15 s são 120 por minuto. Arredonda para baixo.
    CHECK(pace(30, 15'000) == 120 && pace(100, 45'000) == 133 && !pace(10, 0) && pace(0, 1'000) == 0);
    {
        // A velocidade só vira recorde com 50 palavras e 20 s.
        Counter c;
        c.add(monday, 49, {}, 25'000);
        c.add(monday, 50, {}, 19'999);
        CHECK(c.f().fastest == Best{});
        c.add(monday, 50, {}, 20'000);
        CHECK((c.f().fastest == Best{150, monday}));
        c.add(monday + 1, 60, {}, 30'000);
        CHECK((c.f().fastest == Best{150, monday}) && (c.f().longest == Best{60, monday + 1}));
    }
    {
        // Mudar a hora do Windows no meio não altera nenhuma duração.
        for (const auto now : {Moment{monday, 540}, Moment{monday - 400, 0}, Moment{monday + 4000, 1439}}) {
            Desk d;
            CHECK(d.hear(L"Bom dia a todos.", 12'000));
            d.around = {.now = now, .effort_ms = 20'000};
            CHECK(d.confirm() && d.tally.figures().total == Sum{4, 1, 12'000, 20'000} && d.tally.figures().day(now.day) == Sum{4, 1, 12'000, 20'000});
        }
    }
    // Tempo poupado: 400 palavras a 40 por minuto são 10 min. Ditar em 4 poupa 6, e em 12 perde 2.
    CHECK(!saved_ms({400, 1, 0, 240'000}, 0) && saved_ms({400, 1, 0, 240'000}, 40) == 360'000 && saved_ms({400, 1, 0, 720'000}, 40) == -120'000);
    return true;
}

// ---------- dias ----------

bool days() {
    const auto at = [](int hour, int minute) { return Around{.now = {0, hour * 60 + minute}}; };
    {
        // Meia-noite, com o domingo começando outra semana.
        Counter c;
        c.add(sunday - 1, 10, at(23, 59));
        c.add(sunday, 7, at(0, 0));
        CHECK(c.f().day(sunday - 1).words == 10 && c.f().day(sunday).words == 7 && c.f().total.words == 17);
        CHECK(c.f().week(sunday - 1).words == 10 && c.f().week(sunday).words == 7 && c.f().week(sunday + 6).words == 7 && c.f().week(sunday + 7).words == 0);
        CHECK(week_of(sunday) == sunday && week_of(sunday + 6) == sunday && week_of(sunday - 1) == sunday - 7);
        // As horas são só de um dia.
        CHECK(c.f().hours_of(sunday)[0] == 7 && c.f().hours_of(sunday)[23] == 0 && c.f().hours_of(sunday - 1)[23] == 0 && c.f().hours_of(sunday + 1)[0] == 0);
        CHECK(c.f().streak == 2 && c.f().active_days == 2);
        CHECK(c.f().streak_at(sunday) == 2 && c.f().streak_at(sunday + 1) == 2 && c.f().streak_at(sunday + 2) == 0);
    }
    {
        // Fuso para leste, que pula para o dia seguinte, e para oeste, que volta um.
        Counter c;
        c.add(monday, 10, at(22, 0));
        c.add(monday + 1, 5, at(3, 0));
        CHECK(c.f().streak == 2);
        c.add(monday, 4, at(23, 0));
        CHECK(c.f().day(monday).words == 14 && c.f().day(monday + 1).words == 5 && c.f().streak == 2 && c.f().active_days == 2);
        c.add(monday + 1, 1, at(1, 0));
        c.add(monday + 2, 1, at(1, 0));
        CHECK(c.f().streak == 3 && c.f().active_days == 3 && (c.f().steady == Best{3, monday + 2}));
    }
    {
        // Hora repetida no fim do horário de verão: a mesma barra.
        Counter c;
        c.add(monday, 10, at(23, 30));
        c.add(monday, 6, at(23, 10));
        CHECK(c.f().hours_of(monday)[23] == 16 && c.f().day(monday).words == 16 && c.f().streak == 1);
    }
    {
        // Adiantado cem dias e corrigido: fica no total e na semana dele, e não na atual.
        Counter c;
        c.add(monday, 10);
        c.add(monday + 100, 8);
        CHECK(c.f().streak == 1);
        c.add(monday, 5);
        CHECK(c.f().total.words == 23 && c.f().week(monday).words == 15 && c.f().week(monday + 100).words == 8 && c.f().day(monday).words == 15);
        CHECK(c.f().streak == 1 && c.f().active_days == 2);
        c.add(monday + 1, 5);
        CHECK(c.f().streak == 2 && c.f().active_days == 3);
    }
    {
        // Atrasado dez dias, com três seguidos: continua a partir da data nova, sem somar.
        Counter c;
        for (int i = 0; i < 3; ++i) c.add(monday + i, 10);
        c.add(monday - 8, 10);
        CHECK(c.f().streak == 3 && c.f().day(monday - 8).words == 10);
        c.add(monday - 7, 10);
        CHECK(c.f().streak == 4);
        // Faltar um dia recomeça, e o recorde fica.
        c.add(monday - 5, 10);
        CHECK(c.f().streak == 1 && (c.f().steady == Best{4, monday - 7}));
    }
    return true;
}

// ---------- marcos e recordes ----------

bool marks() {
    using P = std::optional<Prize>;
    const auto has = [](const Counter& c, Mark mark, std::uint64_t value) { return c.f().reached.contains({mark, value}); };
    {
        // Um por ditado e três por dia, na ordem da tabela.
        Counter c;
        CHECK(c.add(monday, 40) == P({Mark::first, 1}));
        // 640: total de 50 a 500 e dia de 250 e 500. Vale o total, com o maior número.
        CHECK(c.add(monday, 600) == P({Mark::total, 500}));
        CHECK(has(c, Mark::total, 50) && has(c, Mark::total, 100) && has(c, Mark::total, 250) && has(c, Mark::total, 500) && !has(c, Mark::total, 750));
        CHECK(c.add(monday, 120) == P({Mark::total, 750}));
        // 1.060, e já houve três avisos. O marco fica, sem aviso.
        CHECK(!c.add(monday, 300) && has(c, Mark::thousand, 1'000) && has(c, Mark::total, 1'000) && (c.tally.given() == Given{monday, 3}));
        // No dia seguinte, o que ficou sem aviso não volta. 250 no dia avisa uma vez.
        CHECK(!c.add(monday + 1, 10));
        CHECK(c.add(monday + 1, 240) == P({Mark::day, 250}) && !c.add(monday + 1, 10));
        // O melhor dia ainda não avisa, porque não houve sete dias com ditado.
        CHECK((c.f().busiest == Best{1'060, monday}));
    }
    {
        // Dois na primeira linha: vale o maior número.
        Counter c;
        CHECK(c.add(monday, 1'000) == P({Mark::thousand, 1'000}) && has(c, Mark::first, 1));
        // O mesmo marco do dia volta em outro dia, mas mil palavras no dia só estreia uma vez. 2.000 no total não é marco.
        CHECK(c.add(monday + 1, 1'000) == P({Mark::day, 1'000}));
    }
    {
        // Sete dias seguidos, e o recorde só do oitavo em diante.
        Counter c;
        CHECK(c.add(monday, 20) == P({Mark::first, 1}) && !c.add(monday + 1, 20));
        CHECK(c.add(monday + 2, 20) == P({Mark::total, 50}) && !c.add(monday + 3, 21));
        CHECK((c.f().busiest == Best{21, monday + 3}));
        CHECK(c.add(monday + 4, 20) == P({Mark::total, 100}) && !c.add(monday + 5, 20));
        CHECK(c.add(monday + 6, 22) == P({Mark::streak, 7}));
        // Hoje já tem 10, e passa de 22 no segundo ditado. O terceiro só aumenta o recorde.
        CHECK(!c.add(monday + 7, 10) && c.add(monday + 7, 13) == P({Mark::record, 23, 22}) && !c.add(monday + 7, 5));
        CHECK((c.f().busiest == Best{28, monday + 7}) && c.f().streak == 8);
        // Empatar não é passar.
        CHECK(!c.add(monday + 8, 28) && c.add(monday + 8, 1) == P({Mark::record, 29, 28}));
        // Um marco do total vem antes do recorde. Eram 208.
        CHECK(c.f().total.words == 200);
        CHECK(c.add(monday + 9, 50) == P({Mark::total, 250}) && (c.f().busiest == Best{50, monday + 9}));
    }
    {
        // Primeiro milhão, cem termos e primeira hora poupada, de uma base que já tem números.
        Figures base;
        base.total = {999'990, 900, 0, 0};
        base.reached = {{{Mark::first, 1}, monday - 900}, {{Mark::thousand, 1'000}, monday - 800}};
        for (const auto n : total_marks()) if (n < 1'000'000) base.reached[{Mark::total, n}] = monday - 300;
        Counter c(base);
        CHECK(!c.add(monday, 9) && c.add(monday, 1) == P({Mark::million, 1'000'000}) && has(c, Mark::total, 1'000'000));
        CHECK(!c.add(monday, 1, {.terms = 99}) && c.add(monday, 1, {.terms = 100}) == P({Mark::terms, 100}) && !c.add(monday, 1, {.terms = 101}));
        base.total = {2'300, 90, 0, 0};
        base.reached.clear();
        base.reached = {{{Mark::first, 1}, monday - 900}};
        for (const auto n : {50, 100, 250, 500, 750, 1'000}) base.reached[{Mark::total, n}] = monday - 300;
        Counter d(base);
        // 2.400 palavras a 40 por minuto são uma hora. Sem o teste, nada.
        CHECK(!d.add(monday, 50) && !d.add(monday, 49, {.typing = 40}) && !d.add(monday, 1, {.effort_ms = 1, .typing = 40}));
        CHECK(d.add(monday, 1, {.typing = 40}) == P({Mark::hour, 1}));
    }
    {
        // Desfazer devolve o estado anterior, com outro ditado no meio ou não, e não repete o aviso.
        Counter c;
        c.add(monday, 40);
        const auto before = c.f();
        CHECK(c.add(monday, 300) == P({Mark::total, 250}) && c.f() != before);
        c.undo(2, monday);
        CHECK(c.f() == before && !has(c, Mark::total, 50));
        // 340 outra vez: os mesmos marcos, sem aviso.
        CHECK(!c.add(monday, 300) && has(c, Mark::total, 250) && (c.tally.given() == Given{monday, 2}));
        Counter d, e;
        d.add(monday, 40);
        d.add(monday, 300);
        d.add(monday + 1, 35);
        d.undo(2, monday + 1);
        e.add(monday, 40);
        e.add(monday + 1, 35);
        CHECK(d.f() == e.f() && has(d, Mark::total, 50) && !has(d, Mark::total, 100));
        // O primeiro ditado também sai.
        Counter f;
        f.add(monday, 1'200);
        f.undo(1, monday);
        CHECK(f.f() == Figures{});
    }
    {
        // Um ditado reaberto não avisa de novo.
        Counter c;
        CHECK(c.add(monday, 40) == P({Mark::first, 1}) && !c.more(1, monday, 60) && has(c, Mark::total, 50) && c.f().total.words == 60);
        CHECK((c.f().longest == Best{60, monday}));
        // Um dia para trás não abre outros três avisos. O dia seguinte abre.
        Counter d({}, {monday, 3});
        CHECK(!d.add(monday, 40) && !d.add(monday - 1, 60) && d.add(monday + 1, 150) == P({Mark::total, 250}));
    }
    {
        // Sem ter como avisar agora, o marco entra na conta, nenhuma vez é gasta e ele não avisa depois.
        Counter c;
        CHECK(!c.add(monday, 60, {.tell = false}) && has(c, Mark::first, 1) && has(c, Mark::total, 50) && !c.tally.given().count);
        CHECK(c.add(monday, 60) == P({Mark::total, 100}) && c.tally.given().count == 1);
        // Trocar o arquivo à mão não devolve as vezes do dia, e um arquivo com mais vezes dadas vale.
        c.tally.rebase(c.f(), {});
        CHECK((c.tally.given() == Given{monday, 1}));
        c.tally.rebase(c.f(), {monday, 3});
        CHECK(!c.add(monday, 200) && (c.tally.given() == Given{monday, 3}));
        // O que ainda vale depois de desfazer.
        Counter d;
        d.add(monday, 40);
        const auto prize = d.add(monday, 300);
        CHECK(prize == P({Mark::total, 250}) && d.tally.holds(*prize, monday) && d.tally.holds({Mark::day, 250}, monday));
        d.undo(2, monday);
        CHECK(!d.tally.holds(*prize, monday) && !d.tally.holds({Mark::day, 250}, monday) && d.tally.holds({Mark::first, 1}, monday));
    }
    return true;
}

// ---------- sorteio ----------

// Cada palavra é única, e a primeira letra diz de onde veio: f da fala, c corrigida pela pessoa, z digitada e k colada.
// A conta independente lê o texto final e soma uma lista simples de confirmações.
bool random() {
    std::printf("semente %u\n", seed);
    std::mt19937 dice(seed);
    const auto pick = [&](std::size_t n) { return static_cast<std::size_t>(dice() % n); };
    struct Entry { Id serial; int day, hour; std::uint64_t words; bool fresh; };
    std::size_t confirmed = 0, undone = 0, reopened = 0, grown = 0;
    for (int round = 0; round < 10'000; ++round) {
        Desk d;
        std::vector<Entry> list;
        std::map<Id, std::uint64_t> had;
        int next = 0;
        const auto coin = [&](wchar_t head) {
            std::wstring word(1, head);
            for (int n = ++next + 25; n; n /= 25) word += static_cast<wchar_t>(L'A' + n % 25);
            return word;
        };
        const auto words = [&] {
            std::vector<Range> found;
            const auto& text = d.text();
            for (std::size_t i = 0; i < text.size();) {
                if (text[i] == L' ') { ++i; continue; }
                const auto begin = i;
                while (i < text.size() && text[i] != L' ') ++i;
                found.push_back({begin, i});
            }
            return found;
        };
        const int steps = 5 + static_cast<int>(pick(25));
        for (int step = 0; step < steps; ++step) {
            const auto all = words();
            const auto part = all.empty() ? Range{} : all[pick(all.size())];
            const auto what = all.empty() ? 0 : pick(12);
            const bool blank = d.s.current().phase == Phase::idle;
            if (what <= 2) {
                std::wstring said;
                for (auto n = 1 + pick(5); n; --n) said += (said.empty() ? L"" : L" ") + coin(L'f');
                if (!blank) {
                    const auto place = pick(3) && !all.empty() ? part.end : d.text().size();
                    CHECK(d.s.select_text({place, place}));
                }
                CHECK(d.hear(said));
            } else if (what == 3) {
                // Só uma palavra da fala vira corrigida. As outras continuam o que eram.
                if (d.text()[part.begin] == L'f') CHECK(d.type(part, coin(L'c')));
            } else if (what == 4) CHECK(d.type({part.end, part.end}, L"q"));
            else if (what == 5) CHECK(d.type({part.end, part.end}, L" " + coin(L'z')));
            else if (what == 6) CHECK(d.s.replace(part, coin(L'k')));
            else if (what == 7) CHECK(d.type(part, L""));
            else if (what == 8 && pick(2)) d.s.undo();
            else {
                // O tempo anda, e às vezes o relógio salta.
                d.around.now.minute = static_cast<int>(pick(1440));
                if (!pick(3)) d.around.now.day += 1;
                if (!pick(20)) d.around.now.day += static_cast<int>(pick(41)) - 20;
                constexpr Outcome ends[] = {Outcome::inserted, Outcome::inserted, Outcome::inserted, Outcome::copied, Outcome::uncertain, Outcome::refused};
                const auto outcome = ends[pick(6)];
                const auto serial = d.s.current().serial;
                std::uint64_t mine = 0;
                for (const auto& one : all) mine += d.text()[one.begin] == L'f' || d.text()[one.begin] == L'c';
                CHECK(d.confirm(outcome, outcome == Outcome::copied ? Act::copy : Act::insert));
                if (outcome != Outcome::refused) {
                    ++confirmed;
                    if (mine > had[serial]) {
                        grown += had[serial] != 0;
                        list.push_back({serial, d.around.now.day, d.around.now.minute / 60, mine - had[serial], !had[serial]});
                        had[serial] = mine;
                    }
                    if (const auto then = pick(4); then == 0) CHECK(d.s.reopen() && ++reopened);
                    else if (then == 1 && outcome == Outcome::inserted) {
                        constexpr Outcome backs[] = {Outcome::undone, Outcome::undone, Outcome::uncertain, Outcome::refused};
                        const auto back = backs[pick(4)];
                        CHECK(d.undo(back));
                        if (back == Outcome::undone) {
                            ++undone;
                            std::erase_if(list, [&](const Entry& e) { return e.serial == serial; });
                            had.erase(serial);
                        }
                    }
                }
            }
            Sum total;
            std::map<int, std::uint64_t> per_day, per_week;
            std::array<std::uint64_t, 24> hours{};
            for (const auto& e : list) {
                total.words += e.words;
                total.dictations += e.fresh;
                per_day[e.day] += e.words;
                per_week[e.day - static_cast<int>(date_of(e.day).weekday)] += e.words;
            }
            // As horas são do último dia em que algo entrou, desde que ele começou.
            for (auto it = list.rbegin(); it != list.rend() && it->day == list.back().day; ++it) hours[static_cast<std::size_t>(it->hour)] += it->words;
            const auto& f = d.tally.figures();
            const auto same = [](const std::map<int, std::uint64_t>& want, const std::map<int, Sum>& got) {
                return want.size() == got.size() && std::ranges::all_of(want, [&](const auto& one) { return got.contains(one.first) && got.at(one.first).words == one.second; });
            };
            if (f.total.words != total.words || f.total.dictations != total.dictations || !same(per_day, f.days) || !same(per_week, f.weeks) || f.hours != hours) {
                std::fprintf(stderr, "rodada %d, passo %d: %llu palavras e %llu ditados, esperados %llu e %llu\n%s\n", round, step, f.total.words, f.total.dictations, total.words, total.dictations, narrow(d.text()).c_str());
                return false;
            }
            // Um número negativo daria a volta e ficaria enorme.
            CHECK(f.total.words < 10'000 && f.total.speech_ms < 10'000'000);
        }
    }
    std::printf("%zu confirmações, %zu reabertas, %zu desfeitas, %zu com palavras a mais\n", confirmed, reopened, undone, grown);
    CHECK(confirmed > 10'000 && reopened > 1'000 && undone > 1'000 && grown > 500);
    return true;
}
} // namespace

int wmain(int argc, wchar_t** argv) {
    const std::wstring_view name = argc > 1 ? argv[1] : L"";
    bool passed = false;
    if (name == L"once") passed = once();
    else if (name == L"reopen") passed = reopen();
    else if (name == L"corrected") passed = corrected();
    else if (name == L"time") passed = time();
    else if (name == L"days") passed = days();
    else if (name == L"marks") passed = marks();
    else if (name == L"random") passed = random();
    else std::fprintf(stderr, "teste desconhecido\n");
    return passed ? 0 : 1;
}
