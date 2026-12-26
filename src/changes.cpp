#include "changes.hpp"
#include "letters.hpp"
#include "pattern.hpp"

#include <algorithm>
#include <array>
#include <string>
#include <unordered_map>
#include <unordered_set>

namespace enuncy {
namespace {
using View = std::wstring_view;
constexpr auto npos = static_cast<std::size_t>(-1);

std::wstring lowered(View text) {
    std::wstring result(text);
    for (auto& c : result) c = static_cast<wchar_t>(lower(c));
    return result;
}
bool upper(wchar_t c) { return lower(c) != static_cast<char32_t>(c); }
bool digit(wchar_t c) { return c >= L'0' && c <= L'9'; }

std::vector<View> split(View text) {
    std::vector<View> found;
    for (std::size_t i = 0; i < text.size();) {
        const auto end = (std::min)(text.find(L' ', i), text.size());
        if (end > i) found.push_back(text.substr(i, end - i));
        i = end + 1;
    }
    return found;
}
// Lista fechada de palavras, em minúsculas.
struct Words {
    std::unordered_set<View> all;
    explicit Words(View text) { for (const auto word : split(text)) all.insert(word); }
    bool operator()(View word) const { return all.contains(word); }
};
// Pares "uma outra", em sequência. Uma palavra pode ter mais de um par.
struct Pairs {
    std::unordered_multimap<View, View> all;
    explicit Pairs(View text) {
        const auto words = split(text);
        for (std::size_t i = 0; i + 1 < words.size(); i += 2) all.emplace(words[i], words[i + 1]);
    }
    bool known(View from) const { return all.contains(from); }
    bool operator()(View from, View to) const {
        const auto [begin, end] = all.equal_range(from);
        return std::any_of(begin, end, [&](const auto& pair) { return pair.second == to; });
    }
};

// O que nunca é acrescentado, tirado, trocado nem movido.
const Words numbers(L"dois duas três quatro cinco seis sete oito nove dez onze doze treze catorze quatorze quinze dezesseis dezessete dezoito "
    L"dezenove vinte trinta quarenta cinquenta sessenta setenta oitenta noventa cem cento duzentos duzentas trezentos trezentas quatrocentos "
    L"quatrocentas quinhentos quinhentas seiscentos seiscentas setecentos setecentas oitocentos oitocentas novecentos novecentas mil milhão "
    L"milhões bilhão bilhões");
const Words times(L"dia dias semana semanas mês meses ano anos hora horas minuto minutos segundo segundos vez vezes noite noites manhã manhãs "
    L"tarde tardes século séculos década décadas");
const Words kept(L"não nunca nem sem se só somente apenas exceto salvo ou antes depois até mais menos talvez jamais eu tu você ele ela nós eles elas "
    L"vocês zero meio meia metade dobro triplo primeiro primeira segundo segunda terceiro terceira terça quarta quinta sexta sábado domingo segundas "
    L"terças quartas quintas sextas sábados domingos feira hoje ontem amanhã anteontem janeiro fevereiro março abril maio junho julho agosto "
    L"setembro outubro novembro dezembro real reais centavo centavos dólar dólares euro euros mg g kg ml l mm cm m km h min s dia dias "
    L"semana semanas mês meses ano anos hora horas minuto minutos segundos litro litros grama gramas quilo quilos metro metros quilômetro "
    L"quilômetros centímetro centímetros porcento graus");
const Words denials(L"não nunca nem sem só somente apenas exceto salvo talvez menos mais jamais");

struct Token {
    std::size_t begin, end;
    std::wstring low;
    bool word = false, first = false, name = false, closed = false;
    std::size_t sentence = 0;
};
bool number(const Token& t) { return t.word && (numbers(t.low) || std::ranges::all_of(t.low, digit)); }

std::vector<Token> tokens(View text) {
    std::vector<Token> all;
    for (std::size_t i = 0; i < text.size();) {
        if (is_space(text[i])) { ++i; continue; }
        auto end = i + 1;
        const bool word = is_word(text[i]);
        if (word) while (end < text.size() && is_word(text[end])) ++end;
        all.push_back({i, end, lowered(text.substr(i, end - i)), word});
        i = end;
    }
    const auto size = all.size();
    const auto joined = [&](std::size_t i) { return i && i < size && all[i - 1].end == all[i].begin; };
    bool words = false;
    for (std::size_t i = 0; i < size; ++i) {
        auto& t = all[i];
        if (i) {
            const auto gap = text.substr(all[i - 1].end, t.begin - all[i - 1].end);
            const auto& last = all[i - 1].low;
            // Reticências seguidas de minúscula são uma pausa, e não o fim da frase.
            const bool pause = last == L"…" || (last == L"." && joined(i - 1) && all[i - 2].low == L".");
            const bool ends = last == L"!" || last == L"?" || last == L"." || last == L"…";
            t.sentence = all[i - 1].sentence;
            if (gap.find_first_of(L"\r\n") != View::npos || (!gap.empty() && ends && !(pause && t.word && !upper(text[t.begin])))) {
                ++t.sentence;
                words = false;
            }
        }
        if (!t.word) continue;
        t.first = !words;
        words = true;
        const auto shown = text.substr(t.begin, t.end - t.begin);
        const bool inside = std::ranges::any_of(shown.substr(1), upper);
        t.name = inside || (!t.first && upper(shown[0]));
        // Palavra colada a um sinal faz parte de um código, endereço, arquivo ou palavra composta.
        auto next = i + 1;
        while (joined(next) && View(L",.;:!?…)").find(text[all[next].begin]) != View::npos) ++next;
        const bool glued = joined(next) || (joined(i) && !(all[i - 1].low == L"(" && !joined(i - 1)));
        t.closed = t.name || glued || kept(t.low) || numbers(t.low) || shown.find_first_of(L"0123456789_") != View::npos;
        if (t.low == L"gente" && i && all[i - 1].low == L"a") t.closed = all[i - 1].closed = true;
    }
    return all;
}

bool vowel(wchar_t c) { return View(L"aeiouáéíóúâêôãõ").find(c) != View::npos; }
// a termina em "end", e b é a mesma raiz com "next".
bool turns(View a, View b, View end, View next) {
    return a.size() > end.size() && a.ends_with(end) && b.size() == a.size() - end.size() + next.size() && b.ends_with(next) &&
        b.starts_with(a.substr(0, a.size() - end.size()));
}

// Singular e plural de nomes e adjetivos.
bool plural(View a, View b) {
    static const Words never(L"que e o a um uma de em por para com como onde quando muito tudo isso isto");
    if (a.size() < 2 || never(a)) return false;
    static const std::array<std::pair<View, View>, 14> ends{{{L"ão", L"ões"}, {L"ão", L"ães"}, {L"ão", L"ãos"}, {L"m", L"ns"}, {L"r", L"res"},
        {L"z", L"zes"}, {L"ês", L"eses"}, {L"al", L"ais"}, {L"el", L"éis"}, {L"el", L"eis"}, {L"ol", L"óis"}, {L"ul", L"uis"}, {L"il", L"is"}, {L"il", L"eis"}}};
    for (const auto& [end, next] : ends) if (turns(a, b, end, next)) return true;
    return vowel(a.back()) && !a.ends_with(L"ão") && b.size() == a.size() + 1 && b.starts_with(a) && b.back() == L's';
}
// Terceira pessoa do singular e do plural, no mesmo tempo verbal.
bool third(View a, View b) {
    static const Pairs odd(L"vai vão foi foram é são está estão tá estão tá tão tem têm vem vêm faz fazem fez fizeram quer querem quis quiseram diz dizem "
        L"disse disseram traz trazem trouxe trouxeram veio vieram teve tiveram esteve estiveram deu deram viu viram vê veem lê leem crê creem dá dão "
        L"pôs puseram põe põem soube souberam coube couberam pôde puderam  fará farão "
        L"dói doem");
    static const Words never(L"eu meu seu teu sou vou dou estou tou ou que se de e a me te lhe ele ela você onde houve");
    if (odd.known(a)) return odd(a, b);
    if (a.size() < 3 || never(a)) return false;
    if (turns(a, b, L"ou", L"aram") || turns(a, b, L"eu", L"eram") || turns(a, b, L"ém", L"êm") || turns(a, b, L"ói", L"oem") ||
        turns(a, b, L"ai", L"aem") || turns(a, b, L"ui", L"uem")) return true;
    if (a.ends_with(L"iu")) {
        const auto before = a[a.size() - 3], earlier = a.size() > 3 ? a[a.size() - 4] : L' ';
        const bool open = vowel(before) && !(before == L'u' && (earlier == L'g' || earlier == L'q'));
        return turns(a, b, L"iu", open ? L"íram" : L"iram");
    }
    if (a.back() == L'á') return a.size() > 3 && turns(a, b, L"á", L"ão");
    if (a.back() == L'a' || a.back() == L'e') return b.size() == a.size() + 1 && b.starts_with(a) && b.back() == L'm';
    return (a.back() == L'r' || a.back() == L'z') && b.size() == a.size() + 2 && b.starts_with(a) && b.ends_with(L"em");
}
// Terceira pessoa do singular e primeira do plural, no mesmo tempo verbal.
bool first(View a, View b) {
    static const Pairs odd(L"vai vamos foi fomos é somos está estamos tá estamos tá tamos tem temos vem vimos faz fazemos fez fizemos quer queremos quis "
        L"quisemos pode podemos pôde pudemos soube soubemos disse dissemos diz dizemos traz trazemos trouxe trouxemos veio viemos teve tivemos deu demos "
        L"viu vimos vê vemos lê lemos dá damos pôs pusemos põe pomos era éramos ia íamos esteve estivemos tinha tínhamos vinha vínhamos punha púnhamos "
        L"sai saímos cai caímos");
    static const Words never(L"eu meu seu teu sou vou dou estou ou que se de");
    if (odd.known(a)) return odd(a, b);
    if (a.size() < 3 || never(a)) return false;
    if (a.ends_with(L"ava")) return turns(a, b, L"ava", L"ávamos");
    if (a.ends_with(L"ia")) return turns(a, b, L"ia", L"íamos") || turns(a, b, L"ia", L"iamos");
    return turns(a, b, L"ou", L"amos") || turns(a, b, L"eu", L"emos") || turns(a, b, L"iu", vowel(a[a.size() - 3]) && a[a.size() - 3] != L'u' ? L"ímos" : L"imos") ||
        turns(a, b, L"a", L"amos") || turns(a, b, L"e", L"emos") || turns(a, b, L"e", L"imos");
}

std::wstring bare(View text) {
    static constexpr View marked = L"áàâãéêíóôõúüç", plain = L"aaaaeeiooouuc";
    std::wstring result(text);
    for (auto& c : result) if (const auto at = marked.find(c); at != View::npos) c = plain[at];
    return result;
}

const Words many(L"os as uns umas esses essas estes estas aqueles aquelas meus minhas teus tuas seus suas nossos nossas alguns algumas muitos muitas "
    L"vários várias poucos poucas outros outras todos todas quantos quantas tantos tantas ambos ambas diversos diversas");
const Words within(L"dos das nos nas aos às pelos pelas desses dessas destes destas daqueles daquelas nesses nessas nestes nestas naqueles naquelas");
const Words one(L"o a um uma esse essa este esta aquele aquela meu minha teu tua seu sua nosso nossa cada nenhum nenhuma algum alguma qualquer");
const Words places(L"de do da dos das em no na nos nas com para pra por pelo pela pelos pelas sem sobre entre até desde contra ao à aos às a sob "
    L"desse dessa deste desta desses dessas nesse nessa neste nesta num numa dele dela deles delas daquele daquela daqueles daquelas");
const Words joints(L"e mas que porque quando se enquanto pois como onde ou caso embora");
const Words openings(L"hoje ontem amanhã agora então aí daí lá aqui depois também já talvez só ainda nunca sempre");
const Words passing(L"não já ainda também só nunca sempre nem quase sequer se me te lhe lhes nos hoje ontem amanhã agora todos todas mesmo mesmos mesmas "
    L"juntos juntas realmente logo");

enum class Kind { agreement, repetition, pause, comma, accent, sound };
constexpr View names[]{L"concordância", L"repetição", L"hesitação", L"vírgula", L"acento", L"palavra parecida"};

// Uma mudança exata e o trecho mostrado em volta dela, que sempre tem uma palavra dos dois lados.
struct Edit {
    std::size_t begin, end;
    std::wstring text;
    Kind kind;
    std::size_t from, to, sentence, words;
};

enum class Person { none, they, we, group, single };

class Judge {
public:
    Judge(View text, View candidate) : text_(text), a_(tokens(text)), b_(tokens(candidate)) {}

    std::vector<Edit> run() {
        if (a_.empty() || b_.empty() || a_.size() * b_.size() > 4'000'000) return {};
        align();
        for (const auto& t : a_) now_.push_back(t.low);
        plural_.assign(a_.size(), false);
        for (std::size_t i = 0; i < a_.size(); ++i) {
            if (!a_[i].word) continue;
            repetition(i);
            // As palavras repetidas já têm a mudança delas.
            if (i >= settled_) {
                pause(i);
                swap(i);
                comma(i);
            }
            static const Words loose(L"mas mais menos depois antes");
            const auto& w = now_[i];
            plural_[i] = many(w) || within(w) || counted(i) || (beside(i) && plural_[i - 1] && w.back() == L's' && !loose(w));
        }
        limit();
        std::ranges::sort(edits_, {}, &Edit::begin);
        return std::move(edits_);
    }

private:
    // A palavra i vem logo depois de outra, só com espaço entre as duas.
    bool beside(std::size_t i) const {
        return i && i < a_.size() && a_[i].word && a_[i - 1].word && a_[i].sentence == a_[i - 1].sentence && a_[i - 1].end < a_[i].begin;
    }
    // "Dois" ou "3" antes de um nome. Em "do 302" e "no 5", o número só identifica.
    bool counted(std::size_t i) const {
        if (!number(a_[i]) || a_[i].low == L"1" || a_[i].low == L"0") return false;
        const auto before = beside(i) ? View(now_[i - 1]) : View();
        return !one(before) && !(digit(a_[i].low[0]) && places(before) && !within(before) && before != L"de" && before != L"com" && before != L"para");
    }
    bool same(std::size_t i) const { return match_[i] != npos && b_[match_[i]].low == a_[i].low; }
    bool sign(std::size_t i, View mark) const { return i < a_.size() && a_[i].low == mark; }

    // Alinha as duas listas pelo menor número de trocas. No empate, fica a primeira palavra igual.
    void align() {
        const auto n = a_.size(), m = b_.size(), row = m + 1;
        std::vector<unsigned> cost((n + 1) * row);
        const auto change = [&](std::size_t i, std::size_t j) -> unsigned {
            const auto &x = a_[i], &y = b_[j];
            if (x.low == y.low) return 0;
            if (!x.word || !y.word) return 5;
            return x.low[0] == y.low[0] && (x.low.size() < 3 || y.low.size() < 3 || x.low[1] == y.low[1]) ? 2 : 3;
        };
        for (std::size_t j = 1; j <= m; ++j) cost[j] = static_cast<unsigned>(2 * j);
        for (std::size_t i = 1; i <= n; ++i) {
            cost[i * row] = static_cast<unsigned>(2 * i);
            for (std::size_t j = 1; j <= m; ++j)
                cost[i * row + j] = (std::min)({cost[(i - 1) * row + j] + 2, cost[i * row + j - 1] + 2, cost[(i - 1) * row + j - 1] + change(i - 1, j - 1)});
        }
        match_.assign(n, npos);
        for (auto i = n, j = m; i || j;) {
            const auto here = cost[i * row + j];
            if (i && here == cost[(i - 1) * row + j] + 2) --i;
            else if (j && here == cost[i * row + j - 1] + 2) --j;
            else match_[--i] = --j;
        }
    }

    void add(std::size_t begin, std::size_t end, std::wstring text, Kind kind, std::size_t from, std::size_t to, std::size_t sentence, std::size_t words) {
        edits_.push_back({begin, end, std::move(text), kind, from, to, sentence, words});
    }
    void put(std::size_t i, std::wstring next, Kind kind) {
        const auto& t = a_[i];
        now_[i] = next;
        if (upper(text_[t.begin])) next[0] = static_cast<wchar_t>(reinterpret_cast<std::uintptr_t>(CharUpperW(reinterpret_cast<LPWSTR>(static_cast<std::uintptr_t>(next[0])))));
        add(t.begin, t.end, std::move(next), kind, t.begin, t.end, t.sentence, 1);
    }

    // "da da cozinha". A pessoa pode repetir de propósito, então os pares comuns e os seguidos de pausa ficam.
    void repetition(std::size_t i) {
        if (beside(i) && a_[i - 1].low == a_[i].low) return;
        auto last = i;
        while (beside(last + 1) && a_[last + 1].low == a_[i].low) ++last;
        if (last == i) return;
        static const Words meant(L"para já logo muito muita muitos muitas quase bem bom tudo assim devagar pouco longe perto tão blá tic toc tique ha haha rá "
            L"cri au miau pega corre esconde pisca puxa quebra troca empurra bate lero reco cai treme agarra oi tchau alô vai vem anda calma obrigado obrigada "
            L"sim claro certo isso cedo sempre aqui ali lá");
        static const Words small(L"o a os as de do da dos das em no na nos nas com por pelo pela que e é um uma ao à às aos me te lhe foi está tá tem são meu "
            L"minha seu sua esse essa este esta como quando porque mas pra");
        const auto& w = a_[i].low;
        std::size_t left = 0;
        for (auto k = i; k <= last; ++k) {
            if (held(k)) return;
            left += same(k);
        }
        if (left != 1 || meant(w) || (w == L"que" && beside(i) && a_[i - 1].low == L"o")) return;
        const bool follows = beside(last + 1);
        if (!small(w) && !follows) return;
        if ((w == L"um" || w == L"uma") && ((follows && number(a_[last + 1])) || (beside(i) && number(a_[i - 1])))) return;
        settled_ = last + 1;
        add(a_[i].end, a_[last].end, L"", Kind::repetition, a_[i].begin, a_[last].end, a_[i].sentence, last - i);
    }

    // Quantos sinais formam a pausa que começa em i: uma vírgula ou reticências.
    std::size_t gap(std::size_t i) const {
        if (sign(i, L",") || sign(i, L"…")) return 1;
        std::size_t n = 0;
        while (sign(i + n, L".") && (!n || a_[i + n - 1].end == a_[i + n].begin)) ++n;
        return n > 1 ? n : 0;
    }
    // "hum" entre pausas. "É" só com reticências, porque também é verbo.
    void pause(std::size_t i) {
        static const Words sounds(L"hum humm hmm hm ahn ahm ãh ah");
        const auto& w = a_[i].low;
        const bool verb = w == L"é";
        if (!verb && !sounds(w)) return;
        const auto size = gap(i + 1);
        const auto next = i + 1 + size;
        if (!size || (verb && sign(i + 1, L",")) || next >= a_.size() || !a_[next].word || a_[next].sentence != a_[i].sentence || !same(next)) return;
        const auto place = match_[next];
        // "Hum, não, pode ir": a vírgula antes de "não" também diz a que ele se refere.
        if (a_[next].low == L"não" && sign(next + 1, L",")) return;
        if (a_[i].first) {
            // "Ah" no começo pode ser só o tom da fala.
            const auto& t = a_[next];
            if (w == L"ah" || same(i) || t.name || digit(text_[t.begin]) || (place && b_[place - 1].sentence == b_[place].sentence)) return;
            auto shown = std::wstring(text_.substr(t.begin, t.end - t.begin));
            CharUpperBuffW(shown.data(), 1);
            add(a_[i].begin, t.end, std::move(shown), Kind::pause, a_[i].begin, t.end, t.sentence, 1);
            return;
        }
        auto before = i;
        while (before && !a_[before - 1].word) --before;
        const auto signs = i - before;
        if (!before || !signs || gap(before) != signs) return;
        const auto last = before - 1;
        const auto &x = a_[last], &y = a_[next];
        // O modelo pode ter ficado com o segundo "é" de "é, é...".
        const auto held = same(last) ? match_[last] : verb && x.low == w && same(i) ? match_[i] : npos;
        if (held == npos || (same(i) && match_[i] != held) || place <= held || place - held > 2 || (place - held == 2 && b_[held + 1].low != L",")) return;
        if (x.sentence != y.sentence || denials(x.low)) return;
        // Dois valores, dois nomes ou a mesma palavra dos dois lados são uma correção falada, e não uma pausa.
        const auto fact = [](const Token& t) { return t.name || number(t) || (t.closed && !Words(L"eu tu você ele ela nós eles elas vocês se até antes depois ou").all.contains(t.low)); };
        if (fact(x) && fact(y)) return;
        for (auto k = last + 1; k-- > 0 && last - k < 4 && a_[k].sentence == y.sentence;) if (a_[k].low == y.low) return;
        // Sem o verbo, "A resposta é, é... três" perderia o sentido.
        static const Words open(L"é que de do da em no na com para pra por o a os as um uma e queria quero preciso precisa vou vai explica acho tem era foi pesquisar");
        if (verb && !open(x.low)) return;
        static const Words starts(L"então bom bem olha enfim aliás daí aí agora");
        const bool comma = place - held == 2 || (x.first && starts(x.low));
        add(x.end, a_[next - 1].end, comma ? L"," : L"", Kind::pause, x.begin, a_[next - 1].end, x.sentence, 1);
    }

    std::size_t start(std::size_t i) const {
        while (i && a_[i - 1].sentence == a_[i].sentence) --i;
        return i;
    }
    // Quantas palavras da lista de expressões começam em i. A maior vale.
    std::size_t phrase(std::size_t i, const std::vector<View>& list) const {
        std::size_t best = 0;
        for (const auto text : list) {
            const auto words = split(text);
            bool all = i + words.size() <= a_.size();
            for (std::size_t k = 0; all && k < words.size(); ++k) all = a_[i + k].low == words[k] && (!k || beside(i + k));
            if (all) best = (std::max)(best, words.size());
        }
        return best;
    }
    // "Voce" sem acento também é item protegido.
    bool held(std::size_t i) const { return a_[i].closed || a_[i].low == L"voce" || a_[i].low == L"voces"; }
    // A vírgula que falta depois da palavra i. Nunca tira uma, nem mexe ao lado de item protegido.
    void comma(std::size_t i) {
        if (!beside(i + 1) || match_[i] == npos || b_[match_[i]].low != now_[i] || match_[i + 1] != match_[i] + 2 || b_[match_[i] + 1].low != L"," || held(i) || held(i + 1)) return;
        static const std::vector<View> openers{L"por favor", L"além disso", L"no entanto", L"nesse caso", L"neste caso", L"entretanto", L"contudo", L"todavia",
            L"porém", L"ou seja", L"por exemplo", L"infelizmente", L"felizmente", L"na verdade", L"enfim", L"aliás", L"sendo assim", L"dessa forma", L"desse modo",
            L"por outro lado", L"de qualquer forma", L"pelo contrário", L"em primeiro lugar"};
        static const std::vector<View> clauses{L"quando", L"se", L"como", L"enquanto", L"caso", L"embora", L"conforme", L"assim que", L"logo que", L"já que",
            L"sempre que", L"depois que", L"desde que", L"mesmo que", L"ainda que", L"visto que", L"uma vez que", L"toda vez que", L"apesar de"};
        auto from = start(i);
        for (auto k = from; k < a_.size() && a_[k].sentence == a_[i].sentence; ++k) if (sign(k, L"?") || (k < i && !a_[k].word)) return;
        if (from + 1 < i && (a_[from].low == L"mas" || a_[from].low == L"e")) ++from;
        if (const auto size = phrase(from, openers); size && from + size == i + 1) return point(i);
        const auto size = phrase(from, clauses);
        const auto &x = a_[i].low, &y = a_[i + 1].low;
        if (!size || i < from + size || places(x) || one(x) || many(x) || joints(x) || (places(y) && y != L"a") || joints(y)) return;
        point(i);
    }
    void point(std::size_t i) { add(a_[i].end, a_[i].end, L",", Kind::comma, a_[i].begin, a_[i].end, a_[i].sentence, 0); }

    // As palavras da resposta no lugar de n palavras do ditado, entre vizinhas que continuam alinhadas.
    bool became(std::size_t i, std::size_t n, View words) const {
        const auto right = i + n < a_.size() ? match_[i + n] : b_.size();
        if (right == npos || (i && match_[i - 1] == npos)) return false;
        auto at = i ? match_[i - 1] + 1 : 0;
        for (const auto word : split(words)) if (at >= right || b_[at++].low != word) return false;
        return at == right;
    }

    // Só uma palavra trocada por outra. O resto da resposta não conta.
    void swap(std::size_t i) {
        const auto& t = a_[i];
        if (t.closed) return;
        if (sound(i)) return;
        if (match_[i] == npos || same(i)) return;
        const auto& next = b_[match_[i]];
        if (!next.word || (next.name && !(t.first && upper(text_[t.begin])))) return;
        if (accent(i, next.low)) return put(i, next.low, Kind::accent);
        if (next.closed && !next.name) return;
        if (verb(i, next.low) || noun(i, next.low)) put(i, next.low, Kind::agreement);
    }

    bool accent(std::size_t i, View next) const {
        const auto& w = a_[i].low;
        if (a_[i].first || bare(w) != bare(next) || bare(w) != w) return false;
        static const Pairs sure(L"voce você voces vocês tambem também alguem alguém ninguem ninguém porem porém alem além possivel possível impossivel impossível "
            L"facil fácil dificil difícil util útil rapido rápido rapida rápida proximo próximo proxima próxima tecnico técnico tecnica técnica cafe café onibus "
            L"ônibus escritorio escritório relatorio relatório horario horário necessario necessário necessaria necessária formulario formulário usuario usuário "
            L"funcionario funcionário salario salário calendario calendário aniversario aniversário endereco endereço servico serviço preco preço cabeca cabeça "
            L"comeco começo almoco almoço familia família memoria memória historico histórico codigo código titulo título paragrafo parágrafo grafico gráfico "
            L"automatico automático eletrica elétrica eletrico elétrico basico básico basica básica otimo ótimo otima ótima pessimo péssimo unico único unica única "
            L"lampada lâmpada camera câmera ate até voo vôo experiencia experiência emergencia emergência urgencia urgência frequencia frequência "
            L"paciencia paciência ciencia ciência audiencia audiência garagem garagem saude saúde irma irmã irmao irmão armario armário estomago estômago hospede hóspede");
        // Também são verbos, então dependem do artigo.
        static const Pairs named(L"medico médico publico público pratica prática musica música duvida dúvida numero número fabrica fábrica analise análise "
            L"copia cópia maquina máquina medica médica politica política credito crédito debito débito deposito depósito transito trânsito inicio início "
            L"anuncio anúncio negocio negócio premio prêmio oficio ofício noticia notícia denuncia denúncia ultimo último ultima última agencia agência "
            L"referencia referência pagina página agua água policia polícia");
        if (w == L"ate" || w == L"voo") return false;
        if (sure(w, next)) return true;
        if (named(w, next)) {
            static const Words article(L"o a um uma do da no na ao à pelo pela meu minha seu sua nosso nossa esse essa este esta outro outra");
            static const Words subjects(L"eu tu você ele ela nós eles elas vocês quem que não");
            return beside(i) && article(a_[i - 1].low) && !(beside(i - 1) && subjects(a_[i - 2].low));
        }
        return (w.size() >= 4 && (turns(w, next, L"ao", L"ão") || turns(w, next, L"cao", L"ção"))) || turns(w, next, L"coes", L"ções") ||
            turns(w, next, L"soes", L"sões") || turns(w, next, L"avel", L"ável") || turns(w, next, L"ivel", L"ível");
    }

    // Palavras que soam igual. A frase em volta precisa mostrar qual é a certa.
    bool sound(std::size_t i) {
        const auto& t = a_[i];
        if (t.first) return false;
        const auto word = [&](std::size_t k) -> View { return beside(k) ? View(a_[k].low) : View(); };
        const auto before = beside(i) ? View(a_[i - 1].low) : View(), after = word(i + 1);
        const auto take = [&](std::size_t n, View next) {
            if (!became(i, n, next)) return false;
            const auto end = a_[i + n - 1].end;
            add(t.begin, end, std::wstring(next), Kind::sound, t.begin, end, t.sentence, n);
            now_[i] = next;
            return true;
        };
        const auto& w = t.low;
        if (w == L"acerca") return !Words(L"de do da dos das disso disto desse dessa deste desta daquele daquela").all.contains(after) && take(1, L"a cerca");
        if (w == L"há") return before == L"daqui" && take(1, L"a");
        if (w == L"a") {
            // "A dois anos atrás" é tempo que passou.
            return beside(i + 1) && number(a_[i + 1]) && beside(i + 2) && times(a_[i + 2].low) && word(i + 3) == L"atrás" && before != L"daqui" && take(1, L"há");
        }
        if (w == L"por") {
            static const Words tries(L"vou vai vamos vão quero quer preciso precisa pode podemos posso");
            static const Words things(L"o a os as um uma meu minha seu sua");
            return tries(before) && things(after) && take(1, L"pôr");
        }
        if (w == L"mal") return Words(L"humor cheiro tempo jeito exemplo gosto hálito negócio estado").all.contains(after) && take(1, L"mau");
        if (w == L"viajem") return Words(L"a uma da na boa minha sua nossa essa esta").all.contains(before) && take(1, L"viagem");
        if (w == L"traz") return Words(L"de por para pra").all.contains(before) && take(1, L"trás");
        if (w == L"concerteza") return take(1, L"com certeza");
        if (w == L"derrepente") return take(1, L"de repente");
        if (w == L"porisso") return take(1, L"por isso");
        if (w == L"apartir") return take(1, L"a partir");
        if (w == L"encima") return take(1, L"em cima");
        if (w == L"afim") return after == L"de" && take(1, L"a fim");
        return false;
    }

    // Quem faz a ação do verbo em i, só quando está logo antes e sem outra leitura.
    Person subject(std::size_t i) const {
        auto k = i;
        while (beside(k) && passing(now_[k - 1])) --k;
        if (!beside(k)) return Person::none;
        const auto p = k - 1;
        const auto& w = now_[p];
        const auto led = [&](std::size_t at) { return beside(at) && places(now_[at - 1]); };
        const auto paired = [&](std::size_t at) { return beside(at) && (now_[at - 1] == L"e" || now_[at - 1] == L"ou" || now_[at - 1] == L"nem"); };
        if (w == L"eles" || w == L"elas" || w == L"vocês") return led(p) ? Person::none : Person::they;
        if (w == L"nós") return led(p) ? Person::none : Person::we;
        if (w == L"gente" && beside(p) && now_[p - 1] == L"a") return led(p - 1) || paired(p - 1) ? Person::none : Person::group;
        if (w == L"ele" || w == L"ela" || w == L"você" || w == L"ninguém" || w == L"alguém") return led(p) || paired(p) ? Person::none : Person::single;
        if (w == L"e") return done_ == Person::none || since_ != a_[i].sentence ? Person::none : done_;
        if (w == L"que") return p && beside(p) && plural_[p - 1] && !many(now_[p - 1]) && !number(a_[p - 1]) ? Person::they : Person::none;

        auto c = p;
        while (beside(c) && !joints(now_[c - 1])) --c;
        const auto lead = beside(c) ? View(now_[c - 1]) : c && a_[c - 1].sentence == a_[c].sentence ? View(L",") : View();
        while (c < p && openings(now_[c])) ++c;
        const bool group = many(now_[c]) || counted(c), alone = one(now_[c]) && now_[c] != L"um" && now_[c] != L"uma";
        if (!group && !alone) return Person::none;
        auto h = c + 1;
        while (h <= p && (many(now_[h]) || one(now_[h]) || number(a_[h]))) ++h;
        if (h > p && now_[c] == L"as") return Person::none;
        // Tempo e medida dizem quanto, e não quem: "cinco reais é pouco".
        if (h <= p && (times(now_[h]) || kept(now_[h]))) return Person::none;
        static const Words pronouns(L"eu tu ele ela você nós eles elas vocês quem");
        for (auto at = h + 1; at <= p; ++at) {
            const bool tied = places(now_[at - 1]);
            if (!tied && (pronouns(now_[at]) || one(now_[at]) || many(now_[at]) || (a_[at].name && !a_[at - 1].name && !one(now_[at - 1])))) return Person::none;
        }
        if (group) return Person::they;
        static const Words crowds(L"maioria minoria metade parte resto restante grupo par dupla dúzia série conjunto número quantidade casal totalidade porção");
        static const Words clear(L"mas que porque quando se enquanto pois onde");
        if (h > p || crowds(now_[h]) || now_[h].back() == L's' || (!lead.empty() && !clear(lead))) return Person::none;
        return Person::single;
    }

    // O verbo i abre a oração, fora palavras como "já" e "não".
    bool opens(std::size_t i) const {
        while (beside(i) && (passing(now_[i - 1]) || openings(now_[i - 1]))) --i;
        return !beside(i) || joints(now_[i - 1]);
    }
    // Uma quantidade maior que um a partir de i, com o nome que vem depois.
    bool several(std::size_t i, bool time) const {
        if (!beside(i) || !(many(now_[i]) || (number(a_[i]) && now_[i] != L"1"))) return false;
        if (now_[i] == L"as" && beside(i + 1) && number(a_[i + 1])) return false;
        auto k = i + 1;
        while (beside(k) && (many(now_[k]) || number(a_[k]))) ++k;
        return time || !beside(k) || !times(now_[k]);
    }

    bool verb(std::size_t i, View next) {
        const auto& w = a_[i].low;
        const auto after = beside(i + 1) ? View(now_[i + 1]) : View();
        // Haver e fazer sem sujeito.
        static const Pairs exist(L"houveram houve haviam havia houverão haverá haverão haverá haveriam haveria hajam haja houvessem houvesse houverem houver");
        static const Pairs pass(L"fazem faz faziam fazia fizeram fez farão fará");
        static const Words helpers(L"vão podem devem iam podiam deviam poderiam deveriam");
        auto k = i;
        while (beside(k) && passing(now_[k - 1])) --k;
        const bool owned = beside(k) && (plural_[k - 1] || Words(L"eles elas vocês").all.contains(now_[k - 1]));
        if (exist.known(w)) {
            static const Words amount(L"um uma muito muita pouco pouca tanto tanta");
            return exist(w, next) && !owned && beside(i + 1) && (several(i + 1, true) || amount(after) || (after.back() == L's' && !places(after)));
        }
        if (helpers(w) && after == L"haver") return !owned && third(next, w);
        if (pass.known(w) || (helpers(w) && after == L"fazer")) {
            const auto at = pass.known(w) ? i + 1 : i + 2;
            const bool since = opens(i) && !(beside(k) && joints(now_[k - 1])) && several(at, true) && (times(beside(at + 1) ? View(now_[at + 1]) : View()));
            if (since) return pass.known(w) ? pass(w, next) : third(next, w);
        }
        auto who = subject(i);
        // "Chegou as peças", com quem faz a ação depois do verbo.
        if (who == Person::none && opens(i)) {
            static const std::vector<View> stems{L"falt", L"sobr", L"rest", L"bast", L"cheg", L"entr", L"acontec", L"aparec", L"ocorr", L"nasc", L"morr", L"exist", L"surg", L"sumi", L"sai", L"cai", L"vei"};
            const auto stem = std::ranges::find_if(stems, [&](View s) { return w.starts_with(s); });
            if (stem != stems.end() && several(i + 1, stem - stems.begin() < 4)) who = Person::they;
        }
        const bool fits = who == Person::they ? third(w, next) : who == Person::we ? first(w, next) :
            who == Person::group ? first(next, w) || third(next, w) : who == Person::single && third(next, w);
        if (fits) {
            done_ = who;
            since_ = a_[i].sentence;
        }
        return fits;
    }

    // Nome ou adjetivo que segue uma quantidade ou um verbo já no plural.
    bool noun(std::size_t i, View next) const {
        if (a_[i].first || !plural(a_[i].low, next) || !beside(i)) return false;
        if (plural_[i - 1]) return true;
        static const Words links(L"estão são foram eram ficaram ficam ficavam estavam continuam continuavam parecem pareciam seguem andam sejam estejam serão "
            L"estarão ficarão estiveram estamos somos fomos ficamos");
        static const Words between(L"muito bem mais menos tão bastante todos todas já quase ainda");
        static const Words ahead(L"vão podem devem iam precisam tinham têm vamos");
        auto k = i;
        while (beside(k) && between(now_[k - 1])) --k;
        if (!beside(k)) return false;
        if (links(now_[k - 1])) return true;
        return (now_[k - 1] == L"ser" || now_[k - 1] == L"ficar" || now_[k - 1] == L"estar" || now_[k - 1] == L"sido") && beside(k - 1) && ahead(now_[k - 2]);
    }

    // Se mais de um terço das palavras da frase mudaria, a frase inteira fica como está.
    void limit() {
        std::unordered_map<std::size_t, std::size_t> total, changed;
        for (const auto& t : a_) total[t.sentence] += t.word;
        for (const auto& e : edits_) changed[e.sentence] += e.words;
        std::erase_if(edits_, [&](const Edit& e) { return 3 * changed[e.sentence] > total[e.sentence]; });
    }

    View text_;
    std::vector<Token> a_, b_;
    std::vector<std::size_t> match_;
    // O ditado com as trocas já aceitas, e quais palavras fazem parte de um nome no plural.
    std::vector<std::wstring> now_;
    std::vector<bool> plural_;
    std::vector<Edit> edits_;
    Person done_ = Person::none;
    std::size_t settled_ = 0, since_ = 0;
};

// Citações, endereços e pedidos ao pé da letra ficam de fora, como no catálogo.
bool literal(View text) {
    static const Pattern marks(U"[\"“”‘’«»`@]|https?://|www\\.|<\\|", Pattern::fold);
    static const Pattern words(U"\\b(repita|literalmente|transcreva|disse|soletr[ea])\\b", Pattern::fold);
    const Letters all(text.begin(), text.end());
    return marks.in(all) || words.in(all) || text.find(L'\0') != View::npos;
}
} // namespace

std::optional<std::vector<Revision>> accepted_changes(std::wstring_view text, std::wstring_view candidate) {
    auto list = review_changes(text, candidate);
    if (!list || literal(text)) return list;
    auto edits = Judge(text, candidate).run();
    const auto& known = *list;
    std::erase_if(edits, [&](const Edit& e) {
        return std::ranges::any_of(known, [&](const Revision& r) { return e.from <= r.range.end && r.range.begin <= e.to; });
    });
    std::vector<Revision> more;
    for (std::size_t i = 0; i < edits.size();) {
        // Trocas que se tocam viram um destaque só, e uma concordância seguida de outra também.
        auto end = i + 1;
        auto to = edits[i].to;
        const auto joined = [&](const Edit& e) {
            if (e.from <= to) return true;
            const auto between = text.substr(to, e.from - to);
            return e.kind == Kind::agreement && edits[end - 1].kind == Kind::agreement && e.sentence == edits[i].sentence &&
                std::ranges::all_of(between, [](wchar_t c) { return c == L' '; });
        };
        while (end < edits.size() && joined(edits[end])) to = (std::max)(to, edits[end++].to);
        Revision next{{edits[i].from, to}, {}};
        auto at = edits[i].from;
        std::vector<Kind> kinds;
        for (; i < end; ++i) {
            const auto& e = edits[i];
            next.text.append(text.substr(at, e.begin - at)).append(e.text);
            at = e.end;
            next.attention |= e.kind == Kind::sound;
            if (std::ranges::find(kinds, e.kind) == kinds.end()) kinds.push_back(e.kind);
        }
        next.text.append(text.substr(at, to - at));
        for (const auto kind : kinds) (next.reason += next.reason.empty() ? L"" : L", ") += names[static_cast<int>(kind)];
        if (next.attention) next.reason.insert(0, L"Atenção: ");
        else CharUpperBuffW(next.reason.data(), 1);
        more.push_back(std::move(next));
    }
    list->insert(list->end(), std::make_move_iterator(more.begin()), std::make_move_iterator(more.end()));
    std::ranges::sort(*list, {}, [](const Revision& r) { return r.range.begin; });
    return list;
}
} // namespace enuncy
