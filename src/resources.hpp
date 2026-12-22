#pragma once
#include "preview.hpp"
#include <future>
#include <mutex>

namespace enuncy {
struct Memory {
    std::optional<Id> ram, vram;
};
enum class Margin { sufficient, insufficient, unknown };
Memory available_memory();
std::optional<Id> dedicated_usage(unsigned long pid);
Margin margin(Memory available, Id ram_mib, Id vram_mib);

class Idle {
    std::optional<Id> since_;
    bool manual_ = false;
public:
    void request() { manual_ = true; }
    bool release(Id now_ms, int seconds, bool busy, bool loaded) {
        if (busy) {
            since_.reset();
            return false;
        }
        if (!loaded) {
            manual_ = false;
            since_.reset();
            return false;
        }
        if (!since_) since_ = now_ms;
        if (!manual_ && (seconds < 0 || now_ms - *since_ < Id(seconds) * 1000)) return false;
        manual_ = false;
        since_.reset();
        return true;
    }
};

class Resources {
public:
    explicit Resources(Memory (*probe)() = available_memory) : probe_(probe) {}
    Response run(Task task, const std::string& text, std::stop_token stop, unsigned timeout,
                 const Audio& audio = {});
    // Cria o auxiliar de fala e inicia a carga em outra thread. Não espera.
    // Com previews, o mesmo auxiliar atende janelas até a pausa.
    void prepare(bool previews = false);
    // Substitui a janela que ainda espera. Sem efeito no modo direto.
    void offer(PreviewWindow window);
    std::optional<PreviewReply> reply();
    bool preview_failed();
    // Interrompe a prévia antes da drenagem. Não espera.
    void settle();
    // Encerra o auxiliar preparado que ainda não recebeu um trecho. Não espera.
    void discard();
    void request() { idle_.request(); }
    // Enquanto há trabalho só a fila de revisão pode acessar reviewer_.
    bool maintain(Id now, int seconds, bool busy);
private:
    Memory (*probe_)();
    // prepare e discard usam a thread do host. run retira o auxiliar na fila de fala.
    std::mutex mutex_;
    std::future<Transcriber> prepared_;
    std::shared_ptr<PreviewFeed> feed_;
    std::future<void> closing_;
    Reviewer reviewer_;
    Idle idle_;
    std::future<bool> releasing_;
};
} // namespace enuncy
