#include "shortcuts.hpp"

namespace enuncy {
namespace {
UINT virtual_key(const std::string& name) {
    if (name == "Esc") return VK_ESCAPE;
    if (name == "F8") return VK_F8;
    if (name == "F9") return VK_F9;
    if (name == "F10") return VK_F10;
    if (name == "F11") return VK_F11;
    if (name == "F12") return VK_F12;
    return 0;
}
}

void Shortcuts::release() {
    for (int i = 0; i < 4; ++i) {
        if (registered_[i]) keys_.release(window_, i + 1);
        registered_[i] = 0;
    }
    ++generation_;
}

void Shortcuts::disable() {
    release();
    enabled_ = active_ = conflict_ = false;
    stop_.request_stop();
    session_.cancel();
}

void Shortcuts::enable(HWND window, const Settings& settings) {
    disable();
    window_ = window;
    settings_ = settings;
    if (!settings.suspended) context(false);
}

void Shortcuts::context(bool active) {
    release();
    active_ = active;
    enabled_ = true;
    for (int i = 0; i < 4; ++i) {
        if ((i != 0) != active) continue;
        const auto vk = virtual_key(settings_.shortcuts[i]);
        if (!vk) continue;
        if (!keys_.bind(window_, i + 1, MOD_NOREPEAT, vk)) {
            disable();
            conflict_ = true;
            return;
        }
        registered_[i] = vk;
    }
}

std::optional<Action> Shortcuts::keyboard(WPARAM id, LPARAM key) const {
    if (id && id <= 4 && registered_[id - 1] && registered_[id - 1] == HIWORD(key))
        return static_cast<Action>(id - 1);
    return {};
}

std::optional<Action> Shortcuts::mouse(unsigned button, bool ctrl, bool other) const {
    if (!enabled_ || other) return {};
    const char* name = button == 1 ? (ctrl ? "Ctrl+Mouse4" : "Mouse4")
                                   : (ctrl ? "Ctrl+Mouse5" : "Mouse5");
    for (unsigned i = 0; i < 4; ++i)
        if ((i != 0) == active_ && settings_.shortcuts[i] == name)
            return static_cast<Action>(i);
    return {};
}

void Shortcuts::execute(Action action, Id focus, Id now) {
    if (!enabled_ || (action == Action::start) == active_) return;
    if (action == Action::start) {
        if (!focus) return;
        failed_ = false;
        session_ = Session(settings_.require_pause, review_);
        session_.focus_changed(focus);
        session_.start(now);
        session_.frame(true);
        context(true);
        return;
    }
    session_.focus_changed(focus);
    if (action == Action::cancel) {
        stop_.request_stop();
        session_.cancel();
        context(false);
        return;
    }
    if (focus != session_.current().destination) return;
    auto intent = std::optional<SimulatedIntent>{};
    if (action == Action::pause) {
        if (session_.current().phase == Phase::dictating) session_.pause(now);
        else {
            failed_ = false;
            session_.resume(now);
            session_.frame(true);
        }
    } else if (action == Action::confirm) {
        intent = session_.confirm(now);
    }
    if (external_) {
        if (busy() && running_ != session_.current().task) stop_.request_stop();
        submit();
    } else if (auto task = session_.current().task) {
        intent = session_.complete(*task, "teste ");
    }
    if (intent) confirmed();
}

void Shortcuts::confirmed() {
    ++confirmations_;
    context(false);
}

void Shortcuts::submit() {
    if (busy() || !session_.current().task) return;
    running_ = *session_.current().task;
    failed_ = false;
    stop_ = std::stop_source{};
    try {
        pending_ = std::async(std::launch::async, run_worker, running_,
            running_.engine == Engine::review ? segment_ : std::string{}, stop_.get_token(), 5000u);
    } catch (const std::system_error&) {
        failed_ = true;
        session_.complete(running_, std::nullopt);
    }
}

void Shortcuts::poll(Id focus) {
    if (!busy() || pending_.wait_for(std::chrono::seconds(0)) != std::future_status::ready) return;
    auto response = pending_.get();
    if (!stop_.stop_requested() && session_.current().task == running_) {
        session_.focus_changed(focus);
        failed_ = response.failure != Failure::none;
        if (failed_) session_.focus_changed(0);
        if (running_.engine == Engine::speech) segment_ = response.text;
        else if (failed_) response.text.clear();
        if (session_.complete(running_, response.text)) confirmed();
        if (failed_ && session_.current().task)
            session_.complete(*session_.current().task, std::nullopt);
    }
    submit();
}

const wchar_t* Shortcuts::status() const {
    if (conflict_) return L"Conflito de teclado — atalhos desativados";
    if (!enabled_) return L"Atalhos suspensos";
    if (!active_) return L"Repouso";
    if (failed_) return L"Falha no auxiliar — retome ou cancele";
    if (session_.current().task) return L"Processando";
    return session_.current().phase == Phase::dictating ? L"Ditando" : L"Pausa";
}
} // namespace enuncy
