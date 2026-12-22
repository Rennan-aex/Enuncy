#pragma once
#include "detection.hpp"

#include <functional>
#include <memory>
#include <string>

namespace enuncy {
enum class Device { cpu, gpu };
// device indica que o motor carregou em outro dispositivo.
enum class EngineStatus : std::uint64_t { ready, missing, memory, device, failed };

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

// Recusa um motor carregado fora do dispositivo pedido. Exceções viram falha.
EngineStatus load(const EngineSetup& setup);
Transcript transcribe(SpeechEngine& engine, std::span<const std::int16_t> audio,
                      std::span<const Interval> voice);
Transcript preview(SpeechEngine& engine, std::span<const std::int16_t> audio,
                   std::span<const Interval> voice, const std::function<bool()>& stop);
EngineStatus reset(SpeechEngine& engine);
} // namespace enuncy
