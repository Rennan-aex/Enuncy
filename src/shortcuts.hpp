#pragma once
#include "scheduler.hpp"
#include "resources.hpp"
#include "settings.hpp"
#include "host.hpp"

namespace enuncy {
enum class Action : unsigned { start, pause, confirm, cancel };

struct Keys {
    decltype(&RegisterHotKey) bind = RegisterHotKey;
    decltype(&UnregisterHotKey) release = UnregisterHotKey;
};

class Shortcuts {
public:
    explicit Shortcuts(Keys keys = {}, Memory (*probe)() = available_memory)
        : resources_(probe), scheduler_([this](Task task, const std::string& input,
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
    // Um trecho sem texto aguarda repetição ou descarte. Só fica em memória.
    bool retained() const { return audio_ && !session_.current().task; }
    void discard();
    // O detector não encontrou voz neste trecho. O áudio fica até a próxima decisão.
    bool omitted() const { return omitted_ && !session_.current().task; }
    // O detector errou ou pode ter errado. A pessoa decide se transcreve mesmo assim.
    bool recoverable() const { return omitted() || (retained() && failure_ == Failure::detector); }
    // Transcreve o trecho inteiro sem consultar o detector.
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
    const Draft& draft() const { return session_.current(); }
    bool busy() const { return scheduler_.busy() || (capture_ && capture_->engaged()); }
    void poll(Id focus);
    void enable(HWND window, const Settings& settings);
    void disable();
    std::optional<Action> mouse(unsigned button, bool ctrl, bool other) const;
    std::optional<Action> keyboard(WPARAM id, LPARAM key) const;
    void execute(Action action, Id focus, Id now);
    const wchar_t* status() const;
    unsigned confirmations() const { return confirmations_; }
    unsigned generation() const { return generation_; }

private:
    void context(bool active);
    void release();
    void confirmed();
    void forget();
    void reset_capture();
    void open_source();
    void listen();
    // Fim da fala. A drenagem e a transcrição integral não esperam uma prévia.
    void hush();
    std::optional<SimulatedIntent> advance();
    Resources resources_;
    Scheduler scheduler_;
    bool sleeping_ = false;
    bool external_ = false, review_ = false, preload_ = false, previews_ = false;
    Preview preview_;
    Failure failure_ = Failure::none;
    // O último trecho terminou sem voz detectada.
    bool silent_ = false;
    std::unique_ptr<Capture> capture_;
    CaptureError capture_error_ = CaptureError::none;
    // Instante da pausa pedida, aplicada à sessão após a drenagem.
    std::optional<Id> stopping_;
    bool confirm_ = false;
    // Cópia do trecho até o bruto entrar no rascunho.
    Audio audio_;
    // Cópia de um trecho sem voz detectada. Nunca coexiste com audio_.
    Audio omitted_;
    // A repetição mantém o pedido de dispensar o detector.
    bool whole_ = false;
    Id begin_ = 0, end_ = 0;
    bool limited_ = false;
    Keys keys_;
    HWND window_{};
    Settings settings_;
    Session session_{false};
    std::array<UINT, 4> registered_{};
    unsigned generation_ = 0, confirmations_ = 0;
    bool enabled_ = false, active_ = false, conflict_ = false;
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
