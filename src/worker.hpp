#pragma once
#include "session.hpp"
#include <cstdint>
#include <stop_token>
#include <memory>
#include <vector>

namespace enuncy {
// PCM mono de 16 bits a 16 kHz. O host e o envio em curso compartilham a mesma cópia.
using Audio = std::shared_ptr<const std::vector<std::int16_t>>;
enum class Failure { none, launch, protocol, disconnected, timeout, cancelled, engine, shutdown, resources, detector,
    // O motor não existe, ficou sem memória ou carregou fora do dispositivo pedido.
    missing, memory, device,
    // Só na revisão: texto que não cabe em uma vez e saída que não é uma revisão.
    length, invalid };
struct Response {
    Failure failure;
    std::string text{};
    // Última prévia descartável. Nunca substitui o texto.
    std::string preview{};
    // O detector examinou o trecho inteiro e não encontrou voz. Não é falha.
    bool silent = false;
};

// Identifica uma prévia pelo trecho, pela versão do rascunho e pela ordem da janela.
struct PreviewKey {
    Id draft, version, begin_ms, sequence;
    bool operator==(const PreviewKey&) const = default;
};
struct PreviewWindow {
    PreviewKey key;
    // Cópia do fim do áudio já capturado. O trecho inteiro continua no host.
    Audio audio;
};
struct PreviewReply {
    PreviewKey key;
    std::string text;
};

// Executável na pasta do host e seus argumentos, sem aspas.
struct Helper {
    std::wstring executable;
    std::vector<std::wstring> arguments{};
};
struct SpeechHelper : Helper {
    SpeechHelper(std::wstring name = L"enuncy_speech.exe", std::vector<std::wstring> list = {}) : Helper{std::move(name), std::move(list)} {}
};
struct ReviewHelper : Helper {
    ReviewHelper(std::wstring name = L"enuncy_review.exe", std::vector<std::wstring> list = {}) : Helper{std::move(name), std::move(list)} {}
};

// A fila de revisão tem acesso exclusivo até devolver o resultado ao host.
class Reviewer {
    struct State;
    std::shared_ptr<State> state_;
public:
    Reviewer() = default;
    Reviewer(Reviewer&&) = default;
    unsigned long pid() const;
    // helper só vale para um processo novo. O residente continua o mesmo.
    Response run(Task task, const std::string& input, std::stop_token stop, unsigned timeout_ms, const ReviewHelper& helper = {});
    bool release();
};

// Auxiliar de fala criado durante a captura. O motor carrega antes de haver tarefa.
// Vale para um trecho. Destruir encerra o processo. Usar fora da thread de mensagens.
class Transcriber {
    struct State;
    std::shared_ptr<State> state_;
public:
    bool launch(const SpeechHelper& helper = {});
    explicit operator bool() const { return state_ != nullptr; }
    // Uma janela por vez, antes de run. Texto vazio indica que não há prévia nova.
    // pause interrompe a inferência e conserva o processo. Após uma falha, descartar o objeto.
    Failure preview(const PreviewWindow& window, std::stop_token pause, std::stop_token drop, std::string& text);
    Response run(Task task, std::stop_token stop, unsigned timeout_ms, const Audio& audio);
};

// Executar fora da thread de mensagens. A cópia recebida pertence ao host.
// Texto com Failure::shutdown foi validado e deve ser guardado.
Response run_worker(Task task, const std::string& input, std::stop_token stop = {},
                    unsigned timeout_ms = 5000, const Audio& audio = {});
} // namespace enuncy
