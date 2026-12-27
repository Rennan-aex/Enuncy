#include "llama_engine.hpp"

using namespace enuncy;
// Mesmo formato do conjunto real, com arquivos mínimos criados pelo teste.
LlamaSetup enuncy::llama_setup(const std::filesystem::path& folder) {
    std::uintmax_t bytes = 0;
    wchar_t size[32]{};
    if (GetEnvironmentVariableW(L"ENUNCY_LLAMA_BYTES", size, 32)) bytes = _wtoi64(size);
    char hash[80]{};
    GetEnvironmentVariableA("ENUNCY_LLAMA_HASH", hash, 80);
    std::vector<EngineFile> libraries;
    for (const auto name : {L"cuda\\ggml-base.dll", L"cuda\\llama.dll", L"cuda\\ggml-cpu-haswell.dll", L"cuda\\ggml-cuda.dll"})
        libraries.push_back({name, bytes, hash});
    return {folder, "1.2.0-dev", std::move(libraries), {L"revisor.gguf", 64, "7ce100971f64e7001e8fe5a51973ecdfe1ced42befe7ee8d5fd6219506b5393c"}};
}
