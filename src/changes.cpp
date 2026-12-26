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

// Verbos no singular que podem ir para o plural sem a resposta do modelo. Os outros só com ela.
const Words common(L"é foi era está tá estava esteve fica ficou ficava tem tinha teve vai ia vem veio pode podia pôde deve devia quer queria sabe sabia vale custa "
    L"chega começa termina funciona parece continua mora trabalha gosta precisava faz fez dá deu cabe falta sobra resta basta existe acontece aparece ocorre surge "
    L"nasce morre cai sai some entra");
const Words nouns(L"pneu museu judeu ateu plebeu liceu troféu chapéu céu véu réu meu seu teu sou vou dou");
bool past(View w) { return w.size() > 3 && !nouns(w) && (w.ends_with(L"ou") || w.ends_with(L"eu") || w.ends_with(L"iu")); }
// O plural de um verbo no singular, ou vazio quando a palavra não é um verbo certo.
std::wstring they(View w) {
    static const std::array<std::pair<View, View>, 28> odd{{{L"é", L"são"}, {L"foi", L"foram"}, {L"era", L"eram"}, {L"está", L"estão"}, {L"tá", L"tão"},
        {L"esteve", L"estiveram"}, {L"tem", L"têm"}, {L"teve", L"tiveram"}, {L"vai", L"vão"}, {L"vem", L"vêm"}, {L"veio", L"vieram"}, {L"pôde", L"puderam"},
        {L"quer", L"querem"}, {L"faz", L"fazem"}, {L"fez", L"fizeram"}, {L"dá", L"dão"}, {L"deu", L"deram"}, {L"viu", L"viram"}, {L"leu", L"leram"},
        {L"caiu", L"caíram"}, {L"saiu", L"saíram"}, {L"cai", L"caem"}, {L"sai", L"saem"}, {L"trouxe", L"trouxeram"}, {L"quis", L"quiseram"},
        {L"disse", L"disseram"}, {L"pôs", L"puseram"}, {L"soube", L"souberam"}}};
    for (const auto& [a, b] : odd) if (a == w) return std::wstring(b);
    const auto turned = [&](View next) { return std::wstring(w.substr(0, w.size() - 2)).append(next); };
    if (past(w)) {
        if (w.ends_with(L"ou")) return turned(L"aram");
        if (w.ends_with(L"eu")) return turned(L"eram");
        const auto before = w[w.size() - 3], earlier = w[w.size() - 4];
        return turned(vowel(before) && !(before == L'u' && (earlier == L'g' || earlier == L'q')) ? L"íram" : L"iram");
    }
    return common(w) && (w.back() == L'a' || w.back() == L'e') ? std::wstring(w) + L'm' : std::wstring();
}
// Palavras que mostram uma oração inteira, e não só o pedaço que corrige outro.
bool verbal(View w) {
    static const Words sure(L"eu tu ele ela nós eles elas vocês você ninguém gente são foram eram estão tão têm vão vêm podem devem querem sabem ficam fazem fazer ser "
        L"estar ter ir vir vamos temos somos estamos posso quero tenho estou tô acho sei preciso precisa há houve havia será serão chove");
    if (sure(w) || common(w) || past(w)) return true;
    static const std::array<View, 9> ends{L"aram", L"eram", L"iram", L"avam", L"ava", L"amos", L"emos", L"imos", L"ei"};
    return w.size() > 4 && std::ranges::any_of(ends, [&](View end) { return w.ends_with(end); });
}

enum class Kind { agreement, repetition, pause, comma, accent, sound, repair };
constexpr View names[]{L"concordância", L"repetição", L"hesitação", L"vírgula", L"acento", L"palavra parecida", L"correção falada"};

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
        gone_.assign(a_.size(), false);
        for (std::size_t i = 1; i < a_.size(); ++i) if (!gone_[i]) repair(i);
        for (std::size_t i = 0; i < a_.size(); ++i) {
            if (!a_[i].word || gone_[i]) continue;
            restart(i);
            if (i >= settled_) repetition(i);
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
        // Duas mudanças nunca mexem na mesma letra. A correção falada vale mais, e depois a que veio antes.
        std::ranges::stable_sort(edits_, {}, [](const Edit& e) { return e.kind != Kind::repair; });
        std::vector<Edit> apart;
        for (auto& e : edits_)
            if (std::ranges::none_of(apart, [&](const Edit& x) { return e.begin < x.end && x.begin < e.end; })) apart.push_back(std::move(e));
        edits_ = std::move(apart);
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

    // Correção falada: "na terça, não, na quarta". Fica só o que veio por último, e só quando os dois lados são do mesmo tipo.
    enum class Fact { none, day, month, number, name, color };
    Fact fact(std::size_t i) const {
        static const Words days(L"segunda terça quarta quinta sexta sábado domingo hoje amanhã ontem anteontem");
        static const Words months(L"janeiro fevereiro março abril maio junho julho agosto setembro outubro novembro dezembro");
        static const Words colors(L"azul verde amarelo amarela vermelho vermelha branco branca preto preta cinza bege marrom rosa roxo roxa laranja dourado dourada "
            L"prateado prateada lilás vinho creme");
        const auto& t = a_[i];
        if (!t.word) return Fact::none;
        if (days(t.low)) return Fact::day;
        if (months(t.low)) return Fact::month;
        if (sign(i + 1, L"$")) return Fact::none;
        if (t.low == L"uma" && beside(i) && (a_[i - 1].low == L"à" || a_[i - 1].low == L"às")) return Fact::number;
        if (number(t) || digit(t.low[0]) || t.low == L"meia" || t.low == L"meio" || t.low == L"zero") return Fact::number;
        return t.name ? Fact::name : colors(t.low) ? Fact::color : Fact::none;
    }
    bool glued(std::size_t i) const { return i && i < a_.size() && a_[i - 1].end == a_[i].begin; }
    // Sinal com espaço depois, que separa as partes. A vírgula de "2,5" não separa.
    bool breaks(std::size_t i) const { return i < a_.size() && !a_[i].word && !glued(i + 1) && a_[i].low != L"%" && a_[i].low != L"$" && a_[i].low != L"º"; }
    // Onde termina o dia, o mês, o número ou o nome que começa em i.
    std::size_t whole(std::size_t i, std::size_t end) const {
        const auto kind = fact(i);
        auto k = i + 1;
        for (; k < end; ++k) {
            if (kind != Fact::name && glued(k) && (!breaks(k) || a_[k].low == L"%")) continue;
            // "Dez por cento" é um valor só.
            if (kind == Fact::number && beside(k) && a_[k].low == L"por" && k + 1 < end && beside(k + 1) && a_[k + 1].low == L"cento") continue;
            if (kind == Fact::number && beside(k) && fact(k) == Fact::number) continue;
            if (kind == Fact::number && beside(k) && a_[k].low == L"e" && k + 1 < end && beside(k + 1) && fact(k + 1) == Fact::number) continue;
            if (kind == Fact::name && beside(k) && a_[k].name) continue;
            if (kind == Fact::color && beside(k) && (a_[k].low.starts_with(L"clar") || a_[k].low.starts_with(L"escur"))) continue;
            break;
        }
        return k;
    }
    // Palavras de ligação que ocupam o mesmo lugar: "no" e "na", "o" e "a".
    static int group(View a) {
        static const std::array<Words, 9> groups{Words(L"em no na nos nas num numa"), Words(L"de do da dos das"), Words(L"ao à aos às"), Words(L"o a os as"),
            Words(L"para pra pro pras pros"), Words(L"por pelo pela pelos pelas"), Words(L"um uma uns umas"), Words(L"com"), Words(L"até")};
        const auto at = std::ranges::find_if(groups, [&](const Words& g) { return g(a); });
        return at == groups.end() ? -1 : static_cast<int>(at - groups.begin());
    }
    static bool alike(View a, View b) { return group(a) >= 0 && group(a) == group(b); }
    bool spoken(std::size_t from, std::size_t to) const {
        for (auto k = from; k < to; ++k) if (a_[k].word && verbal(a_[k].low) && fact(k) == Fact::none) return true;
        return false;
    }
    std::size_t count(std::size_t from, std::size_t to) const {
        std::size_t n = 0;
        for (auto k = from; k < to; ++k) n += a_[k].word;
        return n;
    }
    // O aviso de correção em i: onde termina e com que clareza ele aparece.
    struct Notice {
        std::size_t end = 0;
        // weak: só "não", que também pode ser contraste. tight: faltou uma pausa, então os dois lados precisam ser do mesmo tipo.
        bool weak = true, tight = false, stop = false;
    };
    Notice notice(std::size_t i, bool paused_before) const {
        static const std::vector<View> free{L"digo", L"quer dizer", L"quero dizer", L"eu quis dizer", L"quis dizer", L"ou melhor", L"melhor dizendo", L"corrigindo", L"retificando",
            L"pera", L"pera aí", L"peraí", L"espera aí", L"opa", L"ops", L"epa", L"minto"};
        static const std::vector<View> paused{L"não", L"aliás", L"desculpa", L"desculpe", L"perdão", L"espera", L"errei", L"eu errei", L"me enganei", L"eu me enganei", L"me confundi",
            L"eu me confundi", L"falei errado", L"errado", L"correção", L"na verdade", L"melhor"};
        static const std::vector<View> joined{L"aliás", L"desculpa", L"desculpe", L"perdão", L"na verdade", L"me confundi", L"me enganei"};
        static const Words sighs(L"ah ih ai eita hum é");
        Notice n;
        auto k = i;
        bool any = false;
        while (k < a_.size()) {
            const auto open = phrase(k, free), closed = phrase(k, paused);
            if (!open && !closed) {
                // "Ah, não, na quinta".
                const auto next = k + 1 + gap(k + 1);
                if (any || !a_[k].word || !sighs(a_[k].low) || !(phrase(next, free) || phrase(next, paused))) break;
                k = next;
                continue;
            }
            const auto next = k + (std::max)(open, closed);
            const auto pause = gap(next) ? gap(next) : sign(next, L".") || sign(next, L":") ? 1 : 0;
            if (!open && !pause && !(phrase(next, free) || phrase(next, paused))) {
                if (!paused_before || !phrase(k, joined)) return {};
                n.tight = true;
            }
            if (a_[k].low != L"não") n.weak = false;
            if (!paused_before && !pause) n.tight = true;
            n.stop = pause == 1 && sign(next, L".");
            any = true;
            k = next + pause;
        }
        n.end = any ? k : 0;
        return n;
    }
    // Um pedaço que começa com preposição ou com "hoje", e o lugar que ele ocupa na frase.
    struct Phrase { std::size_t from, to; int slot; };
    std::vector<Phrase> phrases(std::size_t from, std::size_t to) const {
        static const Words loose(L"hoje amanhã ontem anteontem cedo depois antes"), parts(L"manhã tarde noite madrugada");
        std::vector<Phrase> all;
        for (auto k = from; k < to; ++k)
            if (a_[k].word && ((places(a_[k].low) && !(k > from && beside(k) && (places(a_[k - 1].low) || a_[k - 1].low == L"depois" || a_[k - 1].low == L"antes"))) || loose(a_[k].low))) all.push_back({k, to, 0});
        for (std::size_t x = 0; x < all.size(); ++x) {
            auto& p = all[x];
            if (x + 1 < all.size()) p.to = all[x + 1].from;
            p.slot = 20 + group(a_[p.from].low);
            for (auto k = p.to; k-- > p.from;) {
                if (fact(k) == Fact::day) p.slot = 1;
                if (fact(k) == Fact::number && (a_[p.from].low == L"às" || a_[p.from].low == L"à")) p.slot = 2;
            }
            for (auto k = p.from; k < p.to; ++k) if (parts(a_[k].low)) p.slot = 3;
        }
        // "Na hora do almoço": o segundo pedaço é parte do primeiro.
        for (std::size_t x = 1; x < all.size();) {
            if (all[x].slot == 20 + group(L"de") && all[x - 1].slot != all[x].slot && all[x - 1].slot != 1) {
                all[x - 1].to = all[x].to;
                all.erase(all.begin() + static_cast<std::ptrdiff_t>(x));
            } else ++x;
        }
        return all;
    }
    std::wstring_view shown(std::size_t from, std::size_t to) const { return from < to ? text_.substr(a_[from].begin, a_[to - 1].end - a_[from].begin) : View(); }

    // i é a pausa antes do aviso, ou o próprio aviso quando a pausa não foi escrita.
    void repair(std::size_t i) {
        if (!(a_[i - 1].word || a_[i - 1].low == L"%") || gone_[i - 1]) return;
        std::size_t size = 0;
        if (a_[i].word) {
            // "Na quarta Não, na quinta" e "dois pacotes quer dizer, três pacotes".
            static const Words before(L"eu que se não te lhe me isso isto ele ela você nós ou e mas sempre só");
            static const std::vector<View> clear{L"digo", L"quer dizer", L"quero dizer", L"ou melhor", L"aliás", L"minto"};
            const bool cut = a_[i].low == L"não" && upper(text_[a_[i].begin]);
            if (!beside(i) || before(a_[i - 1].low) || !(cut || phrase(i, clear))) return;
        } else {
            size = gap(i) ? gap(i) : sign(i, L".") || sign(i, L";") || sign(i, L"—") || sign(i, L"–") || (sign(i, L"-") && !glued(i)) ? 1 : 0;
            if (!size || glued(i + size)) return;
        }
        const auto said = notice(i + size, size > 0);
        const bool weak = said.weak;
        auto b = said.end;
        if (!b || b >= a_.size() || !a_[b].word) return;
        const auto from = start(i - 1);
        bool tight = said.tight || !size;
        // "Na quarta, não, é na quinta".
        if (a_[b].low == L"é" && beside(b + 1)) {
            bool twice = false;
            for (auto k = from; k < i; ++k) twice |= a_[k].low == L"é";
            if (!twice) { ++b; tight = true; }
        }
        // O pedaço novo vai até a próxima pausa ou oração.
        static const Words starts(L"eu nós ele ela eles elas você vocês");
        auto end = b + 1;
        while (end < a_.size() && !breaks(end) && a_[end].sentence == a_[b].sentence && a_[end].low != L"!" && a_[end].low != L"?") {
            if (a_[end].word && joints(a_[end].low) && a_[end].low != L"como" && !(a_[end].low == L"e" && end + 1 < a_.size() && fact(end + 1) == Fact::number && fact(end - 1) == Fact::number)) break;
            if (starts(a_[end].low) && upper(text_[a_[end].begin])) break;
            ++end;
        }
        if (glued(end)) while (end > b + 1 && !a_[end - 1].word && a_[end - 1].low != L"%") --end;
        static const Words denied(L"não nunca nem sem jamais ou exceto se"), firm(L"não sim nem também ainda já só");
        for (auto k = b; k < end; ++k) if (firm(a_[k].low) || (a_[k].low == L"a" && beside(k + 1) && (a_[k + 1].low == L"menos" || a_[k + 1].low == L"mais"))) return;
        // Quem dita uma frase sobre palavras quer todas elas.
        static const Words cited(L"disser dizer diga escreva escreve escrever frase palavra palavras citação mantenha texto");
        for (auto k = from; k < a_.size() && a_[k].sentence <= a_[b].sentence; ++k) if ((k < i - 1 || k > b) && !(k > i - 1 && k < b) && !gone_[k] && cited(a_[k].low)) return;
        static const Words checks(L"tá né ok viu certo beleza combinado entendeu");
        if (weak) {
            // Em "a gente se encontra", "se" não é condição.
            for (auto k = from; k < i; ++k) if (denied(a_[k].low) && !(a_[k].low == L"se" && beside(k) && !joints(a_[k - 1].low))) return;
            for (auto k = b; k < a_.size() && a_[k].sentence == a_[b].sentence; ++k) if (a_[k].low == L"sim" || (a_[k].low == L"?" && !checks(a_[k - 1].low))) return;
        }
        // "Comprar dois quer dizer três" também pode explicar, e não corrigir.
        const auto& opening = a_[from].low;
        const bool means = !size && !gap(b - 1) && a_[i].low == L"quer";
        static const Words tells(L"quando se fala falar falou diz disse escreve significa placa sinal");
        for (auto k = from; means && k < i; ++k) if (tells(a_[k].low)) return;
        if (means && opening.size() > 3 && (opening.ends_with(L"ar") || opening.ends_with(L"er") || opening.ends_with(L"ir"))) return;
        // A parte trocada não pode levar embora o verbo, e o que entra não pode ser outra oração.
        // "Na sexta, não. No sábado." e "dois quer dizer três" já são a frase toda.
        const auto entire = [&](std::size_t s) { return s == from && ((weak && a_[b].first && said.stop) || !size); };
        const auto fits = [&](std::size_t s) {
            if (entire(s)) return false;
            const bool tail = spoken(s, i), next = spoken(b, end);
            const auto& w = a_[from].low;
            const bool before = s > from && (spoken(from, s) || !(one(w) || many(w) || places(w) || a_[from].name || number(a_[from])));
            if (!tail) return !(next && before);
            // Duas orações inteiras só são a mesma ideia quando repetem o verbo.
            for (auto k = s; next && k < i; ++k)
                for (auto y = b; y < end; ++y) if (a_[k].low == a_[y].low && verbal(a_[k].low) && fact(k) == Fact::none) return true;
            return false;
        };
        const auto first = [&](std::size_t s, std::size_t to) {
            for (auto k = s; k < to; ++k) if (fact(k) != Fact::none) return k;
            return to;
        };
        // O dia, o número ou o nome do pedaço antigo que começa em s, sem olhar os que vêm depois dele.
        const auto fact_of = [&](std::size_t s) {
            const auto next = phrases(s, i);
            const std::size_t at = !next.empty() && (next[0].from == s || !(one(a_[s].low) || many(a_[s].low)));
            const auto to = at < next.size() ? next[at].from : i;
            const auto found = first(s, to);
            return found < to ? found : i;
        };
        const auto& w = a_[b].low;
        const auto head = first(b, (std::min)(end, b + 4));
        const auto kind = head < end ? fact(head) : Fact::none;
        const auto timely = [](Fact f) { return f == Fact::day || f == Fact::month || f == Fact::number; };
        const bool link = places(w) || one(w) || many(w);
        const auto same = [&](std::size_t x, std::size_t y) { return a_[x].low == a_[y].low || plural(a_[x].low, a_[y].low) || plural(a_[y].low, a_[x].low); };

        // Troca o que vai de s até i pelo que começa em b, com "text" no lugar das palavras de b até stop.
        const auto put_in = [&](std::size_t s, std::size_t stop, std::wstring text) {
            // "Na na terça, não, na quarta": a repetição sai junto.
            while (s > from && beside(s) && a_[s - 1].low == a_[s].low) --s;
            if (upper(text_[a_[s].begin]) && a_[s].first) CharUpperBuffW(text.data(), 1);
            // Depois de um ponto, a maiúscula só abria a frase: "na quarta. Não. Na quinta".
            else if (a_[b].first && !(a_[s].name && !link && kind != Fact::day)) CharLowerBuffW(text.data(), 1);
            add(a_[s].begin, a_[stop - 1].end, std::move(text), Kind::repair, a_[s].begin, a_[stop - 1].end, a_[s].sentence, 1);
            std::fill(gone_.begin() + s, gone_.begin() + stop, true);
            // "Com a Jéssica, sobre o pagamento": a segunda vírgula só fechava a correção.
            static const Words goes(L"sobre para pra");
            const auto next = end + 1 < a_.size() ? View(a_[end + 1].low) : View();
            const bool acts = group(a_[s].low) == group(L"para") && next.size() > 4 && (next.ends_with(L"ar") || next.ends_with(L"er") || next.ends_with(L"ir"));
            if (sign(end, L",") && end - b <= 5 && (goes(next) || acts) && sign(i, L",") && stop <= end)
                add(a_[end].begin, a_[end].end, L"", Kind::repair, a_[end - 1].begin, a_[end].end, a_[s].sentence, 0);
        };
        // O pedaço novo só tira do antigo o que ele repete. "Dois pacotes de arroz, digo, três pacotes" continua sendo de arroz.
        const auto blend = [&](std::size_t s, std::wstring lead = {}) {
            if (entire(s)) return false;
            const auto old = fact_of(s);
            const auto was = old < i ? fact(old) : Fact::none;
            // "Duas horas e meia, quer dizer, três horas": o pedaço antigo é o tempo todo.
            if (kind == Fact::number && end < a_.size() && a_[end].low == L"e" && end + 1 < a_.size() && fact(end + 1) == Fact::number && !phrases(s, i).empty()) return false;
            const auto lone = places(a_[s].low) ? s + 1 : s;
            const bool counts = kind == Fact::number && (was == kind || (old == i && lone < i && (a_[lone].low == L"um" || a_[lone].low == L"uma")));
            const auto noun = [&](std::size_t x, std::size_t to) {
                while (x < to && (places(a_[x].low) || one(a_[x].low) || many(a_[x].low))) ++x;
                return (std::min)(x + 1, to);
            };
            // Onde terminam o dia, o número, o nome ou a coisa de cada lado.
            const auto stop = counts && old == i ? lone + 1 : was != Fact::none && (was == kind || timely(was)) ? whole(old, i) : noun(s, i);
            const auto done = kind != Fact::none && (was == kind || counts || timely(kind)) ? whole(head, end) : noun(b, end);
            const auto mine = phrases(stop, i), theirs = phrases(done, end);
            const auto rest = mine.empty() ? i : mine[0].from, last = theirs.empty() ? end : theirs[0].from;
            std::wstring name;
            bool owned = false;
            if (counts) {
                const bool single = old == i || a_[old].low == L"1" || a_[old].low == L"um" || a_[old].low == L"uma";
                const bool alone = w == L"1" || a_[head].low == L"um" || a_[head].low == L"uma";
                const bool money = a_[b].low == L"r" && stop < rest && a_[stop].low.starts_with(L"rea");
                if (done == last) {
                    owned = true;
                    if (stop < rest && !money) {
                        name = shown(stop, rest);
                        if (single != alone) {
                            if (rest != stop + 1 || !single) return false;
                            name = several_of(name);
                            if (name.empty()) return false;
                        }
                    }
                } else if (stop < rest && same(stop, done)) {
                    owned = true;
                    // "Três blusas azuis, digo, quatro blusas".
                    if (last == done + 1 && rest > stop + 1) {
                        if (a_[stop].low != a_[done].low) return false;
                        name = shown(stop + 1, rest);
                    }
                } else owned = stop == rest;
            } else if (was == Fact::day || was == Fact::month) {
                owned = true;
                if (stop < rest && done == last) name = shown(stop, rest);
            } else owned = was == Fact::none && kind == Fact::none && a_[stop - 1].low == a_[done - 1].low && done == last;
            const auto hour = [&] {
                int value = 0;
                for (const auto c : a_[head].low) { if (!digit(c)) break; value = value * 10 + (c - L'0'); }
                return counts && value >= 13;
            };
            std::wstring close, later_;
            std::size_t lost = 0;
            bool timed = false;
            for (const auto& p : mine) {
                // "Às seis da tarde com o Beto, não, terça às sete": "da tarde" segue a hora nova.
                const bool follows = p.slot == 3 && timed;
                timed = p.slot == 2 && std::ranges::any_of(theirs, [](const Phrase& q) { return q.slot == 2; });
                const bool of = p.slot == 20 + group(L"de"), taken = std::ranges::any_of(theirs, [&](const Phrase& q) { return q.slot == p.slot; });
                if (taken || (p.slot == 3 && hour())) continue;
                if (of && !owned) {
                    // "Três caixas de leite, digo, quatro garrafas": não dá para saber se continua sendo de leite.
                    if (counts) return false;
                    // "O relatório de vendas, digo, a planilha" e "a casa da Rita, digo, o hotel" também não.
                    if (!places(a_[s].low) && was == Fact::none) return false;
                    for (auto k = p.from; k < p.to; ++k) if (fact(k) == Fact::name || fact(k) == Fact::number) return false;
                    lost += count(p.from, p.to);
                    continue;
                }
                auto& where = of || (p.slot == 3 && !follows) || theirs.empty() ? close : later_;
                where.append(L" ").append(shown(p.from, p.to));
            }
            if (lost > count(b, end) + 2 || count(done, end) > 8) return false;
            auto text = std::wstring(shown(b, last));
            if (!lead.empty()) text = lead + L" " + text;
            if (!name.empty()) text.append(L" ").append(name);
            // "Dez por cento, digo, quinze".
            if (counts && old < i && done == last && a_[done - 1].low != L"%" && a_[done - 1].low != L"cento") {
                if (a_[stop - 1].low == L"%") text += L"%";
                else if (a_[stop - 1].low == L"cento" && stop > s + 2 && a_[stop - 2].low == L"por") text += L" por cento";
            }
            text += close;
            if (later_.empty()) {
                put_in(s, last, std::move(text));
                return true;
            }
            text.append(L" ").append(shown(last, end)).append(later_);
            put_in(s, end, std::move(text));
            return true;
        };

        // A mesma palavra, ou outra que ocupa o mesmo lugar, começa os dois pedaços.
        for (const bool exact : {true, false}) for (auto k = i; k-- > from && i - k <= 12;) {
            if (breaks(k)) break;
            if (!a_[k].word || !(a_[k].low == w || alike(a_[k].low, w))) continue;
            const auto old = fact_of(k);
            const bool lone = old == i && kind == Fact::number && places(a_[k].low) && k + 1 < i && (a_[k + 1].low == L"um" || a_[k + 1].low == L"uma");
            const auto was = old < i ? fact(old) : lone ? Fact::number : Fact::none;
            // "De 10 a 15 de junho, não, de 12 a 15": primeiro o que é do mesmo tipo.
            if (exact && was != kind) continue;
            if (!link && (was == Fact::none || was != kind || fact(k) != Fact::none)) continue;
            if (was != kind && (timely(was) || timely(kind)) && !(timely(was) && timely(kind))) continue;
            if (tight && (was == Fact::none || was != kind)) continue;
            // "O preço subiu, digo, a taxa": o artigo só vale para o nome que vem logo depois dele.
            if (!fits(k)) continue;
            // "O caderno vermelho, não, o preto": só a cor muda.
            if (was == Fact::color && kind == was && old != k + 1 && head == b + 1) {
                b = head;
                auto text = std::wstring(shown(head, whole(head, end)));
                if (const auto stop = whole(old, i); stop < i) text.append(L" ").append(shown(stop, i));
                return put_in(old, whole(head, end), std::move(text));
            }
            if (blend(k)) return;
        }

        if (kind == Fact::day || kind == Fact::month) {
            auto s = i;
            for (auto k = i; k-- > from && i - k <= 10;) if (fact(k) == kind) { s = k; break; }
            if (s == i || !fits(s)) return;
            const auto before = beside(s) ? View(a_[s - 1].low) : View();
            const bool inside = before == L"no" || before == L"na";
            if (head > b) {
                if (head == b + 1 && places(w)) blend(places(before) ? s - 1 : s);
                return;
            }
            static const Words loose(L"hoje amanhã ontem anteontem"), later(L"sábado domingo");
            if (!inside) blend(s);
            else if (loose(w)) blend(s - 1);
            else if (kind == Fact::day) blend(s - 1, later(w) ? L"no" : L"na");
            return;
        }
        const bool single = w == L"um" || w == L"uma";
        if (kind == Fact::number && (head == b || (w == L"r" && head <= b + 2))) {
            auto s = i;
            for (auto k = i; k-- > from && !breaks(k);) if (fact(k) == Fact::number || ((a_[k].low == L"um" || a_[k].low == L"uma") && beside(k + 1) && k + 1 < i)) { s = k; break; }
            if (s == i) return;
            while (s > from && !breaks(s - 1) && ((glued(s) && a_[s - 1].low != L"(") || (beside(s) && fact(s - 1) == Fact::number) ||
                   (s > from + 1 && beside(s) && a_[s - 1].low == L"e" && beside(s - 1) && fact(s - 2) == Fact::number))) --s;
            if (a_[s].low == L"cento" && s > from + 1 && beside(s) && a_[s - 1].low == L"por" && beside(s - 1) && fact(s - 2) == Fact::number) s -= 2;
            // "Duas horas e meia, quer dizer, três horas": o tempo antigo sai inteiro.
            if (s > from + 2 && beside(s) && a_[s - 1].low == L"e" && beside(s - 1) && beside(s - 2) && fact(s - 3) == Fact::number) {
                if (tight || !fits(s - 3) || whole(head, end) == end) return;
                return put_in(s - 3, end, std::wstring(shown(b, end)));
            }
            // "3 a 1, não, 3 a 2" é um placar. Em "de 10 a 15", cada número vale sozinho.
            const auto score = [&](std::size_t x, std::size_t to) {
                return x + 2 < to && fact(x) == Fact::number && (a_[x + 1].low == L"a" || a_[x + 1].low == L"x") && beside(x + 1) && beside(x + 2) && (fact(x + 2) == Fact::number || a_[x + 2].low == L"um") &&
                    !(x > from && beside(x) && group(a_[x - 1].low) == group(L"de"));
            };
            const auto old_score = s > from + 1 && score(s - 2, i) ? s - 2 : score(s, i) ? s : i;
            if ((old_score < i) != score(b, end)) return;
            if (old_score < i) {
                if (!tight && fits(old_score)) put_in(old_score, whole(b + 2, end), std::wstring(shown(b, whole(b + 2, end))));
                return;
            }
            if (s > from && a_[s - 1].low == L"$") --s;
            if (s > from && a_[s - 1].low == L"r" && a_[s].low == L"$") --s;
            if (tight) {
                // "Dois pacotes de arroz quer dizer três pacotes": sem a pausa, a coisa contada precisa ser a mesma.
                const auto value = first(s, i);
                const auto stop = value == i ? s + 1 : whole(value, i), done = whole(head, end);
                if (stop >= i || done >= end || !same(stop, done)) return;
            }
            if (fits(s)) blend(s);
            return;
        }
        if (tight) return;
        if (single && b + 1 < end) {
            // "Duas caixas, digo, uma caixa".
            for (auto k = i; k-- > from && !breaks(k);)
                if (k + 1 < i && fact(k) == Fact::number && plural(a_[b + 1].low, a_[k + 1].low) && fits(k)) {
                    const auto tail = shown(k + 2, i);
                    auto text = std::wstring(shown(b, b + 2));
                    if (b + 2 == end && !tail.empty()) text.append(L" ").append(tail);
                    return put_in(k, b + 2, std::move(text));
                }
            return;
        }
        if (kind == Fact::color && head == b) {
            for (auto k = i; k-- > from && i - k <= 2;) if (fact(k) == Fact::color && whole(k, i) == i && fits(k)) return put_in(k, whole(b, end), std::wstring(shown(b, whole(b, end))));
            return;
        }
        if (kind == Fact::name && head == b) {
            auto s = i;
            while (s > from && a_[s - 1].name && (s == i || beside(s))) --s;
            if (s == i || !fits(s)) return;
            const auto before = beside(s) ? View(a_[s - 1].low) : View();
            static const Words gendered(L"o a do da no na ao à pelo pela");
            if (gendered(before) && a_[s].low.back() != a_[whole(b, end) - 1].low.back() && a_[s].low.back() != w.back()) return;
            return put_in(s, whole(b, end), std::wstring(shown(b, whole(b, end))));
        }
        // Uma palavra por outra, com o aviso claro: "o tom é grave, digo, agudo".
        if (!weak && kind == Fact::none && end == b + 1 && !link && !a_[b].closed && !verbal(w) && w.size() > 3 && beside(i - 1) && !a_[i - 1].closed && !verbal(a_[i - 1].low) &&
            a_[i - 1].low.size() > 3 && a_[i - 1].low.back() == w.back() && !w.ends_with(L"mente")) put_in(i - 1, b + 1, std::wstring(shown(b, b + 1)));
    }

    static bool filler(View w) {
        static const Words sounds(L"hum humm hummm hmm hmmm hm ahn ahm ãh ãhn uhm ehm eh éé ééé éééé ah é uh uhh ã ham né tipo assim sabe então bom");
        return sounds(w);
    }
    // "Se der, ahn, se der tempo": a pessoa recomeçou a frase. A primeira parte fica e a repetida sai.
    void restart(std::size_t i) {
        static const Words small(L"o a os as de do da dos das em no na com para pra por que e se um uma eu ele ela você quando");
        static const Words meant(L"muito muita tão bem mais bom boa não nunca nem sem");
        for (std::size_t n = 5; n; --n) {
            const auto stop = i + n;
            bool good = stop < a_.size() && !gone_[i];
            for (auto k = i + 1; good && k < stop; ++k) good = beside(k) && !gone_[k];
            const auto pause = good ? gap(stop) : 0;
            if (!pause) continue;
            auto next = stop + pause;
            bool sound = false;
            if (next < a_.size() && filler(a_[next].low) && gap(next + 1)) {
                next += 1 + gap(next + 1);
                sound = true;
            }
            good = beside(next + n) && a_[next].sentence == a_[i].sentence;
            for (std::size_t k = 0; good && k < n; ++k) good = a_[i + k].low == a_[next + k].low && (!k || beside(next + k));
            for (auto k = i; good && k < next + n; ++k) good = !gone_[k];
            if (!good) continue;
            if (n == 1 && !small(a_[i].low) && !(sound && !a_[i].closed && !meant(a_[i].low))) return;
            if (!sound && n > 1) {
                std::size_t seen = 0;
                for (std::size_t k = 0; k + n <= b_.size(); ++k) {
                    bool all = true;
                    for (std::size_t x = 0; all && x < n; ++x) all = b_[k + x].low == a_[i + x].low;
                    seen += all;
                }
                if (seen != 1) return;
                for (std::size_t k = 0; k < n; ++k) if (meant(a_[i + k].low)) return;
            }
            add(a_[stop - 1].end, a_[next + n - 1].end, L"", Kind::repetition, a_[stop - 1].begin, a_[next + n - 1].end, a_[i].sentence, 0);
            std::fill(gone_.begin() + stop, gone_.begin() + next + n, true);
            return;
        }
        // "A carteira a carteira", sem pausa. Em "passo a passo a passo", a repetição é de propósito.
        static const Words opens_(L"o a os as um uma no na nos nas do da dos das ao à aos às meu minha seu sua esse essa este esta pelo pela eu ele ela você");
        if (!opens_(a_[i].low) || gone_[i]) return;
        for (std::size_t n = 4; n > 1; --n) {
            const auto next = i + n;
            bool good = next + n <= a_.size() && !(beside(i) && a_[i - 1].low == a_[next - 1].low) && a_[i].low != a_[i + 1].low;
            for (auto k = i; good && k < next + n; ++k) good = !gone_[k] && (k == i || beside(k)) && !number(a_[k]) && !meant(a_[k].low) && a_[k].low != L"uma";
            for (std::size_t k = 0; good && k < n; ++k) good = a_[i + k].low == a_[next + k].low && upper(text_[a_[i + k].begin]) >= upper(text_[a_[next + k].begin]);
            if (!good) continue;
            add(a_[next - 1].end, a_[next + n - 1].end, L"", Kind::repetition, a_[i].begin, a_[next + n - 1].end, a_[i].sentence, 0);
            std::fill(gone_.begin() + next, gone_.begin() + next + n, true);
            return;
        }
    }
    // Palavras depois das quais o número é um código, e não uma quantidade.
    static bool coded(View w) {
        static const Words labels(L"ramal senha código número telefone final conta sala portão casa bloco linha canal protocolo cep");
        return labels(w);
    }

    // "Mais de duzentos", "cerca de vinte", "quase dez".
    bool about(std::size_t i) const {
        if (!beside(i)) return false;
        if (a_[i].low == L"quase") return beside(i + 1) && number(a_[i + 1]);
        return (a_[i].low == L"mais" || a_[i].low == L"menos" || a_[i].low == L"cerca") && beside(i + 1) && a_[i + 1].low == L"de" && beside(i + 2) && number(a_[i + 2]);
    }
    // O modelo diz que é singular ou plural. Sem ele, só o que não depende da frase toda.
    bool asks(std::size_t i) const {
        for (auto k = i; k < a_.size() && a_[k].sentence == a_[i].sentence; ++k) if (a_[k].low == L"?") return true;
        return false;
    }
    bool shouts(std::size_t i) const {
        for (auto k = i; k < a_.size() && a_[k].sentence == a_[i].sentence; ++k) if (a_[k].low == L"!") return true;
        return false;
    }
    static constexpr std::array<View, 18> stems{L"falt", L"sobr", L"rest", L"bast", L"cheg", L"entr", L"acontec", L"aparec", L"ocorr", L"nasc", L"morr", L"exist", L"surg",
        L"sumi", L"sai", L"cai", L"vei", L"acab"};
    // "Deve ter acontecido umas três quedas", "vai faltar dois copos".
    bool helped(std::size_t i) const {
        static const Words helpers(L"deve pode vai devia podia poderia deveria");
        auto k = i + 1;
        if (!helpers(a_[i].low) || !beside(k)) return false;
        if (a_[k].low == L"ter" && beside(k + 1)) ++k;
        const auto stem = std::ranges::find_if(stems, [&](View s) { return a_[k].low.starts_with(s); });
        return stem != stems.end() && several(k + 1, stem - stems.begin() < 4);
    }
    // "Os alunos que faltaram na prova" + verbo.
    bool related(std::size_t i) const {
        const auto from = start(i);
        if (sure_ || !(many(now_[from]) || counted(from)) || !beside(i) || joints(now_[i - 1]) || places(now_[i - 1]) || one(now_[i - 1]) || many(now_[i - 1])) return false;
        auto k = from + 1;
        while (k < i && a_[k].low != L"que") ++k;
        if (k + 1 >= i || !plural_[k - 1]) return false;
        std::size_t verbs = 0;
        for (auto at = from + 1; at < i; ++at) {
            if (!beside(at) || (at > k && (joints(now_[at]) || Words(L"eu tu você ele ela nós eles elas vocês o a os as").all.contains(now_[at])))) return false;
            verbs += at > k && verbal(now_[at]);
        }
        return verbs == 1;
    }
    std::wstring alone(std::size_t i) {
        static const std::vector<std::pair<View, View>> single{{L"houveram", L"houve"}, {L"haviam", L"havia"}, {L"haverão", L"haverá"}, {L"haveriam", L"haveria"},
            {L"fazem", L"faz"}, {L"faziam", L"fazia"}, {L"fizeram", L"fez"}, {L"farão", L"fará"}, {L"vão", L"vai"}, {L"podem", L"pode"}, {L"devem", L"deve"},
            {L"iam", L"ia"}, {L"podiam", L"podia"}, {L"deviam", L"devia"}, {L"poderiam", L"poderia"}, {L"deveriam", L"deveria"}, {L"vamos", L"vai"},
            {L"fomos", L"foi"}, {L"temos", L"tem"}, {L"somos", L"é"}, {L"estamos", L"está"}, {L"tamos", L"tá"}};
        const auto& w = a_[i].low;
        const auto before = beside(i) ? View(now_[i - 1]) : View();
        if (asks(i) || held(i)) return {};
        sure_ = true;
        struct Off { bool& flag; ~Off() { flag = false; } } off{sure_};
        for (const auto& [a, b] : single) if (a == w && verb(i, b)) return std::wstring(b);
        if (!places(before) && !one(before)) if (auto next = they(w); !next.empty() && verb(i, next)) return next;
        if (before.empty()) return {};
        const bool group = many(before) || (within(before) && before != L"nos");
        if (group && (w == L"outra" || w == L"outro" || w == L"mesma" || w == L"mesmo") && beside(i + 1)) return w + L's';
        // O modelo passou o artigo para o singular: a pessoa disse um dos dois errado, e o plural é o que ela marcou.
        if (group && match_[i - 1] != npos && one(b_[match_[i - 1]].low) && same(i) && w.size() > 2 && !verbal(w)) return several_of(w);
        // Sem o artigo mudado, o verbo depois mostra que "os menino" é quem faz a ação.
        auto top = i - 1;
        while (beside(top) && many(now_[top - 1])) --top;
        if ((many(before) || (counted(i - 1) && top < i - 1)) && (a_[top].first || (beside(top) && joints(now_[top - 1]) && now_[top - 1] != L"que")) && w.size() > 3 && !verbal(w) && !places(w)) {
            bool acts = false;
            for (auto k = i + 1; !acts && beside(k) && !joints(a_[k].low) && !one(a_[k].low) && !Words(L"eu tu você ele ela").all.contains(a_[k].low); ++k)
                acts = !places(a_[k - 1].low) && !one(a_[k - 1].low) && !they(a_[k].low).empty();
            if (acts) return several_of(w);
        }
        // "Os vizinhos novo são".
        if (before != a_[i - 1].low && before.ends_with(L's') && vowel(w.back()) && !w.ends_with(L"ão") && beside(i + 1) && !they(a_[i + 1].low).empty() &&
            !verbal(w) && !places(w) && !joints(w) && !openings(w) && !one(w)) return w + L's';
        // "As cadeiras chegaram quebrada".
        static const Words owns(L"têm tinham tiveram haviam");
        if (before != a_[i - 1].low && (before.ends_with(L"m") || before.ends_with(L"ão")) && !owns(before) && participle(w)) return w + L's';
        return {};
    }
    // O plural de um nome no singular, ou vazio.
    static std::wstring several_of(View w) {
        static const std::array<std::pair<View, View>, 12> odd{{{L"irmão", L"irmãos"}, {L"mão", L"mãos"}, {L"cidadão", L"cidadãos"}, {L"órgão", L"órgãos"}, {L"grão", L"grãos"},
            {L"pão", L"pães"}, {L"cão", L"cães"}, {L"alemão", L"alemães"}, {L"capitão", L"capitães"}, {L"cristão", L"cristãos"}, {L"chão", L"chãos"}, {L"mal", L"males"}}};
        for (const auto& [a, b] : odd) if (a == w) return std::wstring(b);
        const auto cut = [&](std::size_t n, View end) { return std::wstring(w.substr(0, w.size() - n)).append(end); };
        if (w.ends_with(L"ão")) return cut(2, L"ões");
        if (vowel(w.back())) return cut(0, L"s");
        if (w.back() == L'm') return cut(1, L"ns");
        if (w.back() == L'r' || w.back() == L'z') return cut(0, L"es");
        const bool marked = bare(w) != w;
        if (w.ends_with(L"al")) return cut(1, L"is");
        if (w.ends_with(L"el")) return cut(2, marked ? L"eis" : L"éis");
        if (w.ends_with(L"ol")) return cut(2, L"óis");
        if (w.ends_with(L"il")) return cut(2, marked ? L"eis" : L"is");
        return {};
    }
    static bool participle(View w) {
        static const Words odd(L"entregue pago paga feito feita aceito aceita aberto aberta escrito escrita gasto gasta preso presa solto solta");
        return odd(w) || w.size() > 4 && (w.ends_with(L"ado") || w.ends_with(L"ada") || w.ends_with(L"ido") || w.ends_with(L"ida"));
    }
    // "Foi cancelado todas as aulas".
    bool passive(std::size_t i) {
        static const Words helpers(L"foi será está ficou");
        if (!helpers(a_[i].low) || !opens(i) || asks(i) || !beside(i + 1) || !participle(a_[i + 1].low) || !several(i + 2, false)) return false;
        static const Words she(L"as todas umas duas muitas várias algumas outras essas estas minhas suas"), he(L"os todos uns dois muitos vários alguns outros esses estes meus seus");
        auto word = a_[i + 1].low;
        const auto& amount = a_[i + 2].low;
        if (she(amount) && word.back() == L'o') word.back() = L'a';
        if (he(amount) && word.back() == L'a') word.back() = L'o';
        const auto next = a_[i].low == L"será" ? std::wstring(L"serão") : they(a_[i].low);
        put(i, next, Kind::agreement);
        put(i + 1, word + L's', Kind::agreement);
        settled_ = i + 2;
        return true;
    }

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
        while (beside(last + 1) && !gone_[last + 1] && a_[last + 1].low == a_[i].low) ++last;
        if (last == i) return;
        // "Com COM" e "a A" são palavras diferentes.
        for (auto k = i + 1; k <= last; ++k) if (upper(text_[a_[k].begin])) return;
        static const Words meant(L"para já logo muito muita muitos muitas quase bem bom tudo assim devagar pouco longe perto tão blá tic toc tique ha haha rá "
            L"cri au miau pega corre esconde pisca puxa quebra troca empurra bate lero reco cai treme agarra oi tchau alô vai vem anda calma obrigado obrigada "
            L"sim claro certo isso cedo sempre aqui ali lá");
        static const Words small(L"o a os as de do da dos das em no na nos nas com por pelo pela que e é um uma ao à às aos me te lhe foi está tá tem são meu "
            L"minha seu sua esse essa este esta como quando porque mas pra");
        const auto& w = a_[i].low;
        const bool follows = beside(last + 1), amount = number(a_[i]);
        // Pronome, "não" e quantidade repetidos contam uma vez só. Em "ramal um um dois", cada um vale.
        static const Words again(L"eu você ele ela nós eles elas vocês não até sem");
        if (held(i)) {
            if (last != i + 1 || !follows || !(again(w) || (amount && !digit(w[0])))) return;
            if (amount && (number(a_[last + 1]) || digit(text_[a_[last + 1].begin]) || (beside(i) && (number(a_[i - 1]) || coded(a_[i - 1].low))))) return;
            if (w == L"não" && (a_[i].first || (beside(i) && a_[i - 1].low == L"que"))) return;
        }
        std::size_t left = 0;
        for (auto k = i; k <= last; ++k) left += same(k);
        // Estas nunca aparecem duas vezes de propósito.
        static const Words sure(L"o a os as da das do dos de em no na nas com por pelo pela e me te lhe");
        // "Para para a clínica" repete a palavra. "Para para pensar" não.
        const bool toward = w == L"para" && i && beside(i) && follows && one(a_[last + 1].low) && left == 1;
        if ((left > 1 && !sure(w)) || (meant(w) && !toward) || (w == L"que" && beside(i) && a_[i - 1].low == L"o")) return;
        if (!small(w) && !follows) return;
        if (w == L"é") {
            // "O que ele é é teimoso".
            if (left != 1) return;
            for (auto k = start(i); k < i; ++k) if (a_[k].low == L"que") return;
        }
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
        static const Words sounds(L"hum humm hummm hmm hmmm hm ahn ahm ãh ãhn uhm ehm eh éé ééé éééé uh uhh ã ham ah");
        const auto& w = a_[i].low;
        const bool verb = w == L"é";
        if (!verb && !sounds(w)) return;
        const auto size = gap(i + 1);
        const auto next = i + 1 + size;
        if (!size || (verb && sign(i + 1, L",")) || next >= a_.size() || !a_[next].word || a_[next].sentence != a_[i].sentence) return;
        const bool plain = !verb && w != L"ah";
        const auto place = match_[next];
        const bool agreed = same(next);
        // "Hum, não, pode ir": a vírgula antes de "não" também diz a que ele se refere.
        if (a_[next].low == L"não" && sign(next + 1, L",")) return;
        if (a_[i].first) {
            // "Ah" no começo pode ser só o tom da fala.
            const auto& t = a_[next];
            // "Hum, que delícia!" é o tom da fala.
            if (t.low == L"que" || shouts(i)) return;
            static const Words opens(L"eu ele ela eles elas nós você vocês alguém a o os as acho");
            if (w == L"ah" || digit(text_[t.begin])) return;
            // Sem a confirmação do modelo, só quando uma frase inteira começa ali.
            if (!(plain || opens(t.low)) && (same(i) || t.name || !agreed || (place && b_[place - 1].sentence == b_[place].sentence))) return;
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
        const bool shown = agreed && held != npos && !(same(i) && match_[i] != held) && place > held && place - held <= 2 && (place - held == 1 || b_[held + 1].low == L",");
        // "Tem, hum, duas" não precisa da vírgula. Entre duas palavras cheias, só o modelo diz.
        static const Words needs(L"o a os as um uma de do da dos das em no na nos nas com para pra por que se tem é foi são era quer quero queria preciso vou vai acho e mas quando");
        static const Words follows(L"o a os as um uma de do da dos das em no na nos nas com para pra por pelo pela");
        if (!shown && !(plain && (needs(x.low) || (follows(y.low) && !x.name && !y.name)))) return;
        if (x.sentence != y.sentence || denials(x.low)) return;
        // Dois valores, dois nomes ou a mesma palavra dos dois lados são uma correção falada, e não uma pausa.
        const auto fact = [](const Token& t) { return t.name || number(t) || (t.closed && !Words(L"eu tu você ele ela nós eles elas vocês se até antes depois ou").all.contains(t.low)); };
        if (fact(x) && fact(y)) return;
        for (auto k = last + 1; k-- > 0 && last - k < 4 && a_[k].sentence == y.sentence;) if (a_[k].low == y.low) return;
        // Sem o verbo, "A resposta é, é... três" perderia o sentido.
        static const Words open(L"é que de do da em no na com para pra por o a os as um uma e queria quero preciso precisa vou vai explica acho tem era foi pesquisar");
        if (verb && !open(x.low)) return;
        static const Words starts(L"então bom bem olha enfim aliás daí aí agora");
        const bool comma = (shown && place - held == 2) || (x.first && starts(x.low));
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
    // A vírgula que falta depois da palavra i. Nunca tira uma, nem mexe depois de "não".
    void comma(std::size_t i) {
        if (!beside(i + 1) || gone_[i + 1] || i < listed_ || a_[i].low == L"não" || a_[i].low == a_[i + 1].low) return;
        const auto &x = a_[i].low, &y = a_[i + 1].low;
        auto from = start(i);
        std::size_t left = 0;
        for (auto k = from; k < i; ++k) if (breaks(k)) { from = k + 1; }
        const bool fresh = from == start(i);
        for (auto k = from; k <= i; ++k) left += a_[k].word;
        const auto at = match_[i];
        const bool shown = at != npos && at + 1 < b_.size() && b_[at].low == now_[i] && b_[at + 1].low == L",";
        const bool exact = shown && match_[i + 1] == at + 2;
        // "Estudei muito mas não passei".
        if ((y == L"mas" || y == L"porém") && !joints(x) && beside(i + 2)) {
            std::size_t right = 0;
            for (auto k = i + 2; beside(k); ++k) ++right;
            if (shown || (left > 3 && right > 1)) return point(i);
        }
        if (!shown) return;
        // Um número e o que ele conta, ou as partes de um nome, ficam juntos.
        if ((number(a_[i]) && (number(a_[i + 1]) || kept(y) || times(y) || !(places(y) || one(y) || pronoun(y) || verbal(y)))) || (a_[i].name && a_[i + 1].name)) return;
        static const std::vector<View> hello{L"bom dia", L"boa tarde", L"boa noite", L"oi", L"olá", L"tchau", L"obrigado", L"obrigada", L"valeu", L"e aí"};
        if (const auto size = phrase(from, hello); size && fresh) {
            if (from + size == i + 1 && a_[i + 1].name) return point(i);
            bool called = i >= from + size;
            for (auto k = from + size; k <= i; ++k) called = called && a_[k].name;
            if (called) return point(i);
        }
        const auto polite = [&](std::size_t k) { return k + 1 < a_.size() && a_[k].low == L"por" && a_[k + 1].low == L"favor"; };
        if (fresh && i == from && upper(text_[a_[i].begin]) && !openings(x) && !one(x) && !many(x) && !places(x) && !joints(x) && !a_[i].closed && exactly(i) && !verbal(x)) {
            // "Gustavo traz a chave por favor": o nome no começo é quem ouve o pedido.
            for (auto k = i + 2; k < a_.size() && a_[k].sentence == a_[i].sentence; ++k) if (polite(k)) return point(i);
        }
        if (polite(i + 1) && exact && (i + 3 >= a_.size() || !a_[i + 3].word)) return point(i);
        if (const auto last = series(i)) {
            for (auto k = i; k < last; ++k) point(k);
            listed_ = last;
            return;
        }
        // "Minha irmã que mora longe, vem hoje": falta a primeira das duas vírgulas.
        if (exact && y == L"que" && fresh && one(a_[from].low) && !spoken(from, i + 1)) {
            for (auto k = i + 2; k + 1 < a_.size() && a_[k].sentence == a_[i].sentence; ++k)
                if (sign(k, L",") && breaks(k)) return a_[k + 1].word && verbal(a_[k + 1].low) && !pronoun(a_[k + 1].low) ? point(i) : void();
            return;
        }
        static const std::vector<View> openers{L"por favor", L"além disso", L"no entanto", L"nesse caso", L"neste caso", L"entretanto", L"contudo", L"todavia",
            L"porém", L"ou seja", L"por exemplo", L"infelizmente", L"felizmente", L"na verdade", L"enfim", L"aliás", L"sendo assim", L"dessa forma", L"desse modo",
            L"por outro lado", L"de qualquer forma", L"pelo contrário", L"em primeiro lugar"};
        static const std::vector<View> clauses{L"quando", L"se", L"como", L"enquanto", L"caso", L"embora", L"conforme", L"assim que", L"logo que", L"já que",
            L"sempre que", L"depois que", L"desde que", L"mesmo que", L"ainda que", L"visto que", L"uma vez que", L"toda vez que", L"apesar de", L"antes que", L"para que"};
        if (asks(i)) return;
        if (from + 1 < i && (a_[from].low == L"mas" || a_[from].low == L"e")) ++from;
        if (const auto size = phrase(from, openers); size && from + size == i + 1) return exact ? point(i) : void();
        const auto size = phrase(from, clauses);
        if (!size || i < from + size || places(x) || one(x) || many(x) || joints(x) || (places(y) && y != L"a" && !exact) || joints(y)) return;
        point(i);
    }
    static bool pronoun(View w) {
        static const Words all(L"eu tu você ele ela nós eles elas vocês me te se");
        return all(w);
    }
    bool exactly(std::size_t i) const { return i + 1 < a_.size() && match_[i] != npos && match_[i + 1] == match_[i] + 2; }
    // "Pão leite manteiga e café": a última palavra antes do "e", ou zero.
    std::size_t series(std::size_t i) const {
        const auto item = [&](std::size_t k) {
            const auto& w = a_[k].low;
            return same(k) && !a_[k].closed && !places(w) && !one(w) && !many(w) && !joints(w) && !openings(w) && !passing(w) && !verbal(w) && w.size() > 1;
        };
        auto k = i;
        if (!item(k)) return 0;
        while (exactly(k) && beside(k + 1) && item(k + 1) && b_[match_[k] + 1].low == L",") ++k;
        const bool ends = k > i && beside(k + 1) && a_[k + 1].low == L"e" && match_[k + 1] == match_[k] + 1 && beside(k + 2) && !a_[k + 2].closed && same(k + 2);
        return ends ? k : 0;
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
        if (sound(i) || t.closed || passive(i)) return;
        if (proposed(i)) return;
        if (const auto next = alone(i); !next.empty()) put(i, next, Kind::agreement);
    }
    bool proposed(std::size_t i) {
        const auto& t = a_[i];
        if (match_[i] == npos || same(i)) return false;
        const auto& next = b_[match_[i]];
        if (!next.word || (next.name && !(t.first && upper(text_[t.begin])))) return false;
        if (accent(i, next.low)) return put(i, next.low, Kind::accent), true;
        if ((next.closed && !next.name) || held(i)) return false;
        if (!verb(i, next.low) && !noun(i, next.low)) return false;
        put(i, next.low, Kind::agreement);
        return true;
    }

    bool accent(std::size_t i, View next) const {
        const auto& w = a_[i].low;
        if (bare(w) != bare(next) || bare(w) != w || w == next) return false;
        static const Pairs sure(L"nao não ja já sao são entao então amanha amanhã voce você voces vocês tambem também alguem alguém ninguem ninguém porem porém alem além possivel possível impossivel impossível "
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
        // Estas também existem sem acento.
        static const Words both(L"esta estas pais sabia secretaria secretarias para forma formas bebe bebes coco cocos avo avos sera amem doido doida fotografo "
            L"interprete pronuncia influencia sequencia magoa macas maca caju camelo cara caras contem mantem detem convem obtem tem vem leem revolver ama amo ira iras "
            L"seria serias historia comercio exercito equivoco vario varia varias valido valida limite termino termina habito medico cumulo dialogo catalogo "
            L"figura intimo intima liquido liquida solido ultimato valera fara dara falara faca facas roca rocas forca forcas calcado calcada sabias pode porque este ache");
        if (w.size() >= 5 && !both(w) && !a_[i].first) return true;
        return (w.size() >= 4 && (turns(w, next, L"ao", L"ão") || turns(w, next, L"cao", L"ção"))) || turns(w, next, L"coes", L"ções") ||
            turns(w, next, L"soes", L"sões") || turns(w, next, L"avel", L"ável") || turns(w, next, L"ivel", L"ível");
    }

    // Palavras que soam igual. A frase em volta precisa mostrar qual é a certa.
    bool sound(std::size_t i) {
        const auto& t = a_[i];
        const auto word = [&](std::size_t k) -> View { return beside(k) ? View(a_[k].low) : View(); };
        const auto before = beside(i) ? View(a_[i - 1].low) : View(), after = word(i + 1), later = word(i + 1).empty() ? View() : word(i + 2);
        const auto fix = [&](View next, Kind kind = Kind::sound) {
            auto shown = std::wstring(next);
            if (upper(text_[t.begin])) CharUpperBuffW(shown.data(), 1);
            add(t.begin, t.end, std::move(shown), kind, t.begin, t.end, t.sentence, 1);
            now_[i] = next;
            return true;
        };
        // Só quando o modelo escreveu o mesmo.
        const auto take = [&](View next, Kind kind = Kind::sound) { return became(i, 1, next) && fix(next, kind); };
        const auto& w = t.low;
        if (w == L"agente") {
            static const Words goes(L"vai foi tem tá está pode quer precisa fica já não se sabe faz fez viu combina combinou chegou");
            return !t.name && (t.first || joints(before) || openings(before)) && goes(after) && fix(L"a gente");
        }
        if (w == L"porque") {
            static const Words asks_(L"sei sabe saber sabia entendi entendo entender explica explicar explicou perguntou perguntar descobrir descobri");
            if (t.first && asks(i) && !after.empty()) return fix(L"por que");
            return asks_(before) && take(L"por que");
        }
        if (w == L"esta") {
            static const Words who(L"ele ela você tudo ninguém alguém");
            if (times(after) || after == L"vez") return false;
            return who(before) ? fix(L"está", Kind::accent) : take(L"está", Kind::accent);
        }
        // "Trás o carregador" e "ela trás o bolo". Depois de "de", "para" e "por", "trás" é lugar.
        if (w == L"trás" && Words(L"o a os as um uma uns umas meu minha seu sua esse essa isso aquele aquela mais comida água dinheiro").all.contains(after) &&
            (t.first || (i && sign(i - 1, L",")) || (joints(before) && before != L"como") || Words(L"ele ela você ninguém me te sempre não").all.contains(before) || (beside(i) && a_[i - 1].name)) && before != L"lá") return fix(L"traz");
        // "Ninguém sabe aonde a Marta guardou". Com verbo de movimento, "aonde" está certo.
        if (w == L"aonde") {
            static const Words still(L"está estão tá tão fica ficam ficou mora moram guardou guardei guardaram deixou deixei deixaram colocou coloquei pôs botou botei trabalha estuda estava ficava comprou");
            static const Words moves(L"vai vão vou vamos ir foi fui foram ia for quer chegar chega levar leva levou levaram");
            for (auto k = i + 1; beside(k); ++k) {
                if (moves(a_[k].low)) return false;
                if (still(a_[k].low)) return fix(L"onde");
            }
            return false;
        }
        // "Não tem nada haver".
        if (w == L"haver" && Words(L"nada tudo muito pouco").all.contains(before) && word(i - 2).size() > 1 &&
            Words(L"tem têm tinha teve ter").all.contains(word(i - 2))) return fix(L"a ver");
        // "Não da para ir".
        if (w == L"da" && Words(L"para pra tempo certo").all.contains(after) && Words(L"não nunca já sempre só").all.contains(before)) return fix(L"dá", Kind::accent);
        if (t.first) return false;
        // "Mora perto, mais nunca vem" e "muito mas caro".
        if (w == L"mais") return i && sign(i - 1, L",") && !after.empty() && !number(a_[i + 1]) && !Words(L"de do da dos das em no na que").all.contains(after) && take(L"mas");
        if (w == L"mas") return Words(L"muito bem cada vez nada nunca ainda quanto é está estou estava ficou fica foi era ser seja").all.contains(before) && !after.empty() && take(L"mais");
        if (t.closed) return false;
        if (heard(i)) return true;
        if (w == L"acerca") return !Words(L"de do da dos das disso disto desse dessa deste desta daquele daquela").all.contains(after) && fix(L"a cerca");
        if (w == L"há") return before == L"daqui" && fix(L"a");
        if (w == L"a") {
            const bool time = beside(i + 1) && number(a_[i + 1]) && times(later) && before != L"daqui" && before != L"de";
            // "A dois anos atrás" é tempo que passou.
            if (time && word(i + 3) == L"atrás") return fix(L"há");
            if ((time && !number(a_[i - 1])) || (after == L"muito" && later == L"tempo")) return take(L"há");
            static const Words goes(L"vou vai vamos fui foi fomos ir irei voltei voltar chegar cheguei chegou devido graças relação obrigado bem-vindo");
            return goes(before) && take(L"à", Kind::accent);
        }
        if (w == L"por") {
            static const Words tries(L"vou vai vamos vão quero quer preciso precisa pode podemos posso");
            static const Words sure(L"o os a as"), things(L"um uma meu minha seu sua");
            if (!tries(before)) return false;
            if (sure(after)) return fix(L"pôr");
            static const Words puts(L"colocar botar pôr");
            return things(after) && match_[i] != npos && puts(b_[match_[i]].low) && fix(L"pôr");
        }
        if (w == L"mal" && Words(L"lobo homem menino dia tempo").all.contains(before) && (after.empty() || joints(after))) return fix(L"mau");
        if (w == L"mal") return Words(L"humor cheiro tempo jeito exemplo gosto hálito negócio estado").all.contains(after) && fix(L"mau");
        if (w == L"mau") return Words(L"passou passar passando passei dormi dormiu dormir sentindo cheirando").all.contains(before) && (after.empty() || places(after) || joints(after) || kept(after)) && fix(L"mal");
        if (w == L"viajem") return (places(before) || Words(L"uma boa minha sua nossa essa esta outra última próxima cada longa").all.contains(before)) && fix(L"viagem");
        if (w == L"traz") return Words(L"de por para pra").all.contains(before) && fix(L"trás");
        if (w == L"concerteza") return fix(L"com certeza");
        if (w == L"derrepente") return fix(L"de repente");
        if (w == L"porisso") return fix(L"por isso");
        if (w == L"apartir") return fix(L"a partir");
        if (w == L"atraz") return fix(L"atrás");
        if (w == L"encima") return fix(L"em cima");
        if (w == L"afim") return after == L"de" && fix(L"a fim");
        if (w == L"avo") {
            if (Words(L"o do ao meu seu nosso pelo").all.contains(before)) return fix(L"avô", Kind::accent);
            return Words(L"a da à minha sua nossa pela").all.contains(before) && fix(L"avó", Kind::accent);
        }
        // Consertar é arrumar. Concerto é de música.
        static const Words mends(L"concertar concertou concertei concerta concertando concertado concertada concertados concertadas concertaram concertamos");
        if (mends(w)) return fix(L"conserta" + w.substr(8));
        static const Words objects(L"carro moto bicicleta geladeira torneira telhado máquina televisão tv celular notebook computador fogão porta portão elevador chuveiro "
            L"impressora ar vazamento sofá relógio cano pia micro-ondas"), music(L"piano violino violão rock jazz orquestra música flauta");
        const auto thing = Words(L"de do da").all.contains(after) ? later : View();
        if (w == L"concerto") return objects(thing) && fix(L"conserto");
        if (w == L"conserto") return after == L"de" && music(thing) && fix(L"concerto");
        // Seção é parte de loja, jornal ou formulário. Sessão é um tempo marcado.
        static const Words parts(L"brinquedos roupas calçados frios bebidas congelados eletrônicos livros móveis higiene limpeza papelaria perfumaria esportes carnes "
            L"laticínios hortifruti verduras frutas ferramentas cosméticos vinhos eleitoral");
        static const Words turns_(L"cinema terapia fotos fisioterapia autógrafos massagem treino psicanálise acupuntura");
        if (w == L"sessão") return (parts(thing) || after == L"eleitoral") && fix(L"seção");
        if (w == L"seção") return turns_(thing) && fix(L"sessão");
        static const Pairs near_(L"comprimento cumprimento cumprimento comprimento dispensa despensa tráfico tráfego tráfego tráfico descrição discrição discrição descrição "
            L"assento acento acento assento cela sela sela cela sessão seção seção sessão concerto conserto conserto concerto cozer coser coser cozer "
            L"cassar caçar caçar cassar eminente iminente ouve houve houve ouve ora hora aja haja viagem viajem cessão sessão cessão seção traz trás trás traz mandado mandato mandato mandado");
        if (match_[i] != npos && near_(w, b_[match_[i]].low)) return take(b_[match_[i]].low);
        return false;
    }

    // Alguma palavra da lista perto de i, na mesma frase.
    bool around(std::size_t i, const Words& list) const {
        for (auto k = i; k-- > 0 && i - k <= 12 && a_[k].sentence == a_[i].sentence;) if (list(a_[k].low)) return true;
        for (auto k = i + 1; k < a_.size() && k - i <= 12 && a_[k].sentence == a_[i].sentence; ++k) if (list(a_[k].low)) return true;
        return false;
    }
    // Palavras de som igual que o assunto da frase resolve: "o concerto do sapato", "um acento da bicicleta".
    bool heard(std::size_t i) {
        struct Pair { Words from; View end, next; Words near_, away; };
        // A palavra errada, o final trocado, o que precisa estar perto e o que não pode estar.
        static const std::vector<Pair> pairs{
            {Words(L"concerto concertos"), L"concerto", L"conserto", Words(L"sapato sapatos tênis bota bolsa mochila carro moto bicicleta geladeira torneira telhado máquina televisão tv "
                L"celular notebook computador fogão porta portão elevador chuveiro impressora vazamento sofá relógio cano pia micro-ondas mecânico oficina sapateiro garantia "
                L"motor freio pneu tela roupa óculos ferro ventilador liquidificador encanador técnico eletricista"),
                Words(L"piano violino violão rock jazz orquestra música flauta banda show ingresso ingressos teatro cantor cantora palco plateia sinfônica coral maestro ópera assistir")},
            {Words(L"conserto consertos"), L"conserto", L"concerto", Words(L"orquestra sinfônica maestro ópera"), Words(L"quebrou quebrado oficina consertar afinar peça garantia luthier")},
            {Words(L"acento acentos"), L"acento", L"assento", Words(L"bicicleta carro ônibus avião cadeira cadeiras banco sofá trem metrô poltrona passageiro passageiros couro moto "
                L"estofado preferencial encosto"), Words(L"palavra palavras letra sílaba agudo circunflexo grave escreve escrever português gráfico")},
            {Words(L"assento assentos"), L"assento", L"acento", Words(L"agudo circunflexo sílaba letra palavra"), Words(L"carro avião ônibus cadeira banco")},
            {Words(L"cessão"), L"cessão", L"sessão", Words(L"cinema filme terapia fotos fisioterapia autógrafos massagem treino psicóloga psicólogo teatro câmara"), Words(L"direitos uso crédito contrato terreno imagem termo")},
            {Words(L"cessão"), L"cessão", L"seção", Words(L"brinquedos roupas calçados frios bebidas congelados eletrônicos livros mercado supermercado loja jornal eleitoral"),
                Words(L"direitos uso crédito contrato terreno imagem termo")},
            {Words(L"comprimento comprimentos"), L"comprimento", L"cumprimento", Words(L"mandou mandar manda mandei abraço educado educada lei meta metas prazo ordem dever"),
                Words(L"metro metros centímetros cm largura altura saia vestido calça cabelo mesa corda tecido medir medida")},
            {Words(L"cumprimento"), L"cumprimento", L"comprimento", Words(L"metro metros centímetros cm largura altura saia vestido calça cabelo corda tecido medir medida mede"), Words(L"lei meta metas prazo ordem mão")},
            {Words(L"cumprido cumprida cumpridos cumpridas"), L"", L"", Words(L"cabelo cabelos vestido saia calça corredor manga mangas fila comprida texto perna pernas corda"), Words(L"prazo meta acordo promessa pena missão foi foram ser sido")},
            {Words(L"dispensa"), L"dispensa", L"despensa", Words(L"arroz feijão comida mantimentos lata latas cozinha compras prateleira macarrão biscoito guarda guardar guardei guardou"), Words(L"trabalho médica licitação emprego")},
            {Words(L"tráfico"), L"tráfico", L"tráfego", Words(L"avenida carros veículos trânsito aéreo rodovia estrada caminhões dados rede site congestionado"), Words(L"drogas armas pessoas animais polícia preso presos")},
            {Words(L"tráfego"), L"tráfego", L"tráfico", Words(L"drogas armas cocaína maconha"), Words(L"carros veículos avenida site")},
            {Words(L"discrição"), L"discrição", L"descrição", Words(L"produto vaga arquivo vídeo anúncio item imagem detalhada função cargo"), Words(L"sigilo segredo agir")},
            {Words(L"mandato"), L"mandato", L"mandado", Words(L"prisão busca apreensão segurança polícia policial juiz oficial"), Words(L"prefeito deputado deputada presidente governador vereador senador anos eleição")},
            {Words(L"mandado"), L"mandado", L"mandato", Words(L"prefeito deputado deputada presidente governador vereador senador eleição"), Words(L"prisão busca apreensão segurança polícia juiz")},
            {Words(L"eminente"), L"eminente", L"iminente", Words(L"perigo risco ameaça queda desabamento"), Words(L"professor doutor cientista")},
            {Words(L"senso"), L"senso", L"censo", Words(L"ibge demográfico escolar população"), Words(L"bom comum crítico humor direção")},
            {Words(L"censo"), L"censo", L"senso", Words(L"bom comum crítico humor"), Words(L"ibge demográfico escolar população")},
            {Words(L"cauda"), L"cauda", L"calda", Words(L"chocolate caramelo açúcar pudim morango bolo sorvete"), Words(L"gato cachorro avião vestido piano cavalo")},
            {Words(L"calda"), L"calda", L"cauda", Words(L"gato cachorro avião cavalo macaco sereia lagartixa cometa"), Words(L"chocolate caramelo açúcar pudim bolo sorvete")},
            {Words(L"estrato"), L"estrato", L"extrato", Words(L"banco bancário conta cartão tomate poupança"), Words(L"social solo")},
            {Words(L"cassar cassou cassando"), L"cass", L"caç", Words(L"rato ratos javali passarinho borboleta borboletas leão coelho"), Words(L"mandato licença registro")},
            {Words(L"caçar caçou caçaram"), L"caç", L"cass", Words(L"mandato licença registro habilitação alvará"), Words(L"rato ratos javali")},
            {Words(L"coser cosendo cosido"), L"cos", L"coz", Words(L"arroz feijão batata carne macarrão legumes ovo ovos panela"), Words(L"botão calça camisa vestido bainha roupa linha")},
            {Words(L"cozer cozendo cozido"), L"coz", L"cos", Words(L"botão bainha agulha"), Words(L"arroz feijão batata carne panela")},
            {Words(L"ascender ascende ascendeu ascendi ascendendo ascenda"), L"asc", L"ac", Words(L"luz vela velas fogo fogueira lâmpada fogão churrasqueira cigarro forno farol"), Words(L"cargo carreira céu social")},
            {Words(L"soando soou soar"), L"so", L"su", Words(L"calor camisa testa academia corrida"), Words(L"alarme campainha sino sirene telefone música estranho apito")},
            {Words(L"sela"), L"sela", L"cela", Words(L"prisão presídio preso presos delegacia detento"), Words(L"cavalo égua montar")},
            {Words(L"cela"), L"cela", L"sela", Words(L"cavalo égua montar"), Words(L"prisão presídio preso presos delegacia")},
        };
        const auto& w = a_[i].low;
        for (const auto& p : pairs) {
            if (!p.from(w) || !around(i, p.near_) || around(i, p.away)) continue;
            auto next = w;
            if (p.end.empty()) next = L"com" + w.substr(3);
            else if (w.starts_with(p.end)) next = std::wstring(p.next) + w.substr(p.end.size());
            else continue;
            put(i, std::move(next), Kind::sound);
            return true;
        }
        return false;
    }

    // Quem faz a ação do verbo em i, só quando está logo antes e sem outra leitura.
    Person subject(std::size_t i) const {
        auto k = i;
        while (beside(k) && passing(now_[k - 1])) --k;
        if (!beside(k)) return Person::none;
        auto p = k - 1;
        // "Eu e o Fábio", "a Bia e eu".
        if (a_[p].name || now_[p] == L"eu") {
            auto s = p;
            while (beside(s) && (a_[s - 1].name || one(now_[s - 1]) || now_[s - 1] == L"e" || now_[s - 1] == L"eu" || now_[s - 1] == L"tu" || now_[s - 1] == L"você")) --s;
            bool me = false, pair = false;
            for (auto at = s; at <= p; ++at) { me |= now_[at] == L"eu"; pair |= now_[at] == L"e"; }
            if (me && pair && now_[s] != L"e") return !beside(s) || joints(now_[s - 1]) ? Person::we : Person::none;
        }
        const auto& w = now_[p];
        const auto led = [&](std::size_t at) { return beside(at) && places(now_[at - 1]); };
        const auto paired = [&](std::size_t at) { return beside(at) && (now_[at - 1] == L"e" || now_[at - 1] == L"ou" || now_[at - 1] == L"nem"); };
        if (w == L"eles" || w == L"elas" || w == L"vocês") return led(p) ? Person::none : Person::they;
        if (w == L"nós") return led(p) ? Person::none : Person::we;
        if (w == L"gente" && beside(p) && now_[p - 1] == L"a") return led(p - 1) || paired(p - 1) ? Person::none : Person::group;
        if (w == L"ele" || w == L"ela" || w == L"você" || w == L"ninguém" || w == L"alguém") return led(p) || paired(p) ? Person::none : Person::single;
        if (sure_ && (w == L"e" || w == L"que")) return Person::none;
        if (w == L"e") return done_ == Person::none || since_ != a_[i].sentence ? Person::none : done_;
        if (w == L"que") return p && beside(p) && plural_[p - 1] && !many(now_[p - 1]) && !number(a_[p - 1]) ? Person::they : Person::none;

        auto c = p;
        while (beside(c) && !joints(now_[c - 1])) --c;
        const auto lead = beside(c) ? View(now_[c - 1]) : c && a_[c - 1].sentence == a_[c].sentence ? View(L",") : View();
        // Pedaço de "4.096" ou de "vinte e cinco" não começa uma oração.
        if (glued(c) || (number(a_[c]) && beside(c) && c > 1 && number(a_[c - 2]))) return Person::none;
        while (c < p && openings(now_[c])) ++c;
        const bool group = many(now_[c]) || counted(c), alone = one(now_[c]) && now_[c] != L"um" && now_[c] != L"uma";
        if (!group && !alone) return Person::none;
        auto h = c + 1;
        while (h <= p && (many(now_[h]) || one(now_[h]) || number(a_[h]))) ++h;
        if (h > p && now_[c] == L"as" && !(c < p && now_[c + 1] == L"outras")) return Person::none;
        // Tempo e medida dizem quanto, e não quem: "cinco reais é pouco".
        if (h <= p && (times(now_[h]) || kept(now_[h]) || (number(a_[h - 1]) && places(now_[h])))) return Person::none;
        static const Words pronouns(L"eu tu ele ela você nós eles elas vocês quem");
        for (auto at = h + 1; at <= p; ++at) {
            const bool tied = places(now_[at - 1]);
            if (!tied && (pronouns(now_[at]) || one(now_[at]) || many(now_[at]) || (a_[at].name && a_[at].low.size() > 1 && !a_[at - 1].name && !one(now_[at - 1])))) return Person::none;
        }
        if (sure_ && h > p && now_[p] != L"outras" && !number(a_[p])) return Person::none;
        // "O que os vizinhos querem é silêncio": o sujeito já tem o verbo dele.
        for (auto at = h + 1; at <= p; ++at) if (verbal(now_[at]) && !places(now_[at - 1])) return Person::none;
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
        if (w == L"quer" && after == L"dizer") return false;
        // "Dois é pouco": aqui a quantidade é uma coisa só.
        if (w == L"é" && Words(L"pouco muito demais bastante suficiente").all.contains(after)) return false;
        // Haver e fazer sem sujeito.
        static const Pairs exist(L"houveram houve haviam havia houverão haverá haverão haverá haveriam haveria hajam haja houvessem houvesse houverem houver");
        static const Pairs pass(L"fazem faz faziam fazia fizeram fez farão fará");
        static const Words helpers(L"vão podem devem iam podiam deviam poderiam deveriam");
        auto k = i;
        while (beside(k) && passing(now_[k - 1])) --k;
        const bool owned = beside(k) && (plural_[k - 1] || Words(L"eles elas vocês").all.contains(now_[k - 1]));
        if (exist.known(w)) {
            static const Words amount(L"um uma muito muita pouco pouca tanto tanta");
            static const Words whole(L"os as todos todas ambos ambas eles elas");
            if (whole(after)) return false;
            return exist(w, next) && !owned && beside(i + 1) && (several(i + 1, true) || amount(after) || about(i + 1) || (after.back() == L's' && !places(after)));
        }
        if (helpers(w) && after == L"haver") return !owned && third(next, w);
        if (pass.known(w) || (helpers(w) && after == L"fazer")) {
            const auto at = pass.known(w) ? i + 1 : i + 2;
            auto unit = at;
            while (beside(unit) && (many(now_[unit]) || number(a_[unit]))) ++unit;
            const bool since = opens(i) && !(beside(k) && joints(now_[k - 1])) && (several(at, true) || (unit == at && beside(at) && now_[at].back() == L's')) && times(beside(unit) ? View(now_[unit]) : View());
            const auto rest = unit + 1;
            const bool clear = !sure_ || (beside(i) && now_[i - 1] == L"já") || (beside(rest) && now_[rest] == L"que");
            if (since && clear) return pass.known(w) ? pass(w, next) : third(next, w);
        }
        auto who = subject(i);
        // "Quantos estados tem a região": quem tem é a região.
        if (who == Person::they && Words(L"quantos quantas").all.contains(now_[start(i)]) && asks(i) && beside(i + 1) && (one(after) || a_[i + 1].name)) return false;
        // "Chegou as peças", com quem faz a ação depois do verbo.
        if (who == Person::none && opens(i)) {
            const auto stem = std::ranges::find_if(stems, [&](View s) { return w.starts_with(s); });
            if (stem != stems.end() && several(i + 1, stem - stems.begin() < 4)) who = Person::they;
            if (helped(i)) who = Person::they;
        }
        if (who == Person::none && related(i)) who = Person::they;
        // "Da era dourada", "de renda", "embora": aqui não há verbo.
        if (who == Person::they && (Words(L"para fora embora dele").all.contains(w) || (beside(i) && ((places(now_[i - 1]) && !now_[i - 1].starts_with(L"del")) || one(now_[i - 1]))))) return false;
        const bool fits = who == Person::they ? third(w, next) : who == Person::we ? first(w, next) :
            who == Person::group ? first(next, w) || (w == L"vamos" && next == L"vai") || third(next, w) : who == Person::single && third(next, w);
        if (fits) {
            done_ = who;
            since_ = a_[i].sentence;
        }
        return fits;
    }

    // Nome ou adjetivo que segue uma quantidade ou um verbo já no plural.
    bool noun(std::size_t i, View next) const {
        static const Words loose(L"embora ali longe perto cedo tarde fora dentro que dele dela disso disto isso");
        const auto& w = a_[i].low;
        if (a_[i].first || !plural(w, next) || !beside(i) || loose(w) || places(w) || openings(w) || verbal(w)) return false;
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

    // Se mais de um terço das palavras da frase mudaria, a frase inteira fica como está. A concordância não conta, porque só muda o fim da palavra.
    void limit() {
        std::unordered_map<std::size_t, std::size_t> total, changed;
        for (const auto& t : a_) total[t.sentence] += t.word;
        for (const auto& e : edits_) if (e.kind != Kind::agreement && e.kind != Kind::repair) changed[e.sentence] += e.words;
        std::erase_if(edits_, [&](const Edit& e) { return e.kind != Kind::repair && 3 * changed[e.sentence] > total[e.sentence]; });
    }

    View text_;
    std::vector<Token> a_, b_;
    std::vector<std::size_t> match_;
    // O ditado com as trocas já aceitas, e quais palavras fazem parte de um nome no plural.
    std::vector<std::wstring> now_;
    std::vector<bool> plural_, gone_;
    std::vector<Edit> edits_;
    Person done_ = Person::none;
    std::size_t settled_ = 0, since_ = 0, listed_ = 0;
    // Sem a proposta do modelo, só valem as leituras mais claras.
    bool sure_ = false;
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
    if (literal(text)) return list;
    // O catálogo recusa a resposta que muda palavras demais. Aqui cada palavra é conferida, então ela ainda serve, menos se for outra coisa.
    const bool other = candidate.empty() || candidate.find_first_of(L"`<>{}[]") != View::npos || candidate.size() > 2 * text.size();
    auto edits = Judge(text, list || !other ? candidate : text).run();
    if (!list) {
        if (edits.empty()) return list;
        list.emplace();
    }
    const auto& known = *list;
    std::erase_if(edits, [&](const Edit& e) {
        return std::ranges::any_of(known, [&](const Revision& r) { return e.from <= r.range.end && r.range.begin <= e.to; });
    });
    // O destaque de uma repetição pode começar antes da mudança anterior, e aí os dois são um só.
    for (auto k = edits.size(); k-- > 1;) edits[k - 1].from = (std::min)(edits[k - 1].from, edits[k].from);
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
            next.attention |= e.kind == Kind::sound || e.kind == Kind::repair;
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
