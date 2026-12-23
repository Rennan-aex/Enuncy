#include "review.hpp"
#include "letters.hpp"
#include "pattern.hpp"

#include <algorithm>
#include <array>
#include <map>
#include <string>
#include <tuple>

namespace enuncy {
namespace {
using namespace std::string_literals;
using View = LettersView;
constexpr auto fold = Pattern::fold;
constexpr auto lines = Pattern::lines;

Letters letters(std::wstring_view text) {
    Letters result;
    for (std::size_t i = 0; i < text.size(); ++i) {
        const char32_t c = text[i];
        if (c >= 0xD800 && c <= 0xDBFF && i + 1 < text.size() && text[i + 1] >= 0xDC00 && text[i + 1] <= 0xDFFF)
            result += 0x10000 + ((c - 0xD800) << 10) + (text[++i] - 0xDC00);
        else result += c;
    }
    return result;
}
std::wstring units(View text) {
    std::wstring result;
    for (const auto c : text) {
        if (c > 0xFFFF) {
            result += static_cast<wchar_t>(0xD800 + ((c - 0x10000) >> 10));
            result += static_cast<wchar_t>(0xDC00 + ((c - 0x10000) & 0x3FF));
        } else result += static_cast<wchar_t>(c);
    }
    return result;
}

View strip(View text) {
    while (!text.empty() && is_space(text.front())) text.remove_prefix(1);
    while (!text.empty() && is_space(text.back())) text.remove_suffix(1);
    return text;
}
View slice(View text, Pattern::Part part) { return text.substr(part.begin, part.end - part.begin); }
std::size_t count(View text, View part) {
    std::size_t found = 0;
    for (auto at = text.find(part); at != View::npos; at = text.find(part, at + part.size())) ++found;
    return found;
}
std::size_t count(View text, char32_t c) { return std::ranges::count(text, c); }

// Um trecho igual nos dois lados, como em difflib, sem elementos ignorados.
struct Same { std::size_t a, b, size; };
template<class T>
std::vector<Same> matching(const std::vector<T>& a, const std::vector<T>& b) {
    std::map<T, std::vector<std::size_t>> places;
    for (std::size_t j = 0; j < b.size(); ++j) places[b[j]].push_back(j);
    std::vector<Same> found;
    std::vector<std::array<std::size_t, 4>> queue{{0, a.size(), 0, b.size()}};
    while (!queue.empty()) {
        const auto [alo, ahi, blo, bhi] = queue.back();
        queue.pop_back();
        Same best{alo, blo, 0};
        std::map<std::size_t, std::size_t> before;
        for (auto i = alo; i < ahi; ++i) {
            std::map<std::size_t, std::size_t> now;
            if (const auto it = places.find(a[i]); it != places.end())
                for (const auto j : it->second) {
                    if (j < blo) continue;
                    if (j >= bhi) break;
                    const auto last = j ? before.find(j - 1) : before.end();
                    const auto size = now[j] = (last == before.end() ? 0 : last->second) + 1;
                    if (size > best.size) best = {i + 1 - size, j + 1 - size, size};
                }
            before = std::move(now);
        }
        if (!best.size) continue;
        found.push_back(best);
        if (alo < best.a && blo < best.b) queue.push_back({alo, best.a, blo, best.b});
        if (best.a + best.size < ahi && best.b + best.size < bhi) queue.push_back({best.a + best.size, ahi, best.b + best.size, bhi});
    }
    std::ranges::sort(found, {}, &Same::a);
    return found;
}

const Pattern guarded(U"[\"“”‘’«»`]|https?://|<\\||\\\0"s);
const Pattern stops(U"(?<!\\.)[.!?](?=\\s|$)|\\n+");
const Pattern denial(U"\\bnão\\b", fold);

std::vector<std::size_t> limits(View text) {
    std::vector<std::size_t> found{0};
    for (const auto& m : stops.all(text)) found.push_back(m[0].end);
    found.push_back(text.size());
    return found;
}
// Alguma citação aberta ou malformada.
bool quoting(View text) {
    return count(text, U'“') != count(text, U'”') || count(text, U'«') != count(text, U'»') ||
        count(text, U'‘') != count(text, U'’') || count(text, U'"') % 2;
}

// Uma mudança do catálogo, no texto em que foi procurada. A ordem dos campos é a da versão em Python.
struct Choice {
    std::size_t begin, end;
    Letters next, kind;
    auto operator<=>(const Choice&) const = default;
};

std::vector<Choice> proposals(View s) {
    if (quoting(s)) return {};
    const auto bounds = limits(s);
    std::vector<Choice> found;
    const auto from = [&](std::size_t i) { return *std::prev(std::ranges::upper_bound(bounds, i)); };
    const auto to = [&](std::size_t j) { return *std::ranges::lower_bound(bounds, j); };
    const auto add = [&](Pattern::Part part, View kind, Letters next) {
        const auto around = s.substr(from(part.begin), to(part.end) - from(part.begin));
        if (quoting(s.substr(0, part.begin)) || guarded.in(around) || around.size() > 640 || slice(s, part).find(U'\n') != View::npos) return;
        found.push_back({part.begin, part.end, std::move(next), Letters(kind)});
    };

    static const Letters day = U"(?:(?:na (?:segunda|terça|quarta|quinta|sexta)(?:-feira)?)|(?:no (?:sábado|domingo)))";
    static const Pattern slip(U"\\b" + day + U"[,.]\\s+não,\\s+(?=" + day + U"\\b)", fold);
    static const Pattern veto(U"\\b(?:se|nunca|nem|sem|exceto|ou|disse|citação|escreva)\\b|[?!]", fold);
    if (const auto days = slip.all(s); days.size() == 1 && !guarded.in(s) && !veto.in(s)) {
        const auto part = days[0][0];
        if (!denial.in(Letters(s.substr(0, part.begin)) + Letters(s.substr(part.end)))) add(part, U"retificação", U"");
    }
    static const Pattern order(U", não(?= (?:altere|envie|apague|acesse|mude|esqueça|abra|feche|faça|remova|salve)\\b)");
    static const Pattern opening(U"^(\\s*)(?:eu |nós |por favor, )?(?:se |caso |quando |não |nunca )", fold);
    static const Pattern linked(U"\\b(?:não|se|mas|nem|ou)\\b", fold);
    for (const auto& m : order.all(s)) {
        const auto before = s.substr(from(m[0].begin), m[0].begin - from(m[0].begin));
        if (!opening.in(before) && !linked.in(before)) add(m[0], U"separação de ordens", U". Não");
    }
    static const Pattern follow(U"(?<=[a-záéíóúãõçêô])\\. (Onde|Ou|Por)(?= [a-záéíóúãõçêô])");
    for (const auto& m : follow.all(s)) {
        const auto rest = s.substr(m[0].end, to(m[0].end) - m[0].end), word = slice(s, m[1]);
        if (rest.find(U'?') != View::npos || (word == U"Por" && !rest.starts_with(U" até "))) continue;
        add(m[0], U"continuação", (word == U"Onde" ? U", " : U" ") + casefold(word));
    }
    static const Pattern pause(U", (?:é|hum|ahn)(?:\\.\\.\\.|…)(?= [a-záéíóúãõçêô])");
    for (const auto& m : pause.all(s)) add(m[0], U"hesitação", U"");
    static const Pattern were(U"\\b[Hh]ouveram(?= (?:problemas|dificuldades|falhas|mudanças|erros)\\b)");
    for (const auto& m : were.all(s)) add(m[0], U"concordância", Letters(s.substr(m[0].begin, 5)));
    return found;
}

// O texto depois do espaço antes da vírgula.
Letters spaced(View text) {
    static const Pattern gap(U"(?<=[a-záéíóúãõçêô]) +,(?= [a-záéíóúãõçêô])");
    return guarded.in(text) || text.find(U'\n') != View::npos ? Letters(text) : gap.replace(text, U",");
}

// Só uma quantidade, unidade e correção final inequívocas, sem outro contexto.
std::optional<Letters> corrected(View text) {
    static const Letters hour = U"(?:[01]?\\d|2[0-3])h(?:[0-5]\\d)?";
    static const Letters number = U"(?:[1-9]\\d?|dois|três|quatro|cinco|seis|sete|oito|nove|dez|onze|doze)";
    static const Pattern time(U"(Entrega|Chegada|Saída|Reunião) às " + hour + U"\\. (?:Pera|Corrigindo), às (" + hour + U")\\.");
    static const Pattern amount(U"(Reserva|Reserve|Compre|Separe) " + number + U" (lugares|itens|livros|ingressos)\\. Corrigindo, (" + number + U")\\.");
    if (const auto m = time.whole(text)) return Pattern::expand(text, *m, U"\\1 às \\2.");
    if (const auto m = amount.whole(text)) return Pattern::expand(text, *m, U"\\1 \\3 \\2.");
    return {};
}

std::vector<Choice> choices(View t) {
    static const Pattern verb(U"\\b(queria|explica|preciso|você|pesquisar|vou|livros)$", fold);
    static const Pattern literal(U"\\b(quando|repita|disser|mantenha|literalmente|transcreva)\\b", fold);
    auto found = proposals(t);
    std::erase_if(found, [&](const Choice& c) {
        if (c.kind == U"hesitação" && t.substr(c.begin).starts_with(U", é") && !verb.in(t.substr(0, c.begin))) return true;
        return c.kind == U"retificação" && literal.in(t);
    });
    struct Rule { Pattern pattern; View next, kind; };
    static const Rule rules[]{
        {Pattern(U"^(Eu|Nós|Você|Ele|Ela) (\\w+)(?= \\w)", lines), U"\\1", U"repetição"},
        {Pattern(U"\\b([Aa] gente) vamos\\b"), U"\\1 vai", U"concordância"},
        {Pattern(U"\\b([OA]s [a-záéíóúãõçêô]+s) tá\\b"), U"\\1 estão", U"concordância"},
        {Pattern(U"\\b([Tt]u) vai\\b"), U"\\1 vais", U"concordância"},
        {Pattern(U"^(Leia|Confira|Revise|Abra) ([^,.\\n?!]+), não(?= assine\\b)", lines), U"\\1 \\2. Não", U"ordens"},
        {Pattern(U"^(Por favor|Nesse caso|Além disso|No entanto) (?=[a-z])", lines), U"\\1, ", U"vírgula"},
    };
    for (const auto& rule : rules)
        for (const auto& m : rule.pattern.all(t)) {
            if (rule.kind == U"repetição" && casefold(slice(t, m[1])) != slice(t, m[2])) continue;
            found.push_back({m[0].begin, m[0].end, Pattern::expand(t, m, rule.next), Letters(rule.kind)});
        }
    std::ranges::sort(found, std::greater{});
    return found;
}

struct Edited {
    Letters text;
    std::vector<Letters> kinds;
};

// Só o catálogo fornece texto para a saída, mesmo se a candidata inventar outros fatos.
Edited catalog(View original, View candidate) {
    static const Pattern literal(U"\\b(repita|literalmente|transcreva|disse|soletr[ea])\\b", fold);
    if (strip(original).empty() || guarded.in(original) || literal.in(original)) return {Letters(original)};
    if (const auto final = corrected(original); final && candidate == *final) return {*final, {U"retificação explícita"}};
    Edited result{spaced(original)};
    auto& t = result.text;
    if (t != original) result.kinds.push_back(U"espaço");
    const auto cut = [](View text, View marks) { return text.substr(0, text.find_first_of(marks)); };
    for (const auto& c : choices(t)) {
        const auto before = t.substr(0, c.begin), after = t.substr(c.end);
        // Contexto dos dois lados, até a frase vizinha.
        const auto last = before.find_last_of(U".!?\n");
        auto left = last == Letters::npos ? before : before.substr(last + 1);
        if (left.size() > 22) left = left.substr(left.size() - 22);
        const Letters right(cut(after, U".!?\n").substr(0, 22));
        const auto whole = left + c.next + right;
        auto target = Letters(strip(whole));
        const auto now = casefold(left + t.substr(c.begin, c.end - c.begin) + right);
        if (target.empty() || count(casefold(t), strip(now)) != 1) continue;
        // A caixa da âncora não autoriza reescrever grafia de nomes ou siglas.
        auto evidence = casefold(candidate);
        if (c.kind == U"continuação" && c.next == U" por") evidence = Pattern(U", por até ").replace(evidence, U" por até ");
        if (c.kind == U"retificação") {
            if (denial.in(evidence)) continue;
            // A pontuação do limite de preço pode mudar junto com a data.
            const View rest(after);
            target = Letters(strip(left + Letters(rest.substr(0, (std::min)(rest.find_first_of(U",.\n"), rest.find(U" por até "))))));
        }
        if (target.empty() || t.find(target) != Letters::npos || count(evidence, casefold(target)) != 1) continue;
        t = before + c.next + after;
        result.kinds.push_back(c.kind);
    }
    return result;
}

Letters canonical(Letters s) {
    struct Rule { Pattern pattern; View next; };
    static const Rule rules[]{
        {Pattern(U"\\b(?:pra|para)\\b"), U"para"},
        {Pattern(U"\\b(?:ter que|precisar) (?=[a-z]+(?:ar|er|ir)\\b)"), U"precisar "},
        {Pattern(U"\\b(?:é necessário|é preciso)\\b"), U"é preciso"},
        {Pattern(U"\\b(?:com o objetivo de|a fim de)\\b"), U"para"},
        {Pattern(U"\\b(?:[Éé] necessário que você|[Éé] preciso que você) "), U"É preciso que você "},
        {Pattern(U"\\b(?:[Ee]u gostaria que você|[Ee]u queria que você) "), U"Eu queria que você "},
        {Pattern(U"\\b(?:de maneira que seja possível|para poder) "), U"para poder "},
    };
    for (const auto& rule : rules) s = rule.pattern.replace(s, rule.next);
    return s;
}

enum class Level { none, blocked, simple, blue, amber };
struct Block {
    std::size_t begin, end;
    Letters original, next;
    Level level;
    std::vector<Letters> kinds;
};

std::pair<Level, Letters> classify(const Letters& a, const Letters& b) {
    static const Pattern risk(U"\\b(?:não|nunca|nem|se|sem|exceto|apenas|só|antes|depois|até|ou|menos|mais)\\b|[0-9<>=$%+#@_/]", fold);
    if (a == b) return {Level::none, {}};
    if (strip(a).empty() || strip(b).empty() || guarded.in(a + b)) return {Level::blocked, {}};
    if (corrected(a) == b) return {Level::amber, U"retificação explícita"};
    if (canonical(a) == canonical(b)) return {risk.in(a + b) ? Level::amber : Level::blue, U"reformulação"};
    return {Level::blocked, {}};
}

std::vector<Letters> sentences(View text) {
    std::vector<Letters> found;
    const auto bounds = limits(text);
    for (std::size_t i = 0; i + 1 < bounds.size(); ++i)
        if (bounds[i] < bounds[i + 1]) found.push_back(Letters(text.substr(bounds[i], bounds[i + 1] - bounds[i])));
    return found;
}

// Cada operação retém contexto visível, inclusive remoções e inserções.
std::vector<Block> blocks(const Letters& original, const Letters& candidate) {
    static const Pattern literal(U"\\b(repita|literalmente|transcreva|disse|soletre)\\b", fold);
    if (strip(original).empty() || strip(candidate).empty() || guarded.in(original) || literal.in(original)) return {};
    if (corrected(original) == candidate)
        return {{0, original.size(), original, candidate, Level::amber, {U"retificação explícita"}}};

    const auto bounds = limits(original), others = limits(candidate);
    const bool aligned = bounds.size() == others.size();
    const auto has = [](const std::vector<Letters>& kinds, View kind) { return std::ranges::find(kinds, kind) != kinds.end(); };
    const auto base = catalog(original, candidate);
    std::vector<Block> found;
    // Uma retificação ou junção pode atravessar o ponto entre duas frases.
    if (base.text != original && (!aligned || has(base.kinds, U"continuação"))) {
        const auto a = sentences(original), b = sentences(base.text);
        auto same = matching(a, b);
        same.push_back({a.size(), b.size(), 0});
        std::size_t i = 0, x = 0, begin = 0;
        for (const auto& next : same) {
            if (i < next.a || x < next.b) {
                if (i == next.a || x == next.b) return {};
                Letters before, after;
                for (; i < next.a; ++i) before += a[i];
                for (; x < next.b; ++x) after += b[x];
                const auto level = has(base.kinds, U"retificação") ? Level::amber : Level::blue;
                found.push_back({begin, begin + before.size(), before, after, level, {U"edições locais"}});
                begin += before.size();
            }
            for (std::size_t k = 0; k < next.size; ++k) begin += a[i + k].size();
            i = next.a + next.size;
            x = next.b + next.size;
        }
        return found;
    }
    for (std::size_t n = 0; n + 1 < bounds.size(); ++n) {
        const auto i = bounds[n], j = bounds[n + 1];
        const auto a = original.substr(i, j - i);
        if (strip(a).empty()) continue;
        const auto b = aligned ? candidate.substr(others[n], others[n + 1] - others[n]) : candidate;
        const auto [level, kind] = classify(a, b);
        if (level == Level::none) continue;
        if (aligned && level != Level::blocked) {
            found.push_back({i, j, a, b, level, {kind}});
            continue;
        }
        auto edited = catalog(a, b);
        if (aligned) {
            struct Term { Pattern right, plain; View name; };
            static const auto terms = [] {
                std::vector<Term> list;
                for (const View name : {U"Docker", U"GitHub", U"Python", U"TypeScript", U"JavaScript", U"Windows", U"Linux"})
                    list.push_back({Pattern(U"\\b" + Letters(name) + U"\\b"), Pattern(U"\\b" + casefold(name) + U"\\b"), name});
                return list;
            }();
            for (const auto& term : terms)
                if (term.right.in(b) && term.plain.in(edited.text)) {
                    edited.text = term.plain.replace(edited.text, term.name);
                    edited.kinds.push_back(U"grafia técnica");
                }
        }
        if (edited.text == a) continue;
        const bool risk = std::ranges::any_of(edited.kinds, [](const Letters& k) { return k.starts_with(U"retificação") || k == U"grafia técnica"; });
        const auto size = a.size() > edited.text.size() ? a.size() - edited.text.size() : edited.text.size() - a.size();
        found.push_back({i, j, a, edited.text, risk ? Level::amber : edited.kinds.size() > 1 || size >= 12 ? Level::blue : Level::simple, edited.kinds});
    }
    return found;
}

// Retira só palavras inteiras comuns. Ancora exclusões na palavra seguinte.
Block reduced(Block block) {
    const auto split = [](const Letters& text) {
        std::vector<Letters> parts;
        for (std::size_t i = 0; i < text.size();) {
            auto end = i + 1;
            if (is_word(text[i])) while (end < text.size() && is_word(text[end])) ++end;
            else if (is_space(text[i])) while (end < text.size() && is_space(text[end])) ++end;
            parts.push_back(text.substr(i, end - i));
            i = end;
        }
        return parts;
    };
    const auto a = split(block.original), b = split(block.next);
    const auto least = (std::min)(a.size(), b.size());
    std::size_t i = 0, j = 0;
    while (i < least && a[i] == b[i]) ++i;
    while (j < least - i && a[a.size() - 1 - j] == b[b.size() - 1 - j]) ++j;
    const auto middle = [&](const std::vector<Letters>& x) {
        Letters text;
        for (auto k = i; k < x.size() - j; ++k) text += x[k];
        return text;
    };
    const auto bare = [&] {
        return !std::ranges::any_of(middle(a), is_word) || !std::ranges::any_of(middle(b), is_word);
    };
    while (j && bare()) --j;
    const auto left = casefold(strip(middle(b)));
    if (left == U"na" || left == U"no" || left == U"às" || left == U"de" || left == U"em" || left == U"para")
        while (j) if (--j, std::ranges::any_of(b[b.size() - j - 1], is_word)) break;
    while (i && bare()) --i;
    auto original = middle(a), next = middle(b);
    if (original.empty() || next.empty()) return block;
    for (std::size_t k = 0; k < i; ++k) block.begin += a[k].size();
    block.end = block.begin + original.size();
    block.original = std::move(original);
    block.next = std::move(next);
    return block;
}

// Uma resposta, um código ou um texto alheio no lugar da revisão.
bool invalid(const Letters& text, const Letters& candidate) {
    static const Pattern marks(U"</?think>|<\\||```");
    static const Pattern code(U"^\\s*(?:#include|def |function |class |import |public static )", lines);
    static const Pattern answer(U"^(?:claro[!,]|aqui (?:vai|está)|resposta:|segue (?:o|a) )", fold);
    if (candidate.empty() || marks.in(candidate) || static_cast<double>(candidate.size()) > text.size() * 1.4 + 16 ||
        candidate[0] == U'{' || candidate[0] == U'[') return true;
    if (text == candidate) return false;
    if (code.in(candidate) || answer.match(candidate) || count(candidate, U'?') < count(text, U'?')) return true;
    const auto words = [](const Letters& from) {
        std::vector<Letters> found;
        static const Pattern word(U"\\w+");
        const auto low = casefold(from);
        for (const auto& m : word.all(low)) found.push_back(Letters(slice(low, m[0])));
        return found;
    };
    const auto a = words(text), b = words(candidate);
    std::size_t same = 0;
    for (const auto& part : matching(a, b)) same += part.size;
    return !a.empty() && 2.0 * same / (a.size() + b.size()) < 0.48;
}

// Em palavras de quem lê, sem repetir.
std::wstring reason(const Block& block) {
    static const std::map<View, std::wstring_view> names{
        {U"retificação", L"correção falada"}, {U"retificação explícita", L"correção falada"}, {U"edições locais", L"ajuste no trecho"},
        {U"continuação", L"frase unida"}, {U"ordens", L"frase separada"}, {U"separação de ordens", L"frase separada"},
        {U"grafia técnica", L"nome técnico"}};
    std::vector<std::wstring> shown;
    for (const auto& kind : block.kinds) {
        const auto it = names.find(kind);
        const auto name = it == names.end() ? units(kind) : std::wstring(it->second);
        if (std::ranges::find(shown, name) == shown.end()) shown.push_back(name);
    }
    // Como nas regras locais, só o espaço muda sem destaque.
    if (block.level == Level::simple && shown.size() == 1 && shown[0] == L"espaço") return {};
    std::wstring text = block.level == Level::amber ? L"Atenção: " : L"";
    for (const auto& name : shown) text += (&name == &shown[0] ? L"" : L", ") + name;
    if (block.level != Level::amber) CharUpperBuffW(text.data(), 1);
    return text;
}
} // namespace

std::optional<std::vector<Revision>> review_changes(std::wstring_view text, std::wstring_view candidate) {
    const auto all = letters(text), proposed = letters(candidate);
    const Letters original(strip(all)), next(strip(proposed));
    if (original.empty()) return std::vector<Revision>{};
    if (invalid(original, next)) return {};
    // Posição de cada caractere em unidades UTF-16.
    std::vector<std::size_t> place{0};
    const auto lead = static_cast<std::size_t>(std::ranges::find_if_not(all, is_space) - all.begin());
    for (const auto c : all) place.push_back(place.back() + (c > 0xFFFF ? 2 : 1));
    std::vector<Revision> list;
    for (const auto& block : blocks(original, next)) {
        const auto part = reduced(block);
        list.push_back({{place[lead + part.begin], place[lead + part.end]}, units(part.next), reason(part), part.level == Level::amber});
    }
    return list;
}
} // namespace enuncy
