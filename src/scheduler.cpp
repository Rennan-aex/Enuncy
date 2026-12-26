#include "scheduler.hpp"
#include "changes.hpp"
#include <algorithm>

namespace enuncy {
void Scheduler::cancel_all() {
    for (auto lane : {&speech_, &review_}) {
        lane->waiting.clear();
        lane->stop.request_stop();
    }
}

bool Scheduler::busy() const {
    return speech_.running || review_.running || !speech_.waiting.empty() || !review_.waiting.empty();
}

bool Scheduler::speaking() const {
    return !speech_.waiting.empty() || (speech_.running && !speech_.stop.stop_requested());
}

void Scheduler::launch(Lane& lane) {
    if (lane.running || lane.waiting.empty()) return;
    auto request = std::move(lane.waiting.front());
    lane.waiting.pop_front();
    lane.running = request.task;
    lane.stop = std::stop_source{};
    try {
        lane.result = std::async(std::launch::async,
            [worker = worker_, request = std::move(request), stop = lane.stop.get_token()] {
                const auto start = Clock::now();
                const bool review = request.task.engine == Engine::review;
                const auto timeout = review ? review_timeout : speech_timeout(request.audio ? request.audio->size() : 0);
                auto response = worker(request.task, request.input, stop, timeout, request.audio);
                std::vector<Revision> changes;
                if (review && response.failure == Failure::none) {
                    if (auto accepted = accepted_changes(widen(request.input), widen(response.text))) changes = std::move(*accepted);
                    else response.failure = Failure::invalid;
                }
                return Completion{request.task, std::move(response), start - request.queued,
                                  Clock::now() - start, std::move(changes)};
            });
    } catch (const std::system_error&) {
        // poll converte a ausência de future em falha de partida.
    }
}

void Scheduler::sync(const Session& session, const Audio& audio) {
    for (auto lane : {&speech_, &review_}) {
        std::erase_if(lane->waiting, [&](const Request& r) {
            return !session.expects(r.task);
        });
        if (lane->running && !lane->stop.stop_requested() &&
            !session.expects(*lane->running))
            lane->stop.request_stop();
    }
    if (auto task = session.current().task; task && task->engine == Engine::speech) {
        if ((speech_.running != task || speech_.stop.stop_requested()) &&
            std::none_of(speech_.waiting.begin(), speech_.waiting.end(),
                         [&](const Request& r) { return r.task == task; }))
            speech_.waiting.push_back({*task, {}, audio});
    }
    launch(speech_);
    if (!speech_.running && session.current().phase != Phase::dictating) launch(review_);
}

std::optional<Scheduler::Completion> Scheduler::poll(Session& session, const Audio& audio) {
    sync(session, audio);
    for (auto lane : {&speech_, &review_}) {
        if (!lane->running) continue;
        auto& result = lane->result;
        if (result.valid() && result.wait_for(Clock::duration::zero()) != std::future_status::ready)
            continue;
        auto done = result.valid() ? result.get() :
            Completion{*lane->running, {Failure::launch}, {}, {}, {}};
        lane->running.reset();
        // IDs podem se repetir após substituir a sessão inteira.
        if (lane->stop.stop_requested()) {
            sync(session, audio);
            continue;
        }
        auto& response = done.response;
        const auto task = done.task;
        // Sem revisão, por qualquer motivo, o texto direto segue como está.
        const bool waived = task.engine == Engine::review && response.failure != Failure::none;
        if (waived) response.text.clear();
        else if (response.failure != Failure::none && session.expects(task)) session.hold(task.draft);
        done.saved = task.engine == Engine::speech && (response.silent || !response.text.empty()) &&
            session.expects(task);
        if (waived) session.waive(task);
        else done.intent = session.complete(task, response.text, done.changes);
        if (task.engine == Engine::speech) {
            // Pode haver outro trecho pendente. Só a revisão recém-criada entra na fila aqui.
            if (auto next = session.pending(task.draft); next && next->engine == Engine::review) {
                if (response.failure == Failure::none)
                    review_.waiting.push_back({*next, session.latest(task.draft), {}});
                else
                    session.waive(*next);
            }
        }
        sync(session);
        return done;
    }
    return {};
}
} // namespace enuncy
