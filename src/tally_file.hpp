#pragma once
// Os números em statistics.json, um arquivo que a pessoa pode ler. Só números, datas e os nomes dos campos.
#include "tally.hpp"

#include <optional>
#include <string>
#include <string_view>

namespace enuncy {
struct Record {
    Figures figures;
    Given given;
    bool operator==(const Record&) const = default;
};
// Muitos anos de semanas cabem com folga.
constexpr std::uint64_t record_limit = 1024 * 1024;
// Vazio se não é um arquivo inteiro e válido desta versão. Um campo a mais já basta para recusar.
std::optional<Record> decode_record(std::string_view bytes);
std::string encode_record(const Record& record);
} // namespace enuncy
