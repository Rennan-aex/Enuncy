// DLL falsa com a interface do llama.cpp. Uma cópia por nome, todas com o mesmo comportamento. Nenhum peso.
#include <windows.h>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>
#pragma warning(push, 0)
#include "llama.h"
#pragma warning(pop)

namespace {
std::wstring variable(const wchar_t* name) {
    wchar_t value[2048]{};
    GetEnvironmentVariableW(name, value, 2048);
    return value;
}
bool mode(const wchar_t* name) { return variable(L"ENUNCY_LLAMA") == name; }
std::string bytes(const std::wstring& text) {
    std::string result(text.size() * 3, '\0');
    result.resize(WideCharToMultiByte(CP_UTF8, 0, text.data(), int(text.size()), result.data(), int(result.size()), nullptr, nullptr));
    return result;
}
// Avisa o teste e pode esperar por ele, para a interrupção cair sempre no mesmo ponto.
void signal(const wchar_t* name) {
    if (const auto event = OpenEventW(EVENT_MODIFY_STATE, FALSE, (variable(L"ENUNCY_LLAMA_EVENTS") + name).c_str())) {
        SetEvent(event);
        CloseHandle(event);
    }
}

ggml_log_callback logger = nullptr;
void log(const char* text) { if (logger) logger(GGML_LOG_LEVEL_INFO, text, nullptr); }
bool is_file(const char* path) {
    // Só um caminho UTF-8 correto abre uma pasta com acentos.
    wchar_t wide[1024]{};
    return MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, path, -1, wide, 1024) && GetFileAttributesW(wide) != INVALID_FILE_ATTRIBUTES;
}

// Um byte por token. O fim da resposta é o 256.
constexpr llama_token finish = 256;
std::string prompt, answer;
std::size_t next = 0;
int fed = 0;
bool frozen = true;
} // namespace

struct llama_model { int unused; };
struct llama_context { int calls; };
struct llama_batch_ext {
    std::vector<llama_token> tokens;
    std::vector<llama_pos> places;
    std::vector<bool> outputs;
};

// O texto do ditado dentro do pedido, sem as barras do JSON.
static std::string dictated() {
    const std::string begin = "{\"ditado\": \"", end = "\"}<|im_end|>\n<|im_start|>assistant\n";
    const auto at = prompt.find(begin);
    if (at == prompt.npos || !prompt.ends_with(end) || !prompt.starts_with("<|im_start|>system\nRevise um ditado") ||
        prompt.find("copie-o.<|im_end|>\n<|im_start|>user\n{") == prompt.npos) return "pedido incorreto";
    std::string text;
    for (auto i = at + begin.size(); i < prompt.size() - end.size(); ++i) {
        if (prompt.compare(i, 4, "\\u00") == 0) { text += static_cast<char>(std::stoi(prompt.substr(i + 4, 2), nullptr, 16)); i += 5; }
        else if (prompt[i] == '\\') { ++i; text += prompt[i] == 'n' ? '\n' : prompt[i] == 't' ? '\t' : prompt[i]; }
        else text += prompt[i];
    }
    return text;
}
static void prepare() {
    next = 0;
    const auto fixed = variable(L"ENUNCY_LLAMA_ANSWER");
    answer = !frozen ? "parâmetros incorretos" : fixed.empty() ? dictated() : bytes(fixed);
    if (mode(L"blank")) answer = " \n";
    if (mode(L"utf8")) answer = "texto \xC3";
}

extern "C" {
void llama_log_set(ggml_log_callback callback, void*) { logger = callback; }
const char* llama_version(void) { return mode(L"version") ? "1.1.0" : "1.2.0-dev"; }
ggml_backend_reg_t ggml_backend_load(const char* path) {
    // Como mensagens de uma biblioteca nativa, por fora do registro.
    std::printf("mensagem solta do motor\n");
    std::fflush(stdout);
    DWORD done{};
    WriteFile(GetStdHandle(STD_OUTPUT_HANDLE), "nativo", 6, &done, nullptr);
    if (!is_file(path) || (mode(L"nocuda") && std::strstr(path, "ggml-cuda"))) return nullptr;
    return reinterpret_cast<ggml_backend_reg_t>(1);
}
ggml_backend_dev_t ggml_backend_dev_by_type(enum ggml_backend_dev_type type) {
    if (type == GGML_BACKEND_DEVICE_TYPE_GPU && mode(L"nogpu")) return nullptr;
    return reinterpret_cast<ggml_backend_dev_t>(1);
}
void llama_backend_init(void) {}

llama_model_params llama_model_default_params(void) { return {}; }
llama_model* llama_model_load_from_file(const char* path, llama_model_params p) {
    if (!is_file(path) || p.n_gpu_layers != 99 || !p.progress_callback || mode(L"broken")) return nullptr;
    if (mode(L"load_memory")) {
        log("ggml_backend_cuda_buffer_type_alloc_buffer: allocating 2375.91 MiB on device 0: cudaMalloc failed: out of memory\n");
        return nullptr;
    }
    if (mode(L"die")) ExitProcess(3);
    signal(L"load");
    for (int i = 0; mode(L"slow_load") && i < 1000; ++i) {
        if (!p.progress_callback(i / 1000.f, p.progress_callback_user_data)) { signal(L"stopped"); return nullptr; }
        Sleep(5);
    }
    if (!p.progress_callback(1, p.progress_callback_user_data)) return nullptr;
    log(mode(L"halfway") ? "load_tensors: offloaded 20/37 layers to GPU\n" : mode(L"cpu") ? "load_tensors: offloaded 0/37 layers to GPU\n" :
        "load_tensors: offloaded 37/37 layers to GPU\n");
    return new llama_model{};
}
void llama_model_free(llama_model* model) { delete model; }
const char* llama_model_chat_template(const llama_model*, const char*) { return mode(L"template") ? "outro" : "<|im_start|>"; }
int32_t llama_model_n_layer(const llama_model*) { return 36; }
int32_t llama_model_n_head_kv(const llama_model*) { return 8; }
const llama_vocab* llama_model_get_vocab(const llama_model*) { return reinterpret_cast<const llama_vocab*>(1); }

llama_context_params llama_context_default_params(void) { return {}; }
llama_context* llama_init_from_model(llama_model*, llama_context_params p) {
    if (mode(L"context_memory")) { log("ggml_gallocr_reserve_n_impl: failed to allocate CUDA0 buffer of size 1\n"); return nullptr; }
    frozen = p.n_ctx == 4096 && p.n_batch == 512 && p.n_ubatch == 128 && p.n_threads == 4 && p.n_threads_batch == 4 && p.offload_kqv && p.op_offload;
    return new llama_context{};
}
void llama_free(llama_context* context) { signal(L"freed"); delete context; }
llama_memory_t llama_get_memory(const llama_context*) { return reinterpret_cast<llama_memory_t>(1); }
void llama_memory_clear(llama_memory_t, bool data) { if (data) { prompt.clear(); fed = 0; } }

int32_t llama_tokenize(const llama_vocab*, const char* text, int32_t size, llama_token* tokens, int32_t most, bool special, bool) {
    if (special || size > most) return -size;
    for (int i = 0; i < size; ++i) tokens[i] = static_cast<unsigned char>(text[i]);
    return size;
}
int32_t llama_token_to_piece(const llama_vocab*, llama_token token, char* piece, int32_t size, int32_t, bool) {
    if (size < 1) return -1;
    *piece = static_cast<char>(token);
    return 1;
}
bool llama_vocab_is_eog(const llama_vocab*, llama_token token) { return token == finish; }

llama_batch_ext* llama_batch_ext_init(llama_context*) { return new llama_batch_ext{}; }
void llama_batch_ext_free(llama_batch_ext* batch) { delete batch; }
void llama_batch_ext_clear(llama_batch_ext* batch) { *batch = {}; }
int32_t llama_batch_ext_add_token(llama_batch_ext* batch, llama_seq_id, llama_token id) {
    if (batch->tokens.size() == 512) return -1;
    batch->tokens.push_back(id);
    batch->places.push_back(-1);
    batch->outputs.push_back(false);
    return int32_t(batch->tokens.size() - 1);
}
bool llama_batch_ext_set_pos(llama_batch_ext* batch, int32_t index, const llama_pos* place) { batch->places[index] = *place; return true; }
bool llama_batch_ext_set_output_logits(llama_batch_ext* batch, int32_t index, bool value) { batch->outputs[index] = value; return true; }
int32_t llama_process(llama_context*, llama_process_type type, llama_batch_ext* batch) {
    if (type != LLAMA_PROCESS_TYPE_DECODE || batch->tokens.empty() || !batch->outputs.back()) return -1;
    // Cada posição vem depois da anterior.
    for (std::size_t i = 0; i < batch->tokens.size(); ++i) if (batch->places[i] != fed++) return -1;
    if (mode(L"run_fail")) return -3;
    if (mode(L"run_memory")) { log("ggml_cuda: out of memory\n"); return -2; }
    // Antes do primeiro token gerado, tudo é pedido.
    if (!next) for (const auto token : batch->tokens) prompt += static_cast<char>(token);
    return 0;
}

llama_sampler* llama_sampler_init_greedy(void) { next = 0; return new llama_sampler{}; }
void llama_sampler_free(llama_sampler* sampler) { delete sampler; }
llama_token llama_sampler_sample(llama_sampler*, llama_context*, int32_t index) {
    if (index != -1) return finish;
    if (!next) prepare();
    // Uma geração sem fim, como a de um modelo que se repete.
    if (mode(L"endless") || mode(L"slow")) {
        if (++next == 3) signal(L"token");
        if (mode(L"slow")) Sleep(5);
        return 'a';
    }
    if (next == answer.size()) return finish;
    return static_cast<unsigned char>(answer[next++]);
}
}
