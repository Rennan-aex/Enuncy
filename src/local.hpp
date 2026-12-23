#pragma once
#include "resources.hpp"

#include <filesystem>

namespace enuncy {
// Motor real do modo local explícito. Executável, arquivos, modelo e perfil saem juntos daqui.
// A pasta já deve ser absoluta. executable só muda nos testes.
SpeechSetup local_setup(const std::filesystem::path& folder, const wchar_t* executable = L"enuncy_whisper.exe");
// Acrescenta o revisor real, também opcional e só por pedido. A falta dele nunca impede o ditado.
void add_reviewer(SpeechSetup& setup, const std::filesystem::path& folder, const wchar_t* executable = L"enuncy_llama.exe");
} // namespace enuncy
