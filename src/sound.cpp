#include "sound.hpp"

#include <mmsystem.h>

#include <algorithm>
#include <cmath>
#include <condition_variable>
#include <cstring>
#include <mutex>
#include <optional>
#include <system_error>
#include <thread>
#include <utility>

namespace enuncy {
namespace {
struct Tone { double pitch, at, length; };
struct Tune { double length; std::vector<Tone> tones; };
// Os sons aprovados em docs/ux/paineis.html.
const Tune& tune(Cue cue) {
    static const std::array<Tune, cue_count> tunes{{
        {.2, {{880, 0, .16}}},
        {.42, {{659.3, 0, .2}, {987.8, .12, .28}}},
        {.68, {{370, 0, .18}, {311.1, .15, .18}, {246.9, .3, .34}}},
    }};
    return tunes[static_cast<std::size_t>(cue)];
}
constexpr int silence = -1, leaving = -2;
}

double cue_length(Cue cue) { return tune(cue).length; }

std::vector<float> synthesize(Cue cue, int rate) {
    const auto& [length, tones] = tune(cue);
    std::vector<float> made(static_cast<std::size_t>(std::lround(length * rate)));
    for (const auto& tone : tones) {
        const bool low = tone.pitch < 400;
        const auto start = static_cast<std::size_t>(std::lround(tone.at * rate));
        for (auto j = start; j < made.size(); ++j) {
            const double t = static_cast<double>(j - start) / rate, body = std::min(1., t / .004) * std::exp(-t * 5.5 / tone.length);
            if (body < 1e-4 && t > .01) break;
            double value = 0;
            for (int k = 1; k < 7; ++k) value += std::sin(2 * 3.14159265358979 * tone.pitch * k * t) * std::exp(-t * k * (low ? 9 : 14)) / std::pow(k, low ? 1.1 : 1.7);
            made[j] += static_cast<float>(value * body * .1);
        }
    }
    // O fim sai sem estalo.
    const auto fading = static_cast<std::size_t>(std::lround(.012 * rate));
    for (std::size_t j = 0; j < fading && j < made.size(); ++j) made[made.size() - 1 - j] *= static_cast<float>(j) / fading;
    return made;
}

std::array<float, cue_bars> cue_shape(Cue cue) {
    const auto wave = synthesize(cue, 8000);
    std::array<float, cue_bars> bars{};
    for (std::size_t k = 0; k < bars.size(); ++k)
        for (auto j = k * wave.size() / bars.size(); j < (k + 1) * wave.size() / bars.size(); ++j) bars[k] = std::max(bars[k], std::abs(wave[j]));
    const float most = *std::max_element(bars.begin(), bars.end());
    for (auto& bar : bars) bar /= most;
    return bars;
}

std::vector<BYTE> cue_wave(Cue cue) {
    constexpr DWORD rate = 44100;
    const auto wave = synthesize(cue, rate);
    const auto bytes = static_cast<DWORD>(wave.size() * 2);
    std::vector<BYTE> file;
    const auto put = [&](const auto& value) { const auto* p = reinterpret_cast<const BYTE*>(&value); file.insert(file.end(), p, p + sizeof(value)); };
    const auto word = [&](const char* text) { file.insert(file.end(), text, text + 4); };
    word("RIFF"); put(DWORD{36 + bytes}); word("WAVE");
    word("fmt "); put(DWORD{16}); put(WORD{1}); put(WORD{1}); put(rate); put(DWORD{rate * 2}); put(WORD{2}); put(WORD{16});
    word("data"); put(bytes);
    for (const auto one : wave) put(static_cast<short>(std::lround(std::clamp(one, -1.f, 1.f) * 32767)));
    return file;
}

bool windows_sound(const BYTE* wave) {
    // SND_NODEFAULT: sem saída de som, o Windows não troca por outro aviso.
    return PlaySoundW(reinterpret_cast<LPCWSTR>(wave), nullptr, wave ? SND_MEMORY | SND_ASYNC | SND_NODEFAULT : 0) != FALSE;
}

std::optional<Cue> CueWatch::next(const CueMoment& now) {
    if (now.run != last_.run) {
        // Um aviso da fala anterior já não diz nada.
        awaited_ = true;
        after_.reset();
    }
    // Abrir um rascunho que já estava com problema não é um acontecimento.
    const bool here = now.draft == last_.draft || now.run != last_.run;
    if (here && now.trouble && now.trouble != last_.trouble) after_ = Cue::attention;
    if (now.ended && now.ended != last_.ended) after_ = now.fine ? Cue::delivered : Cue::attention;
    last_ = now;
    if (awaited_ && now.heard) {
        awaited_ = false;
        return Cue::ready;
    }
    // O som de um resultado nunca entra em uma gravação.
    return now.open ? std::nullopt : std::exchange(after_, std::nullopt);
}

struct CuePlayer::Desk {
    std::mutex lock;
    std::condition_variable ready;
    std::optional<int> next;
};

void CuePlayer::work(std::shared_ptr<Desk> desk, SoundOutput output) {
    // O Windows lê daqui enquanto toca, então nada muda até o programa sair.
    const std::array<std::vector<BYTE>, cue_count> waves{cue_wave(Cue::ready), cue_wave(Cue::delivered), cue_wave(Cue::attention)};
    for (;;) {
        int next = silence;
        {
            std::unique_lock guard(desk->lock);
            desk->ready.wait(guard, [&] { return desk->next.has_value(); });
            next = *std::exchange(desk->next, std::nullopt);
        }
        try {
            // Uma falha não vira aviso. O que importa também está escrito na janela.
            output(next >= 0 ? waves[static_cast<std::size_t>(next)].data() : nullptr);
        } catch (...) {}
        if (next == leaving) return;
    }
}

void CuePlayer::send(int request) {
    {
        std::lock_guard guard(desk_->lock);
        desk_->next = request;
    }
    desk_->ready.notify_all();
}

void CuePlayer::play(Cue cue) {
    if (!output_) return;
    if (!desk_) {
        auto desk = std::make_shared<Desk>();
        try { std::thread(work, desk, output_).detach(); }
        catch (const std::system_error&) { return; }
        desk_ = std::move(desk);
    }
    // Meio segundo de folga para o aparelho acordar.
    until_ = GetTickCount64() + static_cast<ULONGLONG>(cue_length(cue) * 1000) + 500;
    send(static_cast<int>(cue));
}
void CuePlayer::hush() {
    if (desk_ && GetTickCount64() < std::exchange(until_, 0)) send(silence);
}
CuePlayer::~CuePlayer() { if (desk_) send(leaving); }
} // namespace enuncy
