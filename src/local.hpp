#pragma once
#include "engine_check.hpp"
#include "resources.hpp"

#include <filesystem>

namespace enuncy {
// Motor real do modo local explícito. Executável, arquivos, modelo e perfil saem juntos daqui.
// A pasta já deve ser absoluta. executable só muda nos testes.
SpeechSetup local_setup(const std::filesystem::path& folder, const wchar_t* executable = L"enuncy_whisper.exe");
// Acrescenta o revisor real, também opcional e só por pedido. A falta dele nunca impede o ditado.
void add_reviewer(SpeechSetup& setup, const std::filesystem::path& folder, const wchar_t* executable = L"enuncy_llama.exe");
// Os mesmos conjuntos em uma pasta guardada, que só vale depois de conferida. A pasta pode estar vazia.
std::shared_ptr<FolderCheck> engine_check(const std::filesystem::path& folder, const std::string& seal, EnginePlace place = {});
std::shared_ptr<FolderCheck> reviewer_check(const std::filesystem::path& folder, const std::string& seal, EnginePlace place = {});
SpeechSetup local_setup(const std::shared_ptr<FolderCheck>& checked, const wchar_t* executable = L"enuncy_whisper.exe");
void add_reviewer(SpeechSetup& setup, const std::shared_ptr<FolderCheck>& checked, const wchar_t* executable = L"enuncy_llama.exe");
} // namespace enuncy
