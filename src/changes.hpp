#pragma once
// Segunda camada do filtro do revisor. Julga cada mudança da resposta sozinha e só aceita tipos reconhecidos, como em
// docs/plans/r0.md. O catálogo de review.hpp vem antes e vale onde as duas mexem.
#include "review.hpp"

#include <optional>
#include <string_view>
#include <vector>

namespace enuncy {
// O catálogo e a segunda camada juntos, em ordem e sem sobreposição. Sem valor quando a resposta inteira é inválida.
std::optional<std::vector<Revision>> accepted_changes(std::wstring_view text, std::wstring_view candidate);
} // namespace enuncy
