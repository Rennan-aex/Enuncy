#pragma once
#include "engine.hpp"

#include <filesystem>
#include <vector>

namespace enuncy {
// Arquivo relativo à pasta do motor. Os hashes são conferidos antes da sessão, por scripts/check_engine.py.
struct EngineFile {
    const wchar_t* name;
    std::uintmax_t bytes;
};
// O conjunto fixado. Outra build pode mudar as estruturas dos cabeçalhos.
struct EngineFiles {
    const char* version;
    std::vector<EngineFile> libraries;
    EngineFile model, detector;
};
struct WhisperSetup {
    std::filesystem::path folder;
    EngineFiles files;
    Device device = Device::gpu;
    // VAD interno do motor, como em A6. Sem ele, o trecho segue inteiro após a detecção.
    bool cut = true;
};
// Definida por quem monta o auxiliar. Pasta vazia indica motor ausente.
WhisperSetup whisper_setup();
} // namespace enuncy
