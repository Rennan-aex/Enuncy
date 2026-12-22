#include "shortcuts.hpp"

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
}

void Shortcuts::release() {
    for (int i = 0; i < 4; ++i) {
        if (registered_[i]) keys_.release(window_, i + 1);
        registered_[i] = 0;
    }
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
        silent_ = false;
        forget();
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
    session_.focus_changed(focus);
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
            if (!stopping_ && settings_.require_pause) return;
            confirm_ = true;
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
        if (action != Action::pause || !session_.retry(begin_, end_, whole_)) return;
        failure_ = Failure::none;
    } else if (action == Action::pause) {
        if (session_.current().phase == Phase::dictating) session_.pause(now);
        else {
            failure_ = Failure::none;
            silent_ = false;
            session_.resume(now);
            if (session_.current().phase == Phase::dictating) {
                forget();
                begin_ = now;
                limited_ = false;
            }
            if (!capture_) session_.frame(true);
            else if (session_.current().phase == Phase::dictating) open_source();
        }
    } else if (action == Action::confirm) {
        intent = session_.confirm(now);
    }
    if (auto next = advance()) intent = std::move(next);
    if (intent) confirmed();
}

std::optional<SimulatedIntent> Shortcuts::advance() {
    if (external_) scheduler_.sync(session_, audio_);
    else if (auto task = session_.current().task) {
        audio_.reset();
        return session_.complete(*task, "teste ");
    }
    return {};
}

void Shortcuts::discard() {
    if (!retained() && !omitted()) return;
    forget();
    failure_ = Failure::none;
    silent_ = false;
}

void Shortcuts::recover() {
    if (!enabled_ || !recoverable() || !session_.retry(begin_, end_, true)) return;
    whole_ = true;
    if (omitted_) audio_ = std::move(omitted_);
    failure_ = Failure::none;
    silent_ = false;
    advance();
}

void Shortcuts::forget() {
    audio_.reset();
    omitted_.reset();
    whole_ = false;
}

void Shortcuts::reset_capture() {
    if (capture_) capture_->cancel();
    preview_.end();
    resources_.discard();
    capture_error_ = CaptureError::none;
    stopping_.reset();
    confirm_ = false;
}

void Shortcuts::open_source() {
    if (!capture_) return;
    reset_capture();
    capture_->start();
    if (capture_->view().state == CaptureState::failed) interrupt(capture_->view().error);
    // A captura começa antes da carga.
    else if (external_ && preload_) {
        resources_.prepare(previews_);
        if (previews_) preview_.begin(session_.draft(), session_.current().version, begin_);
    }
}

void Shortcuts::hush() {
    preview_.end();
    resources_.settle();
}

void Shortcuts::interrupt(CaptureError error) {
    if (session_.current().phase != Phase::dictating) return;
    reset_capture();
    capture_error_ = error;
    session_.interrupt();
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
        auto audio = capture_->take();
        // O auxiliar preparado segue para a transcrição.
        stopping_.reset();
        confirm_ = false;
        session_.pause(paused);
        // Sem áudio neste trecho, não confirma o texto anterior.
        if (!session_.current().task) {
            resources_.discard();
            return;
        }
        audio_ = std::move(audio);
        end_ = paused;
        if (confirm) session_.confirm(paused);
        if (advance()) confirmed();
    }
}

void Shortcuts::confirmed() {
    ++confirmations_;
    forget();
    context(false);
}

void Shortcuts::poll(Id focus) {
    session_.focus_changed(focus);
    listen();
    if (auto done = scheduler_.poll(session_, audio_)) {
        if (done->saved) {
            // Uma omissão do detector não pode apagar a fala.
            auto audio = std::move(audio_);
            forget();
            if (done->response.silent) omitted_ = std::move(audio);
        }
        failure_ = done->response.failure;
        silent_ = done->response.silent;
        if (done->intent) confirmed();
    }
}

const wchar_t* Shortcuts::status() const {
    const bool dictating = session_.current().phase == Phase::dictating;
    if (capture_ && !dictating && capture_->engaged()) return L"Fechando microfone";
    if (conflict_) return L"Conflito de teclado — atalhos desativados";
    if (!enabled_) return L"Atalhos suspensos";
    if (!active_) return L"Repouso";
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
    case CaptureError::failed: return L"Falha no microfone — retome ou cancele";
    }
    if (retained() && failure_ == Failure::detector)
        return L"Falha na detecção de fala — repita ou descarte o trecho";
    if (retained() && failure_ == Failure::missing)
        return L"Motor de fala ausente — repita ou descarte o trecho";
    if (retained() && failure_ == Failure::memory)
        return L"Motor de fala sem memória — repita ou descarte o trecho";
    if (retained() && failure_ == Failure::device)
        return L"Placa de vídeo indisponível — repita ou descarte o trecho";
    if (retained()) return failure_ == Failure::resources ?
        L"Sem margem de memória — repita ou descarte o trecho" :
        L"Transcrição interrompida — repita ou descarte o trecho";
    if (failure_ == Failure::resources) return L"Sem margem de memória — retome ou cancele";
    if (failure_ != Failure::none) return L"Falha no auxiliar — retome ou cancele";
    if (silent_) return L"Nenhuma fala detectada — retome ou cancele";
    if (session_.current().task) return limited_ ? L"Limite de dez minutos — processando" : L"Processando";
    if (!dictating) return limited_ ? L"Limite de dez minutos — confira e retome" : L"Pausa";
    if (!capture_) return L"Ditando";
    if (stopping_) return L"Finalizando captura";
    return capture_->view().state == CaptureState::opening ? L"Abrindo microfone" : L"Gravando";
}
} // namespace enuncy
