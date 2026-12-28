#pragma once
#include <windows.h>

#include <cstdlib>
#include <filesystem>
#include <string>

// O destino pelo programa inteiro, com a janela de outro processo.
struct Outside {
    PROCESS_INFORMATION info{};
    HWND window{};
    explicit Outside(const std::filesystem::path& program = L"destination_tests.exe", const wchar_t* kind = L"fields") {
        wchar_t self[32768], station[128]{}, desk[128]{};
        GetModuleFileNameW(nullptr, self, 32768);
        auto line = L"\"" + (std::filesystem::path(self).parent_path() / program).wstring() + L"\" " + kind;
        SECURITY_ATTRIBUTES shared{sizeof(shared), nullptr, TRUE};
        HANDLE read{}, write{};
        CreatePipe(&read, &write, &shared, 0);
        SetHandleInformation(read, HANDLE_FLAG_INHERIT, 0);
        GetUserObjectInformationW(GetProcessWindowStation(), UOI_NAME, station, sizeof(station), nullptr);
        GetUserObjectInformationW(GetThreadDesktop(GetCurrentThreadId()), UOI_NAME, desk, sizeof(desk), nullptr);
        auto where = std::wstring(station) + L"\\" + desk;
        STARTUPINFOW start{sizeof(start)};
        start.lpDesktop = where.data();
        start.dwFlags = STARTF_USESTDHANDLES;
        start.hStdOutput = write;
        const bool ok = CreateProcessW(nullptr, line.data(), nullptr, nullptr, TRUE, CREATE_SUSPENDED, nullptr, nullptr, &start, &info);
        // Se o teste for encerrado no meio, este programa sai junto. Sozinho, ele seguraria a área de trabalho até o computador reiniciar.
        static const auto job = [] {
            const auto made = CreateJobObjectW(nullptr, nullptr);
            JOBOBJECT_EXTENDED_LIMIT_INFORMATION limits{};
            limits.BasicLimitInformation.LimitFlags = JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE;
            SetInformationJobObject(made, JobObjectExtendedLimitInformation, &limits, sizeof(limits));
            return made;
        }();
        if (ok) {
            AssignProcessToJobObject(job, info.hProcess);
            ResumeThread(info.hThread);
        }
        CloseHandle(write);
        char text[32]{};
        DWORD size = 0;
        if (ok && ReadFile(read, text, sizeof(text) - 1, &size, nullptr)) window = reinterpret_cast<HWND>(static_cast<ULONG_PTR>(std::strtoull(text, nullptr, 10)));
        CloseHandle(read);
    }
    ~Outside() { TerminateProcess(info.hProcess, 0); WaitForSingleObject(info.hProcess, 5000); CloseHandle(info.hThread); CloseHandle(info.hProcess); }
    // 101 é um campo, 102 é outro e 103 é o de senha.
    bool focus(int id) const { return SendMessageW(window, WM_APP + 1, id, 0) == 1; }
    std::wstring text(int id) const {
        std::wstring value(4096, L'\0');
        value.resize(static_cast<std::size_t>(SendMessageW(GetDlgItem(window, id), WM_GETTEXT, value.size(), reinterpret_cast<LPARAM>(value.data()))));
        return value;
    }
};
