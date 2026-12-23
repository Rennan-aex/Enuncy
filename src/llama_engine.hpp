#pragma once
#include "engine_files.hpp"

namespace enuncy {
// O conjunto fixado. Outra build pode mudar as estruturas dos cabeçalhos.
struct LlamaSetup {
    std::filesystem::path folder;
    const char* version;
    std::vector<EngineFile> libraries;
    EngineFile model;
};
// Definida por quem monta o auxiliar.
LlamaSetup llama_setup(const std::filesystem::path& folder);
inline bool present(const LlamaSetup& setup) { return intact(setup.folder, setup.libraries) && intact(setup.folder, {setup.model}); }
} // namespace enuncy
