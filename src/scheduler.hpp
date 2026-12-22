#pragma once
#include "worker.hpp"
#include <chrono>
#include <deque>
#include <future>
#include <functional>

namespace enuncy {
// Apenas a thread do host modifica filas e sessão.
class Scheduler {
    using Clock = std::chrono::steady_clock;
    struct Request {
        Task task;
        std::string input;
        Audio audio;
        Clock::time_point queued = Clock::now();
    };
public:
    struct Completion {
        Task task;
        Response response;
        Clock::duration queue, execution;
        // O bruto entrou no rascunho ou o trecho não tinha voz. O áudio já pode ser descartado.
        bool saved = false;
        std::optional<SimulatedIntent> intent{};
    };
    using Worker = std::function<decltype(run_worker)>;
    explicit Scheduler(Worker worker = run_worker) : worker_(std::move(worker)) {}
    ~Scheduler() { cancel_all(); }
    void cancel_all();
    bool busy() const;
    // Chamar após cada comando, inclusive antes de trocar de rascunho.
    // O áudio pertence à fala pendente do rascunho atual.
    void sync(const Session& session, const Audio& audio = {});
    std::optional<Completion> poll(Session& session, const Audio& audio = {});

private:
    struct Lane {
        std::deque<Request> waiting;
        std::optional<Task> running;
        std::stop_source stop;
        std::future<Completion> result;
    };
    Lane speech_, review_;
    Worker worker_;
    void launch(Lane& lane);
};
} // namespace enuncy
