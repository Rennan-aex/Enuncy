#include "shortcuts.hpp"
#include <algorithm>

namespace enuncy {
namespace {
// Ctrl+F2. F2 já é a tecla de editar no Windows.
constexpr int summon_id = 5;
}

void Shortcuts::release() {
    for (int i = 0; i < 4; ++i) {
        if (registered_[i].key) keys_.release(window_, i + 1);
        registered_[i] = {};
    }
    if (summoning_) keys_.release(window_, summon_id);
    summoning_ = false;
    ++generation_;
}

bool Shortcuts::maintain(Id now) {
    const bool occupied = busy() || session_.current().phase == Phase::dictating;
    // Só depois de a revisão terminar, porque ela pode precisar da memória que a fala acabou de soltar.
    if (upkeep_ && enabled_ && !occupied && settings_.idle_seconds && loadable() && resources_.spent() && resources_.present()) resources_.keep(previews_);
    warmed_ = warmed_ && resources_.held() != Resources::Held::none;
    return resources_.maintain(now, !settings_.idle_seconds && warmed_ ? -1 : settings_.idle_seconds, occupied, settings_.keep_reviewer);
}

bool Shortcuts::warm() {
    if (!enabled_ || !loadable() || !resources_.present()) return false;
    resources_.keep(previews_);
    return warmed_ = true;
}

bool Shortcuts::load() {
    if (!loadable() || !resources_.present()) return false;
    resources_.load(previews_);
    return true;
}

void Shortcuts::suspend() {
    if (sleeping_ || !enabled_) return;
    sleeping_ = true;
    // O que já começou a ser escrito vira não conferido. O resto nem começa.
    if (delivery_) delivery_->suspend(GetTickCount64());
    conclude();
    release();
    held_.reset();
    tapped_.reset();
    if (keep_) salvage();
    enabled_ = false;
    scheduler_.cancel_all();
    reset_capture();
    // Sem rascunhos guardados, o repouso não muda de fase.
    if (keep_) session_.halt();
    else session_.interrupt();
    halt();
    unload();
}

// O áudio já gravado espera uma nova ação.
void Shortcuts::halt() {
    std::erase_if(pieces_, [](const Piece& p) { return !p.audio; });
    for (auto& piece : pieces_)
        if (piece.state == Piece::State::waiting) {
            piece.state = Piece::State::failed;
            piece.failure = Failure::cancelled;
        }
}

std::wstring Shortcuts::key(Action action) const {
    const auto& name = settings_.shortcuts[static_cast<std::size_t>(action)];
    std::wstring text(name.begin(), name.end());
    if (const auto at = text.find(L"Mouse"); at != std::wstring::npos) text.insert(at + 5, L" ");
    return text;
}

void Shortcuts::use_review(bool enabled) {
    review_ = enabled;
    session_.use_review(enabled);
    if (enabled) return;
    for (const auto& [id, draft] : session_.drafts())
        if (const auto task = draft.task; task && task->engine == Engine::review) session_.waive(*task);
    scheduler_.sync(session_, current_audio());
    unload();
}

void Shortcuts::use_drafts(bool enabled) {
    keep_ = enabled;
    renew();
}

void Shortcuts::prune() {
    const auto& drafts = session_.drafts();
    std::erase_if(pieces_, [&](const Piece& p) { return !drafts.contains(p.task.draft); });
    std::erase_if(signs_, [&](const auto& s) { return !drafts.contains(s.first); });
}

void Shortcuts::salvage() {
    if (!capture_ || session_.current().phase != Phase::dictating) return;
    const auto samples = static_cast<std::size_t>(capture_->view().samples);
    auto audio = samples >= kept_speech ? capture_->copy(0, samples) : Audio{};
    if (!audio) return;
    session_.frame(true);
    if (session_.pause(begin_ + samples * 1000 / sample_rate))
        pieces_.push_back({*session_.current().task, std::move(audio), Piece::State::failed, Failure::cancelled});
}

void Shortcuts::shelve() {
    salvage();
    std::erase_if(pieces_, [&](const Piece& p) { return here(p) && !p.audio; });
    const auto id = session_.draft();
    const bool speech = std::any_of(pieces_.begin(), pieces_.end(), [&](const Piece& p) { return here(p); });
    if (session_.shelve(speech)) {
        shelf_.clear();
        for (auto& piece : pieces_) {
            if (piece.task.draft != id) continue;
            if (piece.state == Piece::State::waiting) {
                piece.state = Piece::State::failed;
                piece.failure = Failure::cancelled;
            }
            shelf_.push_back(std::move(piece));
        }
        shelf_signs_ = signs();
        // O erro do microfone já passou.
        shelf_signs_.capture = CaptureError::none;
    }
    forget();
}

std::vector<DraftView> Shortcuts::drafts() const {
    std::vector<DraftView> list;
    if (!keep_) return list;
    for (const auto& [id, d] : session_.drafts()) {
        if (d.phase == Phase::idle) continue;
        DraftView view{id, d.serial, d.destination, &d.document, id == session_.draft()};
        for (const auto& piece : pieces_) {
            if (piece.task.draft != id) continue;
            view.waiting |= piece.state == Piece::State::waiting;
            view.failed |= piece.state == Piece::State::failed;
        }
        list.push_back(view);
    }
    return list;
}

std::vector<Id> Shortcuts::expected() const {
    std::vector<Id> list;
    for (const auto& piece : pieces_) if (piece.state == Piece::State::waiting) list.push_back(piece.task.begin_ms);
    return list;
}

void Shortcuts::add_draft(Id focus) {
    if (!keep_ || !active_ || !enabled_ || delivering()) return;
    if (session_.current().phase == Phase::dictating) { refusal_ = Refusal::recording; return; }
    if (session_.pristine()) return;
    if (drafts().size() >= draft_limit) { refusal_ = Refusal::crowded; return; }
    scheduler_.sync(session_, current_audio());
    session_.create(focus);
    ++generation_;
}

void Shortcuts::open_draft(Id draft) {
    if (!keep_ || !active_ || !enabled_ || delivering() || draft == session_.draft() || !session_.drafts().contains(draft)) return;
    if (session_.current().phase == Phase::dictating) { refusal_ = Refusal::recording; return; }
    scheduler_.sync(session_, current_audio());
    session_.select(draft);
    ++generation_;
}

void Shortcuts::drop_draft(Id draft) {
    if (!keep_ || !active_ || !enabled_ || delivering() || !session_.drafts().contains(draft)) return;
    if (session_.current().phase == Phase::dictating) { refusal_ = Refusal::recording; return; }
    session_.discard(draft);
    prune();
    scheduler_.sync(session_, current_audio());
    if (session_.current().phase == Phase::idle) context(false);
    else ++generation_;
}

bool Shortcuts::open_blank(Id focus) {
    if (!keep_ || !enabled_ || delivering()) return false;
    if (session_.current().phase == Phase::dictating) { refusal_ = Refusal::recording; return false; }
    if (active_ && session_.pristine()) return true;
    if (drafts().size() >= draft_limit) {
        refusal_ = Refusal::crowded;
        open_drafts();
        return false;
    }
    scheduler_.sync(session_, current_audio());
    dismiss();
    confirmed_.clear();
    if (!session_.create(focus)) return false;
    prune();
    if (active_) ++generation_;
    else context(true);
    return active_;
}

Refusal Shortcuts::recall(std::wstring_view text) {
    if (!keep_ || !enabled_) return Refusal::waiting;
    if (active_ && session_.current().phase == Phase::dictating) return Refusal::recording;
    if (delivering()) return Refusal::waiting;
    if (!revive(text)) return Refusal::crowded;
    // O que chegou por último é o mais novo.
    if (active_) open_draft(drafts().back().id);
    else open_drafts();
    return Refusal::none;
}

bool Shortcuts::open_drafts() {
    if (!enabled_ || active_) return false;
    const auto list = drafts();
    if (list.empty()) return false;
    // O repouso fica em um lugar vazio. Vale o rascunho mais novo.
    if (session_.current().phase == Phase::idle) {
        const auto empty = session_.draft();
        session_.select(list.back().id);
        session_.discard(empty);
    }
    context(true);
    return active_;
}

bool Shortcuts::reopen() {
    if (!enabled_ || delivering() || !closed()) return false;
    if (session_.current().phase == Phase::dictating) { refusal_ = Refusal::recording; return false; }
    // Um rascunho aberto e vazio dá lugar a ele.
    const bool replaces = session_.current().phase != Phase::idle && session_.pristine();
    if (drafts().size() - replaces >= draft_limit) { refusal_ = Refusal::crowded; return false; }
    scheduler_.sync(session_, current_audio());
    const auto id = session_.reopen();
    if (!id) return false;
    prune();
    for (auto& piece : shelf_) {
        piece.task.draft = id;
        pieces_.push_back(std::move(piece));
    }
    shelf_.clear();
    signs() = std::exchange(shelf_signs_, {});
    if (active_) ++generation_;
    else context(true);
    return active_;
}

bool Shortcuts::withdraw(Id closed) {
    if (!delivery_ || !undoable() || closed != conclusion_->closed || !reopen()) return false;
    // Pedir duas vezes não apaga duas vezes. O resultado anterior sai ao começar.
    if (session_.withdraw()) deliver_on(GetTickCount64());
    return true;
}

bool Shortcuts::move(Id focus) {
    if (!editable() || !session_.move(focus)) return false;
    excuse();
    // Uma confirmação pedida antes valia para o outro destino.
    ++generation_;
    return true;
}

void Shortcuts::forget_closed() {
    dismiss();
    session_.forget_closed();
    shelf_.clear();
    shelf_signs_ = {};
}

void Shortcuts::wake() {
    if (!sleeping_) return;
    sleeping_ = false;
    context(active_);
}

void Shortcuts::disable() {
    sleeping_ = false;
    if (delivery_) delivery_->suspend(GetTickCount64());
    conclude();
    unload();
    release();
    held_.reset();
    tapped_.reset();
    // Desligar os atalhos não apaga o que foi falado. Tudo continua nos rascunhos.
    if (keep_) salvage();
    enabled_ = active_ = conflict_ = false;
    scheduler_.cancel_all();
    reset_capture();
    confirmed_.clear();
    refusal_ = Refusal::none;
    if (keep_) {
        session_.halt();
        halt();
        // Um rascunho que não chegou a ter nada não ocupa lugar.
        if (std::none_of(pieces_.begin(), pieces_.end(), [&](const Piece& p) { return here(p); }) &&
            session_.current().document.text().empty()) session_.discard(session_.draft());
        prune();
    } else {
        forget();
        session_.cancel();
    }
    maintain(GetTickCount64());
}

void Shortcuts::enable(HWND window, const Settings& settings) {
    disable();
    window_ = window;
    settings_ = settings;
    if (keep_) session_.require_pause(settings.require_pause);
    if (!settings.suspended) context(false);
}

void Shortcuts::context(bool active) {
    release();
    active_ = active;
    enabled_ = true;
    for (int i = 0; i < 4; ++i) {
        // Segurar de novo volta a gravar, então essa tecla continua valendo durante o ditado.
        if ((i != 0) != active && (i || settings_.starting != Starting::hold)) continue;
        const auto chord = read_chord(settings_.shortcuts[i]);
        if (!chord || chord->mouse()) continue;
        if (!keys_.bind(window_, i + 1, MOD_NOREPEAT | chord->mods, chord->key)) {
            disable();
            conflict_ = true;
            clash_ = i;
            return;
        }
        registered_[i] = *chord;
    }
    if (active && summon_) summoning_ = keys_.bind(window_, summon_id, MOD_NOREPEAT | MOD_CONTROL, VK_F2) != FALSE;
}

bool Shortcuts::summoned(WPARAM id, LPARAM key) const {
    return summoning_ && id == summon_id && HIWORD(key) == VK_F2;
}

bool Shortcuts::editable() const {
    const auto phase = session_.current().phase;
    return active_ && !delivering() && phase != Phase::idle && phase != Phase::cancelled;
}

std::optional<Action> Shortcuts::keyboard(WPARAM id, LPARAM key) const {
    if (id && id <= 4 && registered_[id - 1].key && registered_[id - 1].key == HIWORD(key))
        return static_cast<Action>(id - 1);
    return {};
}

std::optional<Action> Shortcuts::mouse(unsigned button, UINT mods) const {
    if (!enabled_) return {};
    const auto name = write_chord({mods, button == 1 ? UINT{VK_XBUTTON1} : UINT{VK_XBUTTON2}});
    for (unsigned i = 0; i < 4; ++i)
        if (((i != 0) == active_ || (!i && settings_.starting == Starting::hold)) && settings_.shortcuts[i] == name)
            return static_cast<Action>(i);
    return {};
}

void Shortcuts::press(Action action, Id focus, Id now) {
    if (enabled_ && active_ && action == Action::pause && settings_.starting == Starting::hold) {
        const auto chord = read_chord(settings_.shortcuts[1]).value_or(Chord{});
        // A mesma tecla desceu de novo, então a subida dela se perdeu.
        if (held_ && held_->chord.key == chord.key) held_.reset();
        const auto recording = [&] { return session_.current().phase == Phase::dictating && (!stopping_ || resume_); };
        const bool before = recording();
        execute(action, focus, now);
        // Quem segura espera que soltar feche o microfone. Também acontece com Mouse 4 um instante antes do Ctrl.
        if (!held_ && !before && recording()) held_ = Hold{chord, now, false, true};
        return;
    }
    if (!enabled_ || action != Action::start || settings_.starting == Starting::tap) return execute(action, focus, now);
    if (settings_.starting == Starting::twice) {
        if (active_) return;
        const auto first = std::exchange(tapped_, now);
        if (!first || now - *first > double_tap) return;
        tapped_.reset();
        return execute(action, focus, now);
    }
    // A repetição do teclado não é outro toque.
    if (held_) return;
    held_ = Hold{read_chord(settings_.shortcuts[0]).value_or(Chord{}), now, !active_};
    if (!active_) execute(action, focus, now);
    // Já grava por outro comando. Daqui em diante, soltar pausa.
    else if (session_.current().phase != Phase::dictating || (stopping_ && !resume_)) execute(Action::pause, focus, now);
}

void Shortcuts::let_go(Id now) {
    if (!held_) return;
    const auto hold = *std::exchange(held_, std::nullopt);
    if (hold.toggled && now < hold.since + shortest_hold) return;
    if (!active_ || session_.current().phase != Phase::dictating) return;
    if (resume_) return stay();
    if (stopping_) return;
    // A subida pode ter hora anterior à da descida, se a janela demorou a atender.
    if (now >= hold.since + shortest_hold) {
        if (capture_) {
            stopping_ = now;
            capture_->stop();
            hush();
        } else {
            session_.pause(now);
            if (auto intent = advance()) confirmed(std::move(*intent));
        }
        return;
    }
    // Um toque não deixa trecho, nem um ditado vazio na tela.
    reset_capture();
    session_.abandon();
    if (!hold.fresh || !session_.pristine()) return;
    if (keep_) shelve();
    else {
        session_.cancel();
        forget();
    }
    scheduler_.sync(session_);
    prune();
    context(false);
}

void Shortcuts::execute(Action action, Id focus, Id now) {
    if (!enabled_ || (action == Action::start) == active_) return;
    if (action == Action::start) {
        if (!focus) return;
        if (keep_ && (drafts().size() >= draft_limit || pieces_.size() >= piece_limit)) {
            // Sem lugar para outro, a pessoa escolhe o que sai ou espera.
            refusal_ = drafts().size() >= draft_limit ? Refusal::crowded : full();
            open_drafts();
            return;
        }
        forget();
        confirmed_.clear();
        dismiss();
        begin_ = now;
        if (!keep_) renew();
        // Depois de desligar os atalhos, o rascunho aberto continua guardado.
        else session_.vacate();
        session_.focus_changed(focus);
        session_.start(now);
        if (!capture_) session_.frame(true);
        // Só abre a fonte depois de registrar o cancelamento.
        context(true);
        if (enabled_) open_source();
        return;
    }
    aim(focus);
    if (delivering()) {
        // Só dá para desistir antes de o texto começar a ser escrito.
        if (action == Action::cancel && delivery_ && delivery_->cancel(now)) {
            refusal_ = Refusal::cancelled;
            conclude();
        }
        return;
    }
    if (action == Action::cancel && keep_) {
        // Um rascunho novo e vazio só devolve a tela ao anterior.
        const bool back = session_.pristine() && drafts().size() > 1;
        if (back) {
            drop_draft(session_.draft());
            return;
        }
        shelve();
        scheduler_.sync(session_);
        reset_capture();
        prune();
        context(false);
        return;
    }
    if (action == Action::cancel) {
        // Interrompe a fila antes do auxiliar preparado, para ela não criar outro.
        session_.cancel();
        scheduler_.sync(session_);
        reset_capture();
        forget();
        context(false);
        return;
    }
    // Um rascunho ainda vazio vale para a janela em que a pessoa começar a falar.
    if (keep_ && focus) session_.retarget(focus);
    if (focus != session_.current().destination) {
        refusal_ = Refusal::elsewhere;
        return;
    }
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
            if (confirm_ || signs().limited) return;
            if (resume_) stay();
            else if (pieces_.size() + 1 < piece_limit) resume_ = now;
            else refusal_ = Refusal::waiting;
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
    deliver_on(now);
}

Refusal Shortcuts::full() const {
    return std::any_of(pieces_.begin(), pieces_.end(), [](const Piece& p) { return p.state == Piece::State::waiting; }) ?
        Refusal::waiting : Refusal::unresolved;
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
            return !seen || !here(p) || p.state != Piece::State::silent; }) >= std::ptrdiff_t{piece_limit}) {
        refusal_ = full();
        return;
    }
    if (seen) {
        signs().failure = Failure::none;
        signs().silent = false;
        std::erase_if(pieces_, [&](const Piece& p) { return here(p) && p.state == Piece::State::silent; });
    }
    session_.resume(now, seen);
    if (session_.current().phase != Phase::dictating) return;
    signs().waived = Failure::none;
    begin_ = now;
    signs().limited = false;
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
                                 [&](const Piece& p) { return here(p) && p.state == state; });
    return it == pieces_.end() ? nullptr : &*it;
}

template<class Choice>
void Shortcuts::repeat(bool whole, Choice choice) {
    for (auto& piece : pieces_) {
        if (!here(piece) || !choice(piece)) continue;
        const auto& old = piece.task;
        // A repetição mantém o pedido de dispensar o detector.
        if (!session_.retry(old.begin_ms, old.end_ms, whole || old.whole)) continue;
        piece = {*session_.current().task, std::move(piece.audio)};
        signs().failure = Failure::none;
        signs().silent = omitted();
        advance();
    }
}

void Shortcuts::discard() {
    if (!retained() && !omitted()) return;
    std::erase_if(pieces_, [&](const Piece& p) { return here(p) && p.state != Piece::State::waiting; });
    signs().failure = Failure::none;
    signs().silent = false;
}

bool Shortcuts::recoverable() const {
    return session_.current().phase != Phase::dictating && std::any_of(pieces_.begin(), pieces_.end(), [&](const Piece& p) {
        return here(p) && (p.state == Piece::State::silent || p.failure == Failure::detector);
    });
}

void Shortcuts::recover() {
    if (enabled_ && !delivering()) repeat(true, [](const Piece& p) {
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
    signs().capture = CaptureError::none;
    stopping_.reset();
    confirm_ = false;
    resume_.reset();
}

void Shortcuts::open_source() {
    if (!capture_) return;
    reset_capture();
    // Sem o motor, ou em um computador que não o carrega, a pessoa falaria em vão.
    const auto lack = resources_.lack();
    const bool present = lasting(lack) || resources_.present();
    signs().lack = lack;
    if (!present) return interrupt(CaptureError::engine);
    if (lack != Lack::none) return interrupt(CaptureError::computer);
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
    signs().capture = error;
    // Os trechos anteriores continuam na transcrição.
    session_.abandon();
}

void Shortcuts::listen() {
    if (!capture_ || !capture_->active()) return;
    const auto before = capture_->view().samples;
    const auto& view = capture_->poll();
    if (view.samples > before) session_.frame(true);
    if (view.limited) {
        signs().limited = true;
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
    gone();
}

void Shortcuts::deliver_on(Id now) {
    if (!delivery_) return;
    if (delivering() && !ordered_) {
        ordered_ = session_.order();
        ordered_chosen_ = chosen_;
        excuse();
        conclusion_.reset();
    }
    delivery_->poll(now);
    conclude();
}

void Shortcuts::conclude() {
    if (!ordered_ || delivering()) return;
    const auto order = *std::exchange(ordered_, std::nullopt);
    // Um pedido que nem chegou ao destino, como ao suspender, não tem resultado.
    if (!delivery_->last() || delivery_->last()->order != order.number) return;
    const auto receipt = *delivery_->last();
    if (receipt.outcome == Outcome::refused) {
        refuse(receipt);
        if (receipt.act != Act::undo && declined) declined(order.serial, receipt.barrier);
        return;
    }
    if (receipt.act == Act::undo) {
        if (receipt.outcome != Outcome::undone) refuse(receipt);
        else ++undone_;
        return;
    }
    gone();
    conclusion_ = Conclusion{receipt, order.serial, closed(), order.text, delivery_->undoable(order.serial), ordered_chosen_, order.pledge.key};
}

void Shortcuts::refuse(const Receipt& receipt) {
    auto& now = signs();
    now.tried = receipt.act;
    now.unsure = receipt.outcome == Outcome::uncertain;
    now.refused = now.unsure && receipt.barrier == Barrier::none ? Barrier::unresponsive : receipt.barrier;
    now.version = session_.current().version;
}

void Shortcuts::gone() {
    ++confirmations_;
    forget();
    if (keep_) {
        shelf_.clear();
        shelf_signs_ = {};
    }
    context(false);
}

void Shortcuts::settle(const Scheduler::Completion& done) {
    // O rascunho pode ter sido confirmado agora ou não ser o atual.
    if (!session_.drafts().contains(done.task.draft)) return;
    auto& signs = signs_[done.task.draft];
    signs.waived = Failure::none;
    if (done.task.engine == Engine::review) {
        signs.waived = done.response.failure;
        if (done.response.failure == Failure::none && done.task.draft == session_.draft()) ++reviewed_;
        return;
    }
    if (done.response.failure != Failure::none) signs.failure = done.response.failure;
    if (done.response.silent) signs.silent = true;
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
    deliver_on(GetTickCount64());
}

Situation Shortcuts::situation() const {
    Situation now;
    now.active = active_;
    now.conflict = conflict_;
    now.opening = resume_ || (!stopping_ && capture_ && capture_->active() && capture_->view().state == CaptureState::opening);
    now.stopping = stopping_ && !resume_;
    now.holding = held_ && !held_->toggled;
    now.limited = signs().limited;
    now.silent = signs().silent;
    now.waived = signs().waived;
    now.capture = signs().capture;
    now.lack = signs().lack;
    now.failure = signs().failure;
    now.begin_ms = begin_;
    now.delivering = delivering();
    now.act = now.delivering ? session_.order()->act : act_;
    if (signs().version == session_.current().version) now.refused = signs().refused;
    now.tried = signs().tried;
    now.unsure = signs().unsure;
    for (const auto& piece : pieces_) {
        if (!here(piece) || piece.state != Piece::State::failed) continue;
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
        return retained() || signs().silent || signs().failure != Failure::none ?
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
    switch (signs().capture) {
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
    case CaptureError::computer: return lasting(signs().lack) ? L"Computador sem suporte ao motor — cancele" : L"Sem memória para o motor — retome ou cancele";
    case CaptureError::failed: return L"Falha no microfone — retome ou cancele";
    }
    if (signs().failure == Failure::resources) return L"Sem margem de memória — retome ou cancele";
    if (signs().failure != Failure::none) return L"Falha no auxiliar — retome ou cancele";
    const bool processing = session_.current().task.has_value();
    if (signs().silent) return processing ? L"Nenhuma fala detectada em um trecho — processando" :
        L"Nenhuma fala detectada — retome ou cancele";
    if (processing && pieces_.size() >= piece_limit) return L"Processando — aguarde para retomar";
    if (processing) return signs().limited ? L"Limite de dez minutos — processando" : L"Processando";
    if (signs().limited) return L"Limite de dez minutos — confira e retome";
    switch (signs().waived) {
    case Failure::none: return L"Pausa";
    case Failure::resources: case Failure::memory: return L"Pausa — sem memória para a revisão";
    case Failure::missing: return L"Pausa — revisor não encontrado";
    case Failure::length: return L"Pausa — trecho longo demais para revisar";
    default: return L"Pausa — a revisão falhou";
    }
}
} // namespace enuncy
