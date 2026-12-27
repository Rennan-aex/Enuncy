#pragma once
#include <windows.h>

#include <string>

// Abre este mesmo teste em uma área de trabalho própria. Nada aparece na tela em uso, nem se ele for encerrado no meio.
inline int aside(const std::wstring& arguments) {
    const auto name = L"Enuncy.Teste." + std::to_wstring(GetCurrentProcessId());
    const auto desktop = CreateDesktopW(name.c_str(), nullptr, nullptr, 0, GENERIC_ALL, nullptr);
    if (!desktop) return 3;
    wchar_t path[32768]{}, station[128]{};
    GetModuleFileNameW(nullptr, path, 32768);
    GetUserObjectInformationW(GetProcessWindowStation(), UOI_NAME, station, sizeof(station), nullptr);
    auto line = L"\"" + std::wstring(path) + L"\" run " + arguments, where = std::wstring(station) + L"\\" + name;
    STARTUPINFOW start{sizeof(start)};
    start.lpDesktop = where.data();
    PROCESS_INFORMATION info{};
    const auto job = CreateJobObjectW(nullptr, nullptr);
    JOBOBJECT_EXTENDED_LIMIT_INFORMATION limits{};
    limits.BasicLimitInformation.LimitFlags = JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE;
    SetInformationJobObject(job, JobObjectExtendedLimitInformation, &limits, sizeof(limits));
    if (!CreateProcessW(nullptr, line.data(), nullptr, nullptr, TRUE, CREATE_SUSPENDED, nullptr, nullptr, &start, &info)) return 3;
    AssignProcessToJobObject(job, info.hProcess);
    ResumeThread(info.hThread);
    WaitForSingleObject(info.hProcess, INFINITE);
    DWORD code = 3;
    GetExitCodeProcess(info.hProcess, &code);
    CloseHandle(info.hThread);
    CloseHandle(info.hProcess);
    CloseHandle(job);
    CloseDesktop(desktop);
    return static_cast<int>(code);
}
