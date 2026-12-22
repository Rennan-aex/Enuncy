#pragma once

#include <cstdint>
#include <map>
#include <optional>
#include <string>

namespace enuncy {
using Id = std::uint64_t;
enum class Phase { idle, dictating, paused, reviewing, editing, pending, cancelled };
enum class Engine { speech, review };

struct Task {
    Id id, draft, version, begin_ms, end_ms;
    Engine engine;
    // Transcreve sem consultar o detector de fala. Só por pedido explícito.
    bool whole = false;
    bool operator==(const Task&) const = default;
};

struct Draft {
    Phase phase = Phase::idle;
    Id destination = 0;
    Id version = 0;
    std::string original, suggestion, editable;
    std::optional<Task> task;
};

struct SimulatedIntent {
    Id draft, destination, version;
    std::string text;
};

// O host serializa comandos e eventos. Destino zero indica perda de foco.
class Session {
public:
    explicit Session(bool require_pause, bool review = false)
        : require_pause_(require_pause), review_(review) {}

    const Draft& current() const { return drafts_.at(active_); }
    Id draft() const { return active_; }
    std::optional<Task> pending(Id draft) const { return drafts_.at(draft).task; }
    bool select(Id draft);
    void start(Id now_ms);
    void pause(Id now_ms);
    void edit(std::string text);
    void resume(Id now_ms);
    // Repete a fala de um trecho que ainda não entrou no rascunho.
    bool retry(Id begin_ms, Id end_ms, bool whole = false);
    void cancel();
    void interrupt();
    std::optional<SimulatedIntent> confirm(Id now_ms);

    void focus_changed(Id destination);
    void frame(bool voiced);
    // Ausência de resultado indica falha do motor.
    std::optional<SimulatedIntent> complete(Task task, std::optional<std::string> result);

private:
    Draft& active() { return drafts_.at(active_); }
    void invalidate(Phase next);
    std::optional<SimulatedIntent> finish();

    bool require_pause_, review_;
    std::map<Id, Draft> drafts_{{1, Draft{}}};
    Id active_ = 1;
    Id focus_ = 0;
    Id next_task_ = 1;
    Id begin_ms_ = 0;
    bool voiced_ = false;
};
} // namespace enuncy
