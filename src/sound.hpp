#pragma once
// Os três sons do ditado, feitos aqui mesmo. Nenhum arquivo é lido, e nada toca na thread da janela.
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#include <array>
#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <vector>

namespace enuncy {
// O microfone já recebe som. O texto saiu como pedido. Algo precisa de atenção.
enum class Cue { ready, delivered, attention };
constexpr int cue_count = 3;
// Amostras de -1 a 1, e a duração em segundos.
std::vector<float> synthesize(Cue cue, int rate = 44100);
double cue_length(Cue cue);
// A altura de cada barra do desenho do som, de 0 a 1.
constexpr int cue_bars = 23;
std::array<float, cue_bars> cue_shape(Cue cue);
// Um arquivo WAV inteiro, em memória.
std::vector<BYTE> cue_wave(Cue cue);

// O que se sabe do ditado em um instante.
struct CueMoment {
    // Muda a cada abertura do microfone. heard diz que ele já entregou som e continua aberto.
    std::uint64_t run = 0;
    bool heard = false;
    // O microfone ainda pode estar recebendo.
    bool open = false;
    // Número da última entrega que terminou, e se ela saiu como a pessoa pediu.
    std::uint64_t ended = 0;
    bool fine = false;
    // O que impede o ditado agora, zero se nada, e de qual rascunho isso é.
    std::uint64_t trouble = 0, draft = 0;
};
// Um som por acontecimento, no máximo.
class CueWatch {
public:
    std::optional<Cue> next(const CueMoment& now);

private:
    CueMoment last_{};
    bool awaited_ = false;
    std::optional<Cue> after_;
};

// Toca um WAV sem esperar o fim. Nulo cala o que estiver tocando. Falso se não há saída de som.
using SoundOutput = std::function<bool(const BYTE* wave)>;
bool windows_sound(const BYTE* wave);

// Quem chama nunca espera, nem por um driver travado. A thread só nasce com o primeiro som.
class CuePlayer {
public:
    explicit CuePlayer(SoundOutput output = windows_sound) : output_(std::move(output)) {}
    ~CuePlayer();
    CuePlayer(const CuePlayer&) = delete;
    CuePlayer& operator=(const CuePlayer&) = delete;
    // Toma o lugar do que ainda não tocou.
    void play(Cue cue);
    // O microfone vai abrir. Sem nada tocando, não chama ninguém.
    void hush();

private:
    struct Desk;
    static void work(std::shared_ptr<Desk> desk, SoundOutput output);
    void send(int request);

    SoundOutput output_;
    std::shared_ptr<Desk> desk_;
    // Até quando o último som pode estar tocando.
    ULONGLONG until_ = 0;
};
} // namespace enuncy
