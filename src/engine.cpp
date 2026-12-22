#include "engine.hpp"

#include <new>

namespace enuncy {
EngineStatus load(const EngineSetup& setup) {
    try {
        const auto loaded = setup.engine->load();
        if (loaded.status != EngineStatus::ready) return loaded.status;
        return loaded.device == setup.device ? EngineStatus::ready : EngineStatus::device;
    } catch (const std::bad_alloc&) {
        return EngineStatus::memory;
    } catch (...) {
        return EngineStatus::failed;
    }
}

Transcript transcribe(SpeechEngine& engine, std::span<const std::int16_t> audio,
                      std::span<const Interval> voice) {
    try {
        auto result = engine.transcribe(audio, voice);
        // Texto de uma inferência que falhou não é aproveitado.
        if (result.status != EngineStatus::ready) result.text.clear();
        return result;
    } catch (const std::bad_alloc&) {
        return {EngineStatus::memory};
    } catch (...) {
        return {EngineStatus::failed};
    }
}
} // namespace enuncy
