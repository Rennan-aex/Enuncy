#pragma once
// Um clique de verdade no meio de um controle dos painéis, depois de rolar até ele. Só nos roteiros da tela em uso.
#include "opened.hpp"

inline bool mouse_click(const wchar_t* name, bool (*stopped)(), CONTROLTYPEID type = 0) {
    for (int i = 0; i < 40 && !stopped(); ++i) {
        const auto control = panes::find(name, panes::window(), type);
        CHECK(control);
        RECT r{}, all{};
        CHECK(SUCCEEDED(control->element->get_CurrentBoundingRectangle(&r)) && GetWindowRect(panes::window(), &all));
        const POINT at{(r.left + r.right) / 2, (r.top + r.bottom) / 2};
        const bool above = r.top < all.top + 60 || IsRectEmpty(&r), below = r.bottom > all.bottom - 12;
        if (!above && !below) {
            CHECK(GetAncestor(WindowFromPoint(at), GA_ROOT) == panes::window());
            SetCursorPos(at.x, at.y);
            Sleep(60);
            for (const DWORD flag : {MOUSEEVENTF_LEFTDOWN, MOUSEEVENTF_LEFTUP}) {
                INPUT one{};
                one.type = INPUT_MOUSE;
                one.mi.dwFlags = flag;
                CHECK(SendInput(1, &one, sizeof(one)) == 1);
                Sleep(40);
            }
            return true;
        }
        SetCursorPos((all.left * 2 + all.right) / 3 + 60, (all.top + all.bottom) / 2);
        INPUT wheel{};
        wheel.type = INPUT_MOUSE;
        wheel.mi.dwFlags = MOUSEEVENTF_WHEEL;
        wheel.mi.mouseData = static_cast<DWORD>(below ? -WHEEL_DELTA : WHEEL_DELTA);
        SendInput(1, &wheel, sizeof(wheel));
        Sleep(180);
    }
    return false;
}
