#pragma once
// Que site é este. Só o nome exato vale: na dúvida, nenhum.
#include <string>
#include <string_view>
#include <vector>

namespace enuncy {
struct Site {
    // Nome em minúsculas, com a porta quando o endereço traz uma. Vazio se não foi identificado.
    std::wstring name{};
    // Há uma página da internet ali, mas não dá para dizer com segurança qual é.
    bool vague = false;
    bool operator==(const Site&) const = default;
};
// Um nome que o próprio Enuncy escreveria.
bool is_site(std::wstring_view name);
// Os endereços dos documentos em volta do campo. Um quadro de outro site dentro da página deixa a resposta incerta.
Site site_of(const std::vector<std::wstring>& addresses);
// Programas em que cada site é um destino diferente. Neles, enviar só vale por site.
bool browses(std::wstring_view program);
} // namespace enuncy
