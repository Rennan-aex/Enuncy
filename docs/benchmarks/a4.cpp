// Adaptador em processo, sem servidor ou ferramentas.
#include "llama.h"
#include <cstring>
#include <string>

static llama_model *modelo;
static llama_context *ctx;

extern "C" __declspec(dllexport) int abrir(const char *arquivo, int camadas, const char *dir) {
    ggml_backend_load_all_from_path(dir);
    llama_backend_init();
    if (camadas && !ggml_backend_dev_by_name("CUDA0")) return 1;
    auto m = llama_model_default_params();
    m.n_gpu_layers = camadas;
    modelo = llama_model_load_from_file(arquivo, m);
    if (!modelo) return 2;
    auto formato = llama_model_chat_template(modelo, nullptr);
    if (!formato || !strstr(formato, "<|im_start|>")) return 3;
    auto c = llama_context_default_params();
    c.n_ctx = 4096;
    c.n_batch = 512;
    c.n_ubatch = 128;
    c.n_threads = c.n_threads_batch = 4;
    c.offload_kqv = camadas != 0;
    c.op_offload = camadas != 0;
    ctx = llama_init_from_model(modelo, c);
    return ctx ? 0 : 4;
}

extern "C" __declspec(dllexport) int gerar(const char *prompt, char *saida, int capacidade) {
    llama_memory_clear(llama_get_memory(ctx), true);
    auto v = llama_model_get_vocab(modelo);
    llama_token tokens[4096];
    int n = llama_tokenize(v, prompt, strlen(prompt), tokens, 4096, false, true);
    if (n <= 0 || n > 3584) return -1;
    for (int i = 0; i < n; i += 512) {
        if (llama_decode(ctx, llama_batch_get_one(tokens+i, std::min(512, n-i)))) return -2;
    }
    auto s = llama_sampler_init_greedy();
    int pos = 0, resultado = -3;
    for (int i = 0; i < 512; ++i) {
        auto t = llama_sampler_sample(s, ctx, -1);
        if (llama_vocab_is_eog(v, t)) {
            saida[pos] = 0;
            resultado = i;
            break;
        }
        int k = llama_token_to_piece(v, t, saida+pos, capacidade-pos-1, 0, false);
        if (k < 0 || llama_decode(ctx, llama_batch_get_one(&t, 1))) {
            resultado = -2;
            break;
        }
        pos += k;
    }
    llama_sampler_free(s);
    return resultado;
}

extern "C" __declspec(dllexport) void fechar() {
    llama_free(ctx);
    llama_model_free(modelo);
    llama_backend_free();
}
