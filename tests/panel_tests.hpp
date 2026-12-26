#pragma once
// Apoio comum da prova de F2, na área própria e na tela em uso.
#include "panel.hpp"

#include <algorithm>
#include <chrono>

namespace proof {
using Clock = std::chrono::steady_clock;
inline double ms(Clock::duration time) { return std::chrono::duration<double, std::milli>(time).count(); }
inline void pump() {
    for (MSG message{}; PeekMessageW(&message, nullptr, 0, 0, PM_REMOVE);) { TranslateMessage(&message); DispatchMessageW(&message); }
}
inline void rest(int time) { for (const auto end = GetTickCount64() + time; GetTickCount64() < end; Sleep(2)) pump(); }
inline void key(HWND window, WORD code, bool shift, bool control, bool alt) {
    BYTE state[256]{};
    state[VK_SHIFT] = shift ? 0x80 : 0;
    state[VK_CONTROL] = control ? 0x80 : 0;
    state[VK_MENU] = alt ? 0x80 : 0;
    SetKeyboardState(state);
    const auto scan = static_cast<LPARAM>(MapVirtualKeyW(code, MAPVK_VK_TO_VSC)) << 16;
    const bool system = (alt && !control) || code == VK_F10;
    PostMessageW(window, system ? WM_SYSKEYDOWN : WM_KEYDOWN, code, 1 | scan | (alt ? 1 << 29 : 0));
    pump();
    if (IsWindow(window)) PostMessageW(window, WM_KEYUP, code, 1 | scan | 0xC0000000);
    pump();
    ZeroMemory(state, sizeof(state));
    SetKeyboardState(state);
}
struct Summary { double median = 0, p95 = 0, worst = 0; };
inline Summary summary(std::vector<double> values) {
    if (values.empty()) return {};
    std::ranges::sort(values);
    const auto at = [&](double part) { return values[static_cast<std::size_t>(part * (values.size() - 1) + .5)]; };
    return {at(.5), at(.95), values.back()};
}
// O roteiro na tela em uso. Exige autorização e a pessoa avisada.
int live(const std::wstring& part, const std::wstring& folder);
} // namespace proof
