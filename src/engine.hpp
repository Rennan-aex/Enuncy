#pragma once
#include "detection.hpp"

#include <functional>
#include <memory>
#include <string>
#include <string_view>

namespace enuncy {
enum class Device { cpu, gpu };
// device indica que o motor carregou em outro dispositivo.
// length só vale para o revisor: o texto não cabe em uma revisão.
enum class EngineStatus : std::uint64_t { ready, missing, memory, device, failed, length };

struct Loaded {
    EngineStatus status;
    // Onde o motor realmente carregou, não o que foi pedido.
    Device device;
};
struct Transcript {
    EngineStatus status;
    std::string text{};
};

// Usado por uma thread de cada vez.
class SpeechEngine {
public:
    virtual ~SpeechEngine() = default;
    virtual Loaded load() = 0;
    // Recebe o trecho inteiro. A voz detectada é só uma indicação.
    virtual Transcript transcribe(std::span<const std::int16_t> audio, std::span<const Interval> voice) = 0;
    // Prévia descartável de uma janela. Consultar stop com frequência e devolver logo quando for verdadeiro.
    // Sem suporte, devolve texto vazio.
    virtual Transcript preview(std::span<const std::int16_t>, std::span<const Interval>,
                               const std::function<bool()>&) { return {EngineStatus::ready}; }
    // Apaga todo contexto deixado pelas prévias. Obrigatório para o motor que as produz.
    virtual void reset() {}
};

struct EngineSetup {
    std::unique_ptr<SpeechEngine> engine;
    Device device;
};
// Definida por quem monta o auxiliar.
EngineSetup make_engine();

// Revisor de texto, usado por uma thread. stop é consultada durante a carga e entre os tokens.
// Interrompido, o resultado não tem valor. Uma saída incompleta é falha, nunca texto.
class ReviewEngine {
public:
    virtual ~ReviewEngine() = default;
    virtual Loaded load(const std::function<bool()>& stop) = 0;
    virtual Transcript revise(std::string_view text, const std::function<bool()>& stop) = 0;
};
// Definida por quem monta o auxiliar de revisão real.
std::unique_ptr<ReviewEngine> make_reviewer();
// Carrega na primeira tarefa e recusa um motor fora da GPU. Exceções viram falha.
Transcript revise(ReviewEngine& engine, bool& loaded, std::string_view text, const std::function<bool()>& stop);

// Recusa um motor carregado fora do dispositivo pedido. Exceções viram falha.
EngineStatus load(const EngineSetup& setup);
Transcript transcribe(SpeechEngine& engine, std::span<const std::int16_t> audio,
                      std::span<const Interval> voice);
Transcript preview(SpeechEngine& engine, std::span<const std::int16_t> audio,
                   std::span<const Interval> voice, const std::function<bool()>& stop);
EngineStatus reset(SpeechEngine& engine);
} // namespace enuncy
