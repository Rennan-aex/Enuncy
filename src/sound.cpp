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
// mute abafa a corda, como a mão sobre ela.
struct Tone { double pitch, at, length, volume = 1, mute = 1; };
// gain iguala o volume que se ouve. Sem ele, os graves e os muito curtos somem ao lado dos outros.
struct Tune { CueGroup group; int weight; double length, gain; std::vector<Tone> tones; };
// Os sons aprovados em docs/ux/paineis.html e docs/ux/movimento.html, na ordem de Cue.
const Tune& tune(Cue cue) {
    static const std::array<Tune, cue_count> tunes{{
        {CueGroup::dictation, 8, .26, .91, {{987.8, 0, .08, .8}, {830.6, .055, .08, .8}, {1318.5, .11, .15, .95}}},
        {CueGroup::dictation, 2, .26, 1.78, {{440, 0, .12, 1, 2.2}, {293.7, .07, .13, 1, 3}}},
        {CueGroup::dictation, 3, .46, 1.51, {{1318.5, 0, .16, .5}, {1046.5, .14, .3, .5}}},
        {CueGroup::dictation, 6, .42, .79, {{659.3, 0, .2}, {987.8, .12, .28}}},
        {CueGroup::dictation, 6, .42, .86, {{987.8, 0, .2}, {659.3, .12, .28}}},
        {CueGroup::window, 1, .32, 1.4, {{440, 0, .12, .6}, {587.3, .05, .26, .75}}},
        {CueGroup::window, 1, .32, 1.57, {{587.3, 0, .12, .6}, {440, .05, .26, .75}}},
        {CueGroup::window, 1, .2, 1.84, {{784, 0, .08, .8, 2.4}, {523.3, .075, .1, .9, 2.4}}},
        {CueGroup::window, 1, .2, 1.78, {{523.3, 0, .08, .9, 2.4}, {784, .075, .1, .8, 2.4}}},
        {CueGroup::warnings, 7, .68, 1.23, {{370, 0, .18}, {311.1, .15, .18}, {246.9, .3, .34}}},
        {CueGroup::panels, 0, .12, 3.89, {{523.3, 0, .09, .6, 3}}},
        {CueGroup::panels, 0, .12, 4.62, {{415.3, 0, .09, .6, 3}}},
        {CueGroup::panels, 0, .12, 3.31, {{1046.5, 0, .08, .5, 2.4}}},
        {CueGroup::panels, 0, .12, 3.55, {{698.5, 0, .08, .55, 2.4}}},
        {CueGroup::warnings, 4, .24, 1.91, {{1318.5, 0, .07, .4}, {1760, .055, .16, .45}}},
        {CueGroup::warnings, 5, 1.2, 1, {{659.3, 0, .24, .7}, {987.8, .12, .26, .7}, {1318.5, .24, .34, .6}, {659.3, .5, .7, .42}, {830.6, .53, .67, .4}, {987.8, .56, .64, .4}, {1318.5, .59, .61, .36}}},
        // Os seis de docs/ux/movimento.html.
        {CueGroup::warnings, 2, .5, 1.26, {{587.3, 0, .2, .8}, {587.3, .2, .3, .8}}},
        {CueGroup::panels, 0, .2, 2.13, {{587.3, 0, .07, .7, 2.6}, {392, .06, .12, .8, 3}}},
        {CueGroup::panels, 0, .2, 2.2, {{392, 0, .07, .8, 3}, {587.3, .06, .12, .7, 2.6}}},
        {CueGroup::panels, 0, .24, 2.24, {{220, 0, .09, 1, 2}, {207.7, .09, .14, 1, 2}}},
        {CueGroup::panels, 0, .52, 1.01, {{880, 0, .1, .7}, {880, .13, .1, .7}, {1174.7, .26, .25, .8}}},
        {CueGroup::panels, 0, .5, 1.06, {{523.3, 0, .14, .7}, {659.3, .1, .14, .7}, {784, .2, .3, .8}}},
    }};
    return tunes[static_cast<std::size_t>(cue)];
}
constexpr int silence = -1, leaving = -2;
}

CueGroup group_of(Cue cue) { return tune(cue).group; }
int weight_of(Cue cue) { return tune(cue).weight; }
double cue_length(Cue cue) { return tune(cue).length; }

std::vector<float> synthesize(Cue cue, int rate) {
    const auto& [group, weight, length, gain, tones] = tune(cue);
    std::vector<float> made(static_cast<std::size_t>(std::lround(length * rate)));
    for (const auto& tone : tones) {
        const bool low = tone.pitch < 400;
        const auto start = static_cast<std::size_t>(std::lround(tone.at * rate));
        for (auto j = start; j < made.size(); ++j) {
            const double t = static_cast<double>(j - start) / rate, body = std::min(1., t / .004) * std::exp(-t * 5.5 / tone.length);
            if (body < 1e-4 && t > .01) break;
            double value = 0;
            for (int k = 1; k < 7; ++k) value += std::sin(2 * 3.14159265358979 * tone.pitch * k * t) * std::exp(-t * k * (low ? 9 : 14) * tone.mute) / std::pow(k, low ? 1.1 : 1.7);
            made[j] += static_cast<float>(value * body * .1 * tone.volume * gain);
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

std::optional<Cue> CueWatch::next(const CueMoment& now, const CueFilter& wanted) {
    // O que já era assim na primeira vez não é um acontecimento.
    if (!last_) last_ = CueMoment{.compact = now.compact, .alone = now.alone};
    const auto was = std::exchange(*last_, now);
    const bool spoke = now.run != was.run;
    if (spoke) {
        // Um aviso da fala anterior já não diz nada.
        awaited_ = true;
        speaking_ = false;
        after_.reset();
    }
    const auto offer = [&](bool happened, Cue cue) {
        if (happened && wanted(cue) && (!after_ || weight_of(cue) > weight_of(*after_))) after_ = cue;
    };
    // Abrir um rascunho que já estava com problema não é um acontecimento.
    const bool here = now.draft == was.draft || spoke;
    offer(here && now.trouble && now.trouble != was.trouble, Cue::attention);
    if (now.ended && now.ended != was.ended) offer(true, now.fine ? Cue::delivered : Cue::attention);
    offer(now.undone != was.undone, Cue::undone);
    offer(was.active && !now.active, Cue::closed);
    // Os outros só contam com o microfone fechado. Durante a fala, não esperam a vez.
    if (!now.open) {
        offer(speaking_ && now.active && !now.leaving, Cue::paused);
        offer(now.reviewed != was.reviewed, Cue::reviewed);
        offer(!was.active && now.active && !now.leaving, Cue::opened);
        offer(now.compact != was.compact && now.alone == was.alone, now.compact ? Cue::smaller : Cue::larger);
        speaking_ = false;
    }
    if (awaited_ && now.heard) {
        awaited_ = false;
        speaking_ = now.open;
        return wanted(Cue::ready) ? std::optional(Cue::ready) : std::nullopt;
    }
    // A única exceção com o microfone aberto, porque só serve durante a fala.
    if (now.open && now.soon && !was.soon) return wanted(Cue::ending) ? std::optional(Cue::ending) : std::nullopt;
    // O som de um resultado nunca entra em uma gravação.
    return now.open ? std::nullopt : std::exchange(after_, std::nullopt);
}

struct CuePlayer::Desk {
    std::mutex lock;
    std::condition_variable ready;
    std::optional<int> next;
    // Quantas vezes já se pediu silêncio.
    int hushed = 0;
};

void CuePlayer::work(std::shared_ptr<Desk> desk, SoundOutput output) {
    // Cada um é feito na primeira vez. O Windows lê daqui enquanto toca, então depois disso ele não muda até o programa sair.
    std::array<std::vector<BYTE>, cue_count> waves;
    for (;;) {
        int next = silence, hushed = 0;
        {
            std::unique_lock guard(desk->lock);
            desk->ready.wait(guard, [&] { return desk->next.has_value(); });
            next = *std::exchange(desk->next, std::nullopt);
            hushed = desk->hushed;
        }
        try {
            // Uma falha não vira aviso. O que importa também está escrito na janela.
            if (next >= 0) {
                auto& wave = waves[static_cast<std::size_t>(next)];
                if (wave.empty()) wave = cue_wave(static_cast<Cue>(next));
                // Fazer o som leva tempo. Se nesse meio tempo o microfone foi abrir, ele já não toca.
                {
                    std::lock_guard guard(desk->lock);
                    if (desk->hushed != hushed) continue;
                }
                output(wave.data());
            } else output(nullptr);
        } catch (...) {}
        if (next == leaving) return;
    }
}

void CuePlayer::send(int request) {
    {
        std::lock_guard guard(desk_->lock);
        desk_->next = request;
        desk_->hushed += request < 0;
    }
    desk_->ready.notify_all();
}

void CuePlayer::play(Cue cue, bool asked) {
    if (!output_) return;
    const auto now = GetTickCount64();
    if (!asked && now < end_ && weight_of(cue) < weight_of(current_)) return;
    if (!desk_) {
        auto desk = std::make_shared<Desk>();
        try { std::thread(work, desk, output_).detach(); }
        catch (const std::system_error&) { return; }
        desk_ = std::move(desk);
    }
    // Meio segundo de folga para o aparelho acordar.
    current_ = cue;
    end_ = now + static_cast<ULONGLONG>(cue_length(cue) * 1000);
    until_ = end_ + 500;
    send(static_cast<int>(cue));
}
void CuePlayer::hush() {
    if (desk_ && GetTickCount64() < std::exchange(until_, 0)) send(silence);
    end_ = 0;
}
CuePlayer::~CuePlayer() { if (desk_) send(leaving); }
} // namespace enuncy
