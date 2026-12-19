// Adaptador em processo, sem servidor ou ferramentas.
#include "llama.h"
#include <cstring>
#include <algorithm>
#include <memory>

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
    if (llama_model_n_layer(modelo) > 36 || llama_model_n_head_kv(modelo) > 8) return 5;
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

extern "C" __declspec(dllexport) const char *formato() {
    return llama_model_chat_template(modelo, nullptr);
}

extern "C" __declspec(dllexport) int gerar(const char *prompt, char *saida, int capacidade) {
    llama_memory_clear(llama_get_memory(ctx), true);
    auto v = llama_model_get_vocab(modelo);
    llama_token tokens[4096];
    int n = llama_tokenize(v, prompt, strlen(prompt), tokens, 4096, false, true);
    if (n <= 0 || n > 3584) return -1;
    std::unique_ptr<llama_batch_ext, decltype(&llama_batch_ext_free)>
        lote(llama_batch_ext_init(ctx), llama_batch_ext_free);
    if (!lote) return -2;
    auto processar = [&](const llama_token *entrada, int tamanho, int offset) {
        llama_batch_ext_clear(lote.get());
        for (int j = 0; j < tamanho; ++j) {
            int idx = llama_batch_ext_add_token(lote.get(), 0, entrada[j]);
            llama_pos pos = offset + j;
            if (idx < 0 || !llama_batch_ext_set_pos(lote.get(), idx, &pos) ||
                !llama_batch_ext_set_output_logits(lote.get(), idx, j == tamanho - 1)) return false;
        }
        return llama_process(ctx, LLAMA_PROCESS_TYPE_DECODE, lote.get()) == 0;
    };
    for (int i = 0; i < n; i += 512) {
        if (!processar(tokens+i, std::min(512, n-i), i)) return -2;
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
        if (k < 0 || !processar(&t, 1, n+i)) {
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
