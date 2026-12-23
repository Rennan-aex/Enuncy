#include "engine.hpp"

#include <new>

namespace enuncy {
namespace {
template<class Action>
Transcript guarded(Action action) {
    try {
        auto result = action();
        // Texto de uma inferência que falhou não é aproveitado.
        if (result.status != EngineStatus::ready) result.text.clear();
        return result;
    } catch (const std::bad_alloc&) {
        return {EngineStatus::memory};
    } catch (...) {
        return {EngineStatus::failed};
    }
}
} // namespace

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
    return guarded([&] { return engine.transcribe(audio, voice); });
}

Transcript preview(SpeechEngine& engine, std::span<const std::int16_t> audio,
                   std::span<const Interval> voice, const std::function<bool()>& stop) {
    return guarded([&] { return engine.preview(audio, voice, stop); });
}

Transcript revise(ReviewEngine& engine, bool& loaded, std::string_view text, const std::function<bool()>& stop) {
    return guarded([&]() -> Transcript {
        if (!loaded) {
            const auto [status, device] = engine.load(stop);
            if (status != EngineStatus::ready) return {status};
            if (device != Device::gpu) return {EngineStatus::device};
            loaded = true;
        }
        return engine.revise(text, stop);
    });
}

EngineStatus reset(SpeechEngine& engine) {
    return guarded([&] {
        engine.reset();
        return Transcript{EngineStatus::ready};
    }).status;
}
} // namespace enuncy
