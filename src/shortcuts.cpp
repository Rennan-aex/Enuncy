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

bool Shortcuts::maintain(Id now) {
    return resources_.maintain(now, settings_.idle_seconds,
        busy() || session_.current().phase == Phase::dictating);
}

void Shortcuts::suspend() {
    if (sleeping_ || !enabled_) return;
    sleeping_ = true;
    release();
    enabled_ = false;
    scheduler_.cancel_all();
    session_.interrupt();
    unload();
}

void Shortcuts::wake() {
    if (!sleeping_) return;
    sleeping_ = false;
    context(active_);
}

void Shortcuts::disable() {
    sleeping_ = false;
    unload();
    release();
    enabled_ = active_ = conflict_ = false;
    scheduler_.cancel_all();
    session_.cancel();
    maintain(GetTickCount64());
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
        failure_ = Failure::none;
        session_ = Session(settings_.require_pause, review_);
        session_.focus_changed(focus);
        session_.start(now);
        session_.frame(true);
        context(true);
        return;
    }
    session_.focus_changed(focus);
    if (action == Action::cancel) {
        session_.cancel();
        scheduler_.sync(session_);
        context(false);
        return;
    }
    if (focus != session_.current().destination) return;
    auto intent = std::optional<SimulatedIntent>{};
    if (action == Action::pause) {
        if (session_.current().phase == Phase::dictating) session_.pause(now);
        else {
            failure_ = Failure::none;
            session_.resume(now);
            session_.frame(true);
        }
    } else if (action == Action::confirm) {
        intent = session_.confirm(now);
    }
    if (external_) {
        scheduler_.sync(session_);
    } else if (auto task = session_.current().task) {
        intent = session_.complete(*task, "teste ");
    }
    if (intent) confirmed();
}

void Shortcuts::confirmed() {
    ++confirmations_;
    context(false);
}

void Shortcuts::poll(Id focus) {
    session_.focus_changed(focus);
    if (auto done = scheduler_.poll(session_)) {
        failure_ = done->response.failure;
        if (done->intent) confirmed();
    }
}

const wchar_t* Shortcuts::status() const {
    if (conflict_) return L"Conflito de teclado — atalhos desativados";
    if (!enabled_) return L"Atalhos suspensos";
    if (!active_) return L"Repouso";
    if (failure_ == Failure::resources) return L"Sem margem de memória — retome ou cancele";
    if (failure_ != Failure::none) return L"Falha no auxiliar — retome ou cancele";
    if (session_.current().task) return L"Processando";
    return session_.current().phase == Phase::dictating ? L"Ditando" : L"Pausa";
}
} // namespace enuncy
