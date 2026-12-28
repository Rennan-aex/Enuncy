#include "keeper.hpp"
#include <ranges>

namespace enuncy {
namespace {
// Entre uma gravação e a próxima, enquanto o texto cresce. Depois de uma falha, a espera é maior.
constexpr Id breath_ms = 1000, relief_ms = 5000;
// Uma confirmação cujo campo não foi consultado até aqui fica fora do histórico.
constexpr Id unknown_ms = 10000;
bool blank(std::wstring_view text) { return text.find_first_not_of(L" \t\r\n") == text.npos; }
} // namespace

Keeper::Keeper(std::filesystem::path directory, VaultSetup setup, std::function<void()> told)
    : vault_(std::move(directory), setup), told_(std::move(told)), thread_() {
    clock_ = setup.clock ? setup.clock : local_moment;
    thread_ = std::thread([this] { work(); });
}

Keeper::~Keeper() {
    { const std::lock_guard guard(lock_); stop_ = true; }
    ready_.notify_all();
    thread_.join();
}

void Keeper::work() {
    std::shared_ptr<const History> history;
    std::unique_lock guard(lock_);
    for (;;) {
        working_ = false;
        idle_.notify_all();
        ready_.wait(guard, [&] { return stop_ || !jobs_.empty(); });
        // Ao sair, a fila ainda vai inteira para o disco.
        if (jobs_.empty()) return;
        const auto job = std::move(jobs_.front());
        jobs_.pop_front();
        working_ = true;
        guard.unlock();
        Done done;
        try { job.run(done); } catch (const std::exception&) { done.failed = true; }
        guard.lock();
        const bool watching = watching_, last = jobs_.empty();
        guard.unlock();
        if (!watching) history.reset();
        else if (last || job.history) try {
            Shelf shelf;
            if (job.history || !history) history = std::make_shared<const History>(vault_.list());
            shelf.history = history;
            for (const auto kind : keeps) shelf.stock[static_cast<std::size_t>(kind)] = vault_.stock(kind);
            shelf.sizes = vault_.weigh();
            done.shelf = std::move(shelf);
        } catch (const std::exception&) { done.failed = true; }
        guard.lock();
        done_.push_back(std::move(done));
        guard.unlock();
        if (told_) told_();
        guard.lock();
    }
}

void Keeper::push(std::function<void(Done&)> job, bool history) {
    { const std::lock_guard guard(lock_); jobs_.push_back({std::move(job), history}); }
    ready_.notify_all();
}

void Keeper::settle() {
    std::unique_lock guard(lock_);
    idle_.wait(guard, [&] { return jobs_.empty() && !working_; });
}

bool Keeper::poll() {
    std::deque<Done> done;
    bool watching;
    { const std::lock_guard guard(lock_); done.swap(done_); watching = watching_; }
    for (auto& one : done) {
        if (one.wrote) {
            flying_ = false;
            if (one.epoch == epoch_ && *one.wrote) have_ = std::move(sending_);
            // O que falhou continua diferente do disco, e vai de novo.
            patience_ms_ = *one.wrote ? breath_ms : relief_ms;
            shelf_.failed = !*one.wrote;
        }
        if (one.failed) shelf_.failed = *one.failed;
        if (one.count) {
            count_ = *one.count;
            // No arquivo, elas já saíram.
            ledger_.expire(count_);
        }
        if (one.left) {
            erased_ = one.left->empty();
            shelf_.busy = std::move(*one.left);
        }
        if (one.shelf && watching) {
            shelf_.stock = one.shelf->stock;
            shelf_.sizes = std::move(one.shelf->sizes);
            shelf_.history = std::move(one.shelf->history);
        }
    }
    return !done.empty();
}

void Keeper::apply(const Settings& settings, Shortcuts& input) {
    vault_.allow(settings);
    const std::array now{settings.history, settings.drafts, settings.recovery, settings.learning};
    const auto fresh = [&](Keep kind) { const auto i = static_cast<std::size_t>(kind); return now[i] && !on_[i]; };
    const bool drafts = fresh(Keep::drafts), recovery = fresh(Keep::recovery), learning = fresh(Keep::learning);
    if (!day_) {
        // O prazo vale antes de qualquer coisa voltar para a tela.
        count_ = vault_.sweep();
        day_ = clock_().day;
    }
    if (!now[0]) awaiting_.clear();
    on_ = now;
    if (!drafts) { if (!now[1]) { have_.drafts.clear(); std::erase_if(waiting_, [](const auto& w) { return w.first == Keep::drafts; }); } }
    if (!recovery) { if (!now[2]) { have_.recovery.clear(); std::erase_if(waiting_, [](const auto& w) { return w.first == Keep::recovery; }); } }
    if (!now[3]) ledger_ = {};
    if (!drafts && !recovery && !learning) return;
    // A fila ainda pode estar escrevendo os mesmos arquivos.
    settle();
    poll();
    if (learning) {
        ledger_ = Ledger(vault_.read(Keep::learning));
        ledger_.expire(count_);
    }
    if (!drafts && !recovery) return;
    if (drafts) have_.drafts = vault_.read(Keep::drafts);
    if (recovery) have_.recovery = vault_.read(Keep::recovery);
    std::vector<std::pair<Keep, Stowed>> found;
    for (const auto& kept : have_.drafts) if (drafts) found.emplace_back(Keep::drafts, kept);
    for (const auto& kept : have_.recovery) if (recovery) {
        // A queda aconteceu com o rascunho aberto. Este texto é o mais novo.
        const auto same = std::ranges::find_if(found, [&](const auto& f) { return f.second.id == kept.id; });
        if (same != found.end()) same->second = kept;
        else found.emplace_back(Keep::recovery, kept);
    }
    for (auto& [kind, kept] : found) {
        // Já aberto, ou já resolvido desde que o tipo foi desligado.
        if (std::ranges::any_of(notes_, [&](const auto& n) { return n.second.id == kept.id; }) ||
            std::ranges::any_of(waiting_, [&](const auto& w) { return w.second.id == kept.id; })) continue;
        const auto serial = input.revive(kept.text);
        if (!serial) { waiting_.emplace_back(kind, std::move(kept)); continue; }
        auto& note = notes_[serial];
        note.id = kept.id;
        note.stored = kind == Keep::drafts;
        note.unseen = true;
        note.safe = std::move(kept);
    }
    // Ligar de novo é outra escolha.
    for (auto& [serial, note] : notes_) note.barred.reset();
    dirty_ = true;
}

Keeper::Lists Keeper::gather(Shortcuts& input, const See& see, bool leaving, bool asked) {
    Lists lists;
    const bool open = input.situation().active;
    const auto views = input.drafts();
    for (auto& [serial, note] : notes_) if (note.safe && std::ranges::find(views, serial, &DraftView::serial) == views.end()) { note.safe.reset(); note.barred.reset(); }
    for (const auto& view : views) {
        auto& note = notes_[view.serial];
        const auto sight = see(view.serial);
        note.secret = note.secret || sight.secret;
        if (open && view.current) note.unseen = false;
        else note.stored = true;
        const auto& text = view.document->text();
        if (note.secret || blank(text)) { note.safe.reset(); continue; }
        if (!on_[1] && !on_[2]) continue;
        if (sight.ready && (!note.safe || note.safe->text != text)) {
            if (!note.id) note.id = fresh_id();
            note.safe = Stowed{note.id, count_, text};
        }
        if (!note.safe || note.barred == note.safe->text) continue;
        note.barred.reset();
        if (on_[1] && (note.stored || leaving)) { if (count_ < note.safe->count + draft_term) lists.drafts.push_back(*note.safe); }
        else if (on_[2] && (!leaving || !asked || note.unseen)) lists.recovery.push_back(*note.safe);
    }
    for (const auto& [kind, kept] : waiting_) {
        if (kind == Keep::recovery && !on_[1]) lists.recovery.push_back(kept);
        else if (count_ < kept.count + draft_term) lists.drafts.push_back(kept);
    }
    return lists;
}

void Keeper::send(const Lists& next, Id now) {
    sending_ = next;
    flying_ = true;
    dirty_ = false;
    last_ms_ = now;
    push([this, next, drafts = on_[1] && next.drafts != have_.drafts, recovery = on_[2] && next.recovery != have_.recovery, epoch = epoch_](Done& done) {
        done.epoch = epoch;
        // Um ditado posto de lado passa de um arquivo para o outro. Ele só sai de um depois de estar no outro.
        done.wrote = (!drafts || vault_.write(Keep::drafts, next.drafts)) && (!recovery || vault_.write(Keep::recovery, next.recovery));
    });
}

void Keeper::follow(Shortcuts& input, const See& see, Id now) {
    poll();
    note(input, see, now);
    const auto next = gather(input, see, false, false);
    if (!on_[1] && !on_[2]) { dirty_ = false; return; }
    dirty_ = next != (flying_ ? sending_ : have_);
    if (!dirty_ || flying_) return;
    // O que saiu da lista sai do disco sem esperar.
    const auto fewer = [](const std::vector<Stowed>& before, const std::vector<Stowed>& after) {
        return std::ranges::any_of(before, [&](const Stowed& kept) { return std::ranges::find(after, kept.id, &Stowed::id) == after.end(); });
    };
    const bool leaving = patience_ms_ != relief_ms && (fewer(have_.drafts, next.drafts) || fewer(have_.recovery, next.recovery));
    if (leaving || now >= last_ms_ + patience_ms_) send(next, now);
}

void Keeper::note(Shortcuts& input, const See& see, Id now) {
    if (const auto undone = input.undone(); undone != undone_) {
        undone_ = undone;
        // O texto saiu do destino, então não foi entregue.
        const auto serial = input.draft().serial;
        std::erase_if(awaiting_, [&](const Awaiting& a) { return a.serial == serial; });
        if (const auto it = filed_.find(serial); it != filed_.end()) {
            drop(it->second);
            filed_.erase(it);
        }
    }
    if (const auto& done = input.conclusion(); done && done->receipt.order != order_) {
        order_ = done->receipt.order;
        if (done->receipt.barrier == Barrier::secret) refuse(done->serial);
        if (on_[0]) {
            const auto time = clock_();
            awaiting_.push_back({done->serial, {fresh_id(), time.day, time.minute, {}, widen(done->text)}, now});
        }
    }
    std::erase_if(awaiting_, [&](Awaiting& a) {
        const auto sight = see(a.serial);
        if (sight.secret || notes_[a.serial].secret) return true;
        if (!sight.ready) return now >= a.since + unknown_ms;
        a.entry.program = sight.name;
        filed_[a.serial] = a.entry;
        push([this, entry = a.entry](Done& done) {
            owed_.push_back(entry);
            std::erase_if(owed_, [&](const Entry& e) { return vault_.add(e); });
            done.failed = !owed_.empty();
        }, true);
        return true;
    });
}

void Keeper::leave(Shortcuts& input, const See& see, bool asked) {
    settle();
    poll();
    note(input, see, GetTickCount64());
    const auto next = gather(input, see, true, asked);
    if ((on_[1] || on_[2]) && next != have_) send(next, GetTickCount64());
    settle();
    poll();
}

void Keeper::teach(Ledger next) {
    if (!on_[3] || next == ledger_) return;
    ledger_ = std::move(next);
    push([this, list = ledger_.list()](Done& done) { done.failed = !vault_.write(Keep::learning, list); });
}

void Keeper::daily() {
    const auto day = clock_().day;
    if (!day_ || day == day_) return;
    day_ = day;
    expire();
}
void Keeper::expire() {
    push([this](Done& done) { done.count = vault_.sweep(); }, true);
    dirty_ = true;
}

void Keeper::watch(bool open) {
    {
        const std::lock_guard guard(lock_);
        if (watching_ == open) return;
        watching_ = open;
    }
    push([](Done&) {}, open);
    if (!open) { shelf_.history.reset(); shelf_.sizes.clear(); }
}

void Keeper::drop(const Entry& entry) {
    push([this, entry](Done& done) {
        std::erase_if(owed_, [&](const Entry& e) { return e.id == entry.id; });
        clear(done, false, [this, entry] { return vault_.drop(entry); });
    }, true);
}
void Keeper::drop_day(int day, std::set<Id> seen) {
    push([this, day, seen = std::move(seen)](Done& done) {
        std::erase_if(owed_, [&](const Entry& e) { return seen.contains(e.id); });
        clear(done, false, [this, day, seen] { return vault_.drop_day(day, &seen); });
    }, true);
}
void Keeper::bar(Keep kind) {
    if (kind == Keep::history) { awaiting_.clear(); filed_.clear(); return; }
    if (kind == Keep::learning) { ledger_ = {}; return; }
    // O texto continua na tela, mas não volta ao disco por causa disso.
    for (auto& [serial, note] : notes_) if (note.safe && (kind == Keep::drafts ? note.stored : !on_[1] || !note.stored)) note.barred = note.safe->text;
    std::erase_if(waiting_, [&](const auto& w) { return w.first == kind; });
    (kind == Keep::drafts ? have_.drafts : have_.recovery).clear();
    // Uma gravação que já estava na fila sai antes, e o resultado dela não vale mais.
    ++epoch_;
}
void Keeper::erase(Keep kind) {
    bar(kind);
    push([this, kind](Done& done) {
        if (kind == Keep::history) owed_.clear();
        clear(done, true, [this, kind] { return vault_.erase(kind); });
    }, kind == Keep::history);
}
void Keeper::erase_all() {
    for (const auto kind : keeps) bar(kind);
    push([this](Done& done) {
        owed_.clear();
        clear(done, true, [this] {
            Vault::Left left;
            for (const auto kind : keeps) for (auto& name : vault_.erase(kind)) left.push_back(std::move(name));
            return left;
        });
    }, true);
}
void Keeper::retry() {
    patience_ms_ = 0;
    dirty_ = true;
    push([this, lessons = ledger_.list()](Done& done) {
        done.left.emplace();
        std::erase_if(again_, [&](auto& one) {
            one.second = one.first();
            done.left->insert(done.left->end(), one.second.begin(), one.second.end());
            return one.second.empty();
        });
        std::erase_if(owed_, [&](const Entry& e) { return vault_.add(e); });
        done.failed = !vault_.write(Keep::learning, lessons) || !owed_.empty();
    }, true);
}
void Keeper::clear(Done& done, bool whole, std::function<Vault::Left()> job) {
    auto left = job();
    // Um arquivo inteiro é tentado de novo pelo nome. Um ditado, só ele.
    if (!left.empty()) {
        if (whole) job = [this, left] { return vault_.erase(left); };
        again_.emplace_back(std::move(job), left);
    }
    done.left.emplace();
    for (const auto& [again, names] : again_) for (const auto& name : names) if (std::ranges::find(*done.left, name) == done.left->end()) done.left->push_back(name);
}
} // namespace enuncy
