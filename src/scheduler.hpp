#pragma once
#include "worker.hpp"
#include <chrono>
#include <deque>
#include <future>

namespace enuncy {
// Apenas a thread do host modifica filas e sessão.
class Scheduler {
    using Clock = std::chrono::steady_clock;
    struct Request {
        Task task;
        std::string input;
        Clock::time_point queued = Clock::now();
    };
public:
    struct Completion {
        Task task;
        Response response;
        Clock::duration queue, execution;
        std::optional<SimulatedIntent> intent{};
    };
    explicit Scheduler(decltype(&run_worker) worker = run_worker) : worker_(worker) {}
    ~Scheduler() { cancel_all(); }
    void cancel_all();
    bool busy() const;
    // Chamar após cada comando, inclusive antes de trocar de rascunho.
    void sync(const Session& session);
    std::optional<Completion> poll(Session& session);

private:
    struct Lane {
        std::deque<Request> waiting;
        std::optional<Task> running;
        std::stop_source stop;
        std::future<Completion> result;
    };
    Lane speech_, review_;
    decltype(&run_worker) worker_;
    void launch(Lane& lane);
};
} // namespace enuncy
