// DLL falsa com a interface do whisper.cpp. Uma cópia por nome, todas com o mesmo comportamento.
#include <windows.h>
#include <cstdio>
#include <cstdint>
#include <cstring>
#include <string>
#include <vector>
#include "whisper.h"

namespace {
std::wstring variable(const wchar_t* name) {
    wchar_t value[256]{};
    GetEnvironmentVariableW(name, value, 256);
    return value;
}
bool mode(const wchar_t* name) { return variable(L"ENUNCY_FAKE") == name; }

ggml_log_callback logger = nullptr;
void log(const char* text) { if (logger) logger(GGML_LOG_LEVEL_INFO, text, nullptr); }
std::string text;
bool is_file(const char* path) {
    // Só um caminho UTF-8 correto abre uma pasta com acentos.
    wchar_t wide[1024]{};
    if (!MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, path, -1, wide, 1024)) return false;
    return GetFileAttributesW(wide) != INVALID_FILE_ATTRIBUTES;
}
} // namespace

struct whisper_context { int calls; std::string residue; };
struct whisper_vad_context { int unused; };
struct whisper_vad_segments { std::vector<std::pair<float, float>> items; };

extern "C" {
void ggml_log_set(ggml_log_callback callback, void*) { logger = callback; }
void whisper_log_set(ggml_log_callback callback, void*) { logger = callback; }
const char* whisper_version(void) { return mode(L"version") ? "1.9.5" : "1.9.6"; }

ggml_backend_reg_t ggml_backend_load(const char* path) {
    // Como mensagens de uma biblioteca nativa, por fora do registro.
    std::printf("mensagem solta do motor\n");
    std::fflush(stdout);
    std::fprintf(stderr, "aviso solto do motor\n");
    DWORD done{};
    WriteFile(GetStdHandle(STD_OUTPUT_HANDLE), "nativo", 6, &done, nullptr);
    if (!is_file(path) || (mode(L"nocuda") && std::strstr(path, "ggml-cuda"))) return nullptr;
    return reinterpret_cast<ggml_backend_reg_t>(1);
}
ggml_backend_dev_t ggml_backend_dev_by_type(enum ggml_backend_dev_type type) {
    if (type == GGML_BACKEND_DEVICE_TYPE_GPU && mode(L"nogpu")) return nullptr;
    return reinterpret_cast<ggml_backend_dev_t>(1);
}

whisper_context_params whisper_context_default_params(void) { return {}; }
whisper_context* whisper_init_from_file_with_params(const char* path, whisper_context_params params) {
    if (!is_file(path) || !params.use_gpu || !params.flash_attn || mode(L"broken")) return nullptr;
    if (mode(L"load_memory")) {
        log("ggml_backend_cuda_buffer_type_alloc_buffer: failed to allocate CUDA0 buffer of size 1\n");
        return nullptr;
    }
    if (mode(L"die")) ExitProcess(3);
    if (mode(L"fallback")) log("whisper_backend_init_gpu: no GPU found\n");
    else log("whisper_backend_init_gpu: using CUDA0 backend\n");
    if (mode(L"halfway")) log("whisper_backend_init_gpu: failed to initialize CUDA0 backend\n");
    return new whisper_context{};
}
void whisper_free(whisper_context* context) { delete context; }

whisper_full_params whisper_full_default_params(whisper_sampling_strategy strategy) {
    whisper_full_params params{};
    params.strategy = strategy;
    params.temperature_inc = 0.2f;
    params.greedy.best_of = 5;
    params.print_progress = params.print_timestamps = true;
    params.language = "en";
    return params;
}
int whisper_full(whisper_context* context, whisper_full_params p, const float* samples, int count) {
    if (mode(L"run_memory")) { log("ggml_gallocr_reserve: failed to allocate CUDA0 buffer\n"); return -7; }
    if (mode(L"run_fail")) return -6;
    if (mode(L"run_fail_late")) { Sleep(1500); return -6; }
    if (p.no_context) context->residue.clear();
    // Como o motor real, devolve vazio quando o próprio VAD não acha fala.
    if (mode(L"blank")) { text = " \n"; return 0; }
    if (mode(L"lines")) { text = " primeira ação\nsegunda linha"; return 0; }
    if (mode(L"long")) {
        text = "inicio";
        for (int i = 0; i < 200; ++i) text += " fração";
        text += " fim";
        return 0;
    }
    if (mode(L"rules")) { text = " Marque na terça, não, na quinta. Houveram problemas , viu."; return 0; }
    if (mode(L"voice")) { text = " Comprei arroz. Nova linha. Comprei feijão."; return 0; }
    if (mode(L"words")) { text = " Falei com o Cauê sobre o git hub. A Raissa ligou."; return 0; }
    if (mode(L"utf8")) { text = "texto \xC3"; return 0; }
    // O texto final só sai quando o teste deixa. As prévias seguem.
    if (const auto name = variable(L"ENUNCY_GATE"); !name.empty() && !p.abort_callback) {
        if (const auto gate = OpenEventW(SYNCHRONIZE, FALSE, name.c_str())) {
            WaitForSingleObject(gate, 30000);
            CloseHandle(gate);
        }
    }
    if (p.abort_callback && mode(L"slow"))
        for (int i = 0; i < 500; ++i) {
            if (p.abort_callback(p.abort_callback_user_data)) return -8;
            Sleep(10);
        }
    const bool frozen = p.strategy == WHISPER_SAMPLING_GREEDY && p.n_threads == 4 && !p.translate &&
        p.temperature == 0 && p.temperature_inc == 0 && p.greedy.best_of == 1 && !p.print_progress &&
        !p.print_realtime && !p.print_special && !p.print_timestamps && !p.initial_prompt &&
        std::strcmp(p.language, "pt") == 0 && p.vad == (p.vad_model_path != nullptr);
    const bool vad = p.vad && is_file(p.vad_model_path) && p.vad_params.threshold == 0.5f &&
        p.vad_params.speech_pad_ms == 300;
    std::int64_t sum = 0;
    for (int i = 0; i < count; ++i) sum += static_cast<std::int64_t>(samples[i] * 32768) * (i % 7 + 1);
    text = " ação " + std::to_string(count) + " " + std::to_string(sum) + (frozen ? " A6" : " outro") +
        (vad ? " corte" : p.vad ? " vad incorreto" : " inteiro") + context->residue;
    context->residue = " contexto" + std::to_string(++context->calls);
    return 0;
}
int whisper_full_n_segments(whisper_context*) { return 2; }
const char* whisper_full_get_segment_text(whisper_context*, int index) {
    // O corte entre segmentos pode cair no meio de um caractere.
    static std::string part;
    const auto half = text.size() < 6 ? text.size() : std::size_t{3};
    part = index ? text.substr(half) : text.substr(0, half);
    return part.c_str();
}

whisper_vad_params whisper_vad_default_params(void) { return {0.9f, 250, 100, 1000.f, 30, 0.1f}; }
whisper_vad_context_params whisper_vad_default_context_params(void) { return {4, true, 0}; }
whisper_vad_context* whisper_vad_init_from_file_with_params(const char* path, whisper_vad_context_params params) {
    // Também aparece no registro do detector e não pode ser confundido com o motor.
    log("whisper_backend_init_gpu: no GPU found\n");
    return is_file(path) && !params.use_gpu && !mode(L"novad") ? new whisper_vad_context{} : nullptr;
}
whisper_vad_segments* whisper_vad_segments_from_samples(whisper_vad_context*, whisper_vad_params params,
                                                       const float* samples, int count) {
    if (params.threshold != 0.5f || params.speech_pad_ms || mode(L"vad_fail")) return nullptr;
    auto result = new whisper_vad_segments{};
    // Quadros de 512 amostras, como o Silero. O último passa do fim.
    for (int at = 0; at < count; at += 512) {
        float peak = 0;
        for (int i = at; i < count && i < at + 512; ++i) peak = samples[i] > peak ? samples[i] : peak;
        if (peak < 0.1f) continue;
        const float begin = at / 160.f, end = (at + 512) / 160.f;
        if (!result->items.empty() && result->items.back().second == begin) result->items.back().second = end;
        else result->items.push_back({begin, end});
    }
    return result;
}
int whisper_vad_segments_n_segments(whisper_vad_segments* s) { return static_cast<int>(s->items.size()); }
float whisper_vad_segments_get_segment_t0(whisper_vad_segments* s, int i) { return s->items[i].first; }
float whisper_vad_segments_get_segment_t1(whisper_vad_segments* s, int i) { return s->items[i].second; }
void whisper_vad_free_segments(whisper_vad_segments* s) { delete s; }
}
