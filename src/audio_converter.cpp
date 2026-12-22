#include "audio_converter.hpp"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <numbers>
#include <numeric>

namespace enuncy {
using enum AudioStatus;

namespace {
// Corte do passa-baixas. Com 256 coeficientes e janela de Blackman, a transição
// termina perto de 8 kHz nas duas taxas aceitas.
constexpr double cutoff = 7450;
} // namespace

AudioConverter::AudioConverter(AudioQueue& queue, Generation id, SourceFormat format)
    : queue_(queue), id_(id), format_(format) {
    if (format.encoding == SampleEncoding::pcm16) sample_bytes_ = 2;
    if (format.encoding == SampleEncoding::float32) sample_bytes_ = 4;
    if (!sample_bytes_ || (format.rate != 44100 && format.rate != 48000)
        || (format.channels != 1 && format.channels != 2)) {
        fail(bad_format);
        return;
    }
    const auto divisor = std::gcd<std::size_t, std::size_t>(sample_rate, format.rate);
    up_ = sample_rate / divisor;
    down_ = format.rate / divisor;
    filter_.resize(up_ * taps);

    using std::numbers::pi;
    for (std::size_t phase = 0; phase < up_; ++phase) {
        std::array<double, taps> row;
        for (std::size_t i = 0; i < taps; ++i) {
            const double distance = static_cast<double>(phase) / up_ + (delay - 1.0) - i;
            const double x = 2 * pi * cutoff / format.rate * distance;
            const double w = pi * distance / delay;
            row[i] = (x == 0 ? 1 : std::sin(x) / x)
                * (0.42 + 0.5 * std::cos(w) + 0.08 * std::cos(2 * w));
        }
        // Ganho unitário por fase evita ondulação em sinais constantes.
        const double gain = std::accumulate(row.begin(), row.end(), 0.0);
        for (std::size_t i = 0; i < taps; ++i)
            filter_[phase * taps + i] = static_cast<float>(row[i] / gain);
    }
}

double AudioConverter::sample(const std::byte* data) const {
    if (format_.encoding == SampleEncoding::pcm16) {
        std::int16_t value;
        std::memcpy(&value, data, sizeof(value));
        return value / 32768.0;
    }
    float value;
    std::memcpy(&value, data, sizeof(value));
    return value;
}

AudioStatus AudioConverter::validate(const AudioPacket& packet) const {
    const auto frame_bytes = sample_bytes_ * format_.channels;
    if (!packet.frames) return bad_size;
    if (!packet.silent && (packet.data.size() % frame_bytes
                           || packet.data.size() / frame_bytes != packet.frames))
        return bad_size;
    if (totals_.received && (packet.discontinuity || packet.position != expected_
                             || packet.first_sample <= last_))
        return discontinuity;
    if (!packet.silent && format_.encoding == SampleEncoding::float32)
        for (std::size_t i = 0; i < packet.data.size(); i += sample_bytes_)
            if (!std::isfinite(sample(packet.data.data() + i))) return bad_format;
    return ok;
}

AudioResult AudioConverter::push(const AudioPacket& packet) {
    if (result_.status != ok) return result_;
    if (finished_) return {closed};
    if (const auto reason = validate(packet); reason != ok) return fail(reason);

    if (!totals_.received) origin_ = packet.first_sample;
    last_ = packet.first_sample;
    expected_ = packet.position + packet.frames;
    const auto* data = packet.data.data();
    for (std::size_t i = 0; i < packet.frames && result_.status == ok; ++i) {
        double mono = 0;
        if (!packet.silent)
            for (unsigned channel = 0; channel < format_.channels; ++channel, data += sample_bytes_)
                mono += sample(data) / format_.channels;
        ++totals_.received;
        totals_.silent += packet.silent;
        feed(mono);
    }
    return result_;
}

void AudioConverter::feed(double value) {
    history_[cursor_] = history_[cursor_ + taps] = value;
    cursor_ = (cursor_ + 1) % taps;
    // A saída n fica em n * down / up. Como up < down, há no máximo uma por entrada.
    if (++fed_ <= base_ + delay) return;

    const auto* coefficients = filter_.data() + phase_ * taps;
    const double sum = std::inner_product(coefficients, coefficients + taps,
                                          history_.data() + cursor_, 0.0);
    // Satura só depois da mistura e do filtro.
    frame_[filled_++] = static_cast<std::int16_t>(
        std::lround(std::clamp(sum * 32768, -32768.0, 32767.0)));
    phase_ += down_;
    base_ += phase_ / up_;
    phase_ %= up_;
    ++totals_.emitted;
    if (filled_ == frame_.size()) deliver();
}

void AudioConverter::deliver() {
    result_ = queue_.offer(id_, sequence_, origin_ + sequence_ * std::chrono::milliseconds(20),
                           std::span{frame_}.first(filled_));
    ++sequence_;
    filled_ = 0;
}

void AudioConverter::flush() {
    // Uma saída para cada instante de 16 kHz coberto pela entrada recebida.
    const auto target = (totals_.received * up_ + down_ - 1) / down_;
    while (result_.status == ok && totals_.emitted < target) {
        ++totals_.tail;
        feed(0);
    }
    if (result_.status == ok && filled_) deliver();
}

AudioResult AudioConverter::finish() {
    if (result_.status != ok) return result_;
    if (finished_) return {closed};
    finished_ = true;
    flush();
    if (result_.status == ok) result_ = queue_.seal(id_);
    return result_;
}

AudioResult AudioConverter::abort(AudioStatus reason) {
    if (result_.status != ok) return result_;
    if (finished_) return {closed};
    return fail(reason);
}

AudioResult AudioConverter::fail(AudioStatus reason) {
    flush();
    if (result_.status == ok) result_ = queue_.fail(id_, reason);
    return result_;
}
} // namespace enuncy
