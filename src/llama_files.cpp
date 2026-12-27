#include "llama_engine.hpp"

// llama.cpp b13519, CUDA 12.4 x64, e Qwen3-4B-Instruct-2507 Q4_K_M. Manter igual a scripts/check_engine.py.
enuncy::LlamaSetup enuncy::llama_setup(const std::filesystem::path& folder) {
    return {folder, "1.2.0-dev", {
        {L"cuda\\libomp.dll", 856064, "1e4222f195d84e7355109d778e751dfe3c085e42c947f7fe3d7853181329dd40"},
        {L"cuda\\ggml-base.dll", 889856, "675276aeb266fc0768d94d559f29894e0a2a6862b846f6aac1c22f6055ad15ed"},
        {L"cuda\\ggml.dll", 78848, "741c356b22f30b262fdff8bcd27302f9434b8cd5954f5e6a8288c9bfc60b3358"},
        {L"cuda\\llama.dll", 4687872, "2e89ab62819efcbd75fc9523ac7ac513168576184694bc8ddf3d843f18471de2"},
        {L"cuda\\ggml-cpu-haswell.dll", 1553920, "cf756fdbb954519d47cb1a0ea98f5815e05663e83cab09780137355e3c80be8c"},
        {L"cuda\\cudart64_12.dll", 553984, "d28e42265da7462162a54da6b7a99ea4fa2caf8139d862bb500db875d0b32dfc"},
        {L"cuda\\cublasLt64_12.dll", 473551360, "2a896460bef60ed57ef32b0875812f355a6984e671d638bb632f5e8c1d7a831f"},
        {L"cuda\\cublas64_12.dll", 100033536, "e40202fe4223c1cd2d2dce7beec59e1ed61c7801bd827309183be9b50e358f4c"},
        {L"cuda\\ggml-cuda.dll", 835443712, "e59b978aea61defcd20d6f777eaf6e6adcf836a93df7a406357423e1b96056f1"}},
        {L"Qwen3-4B-Instruct-2507-Q4_K_M.gguf", 2497281120, "3605803b982cb64aead44f6c1b2ae36e3acdb41d8e46c8a94c6533bc4c67e597"}};
}
