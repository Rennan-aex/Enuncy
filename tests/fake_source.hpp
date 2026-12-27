#pragma once
#include "capture.hpp"

#include <deque>
#include <thread>

#ifdef WORKER_TEST
// Com a fonte falsa, ninguém mede a saída do auxiliar. Em um computador lento, passar de 3 s seguraria a confirmação.
namespace enuncy { extern Id release_ms, goodbye_ms; }
inline const bool unhurried = (enuncy::release_ms = 15000, true);
#endif

// Dispositivo falso. Conta acessos e acusa qualquer uso fora da ordem.
struct FakeDevice {
    struct Packet {
        float level = 0.5f;
        bool warning = false;
        std::uint64_t skip = 0;
        bool timed = true;
    };

    std::atomic<int> attempts = 0, opens = 0, reads = 0, closes = 0, violations = 0;
    std::atomic<int> standard = 1, heard = 0;
    std::atomic<bool> hold_open = false, hold_close = false, flowing = false;
    std::atomic<enuncy::CaptureError> refusal = enuncy::CaptureError::none;
    std::atomic<enuncy::CaptureError> removal = enuncy::CaptureError::none;
    enuncy::SourceFormat format{enuncy::SampleEncoding::float32, 48000, 1};
    std::function<bool()> armed = [] { return true; };

    void feed(int count, Packet packet = {}) {
        std::lock_guard lock(mutex);
        packets.insert(packets.end(), count, packet);
    }
    bool drained() {
        std::lock_guard lock(mutex);
        return packets.empty();
    }
    bool closed() const { return opens == closes; }
    enuncy::SourceFactory factory();

    std::mutex mutex;
    std::deque<Packet> packets;
};

class FakeSource final : public enuncy::CaptureSource {
public:
    explicit FakeSource(FakeDevice& device) : device_(device) {}
    ~FakeSource() override { if (open_) ++device_.violations; }

    enuncy::CaptureError open(enuncy::SourceFormat& format) override {
        ++device_.attempts;
        if (!device_.armed() || !device_.closed()) ++device_.violations;
        while (device_.hold_open) std::this_thread::sleep_for(std::chrono::milliseconds(1));
        if (device_.refusal != enuncy::CaptureError::none) return device_.refusal;
        ++device_.opens;
        open_ = true;
        id_ = device_.standard;
        format = device_.format;
        next_ = std::chrono::steady_clock::now();
        return enuncy::CaptureError::none;
    }

    enuncy::SourceReading read() override {
        ++device_.reads;
        if (!open_) ++device_.violations;
        device_.heard = id_;
        FakeDevice::Packet packet;
        bool fed = false;
        {
            std::lock_guard lock(device_.mutex);
            if (!device_.packets.empty()) {
                packet = device_.packets.front();
                device_.packets.pop_front();
                fed = true;
            }
        }
        if (!fed) {
            if (device_.removal != enuncy::CaptureError::none) return {device_.removal};
            // Espera sem a trava, para não atrasar o teste que alimenta a fonte.
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
            if (!device_.flowing) return {};
        }
        samples_.fill(packet.level);
        position_ += packet.skip;
        enuncy::AudioPacket audio{position_, next_, samples_.size(), std::as_bytes(std::span{samples_})};
        audio.discontinuity = packet.warning;
        if (!packet.timed) audio.first_sample = {};
        position_ += samples_.size();
        next_ += std::chrono::milliseconds(10);
        return {enuncy::CaptureError::none, audio, packet.timed};
    }

    void close() override {
        if (!open_) ++device_.violations;
        while (device_.hold_close) std::this_thread::sleep_for(std::chrono::milliseconds(1));
        open_ = false;
        ++device_.closes;
    }

private:
    FakeDevice& device_;
    bool open_ = false;
    int id_ = 0;
    std::uint64_t position_ = 0;
    std::chrono::steady_clock::time_point next_;
    // 10 ms em 48 kHz.
    std::array<float, 480> samples_{};
};

inline enuncy::SourceFactory FakeDevice::factory() {
    return [this] { return std::make_unique<FakeSource>(*this); };
}
