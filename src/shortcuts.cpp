#include "shortcuts.hpp"
#include <algorithm>

namespace enuncy {
namespace {
UINT virtual_key(const std::string& name) {
    if (name == "Esc") return VK_ESCAPE;
    if (name == "F8") return VK_F8;
    if (name == "F9") return VK_F9;
    if (name == "F10") return VK_F10;
    if (name == "F11") return VK_F11;
    if (name == "F12") return VK_F12;
    return 0;
}
// Ctrl+F2. F2 já é a tecla de editar no Windows.
constexpr int summon_id = 5;
}

void Shortcuts::release() {
    for (int i = 0; i < 4; ++i) {
        if (registered_[i]) keys_.release(window_, i + 1);
        registered_[i] = 0;
    }
    if (summoning_) keys_.release(window_, summon_id);
    summoning_ = false;
    ++generation_;
}

bool Shortcuts::maintain(Id now) {
    return resources_.maintain(now, settings_.idle_seconds,
        busy() || session_.current().phase == Phase::dictating);
}

void Shortcuts::suspend() {
    if (sleeping_ || !enabled_) return;
    sleeping_ = true;
    release();
    enabled_ = false;
    scheduler_.cancel_all();
    reset_capture();
    session_.interrupt();
    // O áudio já gravado espera uma nova ação.
    std::erase_if(pieces_, [](const Piece& p) { return !p.audio; });
    for (auto& piece : pieces_)
        if (piece.state == Piece::State::waiting) {
            piece.state = Piece::State::failed;
            piece.failure = Failure::cancelled;
        }
    unload();
}

void Shortcuts::wake() {
    if (!sleeping_) return;
    sleeping_ = false;
    context(active_);
}

void Shortcuts::disable() {
    sleeping_ = false;
    unload();
    release();
    enabled_ = active_ = conflict_ = false;
    scheduler_.cancel_all();
    reset_capture();
    forget();
    limited_ = false;
    confirmed_.clear();
    session_.cancel();
    maintain(GetTickCount64());
}

void Shortcuts::enable(HWND window, const Settings& settings) {
    disable();
    window_ = window;
    settings_ = settings;
    if (!settings.suspended) context(false);
}

void Shortcuts::context(bool active) {
    release();
    active_ = active;
    enabled_ = true;
    for (int i = 0; i < 4; ++i) {
        if ((i != 0) != active) continue;
        const auto vk = virtual_key(settings_.shortcuts[i]);
        if (!vk) continue;
        if (!keys_.bind(window_, i + 1, MOD_NOREPEAT, vk)) {
            disable();
            conflict_ = true;
            return;
        }
        registered_[i] = vk;
    }
    if (active && summon_) summoning_ = keys_.bind(window_, summon_id, MOD_NOREPEAT | MOD_CONTROL, VK_F2) != FALSE;
}

bool Shortcuts::summoned(WPARAM id, LPARAM key) const {
    return summoning_ && id == summon_id && HIWORD(key) == VK_F2;
}

bool Shortcuts::editable() const {
    const auto phase = session_.current().phase;
    return active_ && phase != Phase::idle && phase != Phase::dictating && phase != Phase::cancelled;
}

std::optional<Action> Shortcuts::keyboard(WPARAM id, LPARAM key) const {
    if (id && id <= 4 && registered_[id - 1] && registered_[id - 1] == HIWORD(key))
        return static_cast<Action>(id - 1);
    return {};
}

std::optional<Action> Shortcuts::mouse(unsigned button, bool ctrl, bool other) const {
    if (!enabled_ || other) return {};
    const char* name = button == 1 ? (ctrl ? "Ctrl+Mouse4" : "Mouse4")
                                   : (ctrl ? "Ctrl+Mouse5" : "Mouse5");
    for (unsigned i = 0; i < 4; ++i)
        if ((i != 0) == active_ && settings_.shortcuts[i] == name)
            return static_cast<Action>(i);
    return {};
}

void Shortcuts::execute(Action action, Id focus, Id now) {
    if (!enabled_ || (action == Action::start) == active_) return;
    if (action == Action::start) {
        if (!focus) return;
        failure_ = Failure::none;
        silent_ = waived_ = false;
        forget();
        confirmed_.clear();
        limited_ = false;
        begin_ = now;
        session_ = Session(settings_.require_pause, review_);
        session_.focus_changed(focus);
        session_.start(now);
        if (!capture_) session_.frame(true);
        // Só abre a fonte depois de registrar o cancelamento.
        context(true);
        if (enabled_) open_source();
        return;
    }
    aim(focus);
    if (action == Action::cancel) {
        // Interrompe a fila antes do auxiliar preparado, para ela não criar outro.
        session_.cancel();
        scheduler_.sync(session_);
        reset_capture();
        forget();
        limited_ = false;
        context(false);
        return;
    }
    if (focus != session_.current().destination) return;
    if (capture_ && session_.current().phase == Phase::dictating) {
        if (action == Action::confirm) {
            // A retomada pedida já conta como gravação. Este comando só desiste dela.
            if (resume_ || (!stopping_ && settings_.require_pause)) {
                if (!settings_.require_pause) stay();
                return;
            }
            confirm_ = true;
        } else if (stopping_) {
            // Depois do limite automático, o comando pode ter sido uma pausa atrasada.
            if (confirm_ || limited_) return;
            if (resume_) stay();
            else if (pieces_.size() + 1 < piece_limit) resume_ = now;
            return;
        }
        if (!stopping_) {
            stopping_ = now;
            capture_->stop();
            hush();
        }
        return;
    }
    auto intent = std::optional<SimulatedIntent>{};
    if (retained()) {
        // Confirmar agora omitiria o trecho sem texto.
        if (action == Action::pause)
            repeat(false, [](const Piece& p) { return p.state == Piece::State::failed; });
        return;
    } else if (action == Action::pause) {
        if (session_.current().phase == Phase::dictating) session_.pause(now);
        else resume(now);
    } else if (action == Action::confirm) {
        intent = session_.confirm(now);
    }
    if (auto next = advance()) intent = std::move(next);
    if (intent) confirmed(std::move(*intent));
}

void Shortcuts::aim(Id focus) {
    session_.focus_changed(focus);
    // Sair do destino revoga também a confirmação que ainda espera a drenagem.
    if (focus != session_.current().destination) confirm_ = false;
}

void Shortcuts::resume(Id now, bool seen) {
    // Uma confirmação pendente já encerrou o ditado. Esc a desfaz.
    if (session_.current().phase == Phase::pending) return;
    // Os trechos sem voz já vistos saem ao retomar e não ocupam a fila.
    if (std::count_if(pieces_.begin(), pieces_.end(), [&](const Piece& p) {
            return !seen || p.state != Piece::State::silent; }) >= std::ptrdiff_t{piece_limit}) return;
    if (seen) {
        failure_ = Failure::none;
        silent_ = false;
        std::erase_if(pieces_, [](const Piece& p) { return p.state == Piece::State::silent; });
    }
    session_.resume(now, seen);
    if (session_.current().phase != Phase::dictating) return;
    waived_ = false;
    begin_ = now;
    limited_ = false;
    if (capture_) open_source();
    else session_.frame(true);
}

std::optional<SimulatedIntent> Shortcuts::advance(Audio audio) {
    const auto task = session_.current().task;
    if (!external_) return task ? session_.complete(*task, "teste ") : std::nullopt;
    if (task && task->engine == Engine::speech &&
        std::none_of(pieces_.begin(), pieces_.end(), [&](const Piece& p) { return p.task == *task; }))
        pieces_.push_back({*task, std::move(audio)});
    scheduler_.sync(session_, current_audio());
    return {};
}

Audio Shortcuts::current_audio() const {
    for (const auto& piece : pieces_)
        if (piece.task == session_.current().task) return piece.audio;
    return {};
}

const Shortcuts::Piece* Shortcuts::find(Piece::State state) const {
    const auto it = std::find_if(pieces_.begin(), pieces_.end(),
                                 [&](const Piece& p) { return p.state == state; });
    return it == pieces_.end() ? nullptr : &*it;
}

template<class Choice>
void Shortcuts::repeat(bool whole, Choice choice) {
    for (auto& piece : pieces_) {
        if (!choice(piece)) continue;
        const auto& old = piece.task;
        // A repetição mantém o pedido de dispensar o detector.
        if (!session_.retry(old.begin_ms, old.end_ms, whole || old.whole)) continue;
        piece = {*session_.current().task, std::move(piece.audio)};
        failure_ = Failure::none;
        silent_ = omitted();
        advance();
    }
}

void Shortcuts::discard() {
    if (!retained() && !omitted()) return;
    std::erase_if(pieces_, [](const Piece& p) { return p.state != Piece::State::waiting; });
    failure_ = Failure::none;
    silent_ = false;
}

bool Shortcuts::recoverable() const {
    return session_.current().phase != Phase::dictating && std::any_of(pieces_.begin(), pieces_.end(), [](const Piece& p) {
        return p.state == Piece::State::silent || p.failure == Failure::detector;
    });
}

void Shortcuts::recover() {
    if (enabled_) repeat(true, [](const Piece& p) {
        return p.state == Piece::State::silent || p.failure == Failure::detector;
    });
}

void Shortcuts::drop_prepared() {
    prepare_ = false;
    if (!scheduler_.speaking()) resources_.discard();
}

void Shortcuts::reset_capture() {
    if (capture_) capture_->cancel();
    preview_.end();
    drop_prepared();
    capture_error_ = CaptureError::none;
    stopping_.reset();
    confirm_ = false;
    resume_.reset();
}

void Shortcuts::open_source() {
    if (!capture_) return;
    reset_capture();
    // Sem o motor, a pessoa falaria em vão.
    if (!resources_.present()) return interrupt(CaptureError::engine);
    capture_->start();
    if (capture_->view().state == CaptureState::failed) interrupt(capture_->view().error);
    // A captura começa antes da carga.
    else if (external_ && preload_) {
        prepare_ = true;
        prepare();
    }
}

void Shortcuts::prepare() {
    if (!prepare_ || scheduler_.speaking()) return;
    prepare_ = false;
    resources_.prepare(previews_);
    if (previews_) preview_.begin(session_.draft(), session_.current().version, begin_);
}

void Shortcuts::hush() {
    prepare_ = false;
    preview_.end();
    resources_.settle();
}

void Shortcuts::interrupt(CaptureError error) {
    if (session_.current().phase != Phase::dictating) return;
    reset_capture();
    capture_error_ = error;
    // Os trechos anteriores continuam na transcrição.
    session_.abandon();
}

void Shortcuts::listen() {
    if (!capture_ || !capture_->active()) return;
    const auto before = capture_->view().samples;
    const auto& view = capture_->poll();
    if (view.samples > before) session_.frame(true);
    if (view.limited) {
        limited_ = true;
        // A pausa acontece no fim do áudio aceito.
        if (!stopping_) stopping_ = begin_ + view.samples * 1000 / sample_rate;
        hush();
    }
    prepare();
    if (preview_.active()) {
        if (const auto end = preview_.due(view.samples)) {
            const auto begin = *end > preview_window ? *end - preview_window : 0;
            if (auto audio = capture_->copy(begin, *end)) resources_.offer({preview_.key(), std::move(audio)});
        }
        if (auto reply = resources_.reply()) preview_.accept(std::move(*reply));
        if (resources_.preview_failed()) preview_.fail();
    }
    if (view.state == CaptureState::failed) {
        interrupt(view.error);
    } else if (view.state == CaptureState::done && stopping_) {
        const auto paused = *stopping_;
        const bool confirm = confirm_;
        const auto next = resume_;
        auto audio = capture_->take();
        stopping_.reset();
        confirm_ = false;
        resume_.reset();
        if (session_.pause(paused)) {
            // Um trecho retido exige decisão antes de confirmar.
            if (confirm && !retained()) session_.confirm(paused);
            // O auxiliar preparado segue para a transcrição.
            if (auto intent = advance(std::move(audio))) confirmed(std::move(*intent));
        } else {
            // Sem áudio neste trecho, não confirma o texto anterior.
            drop_prepared();
        }
        if (next) resume(*next, false);
    }
}

void Shortcuts::confirmed(SimulatedIntent intent) {
    confirmed_ = std::move(intent.text);
    ++confirmations_;
    forget();
    context(false);
}

void Shortcuts::settle(const Scheduler::Completion& done) {
    waived_ = done.task.engine == Engine::review && done.response.failure == Failure::resources;
    if (waived_) return;
    if (done.response.failure != Failure::none) failure_ = done.response.failure;
    if (done.response.silent) silent_ = true;
    const auto it = std::find_if(pieces_.begin(), pieces_.end(),
                                 [&](const Piece& p) { return p.task == done.task; });
    if (it == pieces_.end()) return;
    if ((done.saved && !done.response.silent) || !it->audio) {
        pieces_.erase(it);
        return;
    }
    // Uma omissão do detector não pode apagar a fala.
    it->state = done.saved ? Piece::State::silent : Piece::State::failed;
    it->failure = done.response.failure;
}

void Shortcuts::poll(Id focus) {
    aim(focus);
    listen();
    if (auto done = scheduler_.poll(session_, current_audio())) {
        if (observer_) observer_(*done);
        settle(*done);
        if (done->intent) confirmed(std::move(*done->intent));
    }
}

Situation Shortcuts::situation() const {
    Situation now;
    now.active = active_;
    now.conflict = conflict_;
    now.opening = resume_ || (!stopping_ && capture_ && capture_->active() && capture_->view().state == CaptureState::opening);
    now.stopping = stopping_ && !resume_;
    now.limited = limited_;
    now.silent = silent_;
    now.waived = waived_;
    now.capture = capture_error_;
    now.failure = failure_;
    now.begin_ms = begin_;
    for (const auto& piece : pieces_) {
        if (piece.state != Piece::State::failed) continue;
        if (!now.retained) now.failure = piece.failure;
        now.retained = true;
        now.retained_ms += piece.task.end_ms - piece.task.begin_ms;
    }
    return now;
}

const wchar_t* Shortcuts::status() const {
    const bool dictating = session_.current().phase == Phase::dictating;
    if (capture_ && !dictating && capture_->engaged()) return L"Fechando microfone";
    if (conflict_) return L"Conflito de teclado — atalhos desativados";
    if (!enabled_) return L"Atalhos suspensos";
    if (!active_) return L"Repouso";
    // O microfone aberto tem precedência sobre avisos de trechos anteriores.
    if (dictating) {
        if (!capture_) return L"Ditando";
        if (resume_) return L"Retomando microfone";
        if (stopping_) return L"Finalizando captura";
        if (capture_->view().state == CaptureState::opening) return L"Abrindo microfone";
        return retained() || silent_ || failure_ != Failure::none ?
            L"Gravando — confira o trecho anterior" : L"Gravando";
    }
    if (const auto* piece = find(Piece::State::failed)) switch (piece->failure) {
    case Failure::detector: return L"Falha na detecção de fala — repita ou descarte o trecho";
    case Failure::missing: return L"Motor de fala ausente — repita ou descarte o trecho";
    case Failure::memory: return L"Motor de fala sem memória — repita ou descarte o trecho";
    case Failure::device: return L"Placa de vídeo indisponível — repita ou descarte o trecho";
    case Failure::resources: return L"Sem margem de memória — repita ou descarte o trecho";
    default: return L"Transcrição interrompida — repita ou descarte o trecho";
    }
    switch (capture_error_) {
    case CaptureError::none: break;
    case CaptureError::denied: return L"Microfone sem permissão — retome ou cancele";
    case CaptureError::missing: return L"Nenhum microfone disponível — retome ou cancele";
    case CaptureError::unsupported: return L"Formato do microfone recusado — retome ou cancele";
    case CaptureError::lost: return L"Microfone desconectado — retome ou cancele";
    case CaptureError::stalled: return L"Microfone sem resposta — retome ou cancele";
    case CaptureError::full: return L"Limite de áudio em memória — retome ou cancele";
    case CaptureError::discontinuity: return L"Falha de continuidade do áudio — retome ou cancele";
    case CaptureError::indicator: return L"Falha do indicador — microfone fechado";
    case CaptureError::engine: return L"Motor de fala ausente — retome ou cancele";
    case CaptureError::failed: return L"Falha no microfone — retome ou cancele";
    }
    if (failure_ == Failure::resources) return L"Sem margem de memória — retome ou cancele";
    if (failure_ != Failure::none) return L"Falha no auxiliar — retome ou cancele";
    const bool processing = session_.current().task.has_value();
    if (silent_) return processing ? L"Nenhuma fala detectada em um trecho — processando" :
        L"Nenhuma fala detectada — retome ou cancele";
    if (processing && pieces_.size() >= piece_limit) return L"Processando — aguarde para retomar";
    if (processing) return limited_ ? L"Limite de dez minutos — processando" : L"Processando";
    if (limited_) return L"Limite de dez minutos — confira e retome";
    return waived_ ? L"Pausa — sem memória para a revisão" : L"Pausa";
}
} // namespace enuncy
