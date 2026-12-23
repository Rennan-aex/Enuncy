#pragma once

#include "document.hpp"

#include <cstdint>
#include <map>
#include <optional>
#include <string>
#include <vector>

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

// Um intervalo entre início ou retomada e pausa. A posição na lista é a ordem da fala.
struct Segment {
    // Muda a cada repetição. Um retorno só entra se coincidir por inteiro.
    Task task;
    std::string text{};
    bool waiting = true;
    // Verdadeiro quando o texto entrou no editável e nenhuma troca integral veio depois.
    bool shown = false;
    // Lugar em que foi ditado. Continua reservado depois de uma falha, para repetir.
    Id slot = 0;
};

struct Draft {
    Phase phase = Phase::idle;
    Id destination = 0;
    Id version = 0;
    std::string original, suggestion, editable;
    // A tarefa pendente mais recente. Outros trechos podem estar em segments.
    std::optional<Task> task;
    std::vector<Segment> segments;
    // Texto com cursor, histórico, lugares reservados e destaques. editable é a cópia em UTF-8.
    Document document;
    // Um trecho falhou ou veio sem fala desde a última decisão. Impede confirmar enquanto houver espera.
    bool notice = false;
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
    // Falso para retorno repetido, cancelado, substituído ou de outra versão.
    bool expects(const Task& task) const;
    // Texto do último trecho do rascunho, usado na revisão.
    std::string latest(Id draft) const;
    bool select(Id draft);
    void start(Id now_ms);
    // Verdadeiro se o trecho tem fala e aguarda transcrição.
    bool pause(Id now_ms);
    // Substitui o texto inteiro. Trechos pendentes entram só no original.
    void edit(std::string text);
    // Edições por intervalo. Trechos pendentes conservam o lugar. Recusadas durante a gravação.
    bool replace(Range range, std::wstring_view text, bool typed = false);
    // Lugar do trecho em gravação, que não acompanha o cursor.
    std::optional<Range> dictating_at() const {
        return current().phase == Phase::dictating ? current().document.reserved(slot_) : std::nullopt;
    }
    bool restore(Id highlight);
    bool undo();
    bool redo();
    // O próximo ditado entra aqui. Não muda o texto nem a confirmação.
    bool select_text(Range range);
    // Mostra uma sugestão no texto atual. Recusada depois do pedido de confirmação.
    std::optional<Id> suggest(Range range, std::wstring_view original, std::wstring_view suggestion);
    // Não espera os trechos anteriores, que continuam válidos.
    // seen indica que a pessoa já podia ver os avisos anteriores.
    void resume(Id now_ms, bool seen = true);
    // Repete a fala de um trecho que ainda não entrou no rascunho, na posição original.
    bool retry(Id begin_ms, Id end_ms, bool whole = false);
    void cancel();
    // Encerra só o trecho em gravação.
    void abandon();
    // Encerra a gravação e todas as tarefas do rascunho atual.
    void interrupt();
    // Um erro exige nova confirmação, mesmo com texto aproveitado.
    void hold(Id draft);
    std::optional<SimulatedIntent> confirm(Id now_ms);

    void focus_changed(Id destination);
    void frame(bool voiced);
    // Encerra uma revisão dispensada. Não é falha e não revoga a confirmação, que nunca usa a sugestão.
    std::optional<SimulatedIntent> waive(Task review);
    // Ausência de resultado indica falha do motor.
    std::optional<SimulatedIntent> complete(Task task, std::optional<std::string> result);

private:
    Draft& active() { return drafts_.at(active_); }
    void invalidate(Phase next);
    bool editing() const { return current().phase != Phase::idle && current().phase != Phase::dictating; }
    bool changed(bool done);
    static void refresh(Draft& draft);
    std::optional<SimulatedIntent> finish();

    bool require_pause_, review_;
    std::map<Id, Draft> drafts_{{1, Draft{}}};
    Id active_ = 1;
    Id focus_ = 0;
    Id next_task_ = 1;
    Id begin_ms_ = 0;
    // Lugar do trecho em gravação.
    Id slot_ = 0;
    bool voiced_ = false;
};
} // namespace enuncy
