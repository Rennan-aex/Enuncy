#pragma once
// Os sons do programa, feitos aqui mesmo. Nenhum arquivo é lido, e nada toca na thread da janela.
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
// Na ordem em que a página mostra.
enum class Cue { ready, paused, reviewed, delivered, undone, opened, closed, smaller, larger, attention, panel_opened, panel_closed, switched_on, switched_off, learned, achieved,
    // Falta um minuto para o limite. Dos painéis: apagar, desfazer, ação que não é possível, fim do teste de digitação e fim de algo demorado.
    ending, erased, restored, refused, typed, finished };
constexpr int cue_count = 22;
// Cada grupo tem a sua chave.
enum class CueGroup { dictation, window, warnings, panels };
constexpr int cue_groups = 4;
CueGroup group_of(Cue cue);
// Quando dois acontecimentos caem juntos, toca o de maior número.
int weight_of(Cue cue);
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
    // Quantas inserções já foram desfeitas, e quantas revisões chegaram ao rascunho à vista.
    std::uint64_t undone = 0, reviewed = 0;
    // Há um ditado aberto, e a janela dele está no modo pequeno.
    bool active = false, compact = false;
    // Quantas vezes ela mudou de tamanho sem a pessoa pedir. Essas mudanças não têm som.
    unsigned alone = 0;
    // A confirmação já foi pedida, ou o texto está saindo do destino.
    bool leaving = false;
    // Falta um minuto para a gravação parar no limite.
    bool soon = false;
    // O que impede o ditado agora, zero se nada, e de qual rascunho isso é.
    std::uint64_t trouble = 0, draft = 0;
};
using CueFilter = std::function<bool(Cue)>;
// Um som por acontecimento, no máximo. Um que a pessoa desligou não tira a vez de outro.
class CueWatch {
public:
    std::optional<Cue> next(const CueMoment& now, const CueFilter& wanted);

private:
    std::optional<CueMoment> last_;
    // Falta o aviso desta fala, e o microfone dela já foi ouvido.
    bool awaited_ = false, speaking_ = false;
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
    // Toma o lugar do que ainda não tocou. Um som menos importante não interrompe outro, a não ser que a pessoa tenha pedido para ouvir.
    void play(Cue cue, bool asked = false);
    // O microfone vai abrir. Sem nada tocando, não chama ninguém.
    void hush();

private:
    struct Desk;
    static void work(std::shared_ptr<Desk> desk, SoundOutput output);
    void send(int request);

    SoundOutput output_;
    std::shared_ptr<Desk> desk_;
    // Até quando o último som pode estar tocando, qual é ele e quando acaba.
    ULONGLONG until_ = 0, end_ = 0;
    Cue current_ = Cue::ready;
};
} // namespace enuncy
