#pragma once
#include "scheduler.hpp"
#include "settings.hpp"
#include "host.hpp"

namespace enuncy {
enum class Action : unsigned { start, pause, confirm, cancel };

struct Keys {
    decltype(&RegisterHotKey) bind = RegisterHotKey;
    decltype(&UnregisterHotKey) release = UnregisterHotKey;
};

class Shortcuts {
public:
    explicit Shortcuts(Keys keys = {}) : keys_(keys) {}
    void use_workers(bool review) { external_ = true; review_ = review; }
    bool busy() const { return scheduler_.busy(); }
    void poll(Id focus);
    void enable(HWND window, const Settings& settings);
    void disable();
    std::optional<Action> mouse(unsigned button, bool ctrl, bool other) const;
    std::optional<Action> keyboard(WPARAM id, LPARAM key) const;
    void execute(Action action, Id focus, Id now);
    const wchar_t* status() const;
    unsigned confirmations() const { return confirmations_; }
    unsigned generation() const { return generation_; }

private:
    void context(bool active);
    void release();
    void confirmed();
    Scheduler scheduler_;
    bool external_ = false, review_ = false, failed_ = false;
    Keys keys_;
    HWND window_{};
    Settings settings_;
    Session session_{false};
    std::array<UINT, 4> registered_{};
    unsigned generation_ = 0, confirmations_ = 0;
    bool enabled_ = false, active_ = false, conflict_ = false;
};

// Cada botão conserva a decisão do primeiro down até o up, mesmo após mudar de contexto.
class Buttons {
public:
    template<class Queue>
    bool event(unsigned button, bool down, Queue queue) {
        auto& state = states_[button - 1];
        if (!down) {
            const bool consumed = state == State::consumed;
            state = State::up;
            return consumed;
        }
        if (state == State::up) state = queue() ? State::consumed : State::passed;
        return state == State::consumed;
    }
private:
    enum class State { up, passed, consumed };
    State states_[2]{};
};
} // namespace enuncy
