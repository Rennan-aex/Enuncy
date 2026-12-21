#include "session.hpp"
#include "settings.hpp"

#include <cstdio>
#include <cstdlib>
#include <string_view>

namespace {
using namespace enuncy;

#define CHECK(condition) do { if (!(condition)) { \
    std::fprintf(stderr, "Falha na linha %d\n", __LINE__); std::exit(1); \
} } while (false)

struct Simulation {
    Session session;
    Id clock = 100;

    explicit Simulation(bool review = false, bool require_pause = false)
        : session(require_pause, review) {
        session.focus_changed(10);
    }

    void frames(bool speech = true) {
        for (bool voiced : {false, speech, false}) {
            clock += 20;
            session.frame(voiced);
        }
    }

    Task dictate(bool confirm = false) {
        session.start(clock);
        frames();
        if (confirm) CHECK(!session.confirm(clock));
        else session.pause(clock);
        return session.current().task.value();
    }
};

void flow() {
    Simulation sim(true);
    auto& s = sim.session;
    CHECK(s.current().phase == Phase::idle);
    const auto first = sim.dictate();
    CHECK(first.begin_ms == 100 && first.end_ms == 160 && s.current().phase == Phase::paused);
    CHECK(!s.complete(first, "um"));
    CHECK(s.current().phase == Phase::reviewing);
    CHECK(!s.complete(s.current().task.value(), "Um."));
    CHECK(s.current().suggestion == "Um." && s.current().editable == "um");
    s.edit("1");
    s.resume(sim.clock);
    CHECK(s.current().phase == Phase::dictating);
    sim.frames();
    CHECK(!s.confirm(sim.clock));
    const auto second = s.current().task.value();
    CHECK(!s.confirm(sim.clock) && s.current().phase == Phase::pending);
    CHECK(!s.complete(second, " dois"));
    CHECK(s.current().original == "um dois" && s.current().editable == "1 dois");
    auto review = s.current().task.value();
    CHECK(!s.confirm(sim.clock));
    sim.clock += 5000;
    auto intent = s.complete(review, "Dois.");
    CHECK(intent && intent->text == "1 dois" && intent->destination == 10);
    CHECK(!s.complete(review, "duplicada") && !s.confirm(sim.clock));
    CHECK(s.current().phase == Phase::idle);
}

void pause_required() {
    Settings settings;
    settings.require_pause = true;
    Simulation sim(false, settings.require_pause);
    auto& s = sim.session;
    s.start(sim.clock);
    sim.frames();
    CHECK(!s.confirm(sim.clock) && s.current().phase == Phase::dictating);
    s.pause(sim.clock);
    CHECK(!s.complete(s.current().task.value(), "um"));
    s.resume(sim.clock);
    sim.frames();
    CHECK(!s.confirm(sim.clock) && !s.current().task);
    s.pause(sim.clock);
    CHECK(!s.confirm(sim.clock));
    CHECK(s.complete(s.current().task.value(), " dois").value().text == "um dois");
    CHECK(!s.confirm(sim.clock));
}

void cancel() {
    Simulation sim(true);
    auto& s = sim.session;
    CHECK(!s.complete(sim.dictate(), "original"));
    auto review = s.current().task.value();
    CHECK(!s.confirm(sim.clock) && s.current().phase == Phase::pending);
    s.cancel();
    CHECK(!s.complete(review, "tarde") && !s.confirm(sim.clock));
    CHECK(s.current().phase == Phase::cancelled && s.current().editable == "original");
    s.edit("recuperado");
    CHECK(!s.complete(review, "repetida"));
    CHECK(s.confirm(sim.clock).value().text == "recuperado");
    auto speech = sim.dictate(true);
    s.cancel();
    CHECK(!s.complete(speech, "tarde") && s.current().editable.empty());
}

void failure() {
    Simulation sim(true);
    auto& s = sim.session;
    s.start(sim.clock);
    sim.frames(false);
    CHECK(!s.confirm(sim.clock) && !s.current().task && !s.confirm(sim.clock));
    s.resume(sim.clock);
    sim.frames();
    CHECK(!s.confirm(sim.clock));
    CHECK(!s.complete(s.current().task.value(), "bruto"));
    CHECK(!s.complete(s.current().task.value(), std::nullopt));
    CHECK(s.current().editable == "bruto" && s.current().phase == Phase::editing);
    s.resume(sim.clock);
    sim.frames();
    CHECK(!s.confirm(sim.clock));
    CHECK(!s.complete(s.current().task.value(), std::nullopt));
    CHECK(s.current().editable == "bruto" && s.current().original == "bruto");
    s.edit(" \t");
    CHECK(!s.confirm(sim.clock));
}

void focus() {
    for (Id other : {0, 20}) {
        Simulation sim;
        auto& s = sim.session;
        auto task = sim.dictate(true);
        s.focus_changed(other);
        s.focus_changed(10);
        CHECK(!s.complete(task, "preservado"));
        s.focus_changed(other);
        CHECK(!s.confirm(sim.clock) && s.current().editable == "preservado");
        s.focus_changed(10);
        CHECK(s.confirm(sim.clock).value().destination == 10);
    }
}

void drafts() {
    Simulation sim;
    auto& s = sim.session;
    auto a = sim.dictate(true);
    CHECK(s.select(2));
    s.focus_changed(20);
    auto b = sim.dictate(true);
    auto swapped = a;
    swapped.draft = b.draft;
    CHECK(!s.complete(swapped, "trocada"));
    CHECK(!s.complete(a, "primeiro") && !s.complete(a, "duplicada"));
    CHECK(s.current().editable.empty() && s.current().task == b);
    auto intent = s.complete(b, "segundo").value();
    CHECK(intent.draft == 2 && intent.destination == 20 && intent.text == "segundo");
    CHECK(s.select(1) && s.current().editable == "primeiro");
    CHECK(!s.confirm(sim.clock));
    s.focus_changed(10);
    CHECK(s.confirm(sim.clock).value().text == "primeiro");
}

void stale() {
    Simulation sim(true);
    auto& s = sim.session;
    auto task = sim.dictate();
    auto wrong = task;
    --wrong.version;
    CHECK(!s.complete(wrong, "antiga"));
    wrong = task;
    ++wrong.end_ms;
    CHECK(!s.complete(wrong, "intervalo"));
    wrong = task;
    wrong.engine = Engine::review;
    CHECK(!s.complete(wrong, "motor"));
    CHECK(s.current().task == task && s.current().original.empty());
    CHECK(!s.complete(task, "base"));
    auto review = s.current().task.value();
    s.resume(sim.clock);
    CHECK(!s.select(2) && !s.complete(review, "atrasada"));
    sim.frames();
    s.pause(sim.clock);
    CHECK(!s.complete(s.current().task.value(), " nova"));
    auto latest = s.current().task.value();
    CHECK(!s.confirm(sim.clock));
    s.edit("manual");
    CHECK(!s.complete(latest, "obsoleta") && !s.complete(review, "antiga"));
    CHECK(s.current().suggestion.empty() && s.current().original == "base nova");
    CHECK(s.current().editable == "manual" && s.current().phase == Phase::editing);
}
} // namespace

int main(int argc, char** argv) {
    if (argc != 2) return 2;
    const std::string_view scenario = argv[1];
    if (scenario == "flow") flow();
    else if (scenario == "pause") pause_required();
    else if (scenario == "cancel") cancel();
    else if (scenario == "failure") failure();
    else if (scenario == "focus") focus();
    else if (scenario == "drafts") drafts();
    else if (scenario == "stale") stale();
    else return 2;
}
