#pragma once
#include <windows.h>

#include <atomic>
#include <thread>

// A trava que o Windows usa para carregar DLLs e iniciar threads, presa por outra thread enquanto existir.
class Loader {
public:
    Loader() : holder_([this] {
        const auto system = GetModuleHandleW(L"ntdll.dll");
        const auto lock = reinterpret_cast<LONG(NTAPI*)(ULONG, ULONG*, ULONG_PTR*)>(GetProcAddress(system, "LdrLockLoaderLock"));
        const auto unlock = reinterpret_cast<LONG(NTAPI*)(ULONG, ULONG_PTR)>(GetProcAddress(system, "LdrUnlockLoaderLock"));
        ULONG_PTR cookie = 0;
        held_ = lock && unlock && lock(0, nullptr, &cookie) >= 0;
        ready_ = true;
        while (!done_) Sleep(1);
        if (held_) unlock(0, cookie);
    }) { while (!ready_) Sleep(1); }
    ~Loader() { done_ = true; holder_.join(); }
    bool held() const { return held_; }

private:
    std::atomic<bool> held_ = false, ready_ = false, done_ = false;
    std::thread holder_;
};
