#pragma once
#include "audio_queue.hpp"
#include "worker.hpp"

#include <condition_variable>

namespace enuncy {
constexpr std::size_t preview_step = 2 * sample_rate, preview_window = 6 * sample_rate;

// Decide quando pedir uma janela e qual resposta mostrar. Não conhece a sessão nem o bruto.
class Preview {
public:
    // Um trecho por vez. Respostas de outro trecho ou versão são recusadas.
    void begin(Id draft, Id version, Id begin_ms);
    void end() { *this = {}; }
    // Fim da janela mais recente ainda não pedida. Marcas perdidas não são repostas.
    std::optional<std::size_t> due(std::uint64_t samples);
    PreviewKey key() const { return key_; }
    // Substitui a prévia inteira. Falso se for antiga ou de outro trecho.
    bool accept(PreviewReply reply);
    void fail();
    bool active() const { return active_; }
    bool failed() const { return failed_; }
    const std::string& text() const { return text_; }
    Id sequence() const { return shown_; }

private:
    // A sequência é a da última janela pedida.
    PreviewKey key_{};
    Id shown_ = 0;
    std::string text_;
    bool active_ = false, failed_ = false;
};

// Entre a thread do host e a do auxiliar preparado. Guarda no máximo um pedido e uma resposta.
class PreviewFeed {
public:
    // Substitui o pedido que ainda não começou.
    void offer(PreviewWindow window);
    std::optional<PreviewReply> take();
    // Pausa. Interrompe a prévia e conserva o auxiliar para a transcrição integral.
    void settle();
    // Cancelamento. O auxiliar será encerrado sem espera.
    void drop();
    bool dropped() const { return drop_.stop_requested(); }
    // Encerra a prévia do trecho com aviso.
    void refuse();
    bool failed() const;
    // Atende pedidos até a pausa. Falso se o auxiliar não serve mais para o trecho.
    bool serve(Transcriber& speech);

private:
    mutable std::mutex mutex_;
    std::condition_variable_any ready_;
    std::optional<PreviewWindow> waiting_;
    std::optional<PreviewReply> reply_;
    std::stop_source pause_, drop_;
    bool failed_ = false;
};
} // namespace enuncy
