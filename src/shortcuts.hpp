#pragma once
#include "scheduler.hpp"
#include "resources.hpp"
#include "settings.hpp"
#include "host.hpp"
#include <string_view>
#include <utility>

namespace enuncy {
enum class Action : unsigned { start, pause, confirm, cancel };
// Trechos na fila de transcrição antes de recusar outra retomada. Com o que está em gravação,
// limita o áudio em memória a quatro vezes dez minutos.
constexpr std::size_t piece_limit = 3;

struct Keys {
    decltype(&RegisterHotKey) bind = RegisterHotKey;
    decltype(&UnregisterHotKey) release = UnregisterHotKey;
};

// O mesmo que status(), em partes, para a janela do editor.
struct Situation {
    // Há um ditado aberto, mesmo com os atalhos suspensos pelo Windows.
    bool active = false, conflict = false;
    bool opening = false, stopping = false, limited = false, silent = false, waived = false;
    CaptureError capture = CaptureError::none;
    Failure failure = Failure::none;
    // Fala retida sem texto, em milissegundos.
    Id retained_ms = 0;
    bool retained = false;
    // Início do trecho em gravação.
    Id begin_ms = 0;
};

class Shortcuts {
public:
    explicit Shortcuts(Keys keys = {}, Memory (*probe)() = available_memory,
                       SpeechSetup setup = {})
        : resources_(probe, std::move(setup)), scheduler_([this](Task task, const std::string& input,
                                              std::stop_token stop, unsigned timeout,
                                              const Audio& audio) {
            return resources_.run(task, input, stop, timeout, audio);
        }), keys_(keys) {}
    void suspend();
    void wake();
    void unload() { resources_.request(); }
    bool maintain(Id now);
    // Troca os quadros fictícios por uma fonte real ou de teste.
    void use_source(SourceFactory factory, CaptureLimits limits = {}) {
        capture_ = std::make_unique<Capture>(std::move(factory), limits);
    }
    const Capture* capture() const { return capture_.get(); }
    // Fecha a fonte e conserva o rascunho.
    void interrupt(CaptureError error);
    // Retomada pedida enquanto o trecho anterior ainda drena. A fonte abre assim que ele fechar.
    bool resuming() const { return resume_.has_value(); }
    // Desiste dessa retomada e conserva o trecho que drena.
    void stay() { resume_.reset(); }
    // Algum trecho sem texto aguarda repetição ou descarte. Só fica em memória.
    bool retained() const { return find(Piece::State::failed) != nullptr; }
    // Descarta todos os trechos sem texto. Os que ainda transcrevem continuam.
    void discard();
    // O detector não encontrou voz em um trecho. O áudio fica até a próxima decisão.
    bool omitted() const { return find(Piece::State::silent) != nullptr; }
    // O detector errou ou pode ter errado. A pessoa decide se transcreve mesmo assim.
    bool recoverable() const;
    // Transcreve esses trechos inteiros sem consultar o detector.
    void recover();
    // preload cria o auxiliar de fala ao abrir a fonte, em paralelo à captura.
    void use_workers(bool review, bool preload = false) {
        external_ = true;
        review_ = review;
        preload_ = preload;
    }
    // Prévia durante a fala, com o auxiliar preparado. Vale a partir do próximo trecho.
    void use_preview(bool enabled) { previews_ = enabled; }
    // Só para exibição. Vazia fora da gravação e nunca entra no rascunho.
    const Preview& preview() const { return preview_; }
    // Edições da janela. Falso se o rascunho não aceita mudança agora, como durante a gravação.
    bool editable() const;
    bool replace(Range range, std::wstring_view text, bool typed) { return editable() && session_.replace(range, text, typed); }
    bool undo() { return editable() && session_.undo(); }
    bool redo() { return editable() && session_.redo(); }
    // O próximo ditado entra aqui. Vale também durante a gravação, sem mover o trecho em curso.
    bool select(Range range) { return active_ && session_.select_text(range); }
    std::optional<Range> dictating_at() const { return session_.dictating_at(); }
    // Tecla que leva o foco ao editor, só com ditado aberto. Ocupada por outro programa, o ditado segue sem ela.
    void use_summon(bool enabled) { summon_ = enabled; }
    bool summoned(WPARAM id, LPARAM key) const;
    // Texto direto para leitura, só entre uma pausa e a próxima gravação, confirmação ou saída.
    std::string_view transcript() const {
        const auto phase = session_.current().phase;
        return phase == Phase::dictating || phase == Phase::idle || phase == Phase::cancelled ?
            std::string_view{} : session_.current().original;
    }
    const Draft& draft() const { return session_.current(); }
    bool busy() const { return scheduler_.busy() || (capture_ && capture_->engaged()); }
    // Recebe cada resultado antes da sessão, só para medir em bancada.
    void observe(std::function<void(const Scheduler::Completion&)> observer) { observer_ = std::move(observer); }
    void poll(Id focus);
    void enable(HWND window, const Settings& settings);
    void disable();
    std::optional<Action> mouse(unsigned button, bool ctrl, bool other) const;
    std::optional<Action> keyboard(WPARAM id, LPARAM key) const;
    void execute(Action action, Id focus, Id now);
    const wchar_t* status() const;
    Situation situation() const;
    // Entrega uma vez o texto da última confirmação, para a janela se despedir dele.
    std::string take_confirmed() { return std::exchange(confirmed_, {}); }
    unsigned confirmations() const { return confirmations_; }
    unsigned generation() const { return generation_; }

private:
    // Trecho gravado cujo texto ainda não entrou no rascunho.
    struct Piece {
        enum class State { waiting, failed, silent };
        Task task;
        // Ausente no perfil sem fonte, que não tem o que repetir.
        Audio audio;
        State state = State::waiting;
        Failure failure = Failure::none;
    };
    const Piece* find(Piece::State state) const;
    void context(bool active);
    void release();
    void confirmed(SimulatedIntent intent);
    void forget() { pieces_.clear(); }
    void aim(Id focus);
    // Uma retomada adiada conserva os avisos que surgiram durante a espera.
    void resume(Id now, bool seen = true);
    // Repete os trechos escolhidos, na ordem da fala.
    template<class Choice> void repeat(bool whole, Choice choice);
    void settle(const Scheduler::Completion& done);
    // Encerra o auxiliar preparado, exceto se ele já pertence a um trecho na fila.
    void drop_prepared();
    void prepare();
    void reset_capture();
    void open_source();
    void listen();
    // Fim da fala. A drenagem e a transcrição integral não esperam uma prévia.
    void hush();
    // Entrega a tarefa recém-criada, com o áudio do trecho.
    std::optional<SimulatedIntent> advance(Audio audio = {});
    Audio current_audio() const;
    Resources resources_;
    Scheduler scheduler_;
    bool sleeping_ = false;
    bool external_ = false, review_ = false, preload_ = false, previews_ = false;
    Preview preview_;
    // Avisos desde a última decisão. Um trecho posterior com sucesso não os apaga.
    Failure failure_ = Failure::none;
    bool silent_ = false;
    // A última revisão foi dispensada por falta de memória.
    bool waived_ = false;
    std::function<void(const Scheduler::Completion&)> observer_;
    std::unique_ptr<Capture> capture_;
    CaptureError capture_error_ = CaptureError::none;
    // Instante da pausa pedida, aplicada à sessão após a drenagem.
    std::optional<Id> stopping_;
    bool confirm_ = false;
    // Instante da retomada pedida durante a drenagem.
    std::optional<Id> resume_;
    // O auxiliar deste trecho espera a fala anterior terminar. Só um motor por vez.
    bool prepare_ = false;
    // Na ordem da fala. A cópia do áudio dura até o bruto entrar no rascunho.
    std::vector<Piece> pieces_;
    Id begin_ = 0;
    bool limited_ = false;
    Keys keys_;
    HWND window_{};
    Settings settings_;
    Session session_{false};
    std::array<UINT, 4> registered_{};
    unsigned generation_ = 0, confirmations_ = 0;
    std::string confirmed_;
    bool enabled_ = false, active_ = false, conflict_ = false;
    bool summon_ = false, summoning_ = false;
};

// Cada botão conserva a decisão do primeiro down até o up, mesmo após mudar de contexto.
class Buttons {
public:
    template<class Queue>
    bool event(unsigned button, bool down, Queue queue) {
        auto& state = states_[button - 1];
        if (!down) {
            const bool consumed = state == State::consumed;
            state = State::up;
            return consumed;
        }
        if (state == State::up) state = queue() ? State::consumed : State::passed;
        return state == State::consumed;
    }
private:
    enum class State { up, passed, consumed };
    State states_[2]{};
};
} // namespace enuncy
