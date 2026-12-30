#include "removal.hpp"
#include "settings.hpp"

#include <userenv.h>

namespace enuncy {
namespace fs = std::filesystem;
namespace {
struct Handle {
    HANDLE value{};
    ~Handle() { if (value) CloseHandle(value); }
};

// Um atalho para outro lugar, de arquivo ou de pasta.
bool points_away(const fs::path& path) {
    const auto found = GetFileAttributesW(path.c_str());
    return found != INVALID_FILE_ATTRIBUTES && (found & FILE_ATTRIBUTE_REPARSE_POINT);
}

// Um antivírus ou um backup pode segurar o arquivo por um instante.
bool gone(const fs::path& path) {
    const auto end = GetTickCount64() + 1000;
    for (;;) {
        if (DeleteFileW(path.c_str())) {
            if (GetFileAttributesW(path.c_str()) == INVALID_FILE_ATTRIBUTES) return true;
        } else if (const auto error = GetLastError(); error == ERROR_FILE_NOT_FOUND || error == ERROR_PATH_NOT_FOUND) return true;
        if (GetTickCount64() >= end) return false;
        Sleep(20);
    }
}
} // namespace

std::vector<std::wstring> erase_data(const fs::path& directory) {
    std::vector<std::wstring> left;
    if (directory.empty() || !directory.is_absolute()) return left;
    // A pasta inteira levaria a outro lugar. O que está lá não é desta pasta.
    if (points_away(directory)) return {directory.filename().wstring()};
    std::vector<std::wstring> known;
    for (const auto& folder : {std::wstring{}, std::wstring(L"historico\\")}) {
        if (!folder.empty() && points_away(directory / L"historico")) {
            left.push_back(L"historico");
            continue;
        }
        WIN32_FIND_DATAW data{};
        const auto search = FindFirstFileW((directory / folder / L"*").c_str(), &data);
        if (search == INVALID_HANDLE_VALUE) continue;
        do {
            const auto name = folder + data.cFileName;
            if (data.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY || !recognize(name)) continue;
            if (data.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT) left.push_back(name);
            else known.push_back(name);
        } while (FindNextFileW(search, &data));
        FindClose(search);
    }
    for (const auto& name : known) if (!gone(directory / name)) left.push_back(name);
    // Só saem vazias. O que a pessoa pôs lá fica.
    if (!points_away(directory / L"historico")) RemoveDirectoryW((directory / L"historico").c_str());
    RemoveDirectoryW(directory.c_str());
    return left;
}

Removal erase_own_data(const fs::path& directory, const wchar_t* instance) {
    // O que acabou de fechar ainda pode estar saindo. Outra cópia aberta usa os mesmos dados.
    for (const auto end = GetTickCount64() + 5000;;) {
        const Handle open{OpenMutexW(SYNCHRONIZE, FALSE, instance)};
        if (!open.value) break;
        if (GetTickCount64() >= end) return Removal::open;
        Sleep(50);
    }
    return erase_data(directory).empty() ? Removal::done : Removal::left;
}

bool elevated() {
    Handle token;
    TOKEN_ELEVATION now{};
    DWORD size = 0;
    // Na dúvida, sim: aí quem apaga é o processo da pessoa.
    return !OpenProcessToken(GetCurrentProcess(), TOKEN_QUERY, &token.value) ||
        !GetTokenInformation(token.value, TokenElevation, &now, sizeof(now), &size) || now.TokenIsElevated;
}

Removal as_person(const std::wstring& argument) {
    DWORD id = 0;
    if (const auto shell = GetShellWindow()) GetWindowThreadProcessId(shell, &id);
    Handle process{id ? OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, id) : nullptr}, token, own;
    if (!process.value || !OpenProcessToken(process.value, TOKEN_DUPLICATE, &token.value) ||
        !DuplicateTokenEx(token.value, TOKEN_QUERY | TOKEN_ASSIGN_PRIMARY | TOKEN_DUPLICATE | TOKEN_ADJUST_DEFAULT | TOKEN_ADJUST_SESSIONID,
            nullptr, SecurityImpersonation, TokenPrimary, &own.value)) return Removal::unreachable;
    wchar_t self[32768]{}, system[MAX_PATH]{};
    const auto length = GetModuleFileNameW(nullptr, self, 32768);
    if (!length || length == 32768 || !GetSystemDirectoryW(system, MAX_PATH)) return Removal::unreachable;
    void* environment = nullptr;
    if (!CreateEnvironmentBlock(&environment, own.value, FALSE)) return Removal::unreachable;
    auto line = L"\"" + std::wstring(self) + L"\" " + argument;
    STARTUPINFOW start{sizeof(start)};
    PROCESS_INFORMATION info{};
    const bool made = CreateProcessWithTokenW(own.value, 0, self, line.data(), CREATE_UNICODE_ENVIRONMENT, environment, system, &start, &info);
    DestroyEnvironmentBlock(environment);
    if (!made) return Removal::unreachable;
    const Handle child{info.hProcess}, thread{info.hThread};
    DWORD code = 0;
    if (WaitForSingleObject(child.value, 60000) != WAIT_OBJECT_0 || !GetExitCodeProcess(child.value, &code)) return Removal::unreachable;
    return code == 0 || code == 1 || code == 4 ? static_cast<Removal>(code) : Removal::unreachable;
}
} // namespace enuncy
