#pragma once
// A escala do segundo monitor, trocada de verdade nos roteiros na tela. Só com a pessoa avisada.
// O Windows não documenta como mudar a escala por código. Estes pedidos são os da tela Configurações.
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#include <algorithm>
#include <cstdio>
#include <cwchar>
#include <iterator>
#include <vector>

class SecondScreen {
    struct Get { DISPLAYCONFIG_DEVICE_INFO_HEADER header; INT32 least, current, most; };
    struct Set { DISPLAYCONFIG_DEVICE_INFO_HEADER header; INT32 relative; };
    static constexpr int steps[]{100, 125, 150, 175, 200, 225, 250, 300, 350, 400, 450, 500};
    MONITORINFOEXW info_{};
    Get now_{};
    int recommended() const { return -now_.least; }

public:
    // Falso sem um segundo monitor ou sem a consulta da escala.
    bool find() {
        info_.cbSize = sizeof(info_);
        HMONITOR monitor{};
        EnumDisplayMonitors(nullptr, nullptr, [](HMONITOR item, HDC, LPRECT, LPARAM out) -> BOOL {
            MONITORINFO info{sizeof(info), {}, {}, 0};
            GetMonitorInfoW(item, &info);
            if (!(info.dwFlags & MONITORINFOF_PRIMARY)) *reinterpret_cast<HMONITOR*>(out) = item;
            return TRUE;
        }, reinterpret_cast<LPARAM>(&monitor));
        UINT32 paths = 0, modes = 0;
        if (!monitor || !GetMonitorInfoW(monitor, &info_) || GetDisplayConfigBufferSizes(QDC_ONLY_ACTIVE_PATHS, &paths, &modes)) return false;
        std::vector<DISPLAYCONFIG_PATH_INFO> path(paths);
        std::vector<DISPLAYCONFIG_MODE_INFO> mode(modes);
        if (QueryDisplayConfig(QDC_ONLY_ACTIVE_PATHS, &paths, path.data(), &modes, mode.data(), nullptr)) return false;
        for (UINT32 i = 0; i < paths; ++i) {
            DISPLAYCONFIG_SOURCE_DEVICE_NAME name{};
            name.header = {DISPLAYCONFIG_DEVICE_INFO_GET_SOURCE_NAME, sizeof(name), path[i].sourceInfo.adapterId, path[i].sourceInfo.id};
            if (DisplayConfigGetDeviceInfo(&name.header) || std::wcscmp(name.viewGdiDeviceName, info_.szDevice)) continue;
            now_.header = {static_cast<DISPLAYCONFIG_DEVICE_INFO_TYPE>(-3), sizeof(now_), path[i].sourceInfo.adapterId, path[i].sourceInfo.id};
            return !DisplayConfigGetDeviceInfo(&now_.header);
        }
        return false;
    }
    RECT area() const { return info_.rcMonitor; }
    // Em porcentagem.
    int current() const { return steps[recommended() + now_.current]; }
    int largest() const { return steps[recommended() + now_.most]; }
    bool change(int percent) const {
        const auto index = static_cast<int>(std::find(std::begin(steps), std::end(steps), percent) - std::begin(steps));
        if (index - recommended() > now_.most) return false;
        Set request{now_.header, index - recommended()};
        request.header.type = static_cast<DISPLAYCONFIG_DEVICE_INFO_TYPE>(-4);
        request.header.size = sizeof(request);
        const auto code = DisplayConfigSetDeviceInfo(&request.header);
        if (code) std::printf("o Windows recusou a escala: erro %ld\n", code);
        return code == ERROR_SUCCESS;
    }
};
