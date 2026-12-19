#include "whisper.h"
#include <vector>

// Interface C mínima para manter inferência e contadores no PID auditado.
extern "C" __declspec(dllexport)
whisper_context *abrir(const char *arquivo, int gpu) {
    auto p = whisper_context_default_params();
    p.use_gpu = gpu != 0;
    p.flash_attn = true;
    return whisper_init_from_file_with_params(arquivo, p);
}

using emitir = void (*)(int, int, const char *);

extern "C" __declspec(dllexport)
int transcrever(whisper_context *ctx, const short *pcm, int n, const char *vad, emitir token) {
    auto p = whisper_full_default_params(WHISPER_SAMPLING_GREEDY);
    p.n_threads = 4;
    p.language = "pt";
    p.translate = false;
    p.no_context = true;
    p.temperature = p.temperature_inc = 0;
    p.greedy.best_of = 1;
    p.print_progress = p.print_realtime = p.print_special = false;
    p.token_timestamps = true;
    p.vad = vad != nullptr;
    p.vad_model_path = vad;
    p.vad_params.threshold = 0.5f;
    p.vad_params.speech_pad_ms = 300;
    std::vector<float> audio(n);
    for (int i = 0; i < n; ++i) audio[i] = pcm[i] / 32768.f;
    if (whisper_full(ctx, p, audio.data(), n)) return -1;
    for (int i = 0; i < whisper_full_n_segments(ctx); ++i) {
        for (int j = 0; j < whisper_full_n_tokens(ctx, i); ++j) {
            if (whisper_full_get_token_id(ctx, i, j) >= whisper_token_eot(ctx)) continue;
            token(10 * whisper_full_get_token_t0(ctx, i, j),
                  10 * whisper_full_get_token_t1(ctx, i, j),
                  whisper_full_get_token_text(ctx, i, j));
        }
    }
    return 0;
}
