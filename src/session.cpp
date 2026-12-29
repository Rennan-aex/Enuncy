#include "session.hpp"
#include "rules.hpp"

#include <algorithm>
#include <cwchar>
#include <utility>

namespace enuncy {
namespace {
constexpr wchar_t dictionary_reason[] = L"Dicionário";

bool blank(const std::string& text) {
    return text.find_first_not_of(" \t\r\n\f\v") == std::string::npos;
}

// O texto que sai do Enuncy, sem espaços nem quebras nas pontas.
std::string trimmed(const std::wstring& text) {
    constexpr auto space = L" \t\r\n\f\v\u00A0\u200B\u2028\u2029\uFEFF";
    const auto begin = text.find_first_not_of(space);
    return begin == text.npos ? std::string{} : narrow(text.substr(begin, text.find_last_not_of(space) + 1 - begin));
}

// O motor entrega cada trecho com um espaço na frente. No meio do texto, o espaço depende dos vizinhos.
std::wstring fitted(std::wstring text, const std::wstring& around, Range place) {
    const auto space = [](wchar_t c) { return c == L' ' || c == L'\n' || c == L'\t'; };
    // Sem o espaço do motor, o texto já vem como deve entrar.
    if (text.front() != L' ') return text;
    if (place.begin == 0 || space(around[place.begin - 1])) text.erase(0, text.find_first_not_of(L' '));
    if (place.end == around.size()) return text;
    const auto next = around[place.end];
    if (space(next)) text.erase(text.find_last_not_of(L' ') + 1);
    else if (!space(text.back()) && !std::wcschr(L".,;:!?)]}\"”…", next)) text += L' ';
    return text;
}

// Onde o trecho aparece, se for uma vez só.
std::optional<Range> sole(const std::wstring& text, std::wstring part) {
    const auto blank = L" \t\r\n";
    part.erase(part.find_last_not_of(blank) + 1);
    part.erase(0, part.find_first_not_of(blank));
    const auto at = text.find(part);
    if (part.empty() || at == text.npos || text.find(part, at + 1) != text.npos) return {};
    return Range{at, at + part.size()};
}

void revoke(Draft& draft) {
    if (draft.phase == Phase::pending) draft.phase = Phase::paused;
}

// Tira as mudanças que tocam em uma palavra do dicionário.
void keep_clear(std::vector<Revision>& list, const std::vector<Spotted>& words) {
    std::erase_if(list, [&](const Revision& r) {
        return std::ranges::any_of(words, [&](const Spotted& w) { return w.range.begin < r.range.end && r.range.begin < w.range.end; });
    });
}

bool waiting(const Draft& draft) {
    return std::any_of(draft.segments.begin(), draft.segments.end(),
                       [](const Segment& s) { return s.waiting; });
}
} // namespace

void Session::refresh(Draft& draft) {
    draft.original.clear();
    draft.editable = narrow(draft.document.text());
    if (draft.task && draft.task->engine == Engine::speech) draft.task.reset();
    for (const auto& segment : draft.segments) {
        draft.original += segment.text;
        if (segment.waiting && (!draft.task || draft.task->id < segment.task.id)) draft.task = segment.task;
    }
}

bool Session::expects(const Task& task) const {
    const auto it = drafts_.find(task.draft);
    if (it == drafts_.end()) return false;
    const auto& d = it->second;
    if (task.engine == Engine::review) return d.task == task;
    return std::any_of(d.segments.begin(), d.segments.end(),
                       [&](const Segment& s) { return s.waiting && s.task == task; });
}

std::string Session::latest(Id draft) const {
    const auto& d = drafts_.at(draft);
    if (d.task && d.task->engine == Engine::review)
        return narrow(d.document.text().substr(d.reviewed.begin, d.reviewed.end - d.reviewed.begin));
    const auto& segments = d.segments;
    return segments.empty() ? std::string{} : segments.back().text;
}

bool Session::select(Id draft) {
    if (draft == active_) return true;
    if (current().phase == Phase::dictating) return false;
    drafts_.try_emplace(draft);
    next_draft_ = std::max(next_draft_, draft + 1);
    revoke(active());
    active_ = draft;
    return true;
}

Id Session::create(Id destination) {
    if (current().phase == Phase::dictating) return 0;
    const auto id = next_draft_;
    const bool vacant = current().phase == Phase::idle;
    const auto before = active_;
    select(id);
    if (vacant) drafts_.erase(before);
    auto& d = active();
    d.phase = Phase::editing;
    d.destination = destination;
    d.serial = ++serials_;
    return id;
}

Id Session::revive(std::wstring_view text) {
    Draft d;
    if (text.empty() || !d.document.rewrite(text)) return 0;
    // Desfazer não pode voltar a um texto vazio que a pessoa nunca viu.
    d.document.settle();
    d.phase = Phase::editing;
    d.serial = ++serials_;
    refresh(d);
    // O mapa segue a ordem de chegada, e o atual continua o mesmo.
    drafts_.emplace(next_draft_++, std::move(d));
    return serials_;
}

bool Session::pristine() const {
    const auto& d = current();
    return (d.phase == Phase::idle || d.phase == Phase::editing) && d.segments.empty() && d.document.text().empty() &&
        !d.document.can_undo() && !d.document.can_redo();
}

bool Session::discard(Id draft) {
    const auto it = drafts_.find(draft);
    if (it == drafts_.end() || current().phase == Phase::dictating || delivering(it->second)) return false;
    if (draft == active_) {
        auto next = std::next(it);
        if (next == drafts_.end() && it != drafts_.begin()) next = std::prev(it);
        if (next == drafts_.end()) next = drafts_.try_emplace(next_draft_++).first;
        active_ = next->first;
    }
    drafts_.erase(it);
    return true;
}

void Session::stop(Draft& d) {
    for (auto& segment : d.segments) segment.waiting = false;
    d.phase = Phase::editing;
    ++d.version;
    d.suggestion.clear();
    d.task.reset();
    refresh(d);
}

void Session::halt() {
    if (current().phase == Phase::dictating) active().document.release(slot_);
    for (auto& [id, d] : drafts_) if (d.phase != Phase::idle && !delivering(d)) stop(d);
}

void Session::close(Draft draft, bool confirmed) {
    draft.phase = Phase::editing;
    draft.notice = false;
    closed_ = Closed{std::move(draft), confirmed, ++closings_};
}

bool Session::shelve(bool speech) {
    auto& d = active();
    if (d.phase == Phase::idle || delivering(d)) return false;
    if (d.phase == Phase::dictating) d.document.release(slot_);
    stop(d);
    const auto version = d.version;
    const bool worth = speech || !blank(d.editable);
    if (worth) close(std::move(d), false);
    d = Draft{};
    d.version = version;
    return worth;
}

Id Session::reopen() {
    if (!closed_ || current().phase == Phase::dictating) return 0;
    const auto before = active_;
    const bool vacant = pristine();
    const auto id = next_draft_;
    select(id);
    if (vacant) drafts_.erase(before);
    auto& d = active();
    d = std::move(closed_->draft);
    closed_.reset();
    ++d.version;
    // Os trechos com falha podem ser repetidos no rascunho novo.
    for (auto& segment : d.segments) segment.task.draft = id;
    return id;
}

Lessons Session::lessons() {
    Lessons found;
    if (!closed_ || !closed_->confirmed) return found;
    auto& d = closed_->draft;
    found.text = d.document.text();
    std::vector<std::wstring> now;
    // As que já contaram continuam no texto e saem daqui uma a uma.
    auto old = d.taught;
    const auto fresh = [&](const wchar_t* what, const Correction& one) {
        now.push_back(what + one.said + L'\t' + one.fixed);
        const auto it = std::ranges::find(old, now.back());
        if (it == old.end()) return true;
        old.erase(it);
        return false;
    };
    for (auto& one : d.document.corrections()) if (fresh(L"c", one)) found.corrections.push_back(std::move(one));
    for (const auto& h : d.document.highlights()) if (h.restored && h.reason == dictionary_reason)
        if (Correction one{h.original, h.suggestion, h.range}; fresh(L"r", one)) found.restored.push_back(std::move(one));
    now.insert(now.end(), old.begin(), old.end());
    d.taught = std::move(now);
    return found;
}

void Session::focus_changed(Id destination) {
    focus_ = destination;
    if (focus_ != current().destination) revoke(active());
}

void Session::invalidate(Phase next) {
    auto& d = active();
    ++d.version;
    d.phase = next;
    d.suggestion.clear();
    // A revisão perde a validade. Os trechos que aguardam transcrição não.
    d.task.reset();
    refresh(d);
}

void Session::start(Id now_ms) {
    if (!focus_ || current().phase != Phase::idle) return;
    active().destination = focus_;
    active().notice = false;
    if (!active().serial) active().serial = ++serials_;
    invalidate(Phase::dictating);
    slot_ = active().document.reserve();
    edits_ = active().edits;
    begin_ms_ = now_ms;
    voiced_ = false;
}

void Session::frame(bool voiced) {
    if (current().phase == Phase::dictating) voiced_ |= voiced;
}

bool Session::pause(Id now_ms) {
    auto& d = active();
    if (d.phase != Phase::dictating || now_ms < begin_ms_) return false;
    d.phase = Phase::paused;
    if (!voiced_) {
        d.document.release(slot_);
        return false;
    }
    Segment segment{Task{next_task_++, active_, d.version, begin_ms_, now_ms, Engine::speech}};
    segment.slot = slot_;
    segment.edits = edits_;
    d.segments.push_back(std::move(segment));
    refresh(d);
    return true;
}

void Session::resume(Id now_ms, bool seen) {
    const auto phase = current().phase;
    if (phase != Phase::editing && phase != Phase::reviewing && phase != Phase::paused) return;
    invalidate(Phase::dictating);
    if (seen) active().notice = false;
    slot_ = active().document.reserve();
    edits_ = active().edits;
    begin_ms_ = now_ms;
    voiced_ = false;
}

bool Session::retry(Id begin_ms, Id end_ms, bool whole) {
    const auto phase = current().phase;
    if (phase != Phase::editing && phase != Phase::reviewing && phase != Phase::paused) return false;
    auto& segments = active().segments;
    const auto it = std::find_if(segments.begin(), segments.end(), [&](const Segment& s) {
        return !s.waiting && s.text.empty() && s.task.begin_ms == begin_ms && s.task.end_ms == end_ms;
    });
    if (it == segments.end()) return false;
    // Pedido depois de uma edição, o texto volta também ao editável.
    it->task = Task{next_task_++, active_, current().version + 1, begin_ms, end_ms, Engine::speech, whole};
    it->waiting = true;
    active().document.reopen(it->slot);
    invalidate(Phase::paused);
    // Repetir é a decisão que o aviso pedia.
    active().notice = false;
    return true;
}

void Session::edit(std::string text) {
    if (!editing()) return;
    auto& d = active();
    d.document.rewrite(widen(text));
    ++d.edits;
    for (auto& segment : d.segments) segment.shown = false;
    invalidate(Phase::editing);
}

bool Session::changed(bool done) {
    active().edits += done;
    // Escrever enquanto fala não encerra a gravação.
    if (done) invalidate(current().phase == Phase::dictating ? Phase::dictating : Phase::editing);
    return done;
}

bool Session::replace(Range range, std::wstring_view text, bool typed) {
    return writing() && changed(active().document.replace(range, text, typed));
}

bool Session::restore(Id highlight) {
    // A consulta fica fechada durante a gravação.
    return editing() && changed(active().document.restore(highlight));
}

bool Session::undo() { return writing() && changed(active().document.undo()); }

bool Session::redo() { return writing() && changed(active().document.redo()); }

bool Session::select_text(Range range) { return !delivering(current()) && active().document.select(range); }

std::optional<Id> Session::suggest(Range range, std::wstring_view original, std::wstring_view suggestion,
                                   std::wstring_view reason, bool attention) {
    auto& d = active();
    if (!editing() || d.phase == Phase::pending || d.phase == Phase::cancelled) return {};
    const auto id = d.document.suggest(range, original, suggestion, reason, attention);
    if (id) {
        ++d.version;
        refresh(d);
    }
    return id;
}

void Session::abandon() {
    if (current().phase != Phase::dictating) return;
    active().document.release(slot_);
    invalidate(Phase::editing);
}

void Session::interrupt() {
    if (current().phase != Phase::dictating && !current().task) return;
    if (current().phase == Phase::dictating) active().document.release(slot_);
    for (auto& segment : active().segments) segment.waiting = false;
    invalidate(Phase::editing);
}

void Session::hold(Id draft) {
    auto& d = drafts_.at(draft);
    d.notice = true;
    revoke(d);
}

void Session::cancel() {
    if (current().phase == Phase::idle || current().phase == Phase::cancelled || delivering(current())) return;
    auto& d = active();
    if (d.phase == Phase::dictating) d.document.release(slot_);
    std::erase_if(d.segments, [&](const Segment& s) {
        if (s.waiting) d.document.release(s.slot);
        return s.waiting;
    });
    invalidate(Phase::cancelled);
}

std::optional<SimulatedIntent> Session::finish() {
    auto& d = active();
    if (!focus_ || focus_ != d.destination || blank(d.editable)) return {};
    if (act_) {
        // Uma entrega por vez. O rascunho continua aberto e espera outra confirmação.
        auto text = trimmed(d.document.text());
        if (order_ || text.empty()) return {};
        order_ = Order{++orders_, active_, d.destination, d.version, std::move(text), *act_, d.serial, pledge_};
        d.task.reset();
        d.phase = Phase::delivering;
        return {};
    }
    SimulatedIntent intent{active_, d.destination, d.version, d.editable};
    // A sugestão que não estava no texto confirmado não volta com ele.
    d.suggestion.clear();
    d.task.reset();
    if (keep_) close(std::move(d), true);
    d = Draft{};
    d.version = intent.version;
    return intent;
}

bool Session::move(Id destination) {
    auto& d = active();
    if (!destination || !editing()) return false;
    revoke(d);
    d.destination = destination;
    // O que foi entregue ficou no outro lugar.
    d.delivered.reset();
    return true;
}

bool Session::withdraw() {
    auto& d = active();
    if (order_ || !editing() || !d.delivered || d.delivered->outcome != Outcome::inserted || d.delivered->sent != Sent::no) return false;
    order_ = Order{++orders_, active_, d.destination, d.version, trimmed(d.document.text()), Act::undo, d.serial};
    d.phase = Phase::delivering;
    return true;
}

bool Session::settle(const Receipt& receipt) {
    if (!order_ || receipt.order != order_->number) return false;
    const auto id = order_->draft;
    const bool undo = order_->act == Act::undo;
    order_.reset();
    auto& d = drafts_.at(id);
    d.phase = Phase::editing;
    if (receipt.outcome == Outcome::refused) return true;
    if (undo) {
        // O ditado volta a ser um rascunho comum. Sem confirmação, ele ainda pode estar lá.
        if (receipt.outcome == Outcome::undone) d.delivered.reset();
        else d.delivered->outcome = Outcome::uncertain;
        return true;
    }
    d.suggestion.clear();
    d.delivered = receipt;
    const auto version = d.version;
    // Guardado sempre, mesmo sem keep: o destino pode não ter recebido o texto.
    close(std::move(d), true);
    if (id != active_) drafts_.erase(id);
    else {
        d = Draft{};
        d.version = version;
    }
    return true;
}

std::optional<SimulatedIntent> Session::confirm(Id now_ms) {
    auto& d = active();
    if (!focus_ || focus_ != d.destination) return {};
    if (d.phase == Phase::dictating && !require_pause_) {
        // Sem fala neste trecho, exige outra confirmação.
        if (!pause(now_ms)) return {};
    }
    if (d.phase != Phase::paused && d.phase != Phase::editing && d.phase != Phase::reviewing)
        return {};
    if (!d.task || d.task->engine == Engine::review) return finish();
    // Com outro trecho ainda em curso, o aviso pode não ter sido visto. Repetir o botão não o dispensa.
    if (d.notice) return {};
    d.phase = Phase::pending;
    return {};
}

Range Session::obey(Draft& d, Range part, std::vector<Say>& said) {
    auto& document = d.document;
    auto after = document.text().size() - part.end, from = part.begin;
    for (bool tight = false; const auto next = next_command(document.text(), {from, document.text().size() - after}, *phrases_, tight);) {
        if (!document.command(next->range, next->text)) {
            // Um ditado ainda espera o lugar dele ali ao lado.
            if (tight) from = next->range.end;
            tight = !tight;
            continue;
        }
        tight = false;
        from = next->range.begin + next->text.size();
        part.begin = std::min(part.begin, next->range.begin);
        after = std::min(after, document.text().size() - from);
        if (next->say) said.push_back(*next->say);
    }
    return {part.begin, document.text().size() - after};
}

std::vector<Spotted> Session::spot(const Draft& d, Range part) const {
    if (!words_) return {};
    const std::wstring_view text = d.document.text();
    auto list = words_.speller->spot(text, part, words_.program ? words_.program(d.serial) : std::wstring(), phrases_ ? commanded(text, part, *phrases_) : std::vector<Range>{});
    // Um termo pode ter virado frase de comando depois de entrar no dicionário.
    if (phrases_) std::erase_if(list, [&](const Spotted& one) { return phrases_->reserves(one.spelling) || phrases_->reserves(text.substr(one.range.begin, one.range.end - one.range.begin)); });
    return list;
}
void Session::swap_words(Draft& d, Range part) {
    std::vector<Revision> list;
    std::vector<std::wstring> used;
    for (auto& one : spot(d, part)) if (one.swap) {
        used.push_back(one.spelling);
        list.push_back({one.range, std::move(one.spelling), dictionary_reason, false});
    }
    if (!list.empty() && d.document.revise(list) && words_.used) words_.used(used);
}

void Session::waive(Task review) {
    if (review.engine != Engine::review || !expects(review)) return;
    auto& d = drafts_.at(review.draft);
    d.task.reset();
    d.phase = Phase::editing;
}

std::optional<SimulatedIntent> Session::complete(Task task, std::optional<std::string> result, const std::vector<Revision>& changes) {
    if (!expects(task)) return {};
    auto& d = drafts_.at(task.draft);
    const bool pending = d.phase == Phase::pending && task.draft == active_;
    const bool useful = result && !blank(*result);
    if (task.engine == Engine::review) {
        waive(task);
        if (!useful) return {};
        d.suggestion = std::move(*result);
        // Uma edição teria trocado a tarefa, então o trecho está onde estava.
        auto list = changes;
        for (auto& change : list) change.range = {change.range.begin + d.reviewed.begin, change.range.end + d.reviewed.begin};
        // Um destaque das regras locais já espera decisão e fica como está.
        std::erase_if(list, [&](const Revision& r) {
            return std::ranges::any_of(d.document.highlights(), [&](const Highlight& h) { return h.range.begin < r.range.end && r.range.begin < h.range.end; });
        });
        // Uma palavra do dicionário também, mesmo quando já veio certa.
        keep_clear(list, spot(d, d.reviewed));
        if (!d.document.revise(list)) return {};
        ++d.version;
        refresh(d);
        return {};
    }

    auto& segment = *std::find_if(d.segments.begin(), d.segments.end(),
                                  [&](const Segment& s) { return s.waiting && s.task == task; });
    segment.waiting = false;
    std::optional<Range> shown;
    bool held = false;
    if (useful) {
        segment.text = std::move(*result);
        auto& document = d.document;
        auto place = document.reserved(segment.slot);
        // Depois de uma edição da pessoa ou de uma fala posterior, o que já estava escrito é outro, e as palavras ficam como texto.
        const bool latest = std::none_of(d.segments.begin() + (&segment - d.segments.data()) + 1, d.segments.end(), [](const Segment& s) { return !s.text.empty(); });
        auto lone = phrases_ && place && latest && d.edits == segment.edits ? lone_command(widen(segment.text), *phrases_) : std::nullopt;
        // Sem nada para mudar, também.
        if (lone == Say::undo ? !document.can_undo() : lone && blank(narrow(document.text()))) lone.reset();
        std::vector<Say> said;
        if (lone == Say::undo) {
            document.release(segment.slot);
            document.undo();
            said.push_back(*lone);
        } else if (place) {
            if (lone == Say::all) {
                document.collapse(segment.slot);
                place = document.reserved(segment.slot);
            }
            const auto after = document.text().size() - place->end;
            // Com um trecho selecionado, ele é o que sai.
            const auto from = lone == Say::erase && place->empty() ? last_sentence(document.text(), place->begin).begin : place->begin;
            segment.shown = document.fill(segment.slot, fitted(widen(segment.text), document.text(), *place));
            const auto part = [&] { return Range{place->begin, document.text().size() - after}; };
            if (segment.shown && lone) {
                const auto words = part();
                if (lone == Say::erase ? document.command({from, words.end}, L"") : document.command(words, L"", Range{0, document.text().size() - (words.end - words.begin)})) said.push_back(*lone);
                else shown = words;
            } else if (segment.shown) {
                // Quem já confirmou não veria a mudança, então vale o texto direto. Uma citação ditada fica como foi dita.
                if (!pending) swap_words(d, part());
                if (rules_ && !pending && !(phrases_ && cites(document.text(), part(), *phrases_))) {
                    auto list = local_rules(document.text(), part());
                    keep_clear(list, spot(d, part()));
                    document.revise(list);
                }
                shown = phrases_ ? obey(d, part(), said) : part();
                // Só quebras de linha não têm o que revisar.
                if (blank(narrow(document.text().substr(shown->begin, shown->end - shown->begin)))) shown.reset();
            }
        }
        document.release(segment.slot);
        // A pessoa ainda não viu o que mudou no resto do texto. Só ela confirma, de novo.
        held = lone && !said.empty();
        if (!said.empty()) d.echo = {++echoes_, std::move(said)};
        if (held && d.phase == Phase::pending) d.phase = Phase::paused;
    }
    refresh(d);
    if (!useful) {
        d.notice = true;
        if (d.phase == Phase::pending) d.phase = Phase::paused;
    }
    if (d.phase == Phase::dictating || waiting(d)) return {};

    d.phase = Phase::editing;
    if (!useful) return {};
    // A revisão cobre o trecho mais recente e só começa com todos os anteriores resolvidos.
    const auto& last = d.segments.back();
    // Quem já confirmou leva o texto direto, sem revisão.
    if (review_ && !pending && last.shown && !last.text.empty()) {
        // Um trecho anterior repetido chega depois do último, que então é procurado no texto.
        if (&last != &segment) shown = sole(d.document.text(), widen(last.text));
        if (!shown) return {};
        d.reviewed = *shown;
        d.task = Task{next_task_++, task.draft, d.version, last.task.begin_ms, last.task.end_ms, Engine::review};
        d.phase = Phase::reviewing;
        return {};
    }
    return pending && !held ? finish() : std::nullopt;
}
} // namespace enuncy
