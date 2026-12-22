#pragma once

#include "audio_queue.hpp"

#include <cstddef>

namespace enuncy {
enum class SampleEncoding { pcm16, float32 };

struct SourceFormat {
    SampleEncoding encoding;
    unsigned rate;
    unsigned channels;
};

struct AudioPacket {
    // Índice do primeiro quadro na fonte, contado por canal.
    std::uint64_t position;
    AudioTime first_sample;
    std::size_t frames;
    // Amostras intercaladas em little endian. Ignoradas quando silent.
    std::span<const std::byte> data;
    bool silent = false;
    // Sem efeito no primeiro pacote, que não tem antecessor.
    bool discontinuity = false;
};

// Entrada em quadros da fonte, saída em amostras de 16 kHz.
struct ConversionTotals {
    std::uint64_t received = 0, silent = 0, tail = 0, emitted = 0;
};

// Uso exclusivo da thread produtora, um objeto por geração da fila.
class AudioConverter {
public:
    // Quadros futuros da fonte necessários para cada amostra de saída.
    static constexpr std::size_t delay = 128;

    // Formato recusado encerra a geração com bad_format.
    AudioConverter(AudioQueue& queue, Generation id, SourceFormat format);
    // Em falha, entrega o áudio já aceito e encerra a geração com o motivo.
    [[nodiscard]] AudioResult push(const AudioPacket& packet);
    // Drena o filtro, entrega o quadro parcial e sela a fila.
    [[nodiscard]] AudioResult finish();
    // Falha da fonte. Entrega o áudio já aceito e encerra a geração com o motivo.
    [[nodiscard]] AudioResult abort(AudioStatus reason);
    [[nodiscard]] AudioResult status() const { return result_; }
    [[nodiscard]] const ConversionTotals& totals() const { return totals_; }

private:
    static constexpr std::size_t taps = 2 * delay;

    AudioStatus validate(const AudioPacket& packet) const;
    double sample(const std::byte* data) const;
    void feed(double value);
    void flush();
    void deliver();
    AudioResult fail(AudioStatus reason);

    AudioQueue& queue_;
    Generation id_;
    SourceFormat format_;
    std::size_t sample_bytes_ = 0;
    // Razão irredutível entre a taxa de saída e a da fonte.
    std::uint64_t up_ = 1, down_ = 1;
    std::vector<float> filter_;
    // Janela circular duplicada para leitura contígua.
    std::array<double, 2 * taps> history_{};
    std::size_t cursor_ = 0;
    std::uint64_t fed_ = 0, base_ = 0, phase_ = 0;
    Pcm frame_{};
    std::size_t filled_ = 0;
    std::uint64_t sequence_ = 0, expected_ = 0;
    AudioTime origin_{}, last_{};
    ConversionTotals totals_;
    AudioResult result_{AudioStatus::ok};
    bool finished_ = false;
};
} // namespace enuncy
