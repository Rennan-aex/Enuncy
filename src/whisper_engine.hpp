#pragma once
#include "engine_files.hpp"

namespace enuncy {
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
// Só confere os arquivos. Não abre nenhum deles.
inline bool present(const WhisperSetup& setup) {
    return intact(setup.folder, setup.files.libraries) && intact(setup.folder, {setup.files.model, setup.files.detector});
}
} // namespace enuncy
