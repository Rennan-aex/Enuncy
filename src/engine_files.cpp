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
    if (!SetDefaultDllDirectories(LOAD_LIBRARY_SEARCH_SYSTEM32)) return EngineStatus::failed;
    for (const auto& file : libraries) {
        const auto full = folder / file.name;
        // As do conjunto já estão abertas quando outra pede por elas, porque a lista segue essa ordem. O resto só vem do programa ou do
        // Windows: a pasta do motor não é procurada, e um arquivo a mais nela nunca é carregado.
        const auto module = LoadLibraryExW(full.c_str(), nullptr, LOAD_LIBRARY_SEARCH_APPLICATION_DIR | LOAD_LIBRARY_SEARCH_SYSTEM32);
        if (!module) {
            const auto error = GetLastError();
            return error == ERROR_NOT_ENOUGH_MEMORY || error == ERROR_COMMITMENT_LIMIT ? EngineStatus::memory : EngineStatus::missing;
        }
        modules_.push_back(module);
    }
    return EngineStatus::ready;
}
} // namespace enuncy
