#include "scheduler.hpp"
#include <atomic>
#include <cstdio>
#include <semaphore>
#include <string_view>
#include <thread>

using namespace enuncy;
using namespace std::chrono_literals;
#define CHECK(expr) do { if (!(expr)) return __LINE__; } while (false)

namespace {
std::binary_semaphore entered{0}, release_review{0}, returned{0};
std::binary_semaphore speaking{0}, finish_speech{0};
bool hold_first{};
std::atomic<int> speech{}, reviews{};
std::atomic<bool> stopped{};

Response simulate(Task task, const std::string& input, std::stop_token token, unsigned, const Audio&) {
    if (task.engine == Engine::speech) {
        if (++speech == 1 && hold_first) {
            speaking.release();
            finish_speech.acquire();
        }
        return {Failure::none, std::to_string(task.draft)};
    }
    if (++reviews == 1) {
        entered.release();
        release_review.acquire();
        stopped = token.stop_requested();
        returned.release();
    }
    // Mesmo um resultado completo pode chegar tarde.
    return {Failure::none, input + "."};
}
}

int main(int argc, char** argv) {
    CHECK(argc == 2);
    const std::string_view mode = argv[1];
    hold_first = mode == "queue";
    Session s(false, true);
    Scheduler q(simulate);
    int intents = 0;
    std::string said;
    auto poll = [&] {
        auto done = q.poll(s);
        if (!done) return false;
        if (done->intent) {
            ++intents;
            said = done->intent->text;
        }
        std::printf("motor %d fila %lld ns execucao %lld ns\n", int(done->task.engine),
            std::chrono::duration_cast<std::chrono::nanoseconds>(done->queue).count(),
            std::chrono::duration_cast<std::chrono::nanoseconds>(done->execution).count());
        return true;
    };
    auto next = [&] { while (!poll()) std::this_thread::yield(); };
    auto drain = [&] { while (q.busy()) { poll(); std::this_thread::yield(); } };
    auto start = [&] {
        s.focus_changed(7);
        s.start(10);
        s.frame(true);
        q.sync(s);
    };
    start();
    s.pause(20);
    q.sync(s);
    if (mode == "queue") {
        speaking.acquire();
        for (Id id : {2, 3}) {
            CHECK(s.select(id));
            start();
            s.pause(30);
            q.sync(s);
            q.sync(s);
        }
        CHECK(s.select(2));
        s.cancel();
        q.sync(s);
        finish_speech.release();
        next();
        next();
        entered.acquire();
        CHECK(speech == 2 && reviews == 1 && s.current().original.empty());
        release_review.release();
        drain();
        CHECK(reviews == 2 && !stopped);
        CHECK(s.select(1) && s.current().suggestion == "1.");
        CHECK(s.select(3) && s.current().suggestion == "3.");
        return intents;
    }
    if (mode == "drafts") {
        CHECK(s.select(2));
        start();
        next(); // A revisão de 1 deve esperar o ditado de 2.
        CHECK(!reviews);
        s.pause(30);
        q.sync(s);
        next();
        CHECK(s.current().original == "2");
        entered.acquire();
        CHECK(s.select(3));
        start();
        s.pause(40);
        q.sync(s);
        next(); // A fala de 3 não depende da revisão válida de 1.
        CHECK(s.current().original == "3" && reviews == 1);
        CHECK(s.select(2));
        s.edit("manual");
        q.sync(s);
        release_review.release();
        drain();
        CHECK(!stopped && reviews == 2 && speech == 3);
        CHECK(s.current().editable == "manual" && s.current().suggestion.empty());
        CHECK(s.select(1) && s.current().suggestion == "1.");
        CHECK(s.select(3) && s.current().suggestion == "3.");
        return intents;
    }
    next();
    entered.acquire();
    auto old = *s.current().task;
    if (mode == "restart") {
        q.cancel_all();
        s = Session(false, true);
        start();
        s.pause(20);
        q.sync(s);
        next();
        CHECK(s.current().task == old);
        release_review.release();
        drain();
        CHECK(stopped && reviews == 2 && speech == 2 && !intents);
        CHECK(s.current().editable == "1" && s.current().suggestion == "1.");
        return 0;
    }
    if (mode == "before") {
        release_review.release();
        next();
        CHECK(s.current().suggestion == "1.");
    }
    if (mode == "edit" || mode == "cancel") {
        if (mode == "edit") s.edit("manual");
        else s.cancel();
        q.sync(s);
        release_review.release();
        drain();
        CHECK(stopped && !intents && s.current().suggestion.empty());
        CHECK(s.current().editable == (mode == "edit" ? "manual" : "1"));
        return 0;
    }
    s.resume(30);
    s.frame(true);
    q.sync(s);
    if (mode == "during") {
        release_review.release();
        returned.acquire();
        drain();
        CHECK(s.current().phase == Phase::dictating);
    }
    CHECK(s.current().suggestion.empty());
    CHECK(!s.confirm(40) && !s.confirm(41));
    q.sync(s);
    next();
    // A confirmação sai com a fala, sem esperar uma revisão nova nem a antiga.
    CHECK(intents == 1 && said == "11" && !s.current().task && !s.complete(old, "late"));
    if (mode == "after") {
        CHECK(reviews == 1);
        release_review.release();
    }
    drain();
    CHECK(stopped == (mode != "before"));
    CHECK(intents == 1 && speech == 2 && reviews == 1 && !s.confirm(42));
    return 0;
}
