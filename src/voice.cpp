#include "voice.hpp"
#include "letters.hpp"

#include <algorithm>
#include <iterator>
#include <utility>
#include <vector>

namespace enuncy {
namespace {
using View = std::wstring_view;
constexpr View literal = L"literalmente";
constexpr View ends = L".!?…;", closing = L".!?…";

bool blank(wchar_t c) { return c != L'\n' && is_space(c); }
bool any(View set, wchar_t c) { return set.find(c) != View::npos; }

// Minúscula e sem acento.
std::wstring plain(View word) {
    std::wstring wide(word.size() * 3 + 1, L'\0');
    wide.resize(FoldStringW(MAP_COMPOSITE, word.data(), static_cast<int>(word.size()), wide.data(), static_cast<int>(wide.size())));
    std::erase_if(wide, [](wchar_t c) { return c >= 0x300 && c <= 0x36F; });
    if (!wide.empty()) LCMapStringEx(LOCALE_NAME_INVARIANT, LCMAP_LOWERCASE, wide.data(), static_cast<int>(wide.size()), wide.data(), static_cast<int>(wide.size()), nullptr, nullptr, 0);
    return wide;
}

struct Word { Range range; std::wstring key; };
std::vector<Word> split(View text, Range part) {
    std::vector<Word> words;
    for (auto i = part.begin; i < part.end; ++i) {
        if (!is_word(text[i])) continue;
        const auto from = i;
        while (i < part.end && is_word(text[i])) ++i;
        words.push_back({{from, i}, plain(text.substr(from, i - from))});
    }
    return words;
}
// Uma frase como ela é comparada.
std::wstring key_of(View phrase) {
    std::wstring key;
    for (const auto& word : split(phrase, {0, phrase.size()})) key += (key.empty() ? L"" : L" ") + word.key;
    return key;
}
// Só espaços entre as duas posições.
bool joined(View text, std::size_t from, std::size_t to) {
    return from < to && std::all_of(text.begin() + from, text.begin() + to, blank);
}

// O que separa o comando do resto.
enum class Gap { none, weak, strong };
struct Edge { Gap gap = Gap::none; std::size_t at = 0; };

// at fica depois da pontuação que continua no texto. A vírgula e o travessão só existem por causa do comando.
Edge before(View text, std::size_t begin, std::size_t from) {
    auto at = from;
    while (at > begin && blank(text[at - 1])) --at;
    if (at == begin || text[at - 1] == L'\n') return {Gap::strong, at};
    if (at == from) return {};
    const auto c = text[at - 1];
    if (any(ends, c)) return {Gap::strong, at};
    if (c == L':') return {Gap::weak, at};
    if (c != L',' && c != L'-' && c != L'–' && c != L'—') return {};
    --at;
    while (at > begin && blank(text[at - 1])) --at;
    return {Gap::weak, at};
}
// at fica depois da pontuação do comando e dos espaços.
Edge after(View text, std::size_t from, std::size_t end) {
    auto at = from;
    bool strong = false;
    while (at < end && any(L".!…;:,", text[at])) strong |= any(ends, text[at++]);
    const auto marks = at;
    while (at < end && blank(text[at])) ++at;
    if (at == end || text[at] == L'\n') return {Gap::strong, at};
    if (at == marks) return {};
    if (marks > from) return {strong ? Gap::strong : Gap::weak, at};
    if (text[at] != L'-' && text[at] != L'–' && text[at] != L'—') return {};
    ++at;
    while (at < end && blank(text[at])) ++at;
    return {Gap::weak, at};
}
bool quoted(View text) { return std::count(text.begin(), text.end(), L'"') % 2 != 0; }

// Uma frase da lista em qualquer lugar da fala. phrase é onde ela começa, depois de "literalmente".
// inside: pedida sem pausa antes, no meio da frase.
struct Match { Range range; std::size_t phrase = 0; Say say{}; bool literal = false, inside = false; Edge left, right; };
// "O capítulo é literalmente nova linha." A pausa depois da frase mostra que ela acabou ali. Um ponto depois de
// "literalmente" fecha a frase de antes, e entre duas vírgulas a palavra é só um comentário.
bool asks_inside(View text, Range part, const Match& m) {
    const auto next = m.range.end < part.end ? text[m.range.end] : L'\n';
    if (m.say >= Say::erase || m.right.gap == Gap::none || !(any(L".,;…\n", next) || (blank(next) && m.right.gap == Gap::strong))) return false;
    const auto gap = text.substr(m.range.begin + literal.size(), m.phrase - m.range.begin - literal.size());
    return std::ranges::all_of(gap, [](wchar_t c) { return blank(c) || c == L','; }) && !(any(gap, L',') && m.left.gap == Gap::weak);
}
std::vector<Match> matches(View text, Range part, const std::vector<Word>& words, const Phrases& phrases) {
    std::vector<Match> list;
    for (std::size_t i = 0; i < words.size(); ++i) {
        const bool asked = words[i].key == literal && i + 1 < words.size();
        const auto first = i + asked;
        // Entre frases que começam igual, vale a mais longa.
        std::optional<Say> say;
        std::size_t last = 0;
        std::wstring key;
        for (auto j = first; j < words.size() && (j == first || joined(text, words[j - 1].range.end, words[j].range.begin)); ++j) {
            key += (key.empty() ? L"" : L" ") + words[j].key;
            if (const auto it = phrases.all().find(key); it != phrases.all().end()) { say = it->second; last = j; }
        }
        if (!say) continue;
        if (asked) {
            // A pessoa pode fazer uma pausa depois de "literalmente".
            auto at = words[i].range.end;
            while (at < words[first].range.begin && any(L",.:…", text[at])) ++at;
            if (!joined(text, at, words[first].range.begin)) continue;
        }
        const Range range{words[i].range.begin, words[last].range.end};
        Match m{range, words[first].range.begin, *say, asked, false, before(text, part.begin, range.begin), after(text, range.end, part.end)};
        m.inside = asked && asks_inside(text, part, m);
        list.push_back(m);
        i = last;
    }
    return list;
}
// Separado do resto por uma pausa, que o motor escreve como pontuação.
bool separate(View text, std::vector<Match>::const_iterator it, std::vector<Match>::const_iterator end) {
    if (it->inside) return true;
    if (it->left.gap == Gap::none || it->right.gap == Gap::none) return false;
    const bool strong = it->left.gap == Gap::strong && it->right.gap == Gap::strong;
    if (it->literal) return strong;
    // Fechar sem ter aberto é só um jeito de falar.
    if (it->say == Say::close) return quoted(text.substr(0, it->left.at));
    if (it->say != Say::open || strong) return strong;
    // Uma vírgula também aparece em enumerações. Entre aspas, o par tira a dúvida.
    return std::any_of(it + 1, end, [&](const Match& m) { return m.say == Say::close && !m.literal && m.left.gap != Gap::none && m.right.gap != Gap::none && m.left.at > it->right.at; });
}
} // namespace

const wchar_t* say_name(Say say) {
    constexpr const wchar_t* names[]{L"Nova linha", L"Novo parágrafo", L"Abre aspas", L"Fecha aspas", L"Novo item", L"Apagar frase", L"Desfazer", L"Selecionar tudo"};
    return names[static_cast<int>(say)];
}

Phrases Phrases::standard() {
    Phrases phrases;
    for (int i = 0; i <= static_cast<int>(Say::all); ++i) {
        std::wstring phrase = say_name(static_cast<Say>(i));
        CharLowerBuffW(phrase.data(), 1);
        phrases.add(phrase, static_cast<Say>(i));
    }
    return phrases;
}

Phrases::Flaw Phrases::add(View phrase, Say say, std::size_t at) {
    if (std::ranges::any_of(phrase, [](wchar_t c) { return !blank(c) && !is_word(c); })) return Flaw::unreadable;
    auto key = key_of(phrase);
    if (key.empty()) return Flaw::empty;
    if (key == literal || key.starts_with(std::wstring(literal) + L' ')) return Flaw::reserved;
    if (!list_.emplace(std::move(key), say).second) return Flaw::repeated;
    written_.insert(written_.begin() + static_cast<std::ptrdiff_t>(std::min(at, written_.size())), {std::wstring(phrase), say});
    return Flaw::none;
}
std::optional<std::size_t> Phrases::remove(View phrase) {
    const auto key = key_of(phrase);
    if (!list_.erase(key)) return {};
    const auto at = std::ranges::find_if(written_, [&](const Written& one) { return key_of(one.text) == key; }) - written_.begin();
    written_.erase(written_.begin() + at);
    return static_cast<std::size_t>(at);
}
std::optional<Say> Phrases::owner(View phrase) const {
    const auto it = list_.find(key_of(phrase));
    return it == list_.end() ? std::nullopt : std::optional(it->second);
}
bool Phrases::reserves(View phrase) const {
    const auto key = key_of(phrase);
    return list_.contains(key) || key == literal || key.starts_with(std::wstring(literal) + L' ');
}
std::wstring Phrases::example() const {
    const auto it = std::ranges::find(written_, Say::paragraph, &Written::say);
    return it != written_.end() ? it->text : written_.empty() ? L"" : written_.front().text;
}

std::optional<Heard> next_command(View text, Range part, const Phrases& phrases, bool tight) {
    const auto words = split(text, part);
    const auto found = matches(text, part, words, phrases);
    for (auto it = found.begin(); it != found.end(); ++it) {
        const auto& m = *it;
        if (!separate(text, it, found.end())) continue;
        const auto to = m.range.end;
        if (m.literal) {
            std::wstring kept(text.substr(m.phrase, to - m.phrase));
            if (IsCharUpperW(text[m.range.begin])) CharUpperBuffW(kept.data(), 1);
            return Heard{m.range, std::move(kept), {}};
        }
        if (m.say >= Say::erase) continue;
        Heard heard{{m.left.at, m.right.at}, {}, m.say};
        auto& [begin, end] = heard.range;
        // Os espaços que sobraram da fala anterior, e os que já estavam depois do cursor.
        if (!tight && begin == part.begin) while (begin && blank(text[begin - 1])) --begin;
        if (!tight && end == part.end) while (end < text.size() && blank(text[end])) ++end;
        const wchar_t last = begin ? text[begin - 1] : L'\n';
        switch (m.say) {
        case Say::line: heard.text = L"\n"; break;
        case Say::paragraph: heard.text = L"\n\n"; break;
        case Say::item: heard.text = last == L'\n' ? L"- " : L"\n- "; break;
        case Say::open: heard.text = last == L'\n' || blank(last) || any(L"([{", last) ? L"\"" : L" \""; break;
        default:
            heard.text = L"\"";
            // O ponto depois do comando é da frase inteira, se a citação ainda não tiver o dela.
            if (!any(closing, last) && to < m.right.at && any(closing, text[to])) heard.text += text[to];
            if (blank(text[end - 1])) heard.text += L' ';
        }
        return heard;
    }
    return {};
}

bool cites(View text, Range part, const Phrases& phrases) {
    const auto words = split(text, part);
    const auto found = matches(text, part, words, phrases);
    for (auto it = found.begin(); it != found.end(); ++it) if (it->say == Say::open && !it->literal && separate(text, it, found.end())) return true;
    return false;
}

std::vector<Range> commanded(View text, Range part, const Phrases& phrases) {
    const auto words = split(text, part);
    const auto found = matches(text, part, words, phrases);
    std::vector<Range> list;
    bool open = false;
    for (auto it = found.begin(); it != found.end(); ++it) {
        if (!separate(text, it, found.end())) {
            // Uma citação aberta agora só fecha para quem lê o texto depois dos comandos.
            if (!open || it->say != Say::close || it->literal || it->left.gap == Gap::none || it->right.gap == Gap::none) continue;
        }
        if (open) list.back().end = it->range.end;
        else list.push_back(it->range);
        if (!it->literal && it->say == Say::open) open = true, list.back().end = part.end;
        else if (!it->literal && it->say == Say::close) open = false;
        else if (open) list.back().end = part.end;
    }
    return list;
}

std::optional<Say> lone_command(View text, const Phrases& phrases) {
    const auto words = split(text, {0, text.size()});
    if (words.empty()) return {};
    std::wstring key;
    for (std::size_t i = 0; i < words.size(); ++i) {
        if (i && !joined(text, words[i - 1].range.end, words[i].range.begin)) return {};
        key += (i ? L" " : L"") + words[i].key;
    }
    const auto it = phrases.all().find(key);
    if (it == phrases.all().end() || it->second < Say::erase) return {};
    const auto odd = [](wchar_t c) { return !blank(c) && !any(L".!…;,", c); };
    const auto first = words.front().range.begin, end = words.back().range.end;
    if (std::any_of(text.begin(), text.begin() + first, [](wchar_t c) { return !blank(c); }) || std::any_of(text.begin() + end, text.end(), odd)) return {};
    return it->second;
}

Range last_sentence(View text, std::size_t at) {
    auto end = at;
    while (end && is_space(text[end - 1])) --end;
    if (!end) return {at, at};
    auto begin = end;
    // Os sinais do fim são desta frase.
    while (begin && any(closing, text[begin - 1])) --begin;
    while (begin && text[begin - 1] != L'\n' && !(blank(text[begin - 1]) && begin > 1 && any(closing, text[begin - 2]))) --begin;
    return {begin, at};
}
} // namespace enuncy
