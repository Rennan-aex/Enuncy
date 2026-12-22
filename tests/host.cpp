#include "host.hpp"
#include <string>
#include <string_view>

namespace {
std::string_view scenario;
int additions, versions, removals;
bool present, invalid;
constexpr UINT restart = WM_APP + 50;

UINT WINAPI register_message(LPCWSTR) {
    return scenario == "registration" ? 0 : restart;
}

BOOL WINAPI notify(DWORD action, PNOTIFYICONDATAW icon) {
    if (IsWindowVisible(icon->hWnd)) invalid = true;
    switch (action) {
    case NIM_DELETE:
        if (present) ++removals;
        present = false;
        return TRUE;
    case NIM_ADD:
        if (present) invalid = true;
        ++additions;
        if (scenario == "unavailable") return FALSE;
        present = true;
        if (scenario == "early_exit") SendMessageW(icon->hWnd, WM_CLOSE, 0, 0);
        return TRUE;
    case NIM_SETVERSION:
        if (!present || icon->uVersion != NOTIFYICON_VERSION_4) invalid = true;
        ++versions;
        if (scenario == "power") {
            if (!SendMessageW(icon->hWnd, WM_POWERBROADCAST, PBT_APMSUSPEND, 0) ||
                !SendMessageW(icon->hWnd, WM_POWERBROADCAST, PBT_APMRESUMEAUTOMATIC, 0) ||
                !SendMessageW(icon->hWnd, WM_QUERYENDSESSION, 0, 0)) invalid = true;
            SendMessageW(icon->hWnd, WM_ENDSESSION, FALSE, 0);
            if (!present) invalid = true;
            PostMessageW(icon->hWnd, WM_ENDSESSION, TRUE, 0);
        } else if (scenario == "recreate" && versions == 1) {
            present = false; // Explorer lost the icon.
            PostMessageW(icon->hWnd, restart, 0, 0);
            PostMessageW(icon->hWnd, restart, 0, 0);
        } else {
            PostMessageW(icon->hWnd, WM_CLOSE, 0, 0);
        }
        return TRUE;
    default:
        invalid = true;
        return FALSE;
    }
}
} // namespace

int main(int argc, char** argv) {
    if (argc != 2) return 1;
    scenario = argv[1];
    auto name = L"Local\\Enuncy.Test." + std::to_wstring(GetCurrentProcessId());
    enuncy::Shell shell{name.c_str(), register_message, notify};
    HANDLE existing = nullptr;
    if (scenario == "duplicate") {
        existing = CreateMutexW(nullptr, FALSE, shell.instance);
        if (!existing) return 1;
    }
    const int result = enuncy::run_host(shell);
    if (existing) CloseHandle(existing);
    if (invalid || present || OpenMutexW(SYNCHRONIZE, FALSE, shell.instance)) return 1;
    if (scenario == "power") return result != 0 || additions != 1 || removals != 1;
    if (scenario == "duplicate") return result != 0 || additions != 0;
    if (scenario == "registration") return result != 1 || additions != 0;
    if (scenario == "unavailable") return result != 1 || additions != 1 || versions != 0;
    if (scenario == "early_exit") return result != 0 || removals != 1 || versions != 0;
    if (scenario == "recreate") return result != 0 || additions != 3 || versions != 3 || removals != 2;
    return 1;
}
