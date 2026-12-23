#include "llama_engine.hpp"

using namespace enuncy;
// Mesmo formato do conjunto real, com arquivos mínimos criados pelo teste.
LlamaSetup enuncy::llama_setup(const std::filesystem::path& folder) {
    std::uintmax_t bytes = 0;
    wchar_t size[32]{};
    if (GetEnvironmentVariableW(L"ENUNCY_LLAMA_BYTES", size, 32)) bytes = _wtoi64(size);
    std::vector<EngineFile> libraries;
    for (const auto name : {L"cuda\\ggml-base.dll", L"cuda\\llama.dll", L"cuda\\ggml-cpu-haswell.dll", L"cuda\\ggml-cuda.dll"})
        libraries.push_back({name, bytes});
    return {folder, "1.2.0-dev", std::move(libraries), {L"revisor.gguf", 64}};
}
