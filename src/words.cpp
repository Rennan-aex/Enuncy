#include "words.hpp"
#include "letters.hpp"

#include <algorithm>
#include <numeric>
#include <utility>

namespace enuncy {
namespace {
using View = std::wstring_view;
bool any(View set, wchar_t c) { return set.find(c) != View::npos; }
bool blank(wchar_t c) { return c != L'\n' && is_space(c); }
bool same(View a, View b) {
    return CompareStringOrdinal(a.data(), static_cast<int>(a.size()), b.data(), static_cast<int>(b.size()), TRUE) == CSTR_EQUAL;
}
// Conserva o número de letras.
std::wstring lower(View text) {
    std::wstring wide(text);
    if (!wide.empty()) LCMapStringEx(LOCALE_NAME_INVARIANT, LCMAP_LOWERCASE, text.data(), static_cast<int>(text.size()), wide.data(), static_cast<int>(wide.size()), nullptr, nullptr, 0);
    return wide;
}
// Os dois termos valem juntos em algum programa.
bool meet(const Term& a, const Term& b) { return !a.paused && !b.paused && (a.program.empty() || b.program.empty() || same(a.program, b.program)); }

// Um hífen ou apóstrofo entre letras faz uma palavra só. Os outros sinais também não separam.
constexpr View hyphens = L"-\u2010\u2011'\u2019", glue = L"@#\\/&+";
bool opens(View text, std::size_t at) {
    if (!at) return true;
    const auto c = text[at - 1];
    if (is_word(c) || any(glue, c)) return false;
    return !any(hyphens, c) || at < 2 || !is_word(text[at - 2]);
}
bool closes(View text, std::size_t at) {
    if (at == text.size()) return true;
    const auto c = text[at];
    if (is_word(c) || any(glue, c)) return false;
    return !any(hyphens, c) || at + 1 == text.size() || !is_word(text[at + 1]);
}

// Os trechos entre aspas. Sem fechar, vai até o fim. Depois de um número, o sinal é de polegada.
std::vector<Range> quotes(View text) {
    std::vector<Range> list;
    wchar_t end = 0;
    for (std::size_t i = 0; i < text.size(); ++i) {
        const auto c = text[i];
        if (end) {
            if (c != end) continue;
            list.back().end = i + 1;
            end = 0;
            continue;
        }
        if (c == L'"' && i && text[i - 1] >= L'0' && text[i - 1] <= L'9') continue;
        end = c == L'"' || c == L'`' ? c : c == L'\u201C' ? L'\u201D' : c == L'\u2018' ? L'\u2019' : c == L'\u00AB' ? L'\u00BB' : 0;
        if (end) list.push_back({i, text.size()});
    }
    return list;
}
bool within(const std::vector<Range>& list, Range range) {
    return std::ranges::any_of(list, [&](const Range& r) { return r.begin < range.end && range.begin < r.end; });
}

// Endereço, caminho ou nome de arquivo em volta de uma posição. Só serve se a palavra for ele inteiro.
bool addressed(View low, Range range, std::size_t at) {
    auto from = at, to = at;
    while (from && !is_space(low[from - 1])) --from;
    while (to < low.size() && !is_space(low[to])) ++to;
    const auto chunk = low.substr(from, to - from);
    bool odd = any(chunk, L'@') || any(chunk, L'\\') || chunk.find(L"://") != View::npos || chunk.find(L"www.") != View::npos;
    for (std::size_t i = 1; !odd && i + 1 < chunk.size(); ++i) odd = (chunk[i] == L'.' || chunk[i] == L'/') && is_word(chunk[i - 1]) && is_word(chunk[i + 1]);
    if (!odd) return false;
    while (from < to && !is_word(low[from])) ++from;
    while (to > from && !is_word(low[to - 1])) --to;
    return range.begin > from || range.end < to;
}
// "raissa arroba exemplo ponto com", quando o motor escreve o endereço por extenso.
bool dictated(View low, Range range) {
    const auto before = low.substr(0, range.begin), after = low.substr(range.end);
    if (before.ends_with(L"arroba ") || after.starts_with(L" arroba ")) return true;
    for (const View end : {L"com", L"org", L"net", L"gov", L"br"})
        if (after.starts_with(L" ponto ") && after.substr(7).starts_with(end) && (after.size() == 7 + end.size() || !is_word(after[7 + end.size()]))) return true;
    return false;
}
// Começo do texto, de uma linha, de um item ou de uma frase.
bool starts(View text, std::size_t at) {
    while (at && (blank(text[at - 1]) || any(L"(-\u2013\u2014\u2022", text[at - 1]))) --at;
    return !at || any(L"\n.!?\u2026", text[at - 1]);
}
} // namespace

std::wstring word_key(View text) {
    std::wstring wide(text.size() * 2 + 1, L'\0');
    wide.resize(text.empty() ? 0 : FoldStringW(MAP_PRECOMPOSED, text.data(), static_cast<int>(text.size()), wide.data(), static_cast<int>(wide.size())));
    std::wstring key;
    for (const auto c : wide) if (!is_space(c)) key += c; else if (!key.empty() && key.back() != L' ') key += L' ';
    if (key.ends_with(L' ')) key.pop_back();
    return lower(key);
}

std::optional<std::size_t> Words::find(View spelling) const {
    const auto key = word_key(spelling);
    for (std::size_t i = 0; i < keys_.size(); ++i) if (keys_[i].front() == key) return i;
    return {};
}

Words::Flaw Words::check(const Term& term, std::vector<std::wstring>& keys) {
    keys.clear();
    if (term.heard.size() > heard_limit) return Flaw::crowded;
    const auto one = [&](const std::wstring& text) {
        if (text.size() > term_letters) return Flaw::longer;
        if (std::ranges::any_of(text, [](wchar_t c) { return c < 32 || any(L"\"`\u201C\u201D\u00AB\u00BB\u2018\x7F\x85\u2028\u2029", c); })) return Flaw::marks;
        if (std::ranges::none_of(text, [](wchar_t c) { return is_word(c); })) return Flaw::empty;
        auto key = word_key(text);
        if (std::ranges::find(keys, key) != keys.end()) return Flaw::repeated;
        keys.push_back(std::move(key));
        return Flaw::none;
    };
    if (const auto wrong = one(term.spelling); wrong != Flaw::none) return wrong;
    for (const auto& text : term.heard) if (const auto wrong = one(text); wrong != Flaw::none) return wrong;
    return Flaw::none;
}

Words::Flaw Words::rivals(std::optional<std::size_t> skip, const Term& next, const std::vector<std::wstring>& keys, std::wstring* rival) const {
    for (std::size_t i = 0; i < list_.size(); ++i) {
        if (i == skip) continue;
        const bool known = keys_[i].front() == keys.front();
        if (!known && (!meet(list_[i], next) || std::ranges::none_of(keys, [&](const std::wstring& key) { return std::ranges::find(keys_[i], key) != keys_[i].end(); }))) continue;
        if (rival) *rival = list_[i].spelling;
        return known ? Flaw::known : Flaw::taken;
    }
    return Flaw::none;
}

Words::Flaw Words::put(std::optional<std::size_t> at, Term next, std::wstring* rival) {
    if (!at) return insert(list_.size(), std::move(next), rival);
    std::vector<std::wstring> keys;
    if (const auto wrong = check(next, keys); wrong != Flaw::none) return wrong;
    if (const auto wrong = rivals(at, next, keys, rival); wrong != Flaw::none) return wrong;
    list_[*at] = std::move(next);
    keys_[*at] = std::move(keys);
    return Flaw::none;
}
Words::Flaw Words::insert(std::size_t at, Term next, std::wstring* rival) {
    if (list_.size() >= term_limit) return Flaw::full;
    std::vector<std::wstring> keys;
    if (const auto wrong = check(next, keys); wrong != Flaw::none) return wrong;
    if (const auto wrong = rivals({}, next, keys, rival); wrong != Flaw::none) return wrong;
    const auto place = static_cast<std::ptrdiff_t>(std::min(at, list_.size()));
    list_.insert(list_.begin() + place, std::move(next));
    keys_.insert(keys_.begin() + place, std::move(keys));
    return Flaw::none;
}
void Words::remove(std::size_t at) {
    list_.erase(list_.begin() + static_cast<std::ptrdiff_t>(at));
    keys_.erase(keys_.begin() + static_cast<std::ptrdiff_t>(at));
}
void Words::count(std::size_t at, std::uint64_t uses) { list_[at].uses = std::min<std::uint64_t>(list_[at].uses + uses, 999'999'999); }

std::optional<Words> Words::of(std::vector<Term> list) {
    if (list.size() > term_limit) return {};
    Words words;
    words.keys_.resize(list.size());
    struct Claim { const std::wstring* key; std::size_t term; bool own; };
    std::vector<Claim> claims;
    for (std::size_t i = 0; i < list.size(); ++i) {
        if (check(list[i], words.keys_[i]) != Flaw::none) return {};
        for (const auto& key : words.keys_[i]) claims.push_back({&key, i, &key == &words.keys_[i].front()});
    }
    std::ranges::sort(claims, [](const Claim& a, const Claim& b) { return *a.key < *b.key; });
    // Com programas diferentes, vários termos podem ter a mesma variante.
    for (std::size_t i = 0; i < claims.size(); ++i) for (auto j = i + 1; j < claims.size() && *claims[j].key == *claims[i].key; ++j)
        if ((claims[i].own && claims[j].own) || meet(list[claims[i].term], list[claims[j].term])) return {};
    words.list_ = std::move(list);
    return words;
}

Speller::Speller(const Words& words) {
    for (const auto& term : words.list()) {
        if (term.paused) continue;
        entries_.push_back({word_key(term.spelling), goals_.size(), true});
        for (const auto& text : term.heard) entries_.push_back({word_key(text), goals_.size(), false});
        goals_.push_back({term.spelling, term.program});
    }
    std::ranges::sort(entries_, {}, &Entry::key);
}

std::vector<Spotted> Speller::spot(View text, Range part, View program, const std::vector<Range>& apart) const {
    std::vector<Spotted> list;
    if (entries_.empty() || part.empty()) return list;
    const auto wide = lower(text);
    const View low = wide;
    const auto quoted = quotes(text);
    struct Match { std::size_t end; const Entry* entry; };
    std::vector<Match> matches;
    for (auto i = part.begin; i < part.end;) {
        if (is_space(low[i]) || !opens(low, i)) { ++i; continue; }
        // Quem começa com o que já foi lido fica entre first e last, porque a lista está em ordem.
        matches.clear();
        const Entry *first = entries_.data(), *last = first + entries_.size();
        std::size_t depth = 0;
        for (auto at = i; at < part.end && first != last; ++depth) {
            auto c = low[at];
            if (blank(c)) {
                c = L' ';
                while (at < part.end && blank(low[at])) ++at;
            } else ++at;
            const auto letter = [&](const Entry& e) { return depth < e.key.size() ? e.key[depth] : L'\0'; };
            first = std::partition_point(first, last, [&](const Entry& e) { return letter(e) < c; });
            last = std::partition_point(first, last, [&](const Entry& e) { return letter(e) <= c; });
            for (auto it = first; it != last && it->key.size() == depth + 1; ++it) {
                const auto& only = goals_[it->term].program;
                if (only.empty() || same(only, program)) matches.push_back({at, it});
            }
        }
        // Entre os que começam igual, vale o mais longo que serve.
        std::size_t next = i + 1;
        for (auto it = matches.rbegin(); it != matches.rend(); ++it) {
            const Range range{i, it->end};
            if (!closes(low, range.end)) continue;
            const auto& spelling = goals_[it->entry->term].spelling;
            const auto said = text.substr(range.begin, range.end - range.begin);
            // Só a maiúscula de começo de frase, que o motor põe em qualquer palavra.
            const bool usual = it->entry->own && said.substr(1) == View(spelling).substr(1) && spelling.front() == low[i] && starts(text, i);
            const bool swap = said != spelling && !usual;
            if (swap && (within(quoted, range) || within(apart, range) || addressed(low, range, range.begin) || addressed(low, range, range.end - 1) || dictated(low, range))) continue;
            list.push_back({range, spelling, swap});
            next = range.end;
            break;
        }
        i = next;
    }
    return list;
}
} // namespace enuncy
