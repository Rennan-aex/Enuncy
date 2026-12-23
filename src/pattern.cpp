#include "pattern.hpp"
#include "letters.hpp"

#include <algorithm>
#include <stdexcept>

namespace enuncy {
namespace {
bool digit(char32_t c) {
    if (c < 128) return c >= U'0' && c <= U'9';
    if (c > 0xFFFF) return false;
    const auto unit = static_cast<wchar_t>(c);
    WORD type = 0;
    GetStringTypeW(CT_CTYPE1, &unit, 1, &type);
    return (type & C1_DIGIT) != 0;
}
} // namespace

char32_t lower(char32_t c) {
    if (c < 128) return c >= U'A' && c <= U'Z' ? c + 32 : c;
    if (c == 0x17F) return U's';
    if (c > 0xFFFF) return c;
    return static_cast<char32_t>(reinterpret_cast<std::uintptr_t>(CharLowerW(reinterpret_cast<LPWSTR>(static_cast<std::uintptr_t>(c)))) & 0xFFFF);
}

Letters casefold(LettersView text) {
    Letters result;
    for (const auto c : text) {
        if (c == U'ß') result += U"ss";
        else result += lower(c);
    }
    return result;
}

struct Pattern::Reader {
    LettersView source;
    std::size_t at = 0, groups = 0;

    [[noreturn]] static void fail() { throw std::invalid_argument("padrão"); }
    bool take(char32_t c) {
        if (at >= source.size() || source[at] != c) return false;
        ++at;
        return true;
    }
    char32_t next() {
        if (at >= source.size()) fail();
        return source[at++];
    }
    // O caractere depois da barra, ou uma classe.
    void escaped(Item& item) {
        const auto c = next();
        if (c == U'w' || c == U's' || c == U'd') item.classes += c;
        else if (c == U'n') item.ranges.push_back({U'\n', U'\n'});
        else if (is_word(c)) fail();
        else item.ranges.push_back({c, c});
    }
    std::vector<Sequence> options() {
        std::vector<Sequence> found{sequence()};
        while (take(U'|')) found.push_back(sequence());
        return found;
    }
    Sequence sequence() {
        Sequence items;
        while (at < source.size() && source[at] != U'|' && source[at] != U')') {
            items.push_back(item());
            auto& last = items.back();
            const bool optional = take(U'?');
            if (optional) last.least = 0;
            else if (last.kind == Item::set && take(U'*')) { last.least = 0; last.most = ~std::size_t{0}; }
            else if (last.kind == Item::set && take(U'+')) last.most = ~std::size_t{0};
            if (optional && last.kind != Item::set && last.kind != Item::group) fail();
            if (at < source.size() && LettersView(U"?*+{").find(source[at]) != LettersView::npos) fail();
        }
        return items;
    }
    Item item() {
        Item result;
        const auto c = next();
        if (c == U'^') result.kind = Item::begin;
        else if (c == U'$') result.kind = Item::end;
        else if (c == U'\\' && take(U'b')) result.kind = Item::edge;
        else if (c == U'\\') escaped(result);
        else if (c == U'[') {
            result.negative = take(U'^');
            while (!take(U']')) {
                const auto first = next();
                if (first == U'\\') { escaped(result); continue; }
                auto last = first;
                if (at + 1 < source.size() && source[at] == U'-' && source[at + 1] != U']') { ++at; last = next(); }
                result.ranges.push_back({first, last});
            }
        } else if (c == U'(') {
            result.kind = Item::group;
            if (take(U'?')) {
                result.behind = take(U'<');
                if (take(U'=') || (source.substr(at, 1) == U"!" && (result.negative = true) && take(U'!'))) result.kind = Item::look;
                else if (result.behind || !take(U':')) fail();
            } else {
                result.capture = ++groups;
            }
            result.options = options();
            if (!take(U')')) fail();
            if (result.behind)
                for (const auto& option : result.options)
                    if (option.size() != 1 || option[0].kind != Item::set || option[0].least != 1 || option[0].most != 1) fail();
        } else if (LettersView(U".?*+{").find(c) != LettersView::npos) fail();
        else result.ranges.push_back({c, c});
        return result;
    }
};

Pattern::Pattern(LettersView source, int options) : flags_(options) {
    Reader reader{source};
    options_ = reader.options();
    if (reader.at != source.size()) Reader::fail();
    groups_ = reader.groups;
}

bool Pattern::has(const Item& item, char32_t c) const {
    const auto listed = [&](char32_t x) {
        return std::ranges::any_of(item.ranges, [&](const auto& r) { return x >= r.first && x <= r.second; });
    };
    bool found = listed(c);
    if (!found && flags_ & fold) {
        const auto low = c == 0x130 || c == 0x131 ? U'i' : lower(c);
        found = listed(low) || std::ranges::any_of(item.ranges, [&](const auto& r) { return r.first == r.second && lower(r.first) == low; });
    }
    for (const auto kind : item.classes) found = found || (kind == U'w' ? is_word(c) : kind == U's' ? is_space(c) : digit(c));
    return found != item.negative;
}

bool Pattern::any(LettersView text, const Item& item, std::size_t at, Match& match, const Next& next) const {
    return std::ranges::any_of(item.options, [&](const Sequence& option) { return run(text, option, 0, at, match, next); });
}

bool Pattern::run(LettersView text, const Sequence& items, std::size_t i, std::size_t at, Match& match, const Next& next) const {
    for (; i < items.size(); ++i) {
        const auto& item = items[i];
        bool holds = false;
        switch (item.kind) {
        case Item::set: {
            std::size_t count = 0;
            while (count < item.most && at + count < text.size() && has(item, text[at + count])) ++count;
            if (count < item.least) return false;
            if (count == item.least) { at += count; continue; }
            // O maior trecho primeiro.
            for (;; --count) {
                if (run(text, items, i + 1, at + count, match, next)) return true;
                if (count == item.least) return false;
            }
        }
        case Item::group: {
            const auto before = item.capture ? match[item.capture] : Part{};
            if (any(text, item, at, match, [&](std::size_t end) {
                    const auto kept = item.capture ? std::exchange(match[item.capture], {at, end}) : Part{};
                    if (run(text, items, i + 1, end, match, next)) return true;
                    if (item.capture) match[item.capture] = kept;
                    return false;
                })) return true;
            if (item.capture) match[item.capture] = before;
            if (item.least) return false;
            continue;
        }
        case Item::look:
            if (item.behind) holds = at && std::ranges::any_of(item.options, [&](const Sequence& o) { return has(o[0], text[at - 1]); });
            else holds = any(text, item, at, match, [](std::size_t) { return true; });
            holds = holds != item.negative;
            break;
        case Item::edge: holds = (at && is_word(text[at - 1])) != (at < text.size() && is_word(text[at])); break;
        case Item::begin: holds = !at || (flags_ & lines && text[at - 1] == U'\n'); break;
        // Também antes da última quebra de linha.
        case Item::end: holds = at == text.size() || (at + 1 == text.size() && text[at] == U'\n'); break;
        }
        if (!holds) return false;
    }
    return next(at);
}

std::optional<Pattern::Match> Pattern::at(LettersView text, std::size_t begin) const {
    Match match(groups_ + 1);
    for (const auto& option : options_)
        if (run(text, option, 0, begin, match, [&](std::size_t end) { match[0] = {begin, end}; return true; })) return match;
    return {};
}

std::optional<Pattern::Match> Pattern::whole(LettersView text) const {
    Match match(groups_ + 1);
    for (const auto& option : options_)
        if (run(text, option, 0, 0, match, [&](std::size_t end) { match[0] = {0, end}; return end == text.size(); })) return match;
    return {};
}

std::optional<Pattern::Match> Pattern::search(LettersView text, std::size_t from) const {
    for (; from <= text.size(); ++from) if (auto match = at(text, from)) return match;
    return {};
}

std::vector<Pattern::Match> Pattern::all(LettersView text) const {
    std::vector<Match> found;
    for (std::size_t from = 0; from <= text.size();) {
        auto match = search(text, from);
        if (!match) break;
        from = (std::max)((*match)[0].end, (*match)[0].begin + 1);
        found.push_back(std::move(*match));
    }
    return found;
}

Letters Pattern::expand(LettersView text, const Match& match, LettersView next) {
    Letters result;
    for (std::size_t i = 0; i < next.size(); ++i) {
        if (next[i] == U'\\' && i + 1 < next.size() && next[i + 1] >= U'1' && next[i + 1] <= U'9') {
            const auto& part = match.at(next[++i] - U'0');
            result += text.substr(part.begin, part.end - part.begin);
        } else {
            result += next[i];
        }
    }
    return result;
}

Letters Pattern::replace(LettersView text, LettersView next) const {
    Letters result;
    std::size_t from = 0;
    for (const auto& match : all(text)) {
        result += text.substr(from, match[0].begin - from);
        result += expand(text, match, next);
        from = match[0].end;
    }
    result += text.substr(from);
    return result;
}
} // namespace enuncy
