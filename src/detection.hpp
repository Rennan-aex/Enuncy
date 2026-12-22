#pragma once

#include <cstddef>
#include <cstdint>
#include <functional>
#include <optional>
#include <span>
#include <vector>

namespace enuncy {
// Intervalo [begin, end) em amostras do trecho.
struct Interval {
    std::size_t begin, end;
    bool operator==(const Interval&) const = default;
};

// 300 ms a 16 kHz, 15 quadros.
constexpr std::size_t voice_margin = 4800;

// Devolve a voz em ordem, sem margem. Vazio indica silêncio. Ausência de valor indica falha.
using Detector = std::function<std::optional<std::vector<Interval>>(std::span<const std::int16_t>)>;
// Definida por quem monta o auxiliar. Usada por uma thread de cada vez.
Detector make_detector();

enum class Voice { present, absent, failed };
struct Detection {
    Voice voice;
    // Ordenados, sem sobreposição, com margem e dentro do trecho.
    std::vector<Interval> intervals{};
};

// Só consulta o áudio. Exceção ou intervalo inválido do detector conta como falha.
Detection detect(std::span<const std::int16_t> audio, const Detector& detector,
                 std::size_t margin = voice_margin);
} // namespace enuncy
