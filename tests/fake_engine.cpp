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
    // Contexto deixado pelas prévias. Contamina o bruto se não for apagado.
    std::string context_;
public:
    ~FakeEngine() override {
        signal(L"freed");
        if (mode_ == L"linger") Sleep(30000);
    }

    Loaded load() override {
        signal(L"loading");
        if (mode_ == L"late") WaitForSingleObject(event(L"gate"), 30000);
        if (mode_ == L"die") ExitProcess(3);
        // Pico artificial e carga com duração conhecida.
        if (const auto size = std::size_t(_wtoi(variable(L"ENUNCY_LOAD_MIB").c_str())) << 20)
            if (const auto block = VirtualAlloc(nullptr, size, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE))
                std::memset(block, 1, size);
        Sleep(_wtoi(variable(L"ENUNCY_LOAD_MS").c_str()));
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
        Sleep(_wtoi(variable(L"ENUNCY_RUN_MS").c_str()));
        if (mode_ == L"run_memory") return {EngineStatus::memory, "parcial"};
        if (mode_ == L"run_throw") throw std::runtime_error("run");
        if (mode_ == L"blank") return {EngineStatus::ready, " \n"};
        if (mode_ == L"utf8") return {EngineStatus::ready, "texto \xC3"};
        if (mode_ == L"large") return {EngineStatus::ready, std::string(ipc::text_limit + 1, 'x')};
        // O teste escolhe o que a fala diz antes de este processo abrir.
        if (mode_ == L"voice") {
            wchar_t said[512]{};
            char bytes[2048]{};
            GetEnvironmentVariableW(L"ENUNCY_SAID", said, 512);
            WideCharToMultiByte(CP_UTF8, 0, said, -1, bytes, sizeof(bytes), nullptr, nullptr);
            return {EngineStatus::ready, " " + std::string(bytes)};
        }
        // O que as regras locais mudam.
        if (mode_ == L"rules") return {EngineStatus::ready, " Marque na terça, não, na quinta. Houveram problemas , viu."};
        const auto sum = ipc::totals({reinterpret_cast<const char*>(audio.data()), audio.size_bytes()},
                                     ipc::block_bytes);
        auto text = std::to_string(sum.bytes) + " " + std::to_string(sum.digest);
        for (const auto& part : voice)
            text += " [" + std::to_string(part.begin) + "," + std::to_string(part.end) + ")";
        // Como o motor real, que põe um espaço antes de cada trecho.
        if (mode_ == L"spoken") text.insert(0, " ");
        return {EngineStatus::ready, text + context_};
    }

    // Um número é o atraso em ms. deaf ignora a interrupção.
    Transcript preview(std::span<const std::int16_t> audio, std::span<const Interval>,
                       const std::function<bool()>& stop) override {
        const auto mode = variable(L"ENUNCY_PREVIEW");
        const auto sum = ipc::totals({reinterpret_cast<const char*>(audio.data()), audio.size_bytes()},
                                     ipc::block_bytes);
        const auto text = std::to_string(sum.bytes) + " " + std::to_string(sum.digest);
        context_ += " contexto " + text;
        if (const auto count = OpenSemaphoreW(SEMAPHORE_MODIFY_STATE, FALSE,
                                              (variable(L"ENUNCY_EVENTS") + L"previews").c_str())) {
            ReleaseSemaphore(count, 1, nullptr);
            CloseHandle(count);
        }
        if (mode == L"deaf") Sleep(30000);
        if (mode == L"die") ExitProcess(3);
        if (mode == L"throw") throw std::runtime_error("preview");
        if (mode == L"memory") return {EngineStatus::memory, "parcial"};
        if (mode == L"utf8") return {EngineStatus::ready, "texto \xC3"};
        if (mode == L"large") return {EngineStatus::ready, std::string(ipc::limit + 1, 'x')};
        const auto end = GetTickCount64() + _wtoi(mode.c_str());
        while (GetTickCount64() < end) {
            if (stop()) return {EngineStatus::ready, "interrompida"};
            Sleep(1);
        }
        return {EngineStatus::ready, text};
    }

    void reset() override {
        if (variable(L"ENUNCY_PREVIEW") == L"dirty") throw std::runtime_error("reset");
        context_.clear();
    }
};
} // namespace

#ifdef SPEECH_MEASURED
// measured_engine.cpp registra os instantes em volta deste motor.
EngineSetup make_target() { return {std::make_unique<FakeEngine>(), Device::gpu}; }
#else
EngineSetup enuncy::make_engine() { return {std::make_unique<FakeEngine>(), Device::gpu}; }
#endif
