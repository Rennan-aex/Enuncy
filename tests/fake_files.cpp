#include "whisper_engine.hpp"

#include <windows.h>

using namespace enuncy;
// Mesmo formato do conjunto real, com arquivos mínimos criados pelo teste. Os modelos têm só a letra x.
WhisperSetup enuncy::whisper_setup(const std::filesystem::path& folder, std::wstring_view model) {
    std::uintmax_t bytes = 0;
    wchar_t size[32]{};
    if (GetEnvironmentVariableW(L"ENUNCY_FAKE_BYTES", size, 32)) bytes = _wtoi64(size);
    char hash[80]{};
    GetEnvironmentVariableA("ENUNCY_FAKE_HASH", hash, 80);
    std::vector<EngineFile> libraries;
    for (const auto name : {L"cuda\\ggml-base.dll", L"cuda\\ggml.dll", L"cuda\\whisper.dll",
                            L"cuda\\ggml-cpu-haswell.dll", L"cuda\\ggml-cuda.dll"})
        libraries.push_back({name, bytes, hash});
    return {folder, {"1.9.6", std::move(libraries), {model == L"turbo" ? L"modelo.bin" : L"outro.bin", 32, "c62e4615bd39e222572f3a1bf7c2132ea1e65b17ec805047bd6b2842c593493f"},
        {L"vad.bin", 16, "9c5729595fb287cc2a2256280448bbe706c0a866f0372515c7483de2af4e6532"}}};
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
