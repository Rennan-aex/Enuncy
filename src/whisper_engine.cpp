#include "whisper_engine.hpp"

#include <windows.h>
#include <shellapi.h>
#include <algorithm>
#include <cmath>
#include <mutex>
#include <string>
#include <string_view>
// Cabeçalhos de terceiros, sem alterações.
#pragma warning(push, 0)
#include "whisper.h"
#pragma warning(pop)

namespace enuncy {
namespace {
namespace fs = std::filesystem;

// O registro do motor é a única confirmação do dispositivo efetivo. O texto nunca é guardado.
struct Notes {
    bool gpu = false, fallback = false, memory = false;
};
// O detector também usa o registro, em outra thread. Cada chamada vê só o seu.
thread_local Notes* notes = nullptr;

void listen(ggml_log_level, const char* text, void*) {
    if (!notes || !text) return;
    const std::string_view line(text);
    const auto has = [&](std::string_view part) { return line.find(part) != line.npos; };
    if (has("whisper_backend_init_gpu: using CUDA")) notes->gpu = true;
    if (has("no GPU found") || (has("failed to initialize") && has("backend"))) notes->fallback = true;
    if (has("failed to allocate") || has("out of memory")) notes->memory = true;
}

struct Listening {
    Notes heard{};
    Listening() { notes = &heard; }
    ~Listening() { notes = nullptr; }
};

std::string utf8(const fs::path& path) {
    const auto text = path.u8string();
    return {text.begin(), text.end()};
}

// Funções resolvidas em execução. O pacote não traz biblioteca de importação.
// O pedido do host prevalece por inteiro sobre o ambiente. Incompleto, indica motor ausente.
WhisperSetup requested() {
    int count = 0;
    const std::unique_ptr<LPWSTR, decltype(&LocalFree)> arguments(CommandLineToArgvW(GetCommandLineW(), &count), LocalFree);
    if (!arguments) return {};
    const auto values = arguments.get();
    if (count < 2 || std::wstring_view(values[1]) != engine_option) return whisper_setup();
    return count == 4 ? whisper_setup(values[2], values[3]) : WhisperSetup{};
}

struct Library {
    EngineStatus status = EngineStatus::missing;
    const WhisperSetup setup = requested();

#define ENUNCY_API(name) decltype(&::name) name = nullptr
    ENUNCY_API(ggml_log_set);
    ENUNCY_API(ggml_backend_load);
    ENUNCY_API(ggml_backend_dev_by_type);
    ENUNCY_API(whisper_version);
    ENUNCY_API(whisper_log_set);
    ENUNCY_API(whisper_context_default_params);
    ENUNCY_API(whisper_init_from_file_with_params);
    ENUNCY_API(whisper_free);
    ENUNCY_API(whisper_full_default_params);
    ENUNCY_API(whisper_full);
    ENUNCY_API(whisper_full_n_segments);
    ENUNCY_API(whisper_full_get_segment_text);
    ENUNCY_API(whisper_vad_default_params);
    ENUNCY_API(whisper_vad_default_context_params);
    ENUNCY_API(whisper_vad_init_from_file_with_params);
    ENUNCY_API(whisper_vad_segments_from_samples);
    ENUNCY_API(whisper_vad_segments_n_segments);
    ENUNCY_API(whisper_vad_segments_get_segment_t0);
    ENUNCY_API(whisper_vad_segments_get_segment_t1);
    ENUNCY_API(whisper_vad_free_segments);
#undef ENUNCY_API

    Library() { status = open(); }

    fs::path path(const EngineFile& file) const { return setup.folder / file.name; }

private:
    EngineStatus open() {
        if (!present(setup)) return EngineStatus::missing;

        // Só a pasta do motor e a do sistema. Nem a pasta atual nem o PATH participam.
        if (!SetDefaultDllDirectories(LOAD_LIBRARY_SEARCH_SYSTEM32 | LOAD_LIBRARY_SEARCH_USER_DIRS))
            return EngineStatus::failed;
        std::vector<HMODULE> modules;
        for (const auto& file : setup.files.libraries) {
            const auto full = path(file);
            // O motor também carrega bibliotecas por conta própria.
            if (!AddDllDirectory(full.parent_path().c_str())) return EngineStatus::failed;
            const auto module = LoadLibraryExW(full.c_str(), nullptr,
                LOAD_LIBRARY_SEARCH_DLL_LOAD_DIR | LOAD_LIBRARY_SEARCH_DEFAULT_DIRS);
            if (!module) {
                const auto error = GetLastError();
                return error == ERROR_NOT_ENOUGH_MEMORY || error == ERROR_COMMITMENT_LIMIT ? EngineStatus::memory
                                                                                          : EngineStatus::missing;
            }
            modules.push_back(module);
        }
        const auto find = [&](auto& function, const char* name) {
            for (const auto module : modules)
                if (const auto address = GetProcAddress(module, name)) {
                    function = reinterpret_cast<std::remove_reference_t<decltype(function)>>(
                        reinterpret_cast<void*>(address));
                    return true;
                }
            return false;
        };
#define ENUNCY_FIND(name) find(name, #name)
        const bool complete = ENUNCY_FIND(ggml_log_set) && ENUNCY_FIND(ggml_backend_load) &&
            ENUNCY_FIND(ggml_backend_dev_by_type) && ENUNCY_FIND(whisper_version) && ENUNCY_FIND(whisper_log_set) &&
            ENUNCY_FIND(whisper_context_default_params) && ENUNCY_FIND(whisper_init_from_file_with_params) &&
            ENUNCY_FIND(whisper_free) && ENUNCY_FIND(whisper_full_default_params) && ENUNCY_FIND(whisper_full) &&
            ENUNCY_FIND(whisper_full_n_segments) && ENUNCY_FIND(whisper_full_get_segment_text) &&
            ENUNCY_FIND(whisper_vad_default_params) && ENUNCY_FIND(whisper_vad_default_context_params) &&
            ENUNCY_FIND(whisper_vad_init_from_file_with_params) && ENUNCY_FIND(whisper_vad_segments_from_samples) &&
            ENUNCY_FIND(whisper_vad_segments_n_segments) && ENUNCY_FIND(whisper_vad_segments_get_segment_t0) &&
            ENUNCY_FIND(whisper_vad_segments_get_segment_t1) && ENUNCY_FIND(whisper_vad_free_segments);
#undef ENUNCY_FIND
        if (!complete || std::string_view(whisper_version()) != setup.files.version) return EngineStatus::missing;

        ggml_log_set(listen, nullptr);
        whisper_log_set(listen, nullptr);
        // Registra só os backends escolhidos. A descoberta automática falhou na A3.
        for (const auto& file : setup.files.libraries) {
            const auto name = fs::path(file.name).filename().wstring();
            const bool cpu = name.starts_with(L"ggml-cpu"), gpu = name.starts_with(L"ggml-cuda");
            if (!cpu && !(gpu && setup.device == Device::gpu)) continue;
            if (!ggml_backend_load(utf8(path(file)).c_str())) return gpu ? EngineStatus::device : EngineStatus::failed;
        }
        if (!ggml_backend_dev_by_type(GGML_BACKEND_DEVICE_TYPE_CPU)) return EngineStatus::failed;
        if (setup.device == Device::gpu && !ggml_backend_dev_by_type(GGML_BACKEND_DEVICE_TYPE_GPU))
            return EngineStatus::device;
        return EngineStatus::ready;
    }
};

// O motor e o detector partem de threads diferentes. A primeira abre, a outra espera.
const Library& library() {
    static const Library instance;
    return instance;
}

std::vector<float> samples(std::span<const std::int16_t> audio) {
    std::vector<float> result(audio.size());
    std::transform(audio.begin(), audio.end(), result.begin(), [](std::int16_t value) { return value / 32768.f; });
    return result;
}

class WhisperEngine final : public SpeechEngine {
    const Library* api_ = nullptr;
    whisper_context* context_ = nullptr;

    // Parâmetros de A6, os mesmos do adaptador da A3.
    Transcript run(std::span<const std::int16_t> audio, bool cut, const std::function<bool()>* stop) {
        if (!context_) return {EngineStatus::failed};
        auto params = api_->whisper_full_default_params(WHISPER_SAMPLING_GREEDY);
        params.n_threads = 4;
        params.language = "pt";
        params.translate = false;
        // Limpa o texto de chamadas anteriores, inclusive das prévias.
        params.no_context = true;
        params.temperature = params.temperature_inc = 0;
        params.greedy.best_of = 1;
        params.print_progress = params.print_realtime = params.print_special = params.print_timestamps = false;
        params.token_timestamps = true;
        const auto detector = utf8(api_->path(api_->setup.files.detector));
        params.vad = cut;
        params.vad_model_path = cut ? detector.c_str() : nullptr;
        params.vad_params.threshold = 0.5f;
        params.vad_params.speech_pad_ms = 300;
        if (stop) {
            // A b5907 só consulta entre codificações e tokens.
            params.abort_callback = [](void* data) { return (*static_cast<const std::function<bool()>*>(data))(); };
            params.abort_callback_user_data = const_cast<std::function<bool()>*>(stop);
        }
        const auto input = samples(audio);
        const Listening listening;
        if (api_->whisper_full(context_, params, input.data(), static_cast<int>(input.size()))) {
            if (stop && (*stop)()) return {EngineStatus::ready};
            return {listening.heard.memory ? EngineStatus::memory : EngineStatus::failed};
        }
        std::string text;
        for (int i = 0; i < api_->whisper_full_n_segments(context_); ++i)
            text += api_->whisper_full_get_segment_text(context_, i);
        // O motor começa cada trecho com espaço. O rascunho espera o espaço no fim.
        constexpr auto blank = " \t\r\n\f\v";
        const auto begin = text.find_first_not_of(blank);
        if (begin == text.npos) return {EngineStatus::ready};
        return {EngineStatus::ready, text.substr(begin, text.find_last_not_of(blank) - begin + 1) + " "};
    }

public:
    ~WhisperEngine() override { if (context_) api_->whisper_free(context_); }

    Loaded load() override {
        api_ = &library();
        const auto wanted = api_->setup.device;
        if (api_->status != EngineStatus::ready) return {api_->status, wanted};
        auto params = api_->whisper_context_default_params();
        params.use_gpu = wanted == Device::gpu;
        params.flash_attn = true;
        const Listening listening;
        context_ = api_->whisper_init_from_file_with_params(utf8(api_->path(api_->setup.files.model)).c_str(), params);
        const auto& heard = listening.heard;
        if (!context_) return {heard.memory ? EngineStatus::memory : EngineStatus::failed, wanted};
        // Sem GPU, a b5907 segue em CPU e informa sucesso. Só o registro mostra a diferença.
        return {EngineStatus::ready, heard.gpu && !heard.fallback ? Device::gpu : Device::cpu};
    }

    Transcript transcribe(std::span<const std::int16_t> audio, std::span<const Interval> voice) override {
        // Um só intervalo do início ao fim também é o pedido que dispensa o detector.
        const bool all = voice.size() == 1 && voice[0] == Interval{0, audio.size()};
        return run(audio, api_->setup.cut && !all, nullptr);
    }

    Transcript preview(std::span<const std::int16_t> audio, std::span<const Interval>,
                       const std::function<bool()>& stop) override { return run(audio, false, &stop); }

    // no_context já apaga o texto das prévias no início de cada chamada.
    void reset() override {}
};

std::optional<std::vector<Interval>> find_voice(std::span<const std::int16_t> audio) {
    const auto& api = library();
    if (api.status != EngineStatus::ready) return {};
    // Uma thread de cada vez. O contexto dura até o fim do processo.
    static whisper_vad_context* const context = [&] {
        auto params = api.whisper_vad_default_context_params();
        params.use_gpu = false;
        return api.whisper_vad_init_from_file_with_params(utf8(api.path(api.setup.files.detector)).c_str(), params);
    }();
    if (!context) return {};
    auto params = api.whisper_vad_default_params();
    params.threshold = 0.5f;
    // detect aplica a margem.
    params.speech_pad_ms = 0;
    const auto input = samples(audio);
    const auto found = api.whisper_vad_segments_from_samples(context, params, input.data(),
                                                            static_cast<int>(input.size()));
    if (!found) return {};
    const std::unique_ptr<whisper_vad_segments, decltype(api.whisper_vad_free_segments)>
        guard(found, api.whisper_vad_free_segments);
    std::vector<Interval> voice;
    for (int i = 0; i < api.whisper_vad_segments_n_segments(found); ++i) {
        // Centésimos de segundo. O último quadro do detector pode passar do fim.
        const auto at = [&](float time) {
            return static_cast<std::size_t>(std::clamp(double(time) * 160, 0.0, double(audio.size())));
        };
        const auto begin = at(api.whisper_vad_segments_get_segment_t0(found, i));
        const auto end = at(api.whisper_vad_segments_get_segment_t1(found, i));
        if (begin < end) voice.push_back({begin, end});
    }
    return voice;
}
} // namespace

// As bibliotecas abrem na thread da carga, para o canal responder logo.
#ifndef SPEECH_MEASURED
EngineSetup make_engine() { return {std::make_unique<WhisperEngine>(), requested().device}; }
#endif
Detector make_detector() { return find_voice; }
} // namespace enuncy
#ifdef SPEECH_MEASURED
// A bancada registra os instantes em volta deste motor.
enuncy::EngineSetup make_target() {
    return {std::make_unique<enuncy::WhisperEngine>(), enuncy::requested().device};
}
#endif
