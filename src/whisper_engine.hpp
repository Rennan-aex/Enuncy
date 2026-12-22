#pragma once
#include "engine.hpp"

#include <filesystem>
#include <string_view>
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
// Definidas por quem monta o auxiliar. Pasta vazia indica motor ausente.
// Só a bancada usa a primeira, que lê o ambiente. A segunda ignora o ambiente e segue A6.
WhisperSetup whisper_setup();
WhisperSetup whisper_setup(const std::filesystem::path& folder, std::wstring_view model);
// Pasta absoluta com cada arquivo no tamanho esperado. Não abre nenhum deles.
bool present(const WhisperSetup& setup);
// Argumento que leva a pasta e o modelo do host ao auxiliar.
constexpr wchar_t engine_option[] = L"--engine";
} // namespace enuncy
