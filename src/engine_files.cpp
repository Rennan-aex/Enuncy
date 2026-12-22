#include "whisper_engine.hpp"

#include <algorithm>

bool enuncy::present(const WhisperSetup& setup) {
    if (!setup.folder.is_absolute()) return false;
    const auto intact = [&](const EngineFile& file) {
        std::error_code error;
        const auto size = std::filesystem::file_size(setup.folder / file.name, error);
        return !error && size == file.bytes;
    };
    const auto& files = setup.files;
    return std::all_of(files.libraries.begin(), files.libraries.end(), intact) && intact(files.model) &&
        intact(files.detector);
}
