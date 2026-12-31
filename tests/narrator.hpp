#pragma once
// Desliga o Narrador como uma pessoa desligaria. Encerrado à força, o Windows entende que ele caiu, e pode abri-lo de novo
// na próxima tela segura, como a do pedido de administrador.
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <tlhelp32.h>

#include <cstdio>

inline DWORD narrator() {
    PROCESSENTRY32W entry{sizeof(entry)};
    const auto all = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    DWORD found = 0;
    for (auto more = Process32FirstW(all, &entry); more && !found; more = Process32NextW(all, &entry)) if (!_wcsicmp(entry.szExeFile, L"Narrator.exe")) found = entry.th32ProcessID;
    CloseHandle(all);
    return found;
}
inline void leave_narrator() {
    const auto id = narrator();
    const auto process = id ? OpenProcess(SYNCHRONIZE, FALSE, id) : nullptr;
    if (!process) return;
    INPUT keys[6]{};
    constexpr WORD codes[]{VK_CONTROL, VK_LWIN, VK_RETURN, VK_RETURN, VK_LWIN, VK_CONTROL};
    for (int i = 0; i < 6; ++i) {
        keys[i].type = INPUT_KEYBOARD;
        keys[i].ki.wVk = codes[i];
        keys[i].ki.wScan = static_cast<WORD>(MapVirtualKeyW(codes[i], MAPVK_VK_TO_VSC));
        keys[i].ki.dwFlags = (i > 2 ? KEYEVENTF_KEYUP : 0) | (codes[i] == VK_LWIN ? KEYEVENTF_EXTENDEDKEY : 0);
    }
    SendInput(6, keys, sizeof(INPUT));
    if (WaitForSingleObject(process, 8000) != WAIT_OBJECT_0) std::printf("o Narrador continua aberto: desligue com Ctrl + Windows + Enter\n");
    CloseHandle(process);
}
