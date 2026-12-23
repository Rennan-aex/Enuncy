#pragma once
// Filtro da A4 v5.1, igual ao de docs/benchmarks/triagem/motor_v51.py. O revisor só propõe. Daqui sai apenas o que
// tem equivalência reconhecida, como mudanças pequenas sobre o texto original.
#include "document.hpp"

#include <optional>
#include <string_view>
#include <vector>

namespace enuncy {
// Mudanças em ordem, sem sobreposição, em posições de text. Vazio de mudanças se nada foi reconhecido.
// Sem valor quando a saída inteira é inválida, como uma resposta, um código ou um texto alheio.
std::optional<std::vector<Revision>> review_changes(std::wstring_view text, std::wstring_view candidate);
} // namespace enuncy
