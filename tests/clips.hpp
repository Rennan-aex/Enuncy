#pragma once
// Áudio de bancada em ritmo de fala, sem microfone.
#include "capture.hpp"

#include <cmath>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <numbers>
#include <thread>

namespace enuncy {
// Sobe de 16 para 48 kHz por seno cardinal com janela de Hann. O conversor do host desfaz.
inline std::vector<float> upsample(std::span<const std::int16_t> audio) {
    constexpr int reach = 32;
    std::vector<float> result(audio.size() * 3);
    for (std::size_t i = 0; i < result.size(); ++i) {
        const auto center = std::ptrdiff_t(i / 3);
        if (i % 3 == 0) { result[i] = audio[center] / 32768.f; continue; }
        double sum = 0;
        for (auto k = center - reach + 1; k <= center + reach; ++k) {
            if (k < 0 || k >= std::ssize(audio)) continue;
            const double x = std::numbers::pi * (double(i) / 3 - double(k));
            sum += audio[k] * std::sin(x) / x * (0.5 + 0.5 * std::cos(x / reach));
        }
        result[i] = float(sum / 32768);
    }
    return result;
}

// Áudio de 48 kHz entregue no ritmo da fala, em pacotes de 10 ms. speed adianta a entrega, sem mudar os instantes.
class Player final : public CaptureSource {
    const std::vector<float>* audio_;
    std::atomic<bool>& done_;
    std::chrono::steady_clock::time_point start_;
    std::size_t at_ = 0;
    const int speed_;
    static constexpr std::size_t packet = 480;
public:
    Player(const std::vector<float>& audio, std::atomic<bool>& done, int speed = 1)
        : audio_(&audio), done_(done), speed_(speed) {}
    CaptureError open(SourceFormat& format) override {
        format = {SampleEncoding::float32, 48000, 1};
        start_ = std::chrono::steady_clock::now();
        return CaptureError::none;
    }
    SourceReading read() override {
        const auto stamp = start_ + std::chrono::milliseconds(10 * (at_ / packet));
        const auto due = start_ + std::chrono::milliseconds(10 * (at_ / packet + 1)) / speed_;
        if (at_ >= audio_->size() || std::chrono::steady_clock::now() < due) {
            done_ = at_ >= audio_->size();
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
            return {};
        }
        const auto size = (std::min)(packet, audio_->size() - at_);
        const AudioPacket audio{at_, stamp, size,
                                std::as_bytes(std::span(*audio_).subspan(at_, size))};
        at_ += size;
        return {CaptureError::none, audio};
    }
    void close() override {}
};

inline std::string load_file(const std::filesystem::path& path) {
    std::ifstream file(path, std::ios::binary);
    return {std::istreambuf_iterator<char>(file), {}};
}

inline std::vector<std::int16_t> load_pcm(const std::filesystem::path& path) {
    const auto bytes = load_file(path);
    std::vector<std::int16_t> audio(bytes.size() / 2);
    std::memcpy(audio.data(), bytes.data(), audio.size() * 2);
    return audio;
}
} // namespace enuncy
