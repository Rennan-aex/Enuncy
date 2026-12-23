#include "llama_engine.hpp"

// llama.cpp b13519, CUDA 12.4 x64, e Qwen3-4B-Instruct-2507 Q4_K_M. Manter igual a scripts/check_engine.py.
enuncy::LlamaSetup enuncy::llama_setup(const std::filesystem::path& folder) {
    return {folder, "1.2.0-dev", {
        {L"cuda\\libomp.dll", 856064},
        {L"cuda\\ggml-base.dll", 889856},
        {L"cuda\\ggml.dll", 78848},
        {L"cuda\\llama.dll", 4687872},
        {L"cuda\\ggml-cpu-haswell.dll", 1553920},
        {L"cuda\\cudart64_12.dll", 553984},
        {L"cuda\\cublasLt64_12.dll", 473551360},
        {L"cuda\\cublas64_12.dll", 100033536},
        {L"cuda\\ggml-cuda.dll", 835443712}},
        {L"Qwen3-4B-Instruct-2507-Q4_K_M.gguf", 2497281120}};
}
