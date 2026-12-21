#pragma once

#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <shellapi.h>

namespace enuncy {
struct Shell {
    const wchar_t* instance = L"Local\\Enuncy.Host";
    decltype(&RegisterWindowMessageW) register_message = RegisterWindowMessageW;
    decltype(&Shell_NotifyIconW) notify = Shell_NotifyIconW;
    bool test_profile = false;
};

class Preferences;
int run_host(Shell shell = {}, Preferences* preferences = nullptr);
} // namespace enuncy
