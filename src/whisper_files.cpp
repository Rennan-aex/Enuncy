#include "whisper_engine.hpp"

#include <windows.h>

using namespace enuncy;
namespace {
std::wstring variable(const wchar_t* name) {
    wchar_t value[1024]{};
    const auto size = GetEnvironmentVariableW(name, value, 1024);
    return size < 1024 ? std::wstring(value, size) : std::wstring{};
}
} // namespace

// whisper.cpp b5907, CUDA 12.4 x64.
WhisperSetup enuncy::whisper_setup(const std::filesystem::path& folder, std::wstring_view model) {
    EngineFiles files{"1.9.6", {
        {L"cuda\\ggml-base.dll", 698880},
        {L"cuda\\ggml.dll", 60416},
        {L"cuda\\whisper.dll", 1313792},
        {L"cuda\\ggml-cpu-haswell.dll", 984576},
        {L"cuda\\cudart64_12.dll", 553984},
        {L"cuda\\cublasLt64_12.dll", 473551360},
        {L"cuda\\cublas64_12.dll", 100033536},
        {L"cuda\\ggml-cuda.dll", 681573376}},
        {L"ggml-large-v3-turbo.bin", 1624555275},
        {L"vad.bin", 885098}};
    if (model == L"large") files.model = {L"ggml-large-v3-q8_0.bin", 1656538283};
    // Um nome desconhecido não pode virar outro modelo em silêncio.
    const bool known = model == L"turbo" || model == L"large";
    return {known ? folder : std::filesystem::path{}, std::move(files)};
}

WhisperSetup enuncy::whisper_setup() {
    const auto model = variable(L"ENUNCY_MODEL");
    auto setup = whisper_setup(variable(L"ENUNCY_ENGINE_DIR"), model.empty() ? L"turbo" : model);
    setup.cut = variable(L"ENUNCY_VAD") != L"whole";
    return setup;
}
