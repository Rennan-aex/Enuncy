#pragma once

#include <array>
#include <chrono>
#include <cstdint>
#include <mutex>
#include <optional>
#include <span>
#include <vector>

namespace enuncy {
using AudioTime = std::chrono::steady_clock::time_point;
using Generation = std::uint64_t;
constexpr std::size_t sample_rate = 16000;
using Pcm = std::array<std::int16_t, sample_rate / 50>;
static_assert(sizeof(Pcm) == 640);
// Dez minutos por trecho, 30.000 quadros completos.
constexpr std::size_t segment_limit = 30000 * Pcm{}.size();

struct AudioFrame {
    Generation generation;
    std::uint64_t sequence;
    AudioTime first_sample;
    std::size_t valid;
    Pcm samples;
};

enum class AudioStatus {
    ok, empty, end, closed, stale, full, bad_sequence, bad_time, bad_size,
    bad_format, discontinuity, source_failed
};

struct AudioResult {
    AudioStatus status;
    // Primeiro índice recusado, preservado até cancelar ou reabrir.
    std::optional<std::uint64_t> refused = {};
};

class AudioQueue {
public:
    explicit AudioQueue(std::size_t capacity = 3000);
    // Só reabre após drenagem ou cancelamento.
    [[nodiscard]] std::optional<Generation> open();
    [[nodiscard]] AudioResult offer(Generation id, std::uint64_t sequence,
                                    AudioTime first_sample, std::span<const std::int16_t> samples);
    [[nodiscard]] AudioResult seal(Generation id);
    // Encerra por falha da fonte. O prefixo aceito continua disponível.
    [[nodiscard]] AudioResult fail(Generation id, AudioStatus reason);
    // Copia um quadro para processamento fora da trava. Repetir até vazio, fim ou erro.
    [[nodiscard]] AudioResult take(Generation id, AudioFrame& output);
    [[nodiscard]] AudioResult cancel(Generation id);

private:
    std::mutex mutex_;
    std::vector<AudioFrame> ring_;
    std::size_t head_ = 0, count_ = 0;
    Generation generation_ = 0;
    std::uint64_t next_ = 0;
    AudioTime last_{};
    bool active_ = false, sealed_ = false, drained_ = false, partial_ = false;
    AudioResult result_{AudioStatus::ok};
};
} // namespace enuncy
