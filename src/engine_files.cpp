#include "engine_files.hpp"

#include <shellapi.h>
#include <algorithm>

namespace enuncy {
bool intact(const std::filesystem::path& folder, const std::vector<EngineFile>& files) {
    return folder.is_absolute() && std::all_of(files.begin(), files.end(), [&](const EngineFile& file) {
        std::error_code error;
        const auto size = std::filesystem::file_size(folder / file.name, error);
        return !error && size == file.bytes;
    });
}

std::optional<std::vector<std::wstring>> engine_request() {
    int count = 0;
    const std::unique_ptr<LPWSTR, decltype(&LocalFree)> arguments(CommandLineToArgvW(GetCommandLineW(), &count), LocalFree);
    // Sem conseguir ler, vale como pedido incompleto, que indica motor ausente.
    if (!arguments) return std::vector<std::wstring>{};
    const auto values = arguments.get();
    if (count < 2 || std::wstring_view(values[1]) != engine_option) return {};
    return std::vector<std::wstring>(values + 2, values + count);
}

std::string utf8(const std::filesystem::path& path) {
    const auto text = path.u8string();
    return {text.begin(), text.end()};
}

EngineStatus Modules::open(const std::filesystem::path& folder, const std::vector<EngineFile>& libraries) {
    // Só a pasta do motor e a do sistema.
    if (!SetDefaultDllDirectories(LOAD_LIBRARY_SEARCH_SYSTEM32 | LOAD_LIBRARY_SEARCH_USER_DIRS)) return EngineStatus::failed;
    for (const auto& file : libraries) {
        const auto full = folder / file.name;
        // O motor também carrega bibliotecas por conta própria.
        if (!AddDllDirectory(full.parent_path().c_str())) return EngineStatus::failed;
        const auto module = LoadLibraryExW(full.c_str(), nullptr, LOAD_LIBRARY_SEARCH_DLL_LOAD_DIR | LOAD_LIBRARY_SEARCH_DEFAULT_DIRS);
        if (!module) {
            const auto error = GetLastError();
            return error == ERROR_NOT_ENOUGH_MEMORY || error == ERROR_COMMITMENT_LIMIT ? EngineStatus::memory : EngineStatus::missing;
        }
        modules_.push_back(module);
    }
    return EngineStatus::ready;
}
} // namespace enuncy
