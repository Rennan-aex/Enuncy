#include "document.hpp"

#define NOMINMAX
#define WIN32_LEAN_AND_MEAN
#include <windows.h>

#include <algorithm>
#include <tuple>
#include <utility>

namespace enuncy {
namespace {
bool high(wchar_t c) { return c >= 0xD800 && c <= 0xDBFF; }
bool low(wchar_t c) { return c >= 0xDC00 && c <= 0xDFFF; }

// Vazio se houver metade de um par substituto.
std::optional<std::wstring> normalized(std::wstring_view text) {
    std::wstring result;
    result.reserve(text.size());
    for (std::size_t i = 0; i < text.size(); ++i) {
        const auto c = text[i];
        if (low(c) || (high(c) && (i + 1 == text.size() || !low(text[i + 1])))) return {};
        if (c == L'\r') {
            if (i + 1 == text.size() || text[i + 1] != L'\n') result += L'\n';
            continue;
        }
        result += c;
        if (high(c)) result += text[++i];
    }
    return result;
}

// Encostar na borda não toca um intervalo com texto.
bool touches(Range changed, Range range) {
    return changed.begin < range.end && range.begin < changed.end;
}

Range shifted(Range range, Range changed, std::size_t size) {
    if (range.begin < changed.end) return range;
    const auto move = [&](std::size_t p) { return p - changed.end + changed.begin + size; };
    return {move(range.begin), move(range.end)};
}

// O texto novo fica depois de um lugar reservado na mesma posição.
Range anchored(Range range, Range changed, std::size_t size) {
    if (range.empty() && range.begin <= changed.begin) return range;
    if (touches(changed, range)) {
        const auto point = std::min(range.begin, changed.begin);
        return {point, point};
    }
    return shifted(range, changed, size);
}

// O texto novo fica antes. Vale para ditados posteriores ao que chegou.
Range followed(Range range, Range changed, std::size_t size) {
    if (touches(changed, range) || (range.empty() && range.begin < changed.end)) {
        const auto point = changed.begin + size;
        return {point, point};
    }
    return shifted(range, changed, size);
}

// A seleção da pessoa quando o texto muda sem ela digitar.
Range kept(Range range, Range changed, std::size_t size) {
    const auto after = changed.begin + size;
    if (range.empty()) {
        if (range.begin <= changed.begin && !changed.empty()) return range;
        if (range.begin > changed.begin && range.begin < changed.end) return {after, after};
        return shifted(range, changed, size);
    }
    if (!touches(changed, range)) return shifted(range, changed, size);
    const auto tail = [&](std::size_t p) { return p - changed.end + after; };
    if (range.begin < changed.begin)
        return {range.begin, range.end > changed.end || changed.empty() ? tail(range.end) : changed.begin};
    return {after, range.end > changed.end ? tail(range.end) : after};
}

// Um ponto fica antes de uma seleção que começa no mesmo lugar.
template <class T>
void arrange(std::vector<T>& items) {
    std::stable_sort(items.begin(), items.end(), [](const T& a, const T& b) {
        return std::tie(a.range.begin, a.range.end) < std::tie(b.range.begin, b.range.end);
    });
}
} // namespace

std::wstring widen(std::string_view text) {
    std::wstring wide(text.size(), L'\0');
    wide.resize(MultiByteToWideChar(CP_UTF8, 0, text.data(), static_cast<int>(text.size()),
                                    wide.data(), static_cast<int>(wide.size())));
    return wide;
}

std::string narrow(std::wstring_view text) {
    std::string bytes(text.size() * 3, '\0');
    bytes.resize(WideCharToMultiByte(CP_UTF8, 0, text.data(), static_cast<int>(text.size()),
                                     bytes.data(), static_cast<int>(bytes.size()), nullptr, nullptr));
    return bytes;
}

bool Document::valid(Range range) const {
    const auto whole = [&](std::size_t p) {
        return p == 0 || p == text_.size() || !high(text_[p - 1]) || !low(text_[p]);
    };
    return range.begin <= range.end && range.end <= text_.size() && whole(range.begin) && whole(range.end);
}

std::vector<Document::Slot>::iterator Document::find(std::uint64_t slot) {
    return std::find_if(slots_.begin(), slots_.end(), [&](const Slot& s) { return s.id == slot; });
}

// Devolve os destaques tocados, que deixam de existir.
std::vector<Highlight> Document::splice(Range range, const Side& next) {
    const auto& text = next.text;
    std::vector<Highlight> lost, rest;
    for (auto& highlight : highlights_) {
        if (touches(range, highlight.range)) {
            lost.push_back(std::move(highlight));
            continue;
        }
        highlight.range = shifted(highlight.range, range, text.size());
        rest.push_back(std::move(highlight));
    }
    highlights_ = std::move(rest);
    text_.replace(range.begin, range.end - range.begin, text);
    voice_.replace(range.begin, range.end - range.begin, next.voice);
    return lost;
}

void Document::commit(Range range, std::wstring text, std::string voice, Range selection, std::vector<Slot> slots,
                      std::vector<Highlight> added) {
    Change change{range.begin, {text_.substr(range.begin, range.end - range.begin), voice_.substr(range.begin, range.end - range.begin), {}, slots_, selection_},
                  {std::move(text), std::move(voice), std::move(added), {}, selection}};
    change.before.highlights = splice(range, change.after);
    highlights_.insert(highlights_.end(), change.after.highlights.begin(), change.after.highlights.end());
    arrange(highlights_);
    arrange(slots);
    slots_ = std::move(slots);
    selection_ = selection;
    done_.push_back(std::move(change));
    undone_.clear();
    flowing_ = false;
}

void Document::join() {
    if (done_.size() < 2) return;
    auto& last = done_.back();
    auto& first = done_[done_.size() - 2];
    auto& typed = first.after.text;
    auto& erased = first.before.text;
    const auto& key = last.after.text;
    const auto& gone = last.before.text;
    // Uma palavra nova depois de um espaço começa outro passo. Uma quebra de linha fica sozinha.
    const auto apart = [](wchar_t before, wchar_t after) {
        return before == L'\n' || after == L'\n' || (before == L' ' && after != L' ');
    };
    if (gone.empty() && !typed.empty()) {
        if (last.begin != first.begin + typed.size() || apart(typed.back(), key.front())) return;
        typed += key;
        first.after.voice += last.after.voice;
    } else if (key.empty() && typed.empty()) {
        if (last.begin + gone.size() == first.begin) {
            if (apart(erased.front(), gone.back())) return;
            erased.insert(0, gone);
            first.before.voice.insert(0, last.before.voice);
            first.begin = last.begin;
        } else if (last.begin == first.begin) {
            if (apart(erased.back(), gone.front())) return;
            for (auto& highlight : last.before.highlights) {
                highlight.range.begin += erased.size();
                highlight.range.end += erased.size();
            }
            erased += gone;
            first.before.voice += last.before.voice;
        } else {
            return;
        }
        first.before.highlights.insert(first.before.highlights.end(), last.before.highlights.begin(), last.before.highlights.end());
    } else {
        return;
    }
    first.after.selection = last.after.selection;
    done_.pop_back();
}

bool Document::select(Range range) {
    if (!valid(range)) return false;
    if (range != selection_) flowing_ = false;
    selection_ = range;
    return true;
}

bool Document::replace(Range range, std::wstring_view text, bool typed) {
    auto next = normalized(text);
    if (!next || !valid(range) || (range.empty() && next->empty())) return false;
    auto slots = slots_;
    for (auto& slot : slots) slot.range = anchored(slot.range, range, next->size());
    const auto caret = range.begin + next->size();
    // Um caractere por vez, que pode ocupar duas posições. Colar ou apagar uma palavra é um passo próprio.
    const bool key = typed && (next->empty() ? range.end - range.begin : next->size()) <= 2;
    const bool follows = key && flowing_;
    commit(range, std::move(*next), std::string(caret - range.begin, '\0'), {caret, caret}, std::move(slots));
    if (follows) join();
    flowing_ = key;
    return true;
}

bool Document::rewrite(std::wstring_view text) {
    auto next = normalized(text);
    if (!next) return false;
    const Range end{next->size(), next->size()};
    auto slots = slots_;
    for (auto& slot : slots) {
        slot.range = end;
        slot.closed = true;
    }
    commit({0, text_.size()}, std::move(*next), std::string(end.end, '\0'), end, std::move(slots));
    return true;
}

std::uint64_t Document::reserve() {
    flowing_ = false;
    const Slot slot{next_++, selection_};
    const auto it = std::find_if(slots_.begin(), slots_.end(), [&](const Slot& s) {
        return std::tie(s.range.begin, s.range.end) > std::tie(slot.range.begin, slot.range.end);
    });
    slots_.insert(it, slot);
    return slot.id;
}

std::optional<Range> Document::reserved(std::uint64_t slot) const {
    const auto it = std::find_if(slots_.begin(), slots_.end(), [&](const Slot& s) { return s.id == slot; });
    return it == slots_.end() ? std::nullopt : std::optional(it->range);
}

void Document::reopen(std::uint64_t slot) {
    if (const auto it = find(slot); it != slots_.end()) it->closed = false;
}

void Document::release(std::uint64_t slot) {
    std::erase_if(slots_, [&](const Slot& s) { return s.id == slot; });
}

void Document::collapse(std::uint64_t slot) {
    if (const auto it = find(slot); it != slots_.end()) it->range.begin = it->range.end;
    arrange(slots_);
}

bool Document::fill(std::uint64_t slot, std::wstring_view text) {
    const auto it = find(slot);
    auto next = normalized(text);
    if (it == slots_.end() || !next || next->empty() || it->closed) return false;
    const auto range = it->range;
    const auto order = it - slots_.begin();
    auto slots = slots_;
    for (auto s = slots.begin(); s != slots.end(); ++s) {
        s->range = s - slots.begin() < order ? anchored(s->range, range, next->size())
                                             : followed(s->range, range, next->size());
    }
    slots.erase(slots.begin() + order);
    const auto selection = kept(selection_, range, next->size());
    std::string voice(next->size(), '\1');
    commit(range, std::move(*next), std::move(voice), selection, std::move(slots));
    return true;
}

std::optional<std::uint64_t> Document::suggest(Range range, std::wstring_view original,
                                               std::wstring_view suggestion, std::wstring_view reason, bool attention) {
    const auto before = normalized(original);
    auto after = normalized(suggestion);
    if (!before || !after || before->empty() || after->empty() || *before == *after || !valid(range) ||
        text_.compare(range.begin, range.end - range.begin, *before) != 0) return {};
    for (const auto& highlight : highlights_)
        if (touches(range, highlight.range)) return {};
    auto slots = slots_;
    for (auto& slot : slots) {
        if (touches(slot.range, range)) return {};
        slot.range = anchored(slot.range, range, after->size());
    }
    const auto id = next_++;
    Highlight added{id, {range.begin, range.begin + after->size()}, *before, *after, std::wstring(reason), attention};
    const auto selection = kept(selection_, range, after->size());
    std::string voice(after->size(), voiced(range) ? '\1' : '\0');
    commit(range, std::move(*after), std::move(voice), selection, std::move(slots), {std::move(added)});
    return id;
}

bool Document::revise(const std::vector<Revision>& list) {
    if (list.empty()) return false;
    const Range whole{list.front().range.begin, list.back().range.end};
    std::wstring text;
    std::string voice;
    std::vector<Highlight> added, held;
    auto from = whole.begin;
    // Os destaques entre as mudanças continuam os mesmos, deslocados.
    const auto hold = [&](std::size_t end) {
        for (const auto& highlight : highlights_) {
            if (highlight.range.begin < from || highlight.range.end > end || !touches(whole, highlight.range)) continue;
            held.push_back(highlight);
            const auto move = [&](std::size_t p) { return whole.begin + text.size() + p - from; };
            held.back().range = {move(highlight.range.begin), move(highlight.range.end)};
        }
    };
    for (const auto& revision : list) {
        const auto& range = revision.range;
        const auto next = normalized(revision.text);
        if (!next || !valid(range) || range.empty() || range.begin < from || (next->empty() && !revision.reason.empty())) return false;
        hold(range.begin);
        text.append(text_, from, range.begin - from);
        voice.append(voice_, from, range.begin - from);
        const auto begin = whole.begin + text.size();
        text += *next;
        voice.append(next->size(), voiced(range) ? '\1' : '\0');
        if (!revision.reason.empty())
            added.push_back({next_ + added.size(), {begin, begin + next->size()}, text_.substr(range.begin, range.end - range.begin), *next,
                             revision.reason, revision.attention});
        from = range.end;
    }
    if (std::ranges::count_if(highlights_, [&](const Highlight& h) { return touches(whole, h.range); }) != std::ptrdiff_t(held.size())) return false;
    auto slots = slots_;
    for (auto& slot : slots) {
        if (touches(slot.range, whole)) return false;
        slot.range = anchored(slot.range, whole, text.size());
    }
    next_ += added.size();
    added.insert(added.end(), std::make_move_iterator(held.begin()), std::make_move_iterator(held.end()));
    // O cursor fica na mesma letra. Só dentro de um trecho trocado ele vai para o fim da troca.
    const auto moved = [&](std::size_t p) {
        auto now = p;
        for (const auto& revision : list) {
            const auto& range = revision.range;
            if (p <= range.begin) break;
            const auto size = normalized(revision.text)->size();
            now = p < range.end ? now - p + range.begin + size : now + size - (range.end - range.begin);
        }
        return now;
    };
    const Range selection{moved(selection_.begin), moved(selection_.end)};
    commit(whole, std::move(text), std::move(voice), selection, std::move(slots), std::move(added));
    return true;
}

bool Document::command(Range range, std::wstring_view text, std::optional<Range> selection) {
    auto next = normalized(text);
    if (!next || !valid(range) || range.empty() || (selection && selection->end > text_.size() - (range.end - range.begin) + next->size())) return false;
    auto slots = slots_;
    for (auto& slot : slots) {
        if (touches(slot.range, range)) return false;
        slot.range = anchored(slot.range, range, next->size());
    }
    const auto place = selection.value_or(kept(selection_, range, next->size()));
    std::string voice(next->size(), voiced(range) ? '\1' : '\0');
    commit(range, std::move(*next), std::move(voice), place, std::move(slots));
    return true;
}

bool Document::restore(std::uint64_t highlight) {
    const auto it = std::find_if(highlights_.begin(), highlights_.end(),
                                 [&](const Highlight& h) { return h.id == highlight; });
    if (it == highlights_.end()) return false;
    const auto range = it->range;
    auto other = *it;
    other.restored = !it->restored;
    auto next = other.restored ? other.original : other.suggestion;
    const auto size = next.size();
    other.range = {range.begin, range.begin + size};
    auto slots = slots_;
    for (auto& slot : slots) slot.range = anchored(slot.range, range, size);
    const auto selection = kept(selection_, range, size);
    commit(range, std::move(next), std::string(size, voiced(range) ? '\1' : '\0'), selection, std::move(slots), {std::move(other)});
    return true;
}

std::vector<Range> Document::spoken() const {
    std::vector<Range> list;
    for (std::size_t at = voice_.find('\1'); at != voice_.npos;) {
        const auto end = std::min(voice_.find('\0', at), voice_.size());
        list.push_back({at, end});
        at = voice_.find('\1', end);
    }
    return list;
}

// Troca um lado pelo outro. Um ditado que ainda espera volta ao lugar que tinha naquele texto.
void Document::exchange(std::size_t begin, Side& from, const Side& to) {
    from.slots = slots_;
    from.selection = selection_;
    const Range range{begin, begin + from.text.size()};
    std::vector<Slot> slots;
    for (auto slot : to.slots) {
        const auto it = find(slot.id);
        if (it == slots_.end()) continue;
        // Desfazer reabre. Um lugar já reaberto não volta a fechar.
        slot.closed = slot.closed && it->closed;
        slots.push_back(slot);
    }
    for (auto slot : slots_) {
        if (std::any_of(slots.begin(), slots.end(), [&](const Slot& s) { return s.id == slot.id; })) continue;
        slot.range = anchored(slot.range, range, to.text.size());
        slots.push_back(slot);
    }
    arrange(slots);
    slots_ = std::move(slots);
    splice(range, to);
    highlights_.insert(highlights_.end(), to.highlights.begin(), to.highlights.end());
    arrange(highlights_);
    selection_ = to.selection;
}

bool Document::undo() {
    if (done_.empty()) return false;
    flowing_ = false;
    auto change = std::move(done_.back());
    done_.pop_back();
    exchange(change.begin, change.after, change.before);
    undone_.push_back(std::move(change));
    return true;
}

bool Document::redo() {
    if (undone_.empty()) return false;
    flowing_ = false;
    auto change = std::move(undone_.back());
    undone_.pop_back();
    exchange(change.begin, change.before, change.after);
    done_.push_back(std::move(change));
    return true;
}
} // namespace enuncy
