#include "shortcuts.hpp"
#include <string_view>

using namespace enuncy;
namespace {
UINT keys[5]{};
UINT conflict{};
BOOL WINAPI bind_key(HWND, int id, UINT mods, UINT vk) {
    if (mods != MOD_NOREPEAT || vk == conflict || keys[id]) return FALSE;
    keys[id] = vk;
    return TRUE;
}
BOOL WINAPI release_key(HWND, int id) {
    keys[id] = 0;
    return TRUE;
}
}

#define CHECK(expr) do { if (!(expr)) return __LINE__; } while (false)

int main(int argc, char** argv) {
    if (argc != 2) return 1;
    const std::string_view scenario = argv[1];
    Shortcuts input({bind_key, release_key}, [] { return Memory{4096, 2048}; });
    Settings s;
    Buttons buttons;
    Id focus = 42;
    auto down = [&](unsigned button, bool ctrl = false) {
        return buttons.event(button, true, [&] {
            auto action = input.mouse(button, ctrl, false);
            if (!action) return false;
            input.execute(*action, focus, 100);
            return true;
        });
    };
    auto up = [&](unsigned button) { return buttons.event(button, false, [] { return false; }); };
    auto status = [&](std::wstring_view expected) { return input.status() == expected; };
    input.enable(nullptr, s);
    CHECK(!down(1) && !down(1, true) && !up(1) && !down(2) && !up(2));
    CHECK(!input.mouse(1, true, true) && !keys[4]);
    if (scenario == "workers") {
        input.use_workers(true);
        auto drain = [&] {
            while (input.busy()) {
                input.poll(focus);
                Sleep(5);
            }
        };
        CHECK(down(1, true) && up(1) && down(2) && up(2) && input.busy());
        drain();
        CHECK(input.confirmations() == 1 && status(L"Repouso"));
        CHECK(down(1, true) && up(1) && down(2) && up(2));
        input.execute(Action::cancel, focus, 101);
        drain();
        CHECK(input.confirmations() == 1 && status(L"Repouso"));
        CHECK(down(1, true) && up(1) && down(2) && up(2));
        ++focus;
        drain();
        CHECK(input.confirmations() == 1 && status(L"Pausa"));
        input.disable();
        return 0;
    }
    if (scenario == "remap") {
        s.shortcuts = {"F8", "Ctrl+Mouse5", "F10", "F11"};
        input.enable(nullptr, s);
        CHECK(!down(1, true) && !up(1) && keys[1] == VK_F8);
        auto start = input.keyboard(1, MAKELPARAM(0, VK_F8));
        CHECK(start == Action::start);
        input.execute(*start, focus, 0);
        CHECK(!keys[1] && !input.keyboard(1, MAKELPARAM(0, VK_F8)));
        CHECK(down(2, true) && up(2) && status(L"Pausa"));
        CHECK(input.keyboard(3, MAKELPARAM(0, VK_F10)) == Action::confirm);
        input.disable();
        CHECK(!keys[3] && !keys[4]);
        return 0;
    }
    if (scenario == "conflict") {
        s.shortcuts[1] = "F9";
        conflict = VK_ESCAPE;
        input.enable(nullptr, s);
        CHECK(down(1, true) && up(1));
        CHECK(!keys[2] && !keys[4] && !down(1, true) && !up(1));
        CHECK(status(L"Conflito de teclado — atalhos desativados"));
        return 0;
    }
    CHECK(down(1, true) && down(1) && up(1) && status(L"Ditando") && keys[4] == VK_ESCAPE);
    if (scenario == "flow") {
        CHECK(down(1) && down(1) && up(1) && status(L"Pausa"));
        CHECK(down(1) && up(1) && status(L"Ditando"));
        CHECK(down(2) && down(2) && up(2) && !up(2));
        CHECK(input.confirmations() == 1 && status(L"Repouso") && !keys[4]);
        CHECK(!down(2) && !up(2));
    } else if (scenario == "focus") {
        focus = 43;
        CHECK(down(2) && up(2) && !input.confirmations());
        auto cancel = input.keyboard(4, MAKELPARAM(0, VK_ESCAPE));
        CHECK(cancel == Action::cancel);
        input.execute(*cancel, focus, 200);
        CHECK(!keys[4] && !down(1) && !up(1) && status(L"Repouso"));
    } else if (scenario == "suspend") {
        CHECK(down(1));
        auto token = input.generation();
        s.suspended = true;
        input.enable(nullptr, s);
        CHECK(token != input.generation() && up(1) && !keys[4]);
        CHECK(!down(1, true) && !up(1));
        s.suspended = false;
        s.require_pause = true;
        input.enable(nullptr, s);
        CHECK(down(1, true) && up(1) && down(2) && up(2) && !input.confirmations());
        CHECK(down(1) && up(1) && down(2) && up(2) && input.confirmations() == 1);
        input.disable();
        CHECK(!down(1, true) && !up(1) && !down(2) && !up(2));
    } else return 1;
    return 0;
}
