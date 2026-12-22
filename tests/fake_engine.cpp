#include "engine.hpp"
#include "protocol.hpp"

#include <stdexcept>

using namespace enuncy;
namespace {
std::wstring variable(const wchar_t* name) {
    wchar_t value[128]{};
    GetEnvironmentVariableW(name, value, 128);
    return value;
}

// O teste cria os eventos e define a ordem, sem depender de tempos.
HANDLE event(const wchar_t* name) {
    return OpenEventW(SYNCHRONIZE | EVENT_MODIFY_STATE, FALSE, (variable(L"ENUNCY_EVENTS") + name).c_str());
}
void signal(const wchar_t* name) {
    if (const auto handle = event(name)) SetEvent(handle);
}

class FakeEngine final : public SpeechEngine {
    const std::wstring mode_ = variable(L"ENUNCY_ENGINE");
public:
    ~FakeEngine() override {
        signal(L"freed");
        if (mode_ == L"linger") Sleep(30000);
    }

    Loaded load() override {
        signal(L"loading");
        if (mode_ == L"late") WaitForSingleObject(event(L"gate"), 30000);
        if (mode_ == L"die") ExitProcess(3);
        if (mode_ == L"load_throw") throw std::runtime_error("load");
        if (mode_ == L"load_alloc") throw std::bad_alloc();
        signal(L"loaded");
        if (mode_ == L"missing") return {EngineStatus::missing, Device::gpu};
        if (mode_ == L"memory") return {EngineStatus::memory, Device::gpu};
        // Como um motor que troca a GPU por CPU e informa sucesso.
        return {EngineStatus::ready, mode_ == L"device" ? Device::cpu : Device::gpu};
    }

    Transcript transcribe(std::span<const std::int16_t> audio, std::span<const Interval> voice) override {
        signal(L"running");
        if (mode_ == L"run_memory") return {EngineStatus::memory, "parcial"};
        if (mode_ == L"run_throw") throw std::runtime_error("run");
        if (mode_ == L"blank") return {EngineStatus::ready, " \n"};
        if (mode_ == L"utf8") return {EngineStatus::ready, "texto \xC3"};
        if (mode_ == L"large") return {EngineStatus::ready, std::string(ipc::text_limit + 1, 'x')};
        const auto sum = ipc::totals({reinterpret_cast<const char*>(audio.data()), audio.size_bytes()},
                                     ipc::block_bytes);
        auto text = std::to_string(sum.bytes) + " " + std::to_string(sum.digest);
        for (const auto& part : voice)
            text += " [" + std::to_string(part.begin) + "," + std::to_string(part.end) + ")";
        return {EngineStatus::ready, text};
    }
};
} // namespace

EngineSetup enuncy::make_engine() { return {std::make_unique<FakeEngine>(), Device::gpu}; }
