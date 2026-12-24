#pragma once
#include "audio_queue.hpp"
#include "worker.hpp"
#include <chrono>
#include <deque>
#include <future>
#include <functional>

namespace enuncy {
// Prazo desde a pausa. Reserva 40 s para uma carga fria, acima do pior caso da A5 mais 25%,
// e 5 s mais um quinto da duração para transcrever. Provisório até o ensaio com motor real.
constexpr unsigned speech_timeout(std::size_t samples) {
    return 45000 + static_cast<unsigned>(samples / (sample_rate / 200));
}

// Pior caso de D9: 2,3 s de carga e 8,5 s no maior trecho aceito. Na A5, com o PC ocupado, a primeira revisão chegou a 30,5 s.
// Nada espera por uma revisão, então o prazo só limita um motor travado.
constexpr unsigned review_timeout = 60000;

// Apenas a thread do host modifica filas e sessão.
class Scheduler {
    using Clock = std::chrono::steady_clock;
    struct Request {
        Task task;
        std::string input;
        Audio audio;
        Clock::time_point queued = Clock::now();
    };
public:
    struct Completion {
        Task task;
        Response response;
        Clock::duration queue, execution;
        // O que o filtro aceitou da sugestão, em posições do texto enviado ao revisor.
        std::vector<Revision> changes{};
        // O bruto entrou no rascunho ou o detector não encontrou voz.
        bool saved = false;
        std::optional<SimulatedIntent> intent{};
    };
    using Worker = std::function<decltype(run_worker)>;
    explicit Scheduler(Worker worker = run_worker) : worker_(std::move(worker)) {}
    ~Scheduler() { cancel_all(); }
    void cancel_all();
    bool busy() const;
    // Há uma fala válida em fila ou em execução.
    bool speaking() const;
    // Chamar após cada comando, inclusive antes de trocar de rascunho.
    // O áudio pertence à tarefa mais recente do rascunho atual. As anteriores já estão na fila.
    void sync(const Session& session, const Audio& audio = {});
    std::optional<Completion> poll(Session& session, const Audio& audio = {});

private:
    struct Lane {
        std::deque<Request> waiting;
        std::optional<Task> running;
        std::stop_source stop;
        std::future<Completion> result;
    };
    Lane speech_, review_;
    Worker worker_;
    void launch(Lane& lane);
};
} // namespace enuncy
