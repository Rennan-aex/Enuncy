#pragma once
#include <windows.h>

#include <filesystem>
#include <string>
#include <vector>

namespace enuncy {
// O que o desinstalador pede ao programa: apagar os dados da pessoa. Ele roda como administrador, e a pasta é de quem está usando
// o computador, então quem apaga é um processo comum, na conta dela.
enum class Removal { done = 0, left = 1, unreachable = 3, open = 4 };

// Apaga da pasta só o que recognize conhece, sem seguir atalhos, e as pastas que ficarem vazias. Devolve o que continua lá.
std::vector<std::wstring> erase_data(const std::filesystem::path& directory);
// O mesmo, com nenhum Enuncy desta sessão aberto. instance é o nome que o programa segura enquanto está aberto.
Removal erase_own_data(const std::filesystem::path& directory, const wchar_t* instance);

// Este processo é de administrador.
bool elevated();
// Abre este mesmo programa como a pessoa que está usando a área de trabalho, espera e devolve o resultado dele.
Removal as_person(const std::wstring& argument);
} // namespace enuncy
