#pragma once
#include "engine.hpp"

#include <windows.h>
#include <cstdint>
#include <filesystem>
#include <string>
#include <string_view>
#include <vector>

namespace enuncy {
// Arquivo relativo à pasta do motor. O hash é conferido por FolderCheck, em uma pasta guardada nas preferências,
// ou antes da sessão por scripts/check_engine.py, em uma pasta pedida por argumento.
struct EngineFile {
    const wchar_t* name;
    std::uintmax_t bytes;
    std::string sha256{};
};
// Pasta absoluta com cada arquivo no tamanho esperado. Não abre nenhum deles.
bool intact(const std::filesystem::path& folder, const std::vector<EngineFile>& files);
// Argumento que leva a pasta do motor do host ao auxiliar.
constexpr wchar_t engine_option[] = L"--engine";
// O que o host pediu depois do argumento acima. Sem valor, não houve pedido.
std::optional<std::vector<std::wstring>> engine_request();

std::string utf8(const std::filesystem::path& path);
// Bibliotecas abertas em execução, só com os cabeçalhos do motor. Nem a pasta atual nem o PATH participam.
class Modules {
    std::vector<HMODULE> modules_;
public:
    EngineStatus open(const std::filesystem::path& folder, const std::vector<EngineFile>& libraries);
    template<class Function>
    bool find(Function& function, const char* name) const {
        for (const auto module : modules_)
            if (const auto address = GetProcAddress(module, name)) {
                function = reinterpret_cast<Function>(reinterpret_cast<void*>(address));
                return true;
            }
        return false;
    }
};
} // namespace enuncy
