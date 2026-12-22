#include "whisper_engine.hpp"

#include <windows.h>

using namespace enuncy;
// Mesmo formato do conjunto real, com arquivos mínimos criados pelo teste.
WhisperSetup enuncy::whisper_setup(const std::filesystem::path& folder, std::wstring_view model) {
    std::uintmax_t bytes = 0;
    wchar_t size[32]{};
    if (GetEnvironmentVariableW(L"ENUNCY_FAKE_BYTES", size, 32)) bytes = _wtoi64(size);
    std::vector<EngineFile> libraries;
    for (const auto name : {L"cuda\\ggml-base.dll", L"cuda\\ggml.dll", L"cuda\\whisper.dll",
                            L"cuda\\ggml-cpu-haswell.dll", L"cuda\\ggml-cuda.dll"})
        libraries.push_back({name, bytes});
    return {folder, {"1.9.6", std::move(libraries), {model == L"turbo" ? L"modelo.bin" : L"outro.bin", 32}, {L"vad.bin", 16}}};
}
WhisperSetup enuncy::whisper_setup() {
    wchar_t folder[1024]{}, model[64]{}, mode[64]{};
    GetEnvironmentVariableW(L"ENUNCY_ENGINE_DIR", folder, 1024);
    GetEnvironmentVariableW(L"ENUNCY_MODEL", model, 64);
    GetEnvironmentVariableW(L"ENUNCY_VAD", mode, 64);
    auto setup = whisper_setup(folder, *model ? model : L"turbo");
    setup.cut = std::wstring_view(mode) != L"whole";
    return setup;
}
