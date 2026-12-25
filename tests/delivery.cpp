// Entrega conduzida pelo núcleo, com um destino falso em memória e textos fictícios.
// Nenhuma janela, tecla ou área de transferência. Nada sai do processo.
#include "delivery.hpp"

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <random>
#include <string_view>

namespace {
using namespace enuncy;

unsigned seed = 0;
#define CHECK(condition) do { if (!(condition)) { \
    std::fprintf(stderr, "Falha na linha %d, semente %u: %s\n", __LINE__, seed, #condition); std::exit(1); \
} } while (false)

constexpr Id limit = 1000;
constexpr Barrier refusals[] = {Barrier::closed, Barrier::changed, Barrier::secret,
                                Barrier::elevated, Barrier::unsupported, Barrier::unresponsive};
constexpr Step steps[] = {Step::check, Step::write, Step::verify, Step::recheck, Step::send};

// A pessoa viu que ia enviar.
const Pledge seen{.hold = Barrier::none};

// Só anota o que foi pedido. O teste escolhe quando e como responder.
struct Fake : Target {
    struct Call { Step step; Order order; };
    std::vector<Call> calls;
    void ask(Step step, Order order) override { calls.push_back({step, std::move(order)}); }
    int count(Step step, Id order = 0) const {
        return static_cast<int>(std::count_if(calls.begin(), calls.end(), [&](const Call& c) {
            return c.step == step && (!order || c.order.number == order); }));
    }
    // Saber onde o texto está não basta. O resultado também conta.
    bool undoable(Id) const override { return true; }
    int writes() const { return count(Step::write); }
    int sends() const { return count(Step::send); }
};

struct Rig {
    Session s{false, false, true};
    Fake target;
    Delivery d{s, target, limit};
    Id now = 100;

    explicit Rig(std::optional<Act> act = Act::insert) {
        s.focus_changed(10);
        s.deliver(act, seen);
    }
    Id write(std::string text, Id destination = 10) {
        const auto id = s.create(destination);
        s.focus_changed(destination);
        s.edit(std::move(text));
        return id;
    }
    void confirm() {
        CHECK(!s.confirm(now));
        d.poll(now);
    }
    // A resposta esperada do passo atual, ou outra.
    Reply reply(Barrier barrier = Barrier::none) const {
        const auto& call = target.calls.back();
        return {call.order.number, call.step, barrier, call.step == Step::verify ? call.order.text : std::string{}};
    }
    bool answer(Barrier barrier = Barrier::none) { return d.answer(reply(barrier), ++now); }
    // Responde bem até o passo pedido estar à espera.
    void reach(Step step) {
        while (d.step() != step) CHECK(d.step() && answer());
    }
    void finish() { while (d.step()) CHECK(answer()); }
    bool ended(Outcome outcome, Sent sent, Barrier barrier) const {
        return !d.step() && !s.order() && d.last() && d.last()->outcome == outcome && d.last()->sent == sent && d.last()->barrier == barrier;
    }
    // O texto saiu da tela e continua guardado, com o resultado.
    bool shelved(const std::string& text) const {
        return s.closed() && s.closed()->confirmed && s.closed()->draft.editable == text && s.closed()->draft.delivered == d.last();
    }
};

// Texto, cursor, histórico e destaques, com desfazer e refazer percorridos até o fim.
struct Picture {
    std::wstring text;
    Range selection;
    std::vector<Highlight> highlights;
    std::vector<std::wstring> past, future;
    std::string original, suggestion, editable;
    Id destination, version, serial;
    std::size_t segments;
    bool notice;
    bool operator==(const Picture&) const = default;

    static Picture of(const Draft& d) {
        Picture p{d.document.text(), d.document.selection(), d.document.highlights(), {}, {}, d.original, d.suggestion,
                  d.editable, d.destination, d.version, d.serial, d.segments.size(), d.notice};
        for (auto copy = d.document; copy.undo();) p.past.push_back(copy.text());
        for (auto copy = d.document; copy.redo();) p.future.push_back(copy.text());
        return p;
    }
};

// Um rascunho com fala, sugestão revista, destaque, seleção e passos dos dois lados do histórico.
void furnish(Rig& r) {
    r.s.start(r.now);
    r.s.frame(true);
    CHECK(r.s.pause(r.now += 100) && !r.s.complete(*r.s.current().task, "bom dia mundo"));
    CHECK(r.s.suggest({4, 7}, L"dia", L"tarde", L"Teste", true));
    CHECK(r.s.replace({0, 3}, L"boa") && r.s.replace({15, 15}, L"!") && r.s.replace({16, 16}, L"?") && r.s.undo());
    CHECK(r.s.select_text({4, 9}));
}

void once() {
    Rig r(Act::send);
    r.write("uma vez");
    for (int i = 0; i < 10; ++i) r.confirm();
    CHECK(r.s.order()->number == 1 && r.target.calls.size() == 1);
    // Os toques continuam sem efeito em cada passo da entrega.
    for (const auto step : steps) {
        r.reach(step);
        for (int i = 0; i < 10; ++i) r.confirm();
    }
    r.finish();
    for (int i = 0; i < 10; ++i) r.confirm();
    CHECK(r.ended(Outcome::inserted, Sent::yes, Barrier::none) && r.shelved("uma vez"));
    CHECK(r.target.calls.size() == 5 && r.target.writes() == 1 && r.target.sends() == 1 && r.d.last()->order == 1);

    // Confirmar durante a fala gera um pedido só, quando o texto chega.
    r.s.start(r.now);
    r.s.frame(true);
    for (int i = 0; i < 10; ++i) r.confirm();
    CHECK(r.s.current().phase == Phase::pending && !r.s.order());
    const auto task = *r.s.current().task;
    CHECK(!r.s.complete(task, "falado") && !r.s.complete(task, "falado"));
    for (int i = 0; i < 10; ++i) r.confirm();
    r.finish();
    CHECK(r.target.writes() == 2 && r.target.sends() == 2 && r.d.last()->order == 2 && r.shelved("falado"));

    // Sem ação escolhida, a confirmação continua como sempre foi.
    Rig plain(std::nullopt);
    plain.write(" simulado ");
    const auto intent = plain.s.confirm(plain.now);
    plain.d.poll(plain.now);
    CHECK(intent && intent->text == " simulado " && !plain.s.order() && plain.target.calls.empty() && !plain.s.closed()->draft.delivered);
}

void order() {
    const auto said = [](const Rig& r) {
        std::vector<Step> list;
        for (const auto& call : r.target.calls) list.push_back(call.step);
        return list;
    };
    for (const auto act : {Act::copy, Act::insert, Act::send}) {
        Rig r(act);
        r.write("na ordem");
        CHECK(!r.s.confirm(r.now) && r.target.calls.empty());
        // A ação vale como estava ao confirmar.
        r.s.deliver(act == Act::send ? Act::insert : Act::send, seen);
        r.d.poll(r.now);
        CHECK(said(r) == std::vector{Step::check});
        r.finish();
        const std::size_t count = act == Act::send ? 5 : 3;
        CHECK(said(r) == std::vector(steps, steps + count));
        CHECK(r.ended(act == Act::copy ? Outcome::copied : Outcome::inserted, act == Act::send ? Sent::yes : Sent::no, Barrier::none));
        CHECK(r.d.last()->act == act);
        for (const auto& call : r.target.calls)
            CHECK(call.order.number == 1 && call.order.destination == 10 && call.order.text == "na ordem" && call.order.act == act);
    }
    // O destino mudou entre conferir e enviar.
    for (const auto barrier : refusals) {
        Rig r(Act::send);
        r.write("sem envio");
        r.confirm();
        r.reach(Step::recheck);
        CHECK(!r.target.sends() && r.answer(barrier));
        CHECK(!r.target.sends() && r.ended(Outcome::inserted, Sent::no, barrier) && r.shelved("sem envio"));
    }
    // Sem resposta na segunda validação, também não envia.
    Rig mute(Act::send);
    mute.write("sem envio");
    mute.confirm();
    mute.reach(Step::recheck);
    mute.d.poll(mute.now += limit);
    CHECK(!mute.target.sends() && mute.ended(Outcome::inserted, Sent::no, Barrier::unresponsive));
    // A tecla saiu e o destino não respondeu. Não há como dizer que foi enviado.
    for (const bool late : {false, true}) {
        Rig r(Act::send);
        r.write("talvez");
        r.confirm();
        r.reach(Step::send);
        if (late) r.d.poll(r.now += limit);
        else CHECK(r.answer(Barrier::closed));
        CHECK(r.target.sends() == 1 && r.ended(Outcome::inserted, Sent::unsure, late ? Barrier::unresponsive : Barrier::closed));
    }
}

void refused() {
    for (const auto barrier : refusals) {
        Rig r(Act::send);
        furnish(r);
        const auto before = Picture::of(r.s.current());
        CHECK(!before.highlights.empty() && before.past.size() > 2 && before.future.size() == 1);
        r.confirm();
        // Guardado, não aceita edição, ditado nem consulta.
        auto& s = r.s;
        const auto id = s.draft();
        s.edit("outro");
        s.resume(r.now);
        s.start(r.now);
        s.cancel();
        s.abandon();
        s.interrupt();
        s.halt();
        s.focus_changed(20);
        s.focus_changed(10);
        CHECK(!s.replace({0, 1}, L"x") && !s.replace({0, 1}, L"x", true) && !s.undo() && !s.redo() && !s.select_text({0, 0}));
        CHECK(!s.restore(before.highlights[0].id) && !s.suggest({0, 3}, L"boa", L"má") && !s.retry(100, 200));
        CHECK(!s.discard(id) && !s.shelve(true) && !s.pause(r.now) && !s.dictating_at());
        CHECK(s.current().phase == Phase::delivering && Picture::of(s.current()) == before);

        if (barrier == Barrier::unresponsive) r.d.poll(r.now += limit);
        else CHECK(r.answer(barrier));
        CHECK(r.ended(Outcome::refused, Sent::no, barrier) && !r.target.writes() && r.target.calls.size() == 1);
        CHECK(s.draft() == id && s.current().phase == Phase::editing && Picture::of(s.current()) == before);
        CHECK(!s.closed() && !s.current().delivered);
        // Nada recomeça sozinho. O rascunho volta a aceitar tudo.
        r.d.poll(r.now += limit);
        CHECK(r.target.calls.size() == 1 && s.redo() && s.undo() && Picture::of(s.current()).text == before.text);
        r.confirm();
        r.finish();
        CHECK(r.target.writes() == 1 && r.d.last()->order == 2 && r.shelved(before.editable));
    }
}

void uncertain() {
    enum { silent_write, silent_read, failed_write, failed_read, other, partial, twice, empty, count };
    for (int mode = 0; mode < count; ++mode) {
        Rig r(Act::send);
        r.write("incerto");
        r.confirm();
        r.reach(mode == silent_write || mode == failed_write ? Step::write : Step::verify);
        auto barrier = Barrier::none;
        if (mode == silent_write || mode == silent_read) {
            r.d.poll(r.now + limit - 1);
            CHECK(r.d.step());
            r.d.poll(r.now += limit);
            barrier = Barrier::unresponsive;
        } else if (mode == failed_write || mode == failed_read) {
            CHECK(r.answer(barrier = Barrier::closed));
        } else {
            auto reply = r.reply();
            reply.found = mode == other ? "outro texto" : mode == partial ? "incert" : mode == twice ? "incertoincerto" : "";
            CHECK(r.d.answer(reply, r.now));
        }
        CHECK(r.ended(Outcome::uncertain, Sent::no, barrier) && r.shelved("incerto") && r.s.current().phase == Phase::idle);
        // Sem nova tentativa, por mais que o tempo passe ou a resposta certa chegue.
        const auto calls = r.target.calls.size();
        for (int i = 0; i < 10; ++i) {
            r.d.poll(r.now += limit);
            CHECK(!r.answer());
            r.confirm();
        }
        CHECK(r.target.calls.size() == calls && r.target.writes() == 1 && !r.target.sends() && r.ended(Outcome::uncertain, Sent::no, barrier));
    }
}

void cancel() {
    for (const auto act : {Act::copy, Act::insert, Act::send}) {
        // Antes mesmo de começar e durante a validação, nada sai.
        for (const bool started : {false, true}) {
            Rig r(act);
            furnish(r);
            const auto before = Picture::of(r.s.current());
            CHECK(!r.s.confirm(r.now));
            if (started) r.d.poll(r.now);
            CHECK(r.d.cancel(r.now) && r.ended(Outcome::refused, Sent::no, Barrier::cancelled));
            r.d.poll(r.now);
            CHECK(!r.target.writes() && r.target.calls.size() == std::size_t{started} && Picture::of(r.s.current()) == before);
            CHECK(!r.d.cancel(r.now) && !r.s.closed());
            if (started) CHECK(!r.answer() && !r.target.writes());
        }
        // Depois de escrever, a conferência segue e só o envio é impedido.
        for (const auto step : {Step::write, Step::verify}) {
            Rig r(act);
            r.write("escrito");
            r.confirm();
            r.reach(step);
            CHECK(r.d.cancel(r.now) == (act == Act::send) && !r.d.cancel(r.now) && r.d.step() == step);
            r.finish();
            CHECK(r.ended(act == Act::copy ? Outcome::copied : Outcome::inserted, Sent::no, act == Act::send ? Barrier::cancelled : Barrier::none));
            CHECK(r.target.writes() == 1 && !r.target.count(Step::recheck) && !r.target.sends() && r.shelved("escrito"));
            // O Esc de um pedido não vale para o seguinte.
            r.write("seguinte");
            r.s.deliver(Act::send, seen);
            r.confirm();
            r.finish();
            CHECK(r.target.sends() == 1 && r.ended(Outcome::inserted, Sent::yes, Barrier::none));
        }
    }
    Rig again(Act::send);
    again.write("conferido");
    again.confirm();
    again.reach(Step::recheck);
    CHECK(again.d.cancel(again.now) && again.ended(Outcome::inserted, Sent::no, Barrier::cancelled) && !again.answer() && !again.target.sends());
    // A tecla já saiu. Esc não tem o que impedir.
    Rig gone(Act::send);
    gone.write("enviado");
    gone.confirm();
    gone.reach(Step::send);
    CHECK(!gone.d.cancel(gone.now) && gone.d.step() == Step::send && gone.answer() && gone.ended(Outcome::inserted, Sent::yes, Barrier::none));
    // Um prazo vencido vale antes do Esc.
    Rig slow;
    slow.write("vencido");
    slow.confirm();
    CHECK(!slow.d.cancel(slow.now + limit) && slow.ended(Outcome::refused, Sent::no, Barrier::unresponsive));
}

void late() {
    Rig r(Act::send);
    r.write("primeiro");
    r.confirm();
    std::vector<Reply> old;
    // Em cada passo, só a resposta dele e deste pedido vale.
    const auto deaf = [&] {
        const auto step = r.d.step();
        const auto calls = r.target.calls.size();
        const auto last = r.d.last();
        for (const auto& reply : old) CHECK(!r.d.answer(reply, r.now));
        for (const auto other : steps) for (const auto barrier : {Barrier::none, Barrier::closed}) {
            const auto number = r.s.order() ? r.s.order()->number : 1;
            if (other != step) CHECK(!r.d.answer({number, other, barrier, "primeiro"}, r.now));
            for (const Id wrong : {Id{0}, number + 1}) CHECK(!r.d.answer({wrong, other, barrier, "primeiro"}, r.now));
        }
        CHECK(r.d.step() == step && r.target.calls.size() == calls && r.d.last() == last);
    };
    for (const auto step : steps) {
        r.reach(step);
        deaf();
        old.push_back(r.reply());
        CHECK(r.answer());
        deaf();
    }
    CHECK(r.ended(Outcome::inserted, Sent::yes, Barrier::none) && r.target.calls.size() == 5);

    // As respostas do primeiro não conduzem o segundo.
    r.write("segundo");
    r.confirm();
    for (const auto step : steps) {
        r.reach(step);
        deaf();
    }
    r.finish();
    CHECK(r.d.last()->order == 2 && r.target.calls.size() == 10 && r.shelved("segundo"));

    // A resposta chega depois do prazo, antes de alguém notar.
    for (const auto step : steps) {
        Rig slow(Act::send);
        slow.write("tarde");
        slow.confirm();
        slow.reach(step);
        const auto calls = slow.target.calls.size();
        CHECK(!slow.d.answer(slow.reply(), slow.now + limit) && slow.target.calls.size() == calls);
        CHECK(slow.ended(step == Step::check ? Outcome::refused : step == Step::write || step == Step::verify ? Outcome::uncertain : Outcome::inserted,
                         step == Step::send ? Sent::unsure : Sent::no, Barrier::unresponsive));
    }
    // Um recibo de outro pedido também não encerra a entrega na sessão.
    Rig wrong;
    wrong.write("guardado");
    CHECK(!wrong.s.settle({0}) && !wrong.s.settle({1}));
    wrong.confirm();
    CHECK(!wrong.s.settle({2, Act::insert, Outcome::inserted}) && wrong.s.current().phase == Phase::delivering);
}

void drafts() {
    Rig r;
    const auto one = r.write("primeiro", 10), two = r.write("segundo", 20), three = r.write("terceiro", 30);
    auto& s = r.s;
    const auto picture = [&](Id id) { return Picture::of(s.drafts().at(id)); };
    const auto first = picture(one), third = picture(three);
    CHECK(s.select(two));
    s.focus_changed(20);
    r.confirm();
    CHECK(s.order()->draft == two && s.order()->destination == 20 && s.order()->text == "segundo");
    // Trocar de rascunho não troca o texto do pedido. Outro não entra em entrega ao mesmo tempo.
    CHECK(s.select(three));
    s.focus_changed(30);
    r.confirm();
    CHECK(s.order()->draft == two && s.current().phase == Phase::editing && picture(three) == third);
    CHECK(!s.discard(two) && s.drafts().contains(two));
    // Quem confirmou durante a fala também espera outra confirmação, sem perder o texto.
    CHECK(s.select_text({8, 8}));
    s.resume(r.now);
    s.frame(true);
    CHECK(!s.confirm(r.now += 10) && s.current().phase == Phase::pending && !s.complete(*s.current().task, " falado"));
    CHECK(s.order()->draft == two && s.current().phase == Phase::editing && s.current().editable == "terceiro falado");
    const auto spoken = picture(three);
    r.finish();
    for (const auto& call : r.target.calls) CHECK(call.order.text == "segundo" && call.order.draft == two);
    CHECK(r.shelved("segundo") && !s.drafts().contains(two) && s.draft() == three && s.drafts().size() == 2);
    CHECK(picture(one) == first && picture(three) == spoken);

    // Recusado longe da tela, volta a ser editável sem tomar o lugar do atual.
    CHECK(s.select(one));
    s.focus_changed(10);
    r.confirm();
    CHECK(s.select(three) && r.answer(Barrier::changed));
    CHECK(s.draft() == three && picture(one) == first && s.drafts().at(one).phase == Phase::editing && picture(three) == spoken);
    // Uma gravação em outro rascunho segue durante o fim da entrega.
    CHECK(s.select(one));
    r.confirm();
    s.vacate();
    s.start(r.now);
    s.frame(true);
    r.finish();
    CHECK(s.current().phase == Phase::dictating && r.shelved("primeiro") && s.pause(r.now += 50));
    CHECK(!s.complete(*s.current().task, "quarto") && s.current().editable == "quarto" && picture(three) == spoken);
}

void text() {
    const std::string kept = "Olá, coração 👩‍💻\n\n  recuo\tç  fim 🇧🇷";
    for (const std::string& edge : {"", " ", "\n", " \t\n\v\f ", "\r\n\r\n", "\xC2\xA0\n", "\xE2\x80\xA8 \xEF\xBB\xBF"}) {
        Rig r;
        r.write(edge + kept + edge);
        const auto shown = r.s.current().editable;
        r.confirm();
        CHECK(r.s.order() && r.s.order()->text == kept && r.s.order()->version == r.s.current().version);
        r.finish();
        // Só a saída perde as pontas. O que volta ao reabrir é o que estava na tela.
        CHECK(r.ended(Outcome::inserted, Sent::no, Barrier::none) && r.shelved(shown));
        CHECK(r.target.calls[1].step == Step::write && r.target.calls[1].order.text == kept);

        Rig blank;
        blank.write(edge + edge);
        blank.confirm();
        CHECK(!blank.s.order() && blank.target.calls.empty() && blank.s.current().phase == Phase::editing && !blank.s.closed());
    }
    // Vale a sugestão ou o original, conforme o que aparece.
    for (const bool original : {false, true}) {
        Rig r;
        furnish(r);
        if (original) CHECK(r.s.restore(r.s.current().document.highlights()[0].id));
        r.confirm();
        CHECK(r.s.order()->text == (original ? "boa dia mundo!" : "boa tarde mundo!"));
    }
    // Um acento, uma quebra ou um espaço diferentes já não contam como conferidos.
    for (const std::string& found : {"voce\nsim", "voc\xC3\xAA sim", "voc\xC3\xAA\nsim "}) {
        Rig r;
        r.write("voc\xC3\xAA\nsim");
        r.confirm();
        r.reach(Step::verify);
        auto reply = r.reply();
        CHECK(reply.found != found);
        reply.found = found;
        CHECK(r.d.answer(reply, r.now) && r.ended(Outcome::uncertain, Sent::no, Barrier::none));
    }
}

void reopen() {
    enum { inserted, sent, copied, uncertain, count };
    for (int mode = 0; mode < count; ++mode) for (const bool keep : {false, true}) {
        Rig r(mode == sent ? Act::send : mode == copied ? Act::copy : Act::insert);
        r.s = Session(false, false, keep);
        r.s.focus_changed(10);
        r.s.deliver(mode == sent ? Act::send : mode == copied ? Act::copy : Act::insert, seen);
        furnish(r);
        const auto before = Picture::of(r.s.current());
        r.confirm();
        if (mode == uncertain) {
            r.reach(Step::verify);
            r.d.poll(r.now += limit);
        } else r.finish();
        const auto outcome = mode == uncertain ? Outcome::uncertain : mode == copied ? Outcome::copied : Outcome::inserted;
        // O aviso existe antes e depois de reabrir.
        CHECK(r.shelved(before.editable) && r.s.closed()->draft.delivered->outcome == outcome);
        const auto calls = r.target.calls.size();
        CHECK(r.s.reopen() && !r.s.closed() && r.s.current().delivered == r.d.last());
        CHECK(r.s.current().delivered->sent == (mode == sent ? Sent::yes : Sent::no));
        const auto after = Picture::of(r.s.current());
        CHECK(after.text == before.text && after.highlights == before.highlights && after.selection == before.selection && after.past == before.past && after.future == before.future);
        for (int i = 0; i < 5; ++i) r.d.poll(r.now += limit);
        CHECK(r.target.calls.size() == calls && !r.s.order());
        // Uma recusa depois não apaga o aviso da entrega anterior.
        r.confirm();
        CHECK(r.answer(Barrier::closed) && r.s.current().delivered->order == 1);
        r.confirm();
        r.finish();
        CHECK(r.target.writes() == 2 && r.s.closed()->draft.delivered->order == 3 && r.d.last()->order == 3);
        // Um rascunho novo não herda o aviso.
        r.write("novo");
        CHECK(!r.s.current().delivered);
    }
    // Cancelado ou recusado nunca aparece como entregue.
    Rig r;
    r.write("cancelado");
    r.confirm();
    CHECK(r.d.cancel(r.now) && r.s.shelve(false) && !r.s.closed()->confirmed && !r.s.closed()->draft.delivered);
}

void suspend() {
    for (const bool before_poll : {false, true}) for (const auto step : steps) {
        if (before_poll && step != Step::check) continue;
        Rig r(Act::send);
        furnish(r);
        const auto before = Picture::of(r.s.current());
        CHECK(!r.s.confirm(r.now));
        if (!before_poll) {
            r.d.poll(r.now);
            r.reach(step);
        }
        const auto calls = r.target.calls.size();
        r.d.suspend(r.now);
        r.s.halt();
        if (step == Step::check) {
            CHECK(r.ended(Outcome::refused, Sent::no, Barrier::suspended) && !r.s.closed());
            const auto after = Picture::of(r.s.current());
            CHECK(after.text == before.text && after.selection == before.selection && after.highlights == before.highlights && after.past == before.past && after.future == before.future);
        } else {
            CHECK(r.ended(Outcome::uncertain, step == Step::send ? Sent::unsure : Sent::no, Barrier::suspended) && r.shelved(before.editable));
        }
        // Na volta, nem o tempo nem a resposta que ficou no caminho continuam a entrega.
        r.now += 3'600'000;
        for (int i = 0; i < 5; ++i) {
            if (calls) CHECK(!r.answer());
            r.d.poll(r.now += limit);
        }
        CHECK(r.target.calls.size() == calls && !r.d.step() && !r.s.order());
        r.d.suspend(r.now);
        CHECK(r.d.last()->barrier == Barrier::suspended && r.d.last()->order == 1);
    }
    // Se só a sessão parar, o pedido continua guardado e a entrega ainda o encerra.
    Rig r;
    r.write("parado");
    r.confirm();
    r.s.halt();
    CHECK(r.s.current().phase == Phase::delivering && r.s.order());
    r.d.suspend(r.now);
    CHECK(r.s.current().phase == Phase::editing && r.s.current().editable == "parado");
}

// Sem o compromisso inteiro, o texto entra e nada é enviado. Os toques repetidos não mudam isso.
void pledged() {
    for (const auto hold : {Barrier::unseen, Barrier::site, Barrier::changed}) {
        Rig r(Act::send);
        r.s.deliver(Act::send, {.key = SendKey::alt_enter, .site = L"exemplo.com", .hold = hold});
        r.write("texto");
        for (int i = 0; i < 5; ++i) r.confirm();
        CHECK(r.s.order()->pledge == (Pledge{SendKey::alt_enter, L"exemplo.com", hold}));
        r.finish();
        CHECK(r.ended(Outcome::inserted, Sent::no, hold) && r.shelved("texto") && r.target.writes() == 1);
        CHECK(!r.target.count(Step::recheck) && !r.target.sends());
    }
    // Quem só diz enviar não viu nada. O padrão é não enviar.
    Rig bare;
    bare.s.deliver(Act::send);
    bare.write("texto");
    bare.confirm();
    bare.finish();
    CHECK(bare.ended(Outcome::inserted, Sent::no, Barrier::unseen) && !bare.target.sends());
    // O compromisso é o do instante da confirmação, e não o de depois.
    Rig late(Act::send);
    late.write("texto");
    late.confirm();
    late.s.deliver(Act::send, {.site = L"outro.com", .hold = Barrier::unseen});
    late.finish();
    CHECK(late.ended(Outcome::inserted, Sent::yes, Barrier::none));
    for (const auto& call : late.target.calls) CHECK(call.order.pledge == seen);
    // A tecla não chegou a sair: não enviado, e não incerto.
    for (const bool intact : {true, false}) {
        Rig r(Act::send);
        r.write("texto");
        r.confirm();
        r.reach(Step::send);
        auto reply = r.reply(Barrier::changed);
        reply.intact = intact;
        CHECK(r.d.answer(reply, r.now) && r.ended(Outcome::inserted, intact ? Sent::no : Sent::unsure, Barrier::changed) && r.target.sends() == 1);
        r.d.poll(r.now += 10 * limit);
        CHECK(r.target.sends() == 1 && !r.s.order());
    }
}

// Quantas vezes cada fim aconteceu, para o sorteio não passar sem exercitar nada.
// Desfazer é um pedido só, que nunca é repetido, e o ditado volta como rascunho aconteça o que acontecer.
void undo() {
    const auto again = [](Rig& r) {
        r.write("texto");
        r.confirm();
        for (int i = 0; i < 3; ++i) { CHECK(r.d.answer(r.reply(), r.now)); }
        CHECK(r.s.closed() && r.d.last()->outcome == Outcome::inserted && r.d.undoable(1) && !r.s.withdraw() && r.s.reopen());
        r.target.calls.clear();
        CHECK(r.s.withdraw() && !r.s.withdraw());
        r.d.poll(r.now);
        CHECK(r.d.step() == Step::undo && r.target.calls.size() == 1 && r.target.calls[0].order.text == "texto" && r.target.calls[0].order.act == Act::undo);
        CHECK(!r.s.move(11) && !r.s.reopen() && !r.s.confirm(r.now));
    };
    const auto ended = [](Rig& r, Outcome outcome, Barrier barrier = Barrier::none) {
        r.d.poll(r.now + 50 * limit);
        CHECK(!r.d.step() && r.target.calls.size() == 1 && r.d.last()->outcome == outcome && r.d.last()->barrier == barrier && r.d.last()->sent == Sent::no);
        CHECK(!r.s.closed() && r.s.current().editable == "texto" && !r.s.order());
    };
    { Rig r; again(r); CHECK(r.d.answer(r.reply(), r.now) && !r.d.answer(r.reply(), r.now)); ended(r, Outcome::undone); CHECK(!r.s.current().delivered && !r.s.withdraw()); }
    for (const auto barrier : {Barrier::edited, Barrier::closed, Barrier::changed, Barrier::held, Barrier::unresponsive}) {
        Rig r;
        again(r);
        auto reply = r.reply(barrier);
        reply.intact = true;
        CHECK(r.d.answer(reply, r.now));
        ended(r, Outcome::refused, barrier);
        CHECK(r.s.current().delivered->outcome == Outcome::inserted);
    }
    // Se a tentativa já começou, ninguém sabe se o texto saiu.
    { Rig r; again(r); CHECK(r.d.answer(r.reply(Barrier::unresponsive), r.now)); ended(r, Outcome::uncertain, Barrier::unresponsive); CHECK(r.s.current().delivered->outcome == Outcome::uncertain && !r.s.withdraw()); }
    { Rig r; again(r); CHECK(!r.d.cancel(r.now)); r.d.poll(r.now + limit); ended(r, Outcome::uncertain, Barrier::unresponsive); }
    { Rig r; again(r); r.d.suspend(r.now); ended(r, Outcome::uncertain, Barrier::suspended); }
    // Só depois de inserido e conferido, e nunca depois de um envio.
    for (const int way : {0, 1, 2}) {
        Rig r(way == 0 ? Act::copy : way == 1 ? Act::send : Act::insert);
        r.write("texto");
        r.confirm();
        while (r.d.step()) {
            auto reply = r.reply();
            if (way == 2 && r.d.step() == Step::verify) reply.found.clear();
            CHECK(r.d.answer(reply, r.now));
        }
        CHECK(!r.d.undoable(1) && r.s.reopen() && !r.s.withdraw());
    }
    // Suspender antes de o pedido sair não toca em nada.
    Rig r;
    r.write("texto");
    r.confirm();
    for (int i = 0; i < 3; ++i) CHECK(r.d.answer(r.reply(), r.now));
    r.target.calls.clear();
    CHECK(r.s.reopen() && r.s.withdraw());
    r.d.suspend(r.now);
    CHECK(r.target.calls.empty() && r.d.last()->outcome == Outcome::refused && r.d.last()->barrier == Barrier::suspended && r.s.current().delivered->outcome == Outcome::inserted);
}

// Só um pedido da pessoa muda o destino de um rascunho com texto.
void moved() {
    Rig r;
    r.write("texto");
    const auto serial = r.s.current().serial;
    r.s.focus_changed(20);
    CHECK(r.s.current().destination == 10 && !r.s.confirm(r.now));
    r.d.poll(r.now);
    CHECK(r.target.calls.empty() && !r.s.move(0) && r.s.move(20));
    CHECK(r.s.current().serial == serial && r.s.current().destination == 20 && r.s.current().editable == "texto");
    r.confirm();
    CHECK(r.target.calls.size() == 1 && r.target.calls[0].order.destination == 20 && !r.s.move(10));
    for (int i = 0; i < 3; ++i) CHECK(r.d.answer(r.reply(), r.now));
    // Levado para outro lugar, o ditado já inserido não está lá ainda.
    CHECK(r.s.reopen() && r.s.current().delivered && r.s.move(10) && !r.s.current().delivered && !r.s.withdraw());
}

int endings[4]{}, sends = 0;

// O teste guarda o próprio registro do que deve existir e confere tudo a cada passo.
void sequence(std::uint32_t start) {
    seed = start;
    std::mt19937 random(start);
    const auto pick = [&](unsigned n) { return static_cast<unsigned>(random() % n); };
    Rig r;
    std::map<Id, std::string> texts;
    std::optional<std::string> shelf;
    std::vector<Reply> past;
    struct Fate { std::string text; Id draft; Act act; bool verified = false, rechecked = false, stopped = false; Barrier hold = Barrier::none; };
    std::map<Id, Fate> fates;
    std::size_t looked = 0;
    Id running = 0, serial = 0;
    auto act = static_cast<Act>(pick(3));
    // Uma em cada três vezes, a pessoa não viu que ia enviar.
    auto hold = pick(3) ? Barrier::none : Barrier::unseen;
    r.s.deliver(act, {.hold = hold});

    const auto follow = [&] {
        // Pedido novo.
        if (r.s.order() && r.s.order()->number != running) {
            const auto& order = *r.s.order();
            CHECK(!running && order.number == fates.size() + 1 && texts.at(order.draft) == order.text && order.act == act && order.pledge.hold == hold);
            running = order.number;
            fates[running] = {.text = order.text, .draft = order.draft, .act = order.act, .hold = order.pledge.hold};
        }
        for (; looked < r.target.calls.size(); ++looked) {
            const auto& call = r.target.calls[looked];
            const auto& fate = fates.at(call.order.number);
            CHECK(call.order.text == fate.text && call.order.draft == fate.draft);
            CHECK(r.target.count(call.step, call.order.number) == 1);
            if (call.step == Step::send) CHECK(fate.act == Act::send && fate.verified && fate.rechecked && !fate.stopped && fate.hold == Barrier::none);
        }
        // Pedido encerrado. Só sai da tela o que pode ter sido escrito.
        if (running && !r.s.order()) {
            const auto& fate = fates.at(running);
            const bool written = r.target.count(Step::write, running);
            ++endings[static_cast<int>(r.d.last()->outcome)];
            sends += r.target.count(Step::send, running);
            CHECK(r.d.last()->order == running && (r.d.last()->outcome == Outcome::refused) == !written);
            CHECK(!(r.d.last()->outcome == Outcome::inserted || r.d.last()->outcome == Outcome::copied) || fate.verified);
            CHECK((r.d.last()->sent == Sent::no) == !r.target.count(Step::send, running));
            if (written) {
                shelf = fate.text;
                texts.erase(fate.draft);
            }
            running = 0;
        }
        // Nenhum texto perdido, trocado ou sobrando.
        for (const auto& [id, text] : texts) CHECK(r.s.drafts().contains(id) && r.s.drafts().at(id).editable == text);
        for (const auto& [id, d] : r.s.drafts()) CHECK(texts.contains(id) || d.editable.empty());
        CHECK(shelf ? r.s.closed() && r.s.closed()->draft.editable == *shelf : !r.s.closed());
    };

    texts[r.write("texto 0")] = "texto 0";
    for (int i = 0; i < 100; ++i) {
        const auto id = r.s.draft();
        const bool held = running && fates.at(running).draft == id;
        // Confirmar e responder saem mais vezes, para muitas entregas chegarem ao fim.
        switch (const auto choice = pick(24); choice < 12 ? choice : choice < 15 ? 4 : 9) {
        case 0:
            if (texts.size() < 4) {
                const Id destination = 10 + pick(2);
                auto text = "texto " + std::to_string(++serial);
                texts[r.write(text, destination)] = text;
            }
            break;
        case 1: {
            const auto text = "mudou " + std::to_string(++serial);
            r.s.edit(text);
            if (texts.contains(id) && !held) texts[id] = text;
            break;
        }
        case 2: if (!texts.empty()) CHECK(r.s.select(std::next(texts.begin(), pick(static_cast<unsigned>(texts.size())))->first)); break;
        case 3: r.s.focus_changed(pick(4) ? r.s.current().destination : pick(2) * 10); break;
        case 4: case 5: for (auto n = 1 + pick(3); n > 0; --n) CHECK(!r.s.confirm(r.now)); break;
        case 6: r.d.poll(r.now += pick(6) ? pick(100) : limit); break;
        case 7: case 8: case 9: {
            // Certa, com falha, com outro texto ou de antes.
            const auto step = r.d.step();
            if (!past.empty() && !pick(4)) {
                const auto reply = past[pick(static_cast<unsigned>(past.size()))];
                if (!step || reply.order != running || reply.step != *step) CHECK(!r.d.answer(reply, r.now));
                break;
            }
            if (!step) break;
            auto reply = r.reply(pick(10) ? Barrier::none : refusals[pick(6)]);
            if (!pick(10)) reply.found += "x";
            const bool well = reply.barrier == Barrier::none;
            auto& fate = fates.at(running);
            if (*step == Step::verify) fate.verified = well && reply.found == fate.text;
            if (*step == Step::recheck) fate.rechecked = well;
            past.push_back(reply);
            CHECK(r.d.answer(reply, r.now));
            break;
        }
        case 10:
            if (pick(3)) break;
            if (running && r.d.step() != Step::send) fates.at(running).stopped = true;
            if (pick(2)) r.d.cancel(r.now);
            else { r.d.suspend(r.now); r.s.halt(); }
            break;
        default:
            if (pick(3)) {
                act = static_cast<Act>(pick(3));
                hold = pick(3) ? Barrier::none : Barrier::unseen;
                r.s.deliver(act, {.hold = hold});
            } else if (shelf && texts.size() < 4) {
                const auto back = r.s.reopen();
                CHECK(back && r.s.current().delivered);
                texts[back] = *shelf;
                shelf.reset();
            }
        }
        follow();
    }
}

void many(int argc, char** argv) {
    if (argc == 3) return sequence(static_cast<std::uint32_t>(std::strtoul(argv[2], nullptr, 10)));
    for (std::uint32_t i = 0; i < 10'000; ++i) sequence(20261224 + i);
    seed = 0;
    std::printf("recusados %d, não conferidos %d, inseridos %d, copiados %d, envios %d\n", endings[0], endings[1], endings[2], endings[3], sends);
    for (const auto total : endings) CHECK(total > 500);
    CHECK(sends > 500);
}
} // namespace

int main(int argc, char** argv) {
    if (argc < 2) return 2;
    const std::string_view scenario = argv[1];
    if (scenario == "once") once();
    else if (scenario == "order") order();
    else if (scenario == "refused") refused();
    else if (scenario == "uncertain") uncertain();
    else if (scenario == "cancel") cancel();
    else if (scenario == "late") late();
    else if (scenario == "drafts") drafts();
    else if (scenario == "text") text();
    else if (scenario == "reopen") reopen();
    else if (scenario == "suspend") suspend();
    else if (scenario == "undo") undo();
    else if (scenario == "moved") moved();
    else if (scenario == "pledged") pledged();
    else if (scenario == "random") many(argc, argv);
    else return 2;
}
