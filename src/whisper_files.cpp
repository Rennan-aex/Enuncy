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

// whisper.cpp b5907, CUDA 12.4 x64. Manter igual a scripts/check_engine.py.
WhisperSetup enuncy::whisper_setup(const std::filesystem::path& folder, std::wstring_view model) {
    EngineFiles files{"1.9.6", {
        {L"cuda\\ggml-base.dll", 698880, "b54a7ed111effca72ed1b9b06b826a246441539f05c54077c2358d32201ac25c"},
        {L"cuda\\ggml.dll", 60416, "2f78d9b76139cec82e8b6e039e5e79167bd3f51382fd69032969b8b0d701fffe"},
        {L"cuda\\whisper.dll", 1313792, "c7d9775804955884e1a12bb2cdefb92d66150e5ddd15fee9d665737cc380c842"},
        {L"cuda\\ggml-cpu-haswell.dll", 984576, "8204e9a317921f307ae72bf66a7b1551fb67c9bcfa3e771f7fbfcffe97c6859c"},
        {L"cuda\\cudart64_12.dll", 553984, "d28e42265da7462162a54da6b7a99ea4fa2caf8139d862bb500db875d0b32dfc"},
        {L"cuda\\cublasLt64_12.dll", 473551360, "2a896460bef60ed57ef32b0875812f355a6984e671d638bb632f5e8c1d7a831f"},
        {L"cuda\\cublas64_12.dll", 100033536, "e40202fe4223c1cd2d2dce7beec59e1ed61c7801bd827309183be9b50e358f4c"},
        {L"cuda\\ggml-cuda.dll", 681573376, "8d3577a656c3cee098d59f607feb979f88b92512a7c07d58c928db40a92fcdff"}},
        {L"ggml-large-v3-turbo.bin", 1624555275, "1fc70f774d38eb169993ac391eea357ef47c88757ef72ee5943879b7e8e2bc69"},
        {L"vad.bin", 885098, "2aa269b785eeb53a82983a20501ddf7c1d9c48e33ab63a41391ac6c9f7fb6987"}};
    if (model == L"large") files.model = {L"ggml-large-v3-q8_0.bin", 1656538283, "24bc434f372355688ab9a623077a63e5361a1c41f4d8d648977e39f9b060f09e"};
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
