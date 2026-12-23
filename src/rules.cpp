#include "rules.hpp"

#define NOMINMAX
#define WIN32_LEAN_AND_MEAN
#include <windows.h>

#include <algorithm>
#include <array>

namespace enuncy {
namespace {
using View = std::wstring_view;

// \w do Python: letra ou número de qualquer alfabeto, e o sublinhado. A tabela do Windows não tem frações,
// nem algumas letras raras de alfabetos que o português não usa, que ficam fora da comparação.
bool word(View text, std::size_t at) {
    if (at >= text.size()) return false;
    const auto c = text[at];
    if (c < 128) return (c >= L'a' && c <= L'z') || (c >= L'A' && c <= L'Z') || (c >= L'0' && c <= L'9') || c == L'_';
    if (c >= 0xBC && c <= 0xBE) return true;
    WORD type = 0;
    GetStringTypeW(CT_CTYPE1, &c, 1, &type);
    return (type & (C1_ALPHA | C1_DIGIT)) != 0;
}
bool edge(View text, std::size_t at) { return (at > 0 && word(text, at - 1)) != word(text, at); }

// \s do Python.
bool space(wchar_t c) {
    return (c >= 9 && c <= 13) || (c >= 0x1C && c <= 0x20) || c == 0x85 || c == 0xA0 || c == 0x1680 ||
        (c >= 0x2000 && c <= 0x200A) || c == 0x2028 || c == 0x2029 || c == 0x202F || c == 0x205F || c == 0x3000;
}
// Sem diferença entre maiúscula e minúscula, só para as letras que as regras usam.
wchar_t fold(wchar_t c) {
    if ((c >= L'A' && c <= L'Z') || (c >= 0xC0 && c <= 0xDE && c != 0xD7)) return c + 32;
    if (c == 0x130 || c == 0x131) return L'i';
    return c == 0x17F ? L's' : c;
}
bool starts(View text, std::size_t at, View part, bool exact = false) {
    return at <= text.size() && text.size() - at >= part.size() &&
        std::equal(part.begin(), part.end(), text.begin() + at, [&](wchar_t a, wchar_t b) { return a == (exact ? b : fold(b)); });
}
template<std::size_t N>
bool whole(View text, std::size_t at, const std::array<View, N>& words, bool exact = false) {
    return std::ranges::any_of(words, [&](View w) { return starts(text, at, w, exact) && edge(text, at + w.size()); });
}
bool plain(View text, std::size_t at) {
    return at < text.size() && ((text[at] >= L'a' && text[at] <= L'z') || View(L"áéíóúãõçêô").find(text[at]) != View::npos);
}

// Citação, código, endereço e marca de controle ficam como foram ditos.
bool guarded(View text) {
    return text.find_first_of(View(L"\"“”‘’«»`\0", 9)) != View::npos || text.find(L"http://") != View::npos ||
        text.find(L"https://") != View::npos || text.find(L"<|") != View::npos;
}
// Alguma citação aberta ou malformada.
bool quoting(View text) {
    const auto count = [&](wchar_t c) { return std::count(text.begin(), text.end(), c); };
    return count(L'"') % 2 || count(L'“') != count(L'”') || count(L'«') != count(L'»') || count(L'‘') != count(L'’');
}
std::size_t letters(View text) {
    return text.size() - std::count_if(text.begin(), text.end(), [](wchar_t c) { return c >= 0xDC00 && c <= 0xDFFF; });
}

// A frase em volta do intervalo.
Range sentence(View text, Range part) {
    Range around{0, text.size()};
    const auto limit = [&](std::size_t end) {
        if (end <= part.begin) around.begin = std::max(around.begin, end);
        if (end >= part.end) around.end = std::min(around.end, end);
    };
    for (std::size_t i = 0; i < text.size(); ++i) {
        if (text[i] == L'\n') {
            while (i + 1 < text.size() && text[i + 1] == L'\n') ++i;
            limit(i + 1);
        } else if ((text[i] == L'.' || text[i] == L'!' || text[i] == L'?') && !(i && text[i - 1] == L'.') &&
                   (i + 1 == text.size() || space(text[i + 1]))) {
            limit(i + 1);
        }
    }
    return around;
}

// Fim de "na terça" ou "no sábado", ou zero. last exige o fim da palavra.
std::size_t day(View text, std::size_t at, bool last) {
    constexpr std::array<View, 5> week{L"segunda", L"terça", L"quarta", L"quinta", L"sexta"};
    constexpr std::array<View, 2> rest{L"sábado", L"domingo"};
    const auto name = at + 3;
    if (starts(text, at, L"na ")) {
        for (const auto w : week) {
            if (!starts(text, name, w)) continue;
            const auto end = name + w.size(), longer = end + 6;
            if (starts(text, end, L"-feira") && (!last || edge(text, longer))) return longer;
            return !last || edge(text, end) ? end : 0;
        }
    } else if (starts(text, at, L"no ")) {
        for (const auto w : rest) if (starts(text, name, w) && (!last || edge(text, name + w.size()))) return name + w.size();
    }
    return 0;
}

// "na terça, não, " antes de outro dia.
struct Slip { Range range; std::size_t next = 0; };
std::vector<Slip> slips(View text) {
    std::vector<Slip> found;
    for (std::size_t i = 0; i < text.size(); ++i) {
        if (!edge(text, i)) continue;
        auto at = day(text, i, false);
        if (!at || at >= text.size() || (text[at] != L',' && text[at] != L'.')) continue;
        const auto skip = [&] {
            const auto from = at;
            while (at < text.size() && space(text[at])) ++at;
            return at > from;
        };
        ++at;
        if (!skip() || !starts(text, at, L"não,")) continue;
        at += 4;
        if (!skip()) continue;
        if (const auto next = day(text, at, true)) {
            found.push_back({{i, at}, next});
            i = at - 1;
        }
    }
    return found;
}
bool vetoed(View text) {
    constexpr std::array<View, 9> words{L"se", L"nunca", L"nem", L"sem", L"exceto", L"ou", L"disse", L"citação", L"escreva"};
    for (std::size_t i = 0; i < text.size(); ++i)
        if (text[i] == L'?' || text[i] == L'!' || (edge(text, i) && whole(text, i, words))) return true;
    return false;
}
bool denies(View text) {
    constexpr std::array<View, 1> no{L"não"};
    for (std::size_t i = 0; i < text.size(); ++i) if (edge(text, i) && whole(text, i, no)) return true;
    return false;
}
} // namespace

std::vector<Revision> local_rules(std::wstring_view text) {
    // Primeiro o espaço antes da vírgula. O resto é decidido no texto já ajustado.
    struct Gap { std::size_t at, size; };
    std::vector<Gap> gaps;
    std::wstring base;
    const bool still = guarded(text) || text.find(L'\n') != View::npos;
    for (std::size_t i = 0; i < text.size(); ++i) {
        if (!still && text[i] == L' ' && i && plain(text, i - 1)) {
            auto end = i;
            while (end < text.size() && text[end] == L' ') ++end;
            if (starts(text, end, L", ") && plain(text, end + 2)) {
                gaps.push_back({base.size(), end - i});
                i = end;
            }
        }
        base += text[i];
    }
    const View s = base;
    // Posição no texto recebido do caractere que ficou em p.
    const auto place = [&](std::size_t p) {
        std::size_t moved = p;
        for (const auto& gap : gaps) if (gap.at <= p) moved += gap.size;
        return moved;
    };

    std::vector<Revision> list;
    if (!quoting(s)) {
        const auto allowed = [&](Range range) {
            const auto around = sentence(s, range);
            const auto part = s.substr(around.begin, around.end - around.begin);
            return !quoting(s.substr(0, range.begin)) && !guarded(part) && letters(part) <= 640 &&
                s.substr(range.begin, range.end - range.begin).find(L'\n') == View::npos;
        };
        const auto add = [&](Range range, std::wstring next, std::wstring reason, bool attention) {
            const Range from{place(range.begin), place(range.end - 1) + 1};
            list.push_back({from, std::move(next), std::move(reason), attention});
        };
        if (const auto found = slips(s); found.size() == 1 && !guarded(s) && !vetoed(s)) {
            const auto& slip = found.front();
            const auto rest = std::wstring(s.substr(0, slip.range.begin)) + std::wstring(s.substr(slip.range.end));
            // O dia que fica faz parte do destaque, porque um trecho apagado não teria onde aparecer.
            if (!denies(rest) && allowed(slip.range))
                add({slip.range.begin, slip.next}, std::wstring(s.substr(slip.range.end, slip.next - slip.range.end)), L"Atenção: troca de dia", true);
        }
        constexpr std::array<View, 5> things{L"problemas", L"dificuldades", L"falhas", L"mudanças", L"erros"};
        for (std::size_t i = 0; i < s.size(); ++i) {
            if (!edge(s, i) || (s[i] != L'H' && s[i] != L'h') || !starts(s, i + 1, L"ouveram ", true) || !whole(s, i + 9, things, true)) continue;
            if (allowed({i, i + 8})) add({i, i + 8}, std::wstring(s.substr(i, 5)), L"Concordância", false);
        }
    }
    for (const auto& gap : gaps) {
        const Range range{place(gap.at) - gap.size, place(gap.at)};
        if (std::ranges::none_of(list, [&](const Revision& r) { return range.begin < r.range.end && r.range.begin < range.end; }))
            list.push_back({range, L"", L"", false});
    }
    std::ranges::sort(list, {}, [](const Revision& r) { return r.range.begin; });
    return list;
}

std::vector<Revision> local_rules(std::wstring_view text, Range part) {
    const auto around = sentence(text, part);
    if (quoting(text.substr(0, around.begin))) return {};
    auto list = local_rules(text.substr(around.begin, around.end - around.begin));
    for (auto& revision : list) {
        revision.range.begin += around.begin;
        revision.range.end += around.begin;
    }
    std::erase_if(list, [&](const Revision& r) { return r.range.begin < part.begin || r.range.end > part.end; });
    return list;
}
} // namespace enuncy
