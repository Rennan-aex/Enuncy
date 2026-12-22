#include "engine.hpp"
#include "metrics.hpp"

using namespace enuncy;
// O motor sob medição. Na bancada autorizada, o adaptador real ocupa este lugar.
EngineSetup make_target();

namespace {
measure::Trace* open_trace() {
    wchar_t name[128]{};
    GetEnvironmentVariableW(measure::trace_variable, name, 128);
    const auto mapping = OpenFileMappingW(FILE_MAP_WRITE, FALSE, name);
    return mapping ? static_cast<measure::Trace*>(MapViewOfFile(mapping, FILE_MAP_WRITE, 0, 0, sizeof(measure::Trace)))
                   : nullptr;
}
void stamp(volatile LONG64* field) {
    if (field) InterlockedExchange64(field, measure::Clock::now().time_since_epoch().count());
}

class MeasuredEngine final : public SpeechEngine {
    std::unique_ptr<SpeechEngine> target_;
    measure::Trace* const trace_ = open_trace();
    // Grava o fim também quando o motor falha com exceção.
    struct Span {
        volatile LONG64* end;
        Span(volatile LONG64* begin, volatile LONG64* finish) : end(finish) { stamp(begin); }
        ~Span() { stamp(end); }
    };
public:
    explicit MeasuredEngine(std::unique_ptr<SpeechEngine> target) : target_(std::move(target)) {}
    Loaded load() override {
        const Span span(trace_ ? &trace_->load_begin : nullptr, trace_ ? &trace_->load_end : nullptr);
        return target_->load();
    }
    Transcript transcribe(std::span<const std::int16_t> audio, std::span<const Interval> voice) override {
        const Span span(trace_ ? &trace_->run_begin : nullptr, trace_ ? &trace_->run_end : nullptr);
        return target_->transcribe(audio, voice);
    }
    Transcript preview(std::span<const std::int16_t> audio, std::span<const Interval> voice,
                       const std::function<bool()>& stop) override { return target_->preview(audio, voice, stop); }
    void reset() override { target_->reset(); }
};
} // namespace

EngineSetup enuncy::make_engine() {
    auto setup = make_target();
    return {std::make_unique<MeasuredEngine>(std::move(setup.engine)), setup.device};
}
