#include "session.hpp"

#include <utility>

namespace enuncy {
namespace {
bool blank(const std::string& text) {
    return text.find_first_not_of(" \t\r\n\f\v") == std::string::npos;
}

void revoke(Draft& draft) {
    if (draft.phase == Phase::pending) {
        draft.phase = draft.task->engine == Engine::speech ? Phase::paused : Phase::reviewing;
    }
}
} // namespace

bool Session::select(Id draft) {
    if (draft == active_) return true;
    if (current().phase == Phase::dictating) return false;
    drafts_.try_emplace(draft);
    revoke(active());
    active_ = draft;
    return true;
}

void Session::focus_changed(Id destination) {
    focus_ = destination;
    if (focus_ != current().destination) revoke(active());
}

void Session::invalidate(Phase next) {
    auto& d = active();
    ++d.version;
    d.task.reset();
    d.phase = next;
    d.suggestion.clear();
}

void Session::start(Id now_ms) {
    if (!focus_ || current().phase != Phase::idle) return;
    active().destination = focus_;
    invalidate(Phase::dictating);
    begin_ms_ = now_ms;
    voiced_ = false;
}

void Session::frame(bool voiced) {
    if (current().phase == Phase::dictating) voiced_ |= voiced;
}

void Session::pause(Id now_ms) {
    auto& d = active();
    if (d.phase != Phase::dictating || now_ms < begin_ms_) return;
    d.phase = Phase::paused;
    if (voiced_) {
        d.task = Task{next_task_++, active_, d.version, begin_ms_, now_ms, Engine::speech};
    }
}

void Session::resume(Id now_ms) {
    const auto& d = current();
    if (d.phase != Phase::editing && d.phase != Phase::reviewing &&
        !(d.phase == Phase::paused && !d.task)) return;
    invalidate(Phase::dictating);
    begin_ms_ = now_ms;
    voiced_ = false;
}

bool Session::retry(Id begin_ms, Id end_ms, bool whole) {
    if ((current().phase != Phase::editing && current().phase != Phase::paused) || current().task ||
        end_ms < begin_ms) return false;
    invalidate(Phase::paused);
    active().task = Task{next_task_++, active_, current().version, begin_ms, end_ms, Engine::speech, whole};
    return true;
}

void Session::edit(std::string text) {
    const auto phase = current().phase;
    if (phase == Phase::idle || phase == Phase::dictating) return;
    invalidate(Phase::editing);
    active().editable = std::move(text);
}

void Session::interrupt() {
    if (current().phase == Phase::dictating || current().task)
        invalidate(Phase::editing);
}

void Session::cancel() {
    if (current().phase != Phase::idle && current().phase != Phase::cancelled)
        invalidate(Phase::cancelled);
}

std::optional<SimulatedIntent> Session::finish() {
    auto& d = active();
    if (!focus_ || focus_ != d.destination || blank(d.editable)) return {};
    SimulatedIntent intent{active_, d.destination, d.version, d.editable};
    d = Draft{};
    d.version = intent.version;
    return intent;
}

std::optional<SimulatedIntent> Session::confirm(Id now_ms) {
    auto& d = active();
    if (!focus_ || focus_ != d.destination) return {};
    if (d.phase == Phase::dictating && !require_pause_) {
        pause(now_ms);
        if (!d.task) return {};
    }
    if (d.phase != Phase::paused && d.phase != Phase::editing && d.phase != Phase::reviewing)
        return {};
    if (!d.task) return finish();
    d.phase = Phase::pending;
    return {};
}

std::optional<SimulatedIntent> Session::complete(Task task, std::optional<std::string> result) {
    auto it = drafts_.find(task.draft);
    if (it == drafts_.end() || it->second.task != task) return {};
    auto& d = it->second;
    const bool pending = d.phase == Phase::pending && task.draft == active_;
    d.task.reset();
    d.phase = Phase::editing;
    if (!result || blank(*result)) return {};

    if (task.engine == Engine::speech) {
        d.original += *result;
        d.editable += *result;
        if (review_) {
            d.task = Task{next_task_++, task.draft, d.version, task.begin_ms, task.end_ms, Engine::review};
            d.phase = pending ? Phase::pending : Phase::reviewing;
            return {};
        }
    } else {
        // Só a edição explícita pode adotar uma sugestão.
        d.suggestion = std::move(*result);
    }
    return pending ? finish() : std::nullopt;
}
} // namespace enuncy
