#pragma once
// Leitura e troca de arquivos inteiros, para as preferências e para o que é cifrado.
// Tudo é local a quem inclui, porque só os testes de queda param entre os passos.
#include "settings.hpp"
#include <windows.h>
#include <optional>
#include <string>
#include <string_view>

namespace enuncy::disk {
namespace {
namespace fs = std::filesystem;

// Falso se o arquivo existe e não pôde ser lido. Ausente, bytes continua vazio.
[[maybe_unused]] bool read_file(const fs::path& path, std::optional<std::string>& bytes, DWORD limit = 4096) {
    auto file = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr,
                            OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file == INVALID_HANDLE_VALUE) {
        const auto error = GetLastError();
        return error == ERROR_FILE_NOT_FOUND || error == ERROR_PATH_NOT_FOUND;
    }
    LARGE_INTEGER length{};
    std::string buffer;
    DWORD size{};
    bool ok = GetFileSizeEx(file, &length) && length.QuadPart <= limit;
    if (ok) {
        // Um a mais, para perceber um arquivo que cresceu nesse meio tempo.
        buffer.resize(static_cast<std::size_t>(length.QuadPart) + 1);
        ok = ReadFile(file, buffer.data(), static_cast<DWORD>(buffer.size()), &size, nullptr) && size == length.QuadPart;
    }
    CloseHandle(file);
    buffer.resize(size);
    if (ok) bytes = std::move(buffer);
    return ok;
}

// Nome da cópia que só existe durante uma gravação. Tem o número do processo.
[[maybe_unused]] fs::path draft_of(fs::path path) {
    path += "." + std::to_string(GetCurrentProcessId()) + ".tmp";
    return path;
}

// Ponto em que uma queda precisa deixar tudo inteiro.
[[maybe_unused]] void pass([[maybe_unused]] const char* step) {
#ifdef SETTINGS_TEST
    if (passing) passing(step);
#endif
}

// Uma sobra com este nome é de um processo que já caiu, e dá lugar.
[[maybe_unused]] bool write_draft(const fs::path& path, std::string_view data) {
    HANDLE file = CreateFileW(path.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, 0, nullptr);
    if (file == INVALID_HANDLE_VALUE) return false;
    pass("opened");
    DWORD written{};
    const bool ok = WriteFile(file, data.data(), static_cast<DWORD>(data.size()), &written, nullptr)
                    && written == data.size() && FlushFileBuffers(file);
    return CloseHandle(file) && ok;
}

// Um antivírus ou um backup pode estar lendo o arquivo neste instante, e o Windows recusa a troca. A espera é curta.
[[maybe_unused]] bool swap_in(const fs::path& temp, const fs::path& path, DWORD flags, ULONGLONG patience_ms) {
    const auto end = GetTickCount64() + patience_ms;
    while (!MoveFileExW(temp.c_str(), path.c_str(), flags | MOVEFILE_WRITE_THROUGH)) {
        const auto error = GetLastError();
        if ((error != ERROR_ACCESS_DENIED && error != ERROR_SHARING_VIOLATION) || GetTickCount64() >= end) return false;
        Sleep(10);
    }
    return true;
}

// Troca o arquivo inteiro de uma vez, para uma queda não deixar metade. Pode rodar na thread da janela.
[[maybe_unused]] bool replace_file(const fs::path& path, std::string_view data) {
    std::error_code error;
    fs::create_directories(path.parent_path(), error);
    if (error) return false;
    const auto temp = draft_of(path);
    const bool written = write_draft(temp, data);
    pass("written");
    if (written && swap_in(temp, path, MOVEFILE_REPLACE_EXISTING, 100)) return true;
    DeleteFileW(temp.c_str());
    return false;
}
} // namespace
} // namespace enuncy::disk
