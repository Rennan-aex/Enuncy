#pragma once
// Regras locais da A4, iguais a controle() de docs/benchmarks/triagem/seletiva.py. Sem modelo, rede ou sorteio.
#include "document.hpp"

#include <string_view>
#include <vector>

namespace enuncy {
// Mudanças em ordem, sem sobreposição, em posições do texto recebido. Vazio se nada tiver equivalência reconhecida.
// Só o espaço antes da vírgula vem sem destaque.
std::vector<Revision> local_rules(std::wstring_view text);
// As mudanças que cabem inteiras em part, com a frase em volta decidindo os bloqueios.
std::vector<Revision> local_rules(std::wstring_view text, Range part);
} // namespace enuncy
