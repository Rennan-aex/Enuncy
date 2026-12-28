// O que as correções ensinam, sem janela. Só textos fictícios. learned.txt foi escrito antes do código.
#include "learning.hpp"
#include "session.hpp"
#include "word_file.hpp"

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <map>
#include <random>
#include <set>

using namespace enuncy;
namespace fs = std::filesystem;
#define CHECK(expr) do { if (!(expr)) { std::fprintf(stderr, "falha na linha %d: %s\n", __LINE__, #expr); return false; } } while (false)

namespace {
constexpr unsigned seed = 20261228;

struct Talk {
    Session s{false, false, true};
    Id now = 0;
    Talk() {
        s.deliver(Act::copy);
        s.focus_changed(42);
    }
    bool hear(std::wstring_view text, bool spaced = true) {
        if (s.current().phase == Phase::idle) s.start(++now);
        else s.resume(++now);
        s.frame(true);
        s.pause(++now);
        return !s.complete(*s.current().task, (spaced ? " " : "") + narrow(text));
    }
    const std::wstring& text() const { return s.current().document.text(); }
    // Como o controle da janela: a primeira tecla leva a seleção, e as outras seguem.
    bool type(Range over, std::wstring_view text) {
        if (text.empty()) return s.replace(over, L"", true);
        for (const auto c : text) {
            if (!s.replace(over, std::wstring_view(&c, 1), true)) return false;
            over = {over.begin + 1, over.begin + 1};
        }
        return true;
    }
    bool paste(Range over, std::wstring_view text) { return s.replace(over, text); }
    Range at(std::wstring_view word) const { const auto i = text().find(word); return {i, i + word.size()}; }
    bool confirm(Outcome outcome = Outcome::copied) {
        s.confirm(++now);
        return s.order() && s.settle({s.order()->number, Act::copy, outcome});
    }
    std::vector<Pair> learned() {
        std::vector<Pair> list;
        for (const auto& one : s.lessons().corrections) list.push_back({one.said, one.fixed});
        return list;
    }
    std::vector<Pair> seen() const {
        std::vector<Pair> list;
        for (const auto& one : s.current().document.corrections()) list.push_back({one.said, one.fixed});
        return list;
    }
};
using Pairs = std::vector<Pair>;

// ---------- os pares ----------

bool pairs(const fs::path& path) {
    std::ifstream file(path, std::ios::binary);
    CHECK(file);
    std::map<std::wstring, std::array<int, 3>> counts;
    bool right = true;
    for (std::string line; std::getline(file, line);) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        if (line.empty() || line.front() == '#') continue;
        const auto wide = widen(line);
        const auto tab = wide.find(L'\t'), open = wide.find(L'['), middle = wide.find(L'>'), close = wide.find(L']');
        CHECK(tab < open && open < middle && middle < close && close != wide.npos);
        const auto kind = wide.substr(0, tab), said = wide.substr(open + 1, middle - open - 1), fixed = wide.substr(middle + 1, close - middle - 1);
        const auto before = wide.substr(tab + 1, open - tab - 1), after = wide.substr(close + 1);
        Talk talk;
        CHECK(talk.hear(before + said + after));
        CHECK(talk.text() == before + said + after);
        CHECK(talk.type({before.size(), before.size() + said.size()}, fixed));
        CHECK(talk.text() == before + fixed + after && talk.confirm());
        auto verdict = Verdict::none;
        const auto lessons = talk.s.lessons();
        for (const auto& one : lessons.corrections) verdict = std::max(verdict, judge(lessons.text, one));
        ++counts[kind][static_cast<std::size_t>(verdict)];
        if (kind == L"nome" ? verdict != Verdict::learn : verdict == Verdict::learn) {
            std::printf("%s: %s > %s, %s\n", narrow(kind).c_str(), narrow(said).c_str(), narrow(fixed).c_str(), verdict == Verdict::learn ? "entrou sozinho" : verdict == Verdict::ask ? "pergunta" : "nada");
            right &= kind == L"nome";
        }
    }
    for (const auto& [kind, n] : counts) std::printf("%s: %d nada, %d pergunta, %d sozinho\n", narrow(kind).c_str(), n[0], n[1], n[2]);
    const auto total = [&](const wchar_t* kind) { const auto& n = counts[kind]; return n[0] + n[1] + n[2]; };
    CHECK(total(L"nome") >= 60 && total(L"comum") >= 50 && total(L"ideia") >= 50);
    CHECK(right && !counts[L"comum"][2] && !counts[L"ideia"][2] && counts[L"nome"][2] >= 48);
    // Um nome da lista de fatos ou de palavras comuns só pergunta, venha de onde vier.
    const auto alone = [](const wchar_t* said, const wchar_t* fixed) { const std::wstring text = std::wstring(L"Falei com ") + fixed + L" hoje"; return judge(text, {said, fixed, {10, 10 + wcslen(fixed)}}); };
    CHECK(alone(L"Renan", L"Rennan") == Verdict::learn && alone(L"cloud", L"Claude") == Verdict::ask && alone(L"renan", L"Rennan") == Verdict::ask);
    CHECK(alone(L"Rennan", L"Rennan") == Verdict::none && alone(L"Sexta", L"Cesta") == Verdict::none && alone(L"Rosa", L"Roza") == Verdict::ask);
    // A maiúscula do começo da frase não diz que é um nome.
    CHECK(judge(L"Kelvyn chegou", {L"Quelvin", L"Kelvyn", {0, 6}}) == Verdict::ask && judge(L"Com Kelvyn chegou", {L"Quelvin", L"Kelvyn", {4, 10}}) == Verdict::learn);
    const std::wstring mail = L"Escreva para Rennan@exemplo hoje";
    CHECK(judge(mail, {L"Renan", L"Rennan", {13, 19}}) == Verdict::none);
    return true;
}

// ---------- o que conta como correção ----------

bool hands() {
    {
        // Uma letra no meio, a palavra inteira e a palavra apagada antes de escrever dão no mesmo.
        Talk a, b, c;
        for (auto* t : {&a, &b, &c}) CHECK(t->hear(L"Falei com Renan, ontem."));
        CHECK(a.type({12, 12}, L"n") && a.text() == L"Falei com Rennan, ontem.");
        CHECK(b.type(b.at(L"Renan"), L"Rennan"));
        CHECK(c.type(c.at(L"Renan"), L"") && c.type({10, 10}, L"Rennan"));
        for (auto* t : {&a, &b, &c}) CHECK(t->seen() == Pairs({{L"Renan", L"Rennan"}}));
        // Letra por letra, de trás para a frente.
        Talk d;
        CHECK(d.hear(L"Falei com Renan"));
        for (std::size_t i = 15; i > 12; --i) CHECK(d.type({i - 1, i}, L""));
        CHECK(d.type({12, 12}, L"nnan hoje cedo") && d.text() == L"Falei com Rennan hoje cedo");
        CHECK(d.seen().empty() || d.seen() == Pairs({{L"Renan", L"Rennan"}}));
        // Escrever depois da palavra corrigida não apaga a correção.
        CHECK(b.type({24, 24}, L" Muito bem") && b.type({b.at(L",").begin, b.at(L",").begin}, L" Lima"));
        CHECK(b.seen() == Pairs({{L"Renan", L"Rennan"}}));
        // Desfazer a troca tira a correção, e refazer a traz de volta.
        while (a.text().find(L"Rennan") != a.text().npos) CHECK(a.s.undo());
        CHECK(a.seen().empty() && a.s.redo() && a.seen().size() == 1);
        // Escrever de novo o que já estava lá também.
        CHECK(a.type(a.at(L"Rennan"), L"Renan") && a.seen().empty());
    }
    {
        // Colada, ditada de novo, escrita do zero, ou trocada por mais de uma palavra.
        Talk a, b, c, d, e;
        for (auto* t : {&a, &b, &d, &e}) CHECK(t->hear(L"Falei com Renan ontem"));
        CHECK(a.paste(a.at(L"Renan"), L"Rennan") && a.seen().empty());
        CHECK(a.type({16, 16}, L"n") && a.seen().empty());
        CHECK(b.s.select_text(b.at(L"Renan")) && b.hear(L"Rennan") && b.text() == L"Falei com Rennan ontem" && b.seen().empty());
        CHECK(c.hear(L"Falei com") && c.type({9, 9}, L" Renan") && c.type({12, 12}, L"n") && c.seen().empty());
        // O sobrenome escrito depois não muda a correção do nome.
        CHECK(d.type(d.at(L"Renan"), L"Rennan Lima") && d.seen() == Pairs({{L"Renan", L"Rennan"}}));
        CHECK(e.type(e.at(L"com Renan"), L"Rennan") && e.seen().empty());
        // Apagada à mão e ditada no mesmo lugar.
        Talk f;
        CHECK(f.hear(L"Falei com Renan ontem") && f.type(f.at(L"Renan"), L"") && f.s.select_text({10, 10}) && f.hear(L"Rennan"));
        CHECK(f.text().find(L"Rennan") != f.text().npos && f.seen().empty());
    }
    {
        // Duas correções, com uma fala no meio delas.
        Talk t;
        CHECK(t.hear(L"Renan e Tainá") && t.type({2, 2}, L"n") && t.s.select_text({14, 14}) && t.hear(L"foram com Cauê"));
        CHECK(t.type(t.at(L"Cauê"), L"Kauê") && t.type(t.at(L"Tainá"), L"Thayná"));
        CHECK(t.seen() == Pairs({{L"Renan", L"Rennan"}, {L"Tainá", L"Thayná"}, {L"Cauê", L"Kauê"}}));
        // Cancelar não ensina. Confirmar ensina uma vez, mesmo depois de reabrir.
        CHECK(t.s.shelve(false) && t.learned().empty() && t.s.reopen() && t.confirm());
        CHECK(t.learned().size() == 3 && t.learned().empty());
        CHECK(t.s.reopen() && t.type({0, 0}, L"A ") && t.confirm() && t.learned().empty());
        CHECK(t.s.reopen() && t.hear(L"Renan") && t.type({t.text().rfind(L"Renan") + 2, t.text().rfind(L"Renan") + 2}, L"n") && t.confirm());
        CHECK(t.learned() == Pairs({{L"Renan", L"Rennan"}}));
    }
    {
        // Uma entrega recusada não encerra nada.
        Talk t;
        CHECK(t.hear(L"Falei com Renan") && t.type({12, 12}, L"n") && t.confirm(Outcome::refused) && t.learned().empty());
    }
    {
        // A palavra que o dicionário ou uma sugestão pôs no texto não veio da fala. A que voltou ao original, sim.
        Talk t;
        Words words;
        CHECK(words.put({}, {L"Thayná", {L"Tainá"}}) == Words::Flaw::none);
        t.s.use_words({std::make_shared<const Speller>(words)});
        CHECK(t.hear(L"Falei com Tainá e Renan") && t.text() == L"Falei com Thayná e Renan");
        CHECK(t.type(t.at(L"Thayná"), L"Taynah") && t.seen().empty());
        CHECK(t.s.undo() || true);
        while (t.text() != L"Falei com Thayná e Renan") CHECK(t.s.undo());
        CHECK(t.s.restore(t.s.current().document.highlights().front().id) && t.seen().empty() && t.confirm());
        const auto lessons = t.s.lessons();
        CHECK(lessons.corrections.empty() && lessons.restored.size() == 1 && lessons.restored[0].said == L"Tainá" && lessons.restored[0].fixed == L"Thayná");
        CHECK(t.s.lessons().restored.empty());
    }
    return true;
}

// ---------- sorteio ----------

// Cada palavra é única, então uma correção diz sozinha de onde veio.
bool random() {
    std::printf("semente %u\n", seed);
    std::mt19937 dice(seed);
    const auto pick = [&](std::size_t n) { return static_cast<std::size_t>(dice() % n); };
    std::size_t learned = 0, missed = 0, exact = 0;
    double worst = 0;
    for (int round = 0; round < 10000; ++round) {
        Talk t;
        int next = 0;
        std::set<std::wstring> spoken;
        // Só as trocas feitas por tecla, de uma palavra em outra.
        std::map<std::wstring, std::set<std::wstring>> edges;
        // Sem desfazer, sugestão nem colagem, sabe-se exatamente o que deve sair.
        std::map<std::wstring, std::wstring> wanted;
        bool plain = true;
        const auto coin = [&](const wchar_t* head) {
            std::wstring word = head;
            for (int n = ++next + 26; n; n /= 26) word += static_cast<wchar_t>(L'a' + n % 26);
            return word;
        };
        const auto words = [&] {
            std::vector<Range> list;
            const auto& text = t.text();
            for (std::size_t i = 0; i < text.size();) {
                if (text[i] == L' ') { ++i; continue; }
                const auto begin = i;
                while (i < text.size() && text[i] != L' ') ++i;
                list.push_back({begin, i});
            }
            return list;
        };
        const int steps = 4 + static_cast<int>(pick(14));
        for (int step = 0; step < steps; ++step) {
            const auto list = words();
            const auto what = step ? pick(plain && round % 2 ? 4 : 10) : 0;
            const auto part = list.empty() ? Range{} : list[pick(list.size())];
            const auto word = t.text().substr(part.begin, part.end - part.begin);
            const auto rename = [&](const std::wstring& to) {
                edges[word].insert(to);
                for (auto& [said, now] : wanted) if (now == word) { now = to; return; }
                if (spoken.contains(word)) wanted[word] = to;
            };
            if (what == 0 || list.empty()) {
                std::wstring said;
                for (auto n = 1 + pick(4); n; --n) {
                    const auto one = coin(L"Fa");
                    spoken.insert(one);
                    said += (said.empty() ? L"" : L" ") + one;
                }
                const auto end = t.text().size();
                CHECK(t.s.select_text({end, end}) && t.hear(said));
            } else if (what == 1) {
                const auto to = coin(L"Di");
                CHECK(t.type(part, to));
                rename(to);
            } else if (what == 2) {
                const auto at = part.begin + 1 + pick(word.size() - 1);
                auto to = word;
                to.insert(at - part.begin, 1, L'x');
                if (t.text().find(to) != std::wstring::npos) continue;
                CHECK(t.type({at, at}, L"x"));
                rename(to);
            } else if (what == 3 && word.size() > 3) {
                const auto at = part.begin + 1 + pick(word.size() - 2);
                auto to = word;
                to.erase(at - part.begin, 1);
                // Duas palavras iguais no texto confundiriam a conta do teste, não a do programa.
                if (t.text().find(to) != std::wstring::npos) continue;
                CHECK(t.type({at, at + 1}, L""));
                rename(to);
            } else if (what > 3) {
                plain = false;
                if (what == 4) t.s.undo();
                else if (what == 5) t.s.redo();
                else if (what == 6) CHECK(t.paste(part, coin(L"Co")));
                else if (what == 7) {
                    const auto one = coin(L"Fa");
                    spoken.insert(one);
                    CHECK(t.s.select_text(part) && t.hear(one));
                } else if (what == 8) CHECK(t.s.suggest(part, word, coin(L"Su"), L"teste").has_value() || true);
                else {
                    // Escrita do zero, ao lado de outra.
                    CHECK(t.type({part.end, part.end}, L" " + coin(L"Ze")));
                }
            }
        }
        const auto text = t.text();
        const auto began = std::chrono::steady_clock::now();
        const auto found = t.seen();
        worst = std::max(worst, std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - began).count());
        CHECK(t.text() == text);
        for (const auto& [said, fixed] : found) {
            ++learned;
            CHECK(spoken.contains(said) && text.find(fixed) != text.npos);
            // Há um caminho de teclas da pessoa entre as duas.
            std::set<std::wstring> seen{said};
            std::vector<std::wstring> open{said};
            while (!open.empty() && !seen.contains(fixed)) {
                const auto from = open.back();
                open.pop_back();
                for (const auto& to : edges[from]) if (seen.insert(to).second) open.push_back(to);
            }
            if (!seen.contains(fixed)) {
                std::fprintf(stderr, "rodada %d: %s > %s\n", round, narrow(said).c_str(), narrow(fixed).c_str());
                return false;
            }
        }
        if (plain) {
            ++exact;
            std::erase_if(wanted, [](const auto& one) { return one.first == one.second; });
            for (const auto& [said, fixed] : wanted) if (std::ranges::find(found, Pair{said, fixed}) == found.end() && !missed++) std::fprintf(stderr, "perdida na rodada %d: %s > %s em %s\n", round, narrow(said).c_str(), narrow(fixed).c_str(), narrow(text).c_str());
            CHECK(found.size() <= wanted.size());
        }
        if (t.confirm()) CHECK(t.learned() == found);
    }
    std::printf("%zu correções, %zu perdidas em %zu ditados sem desfazer, pior conta %.2f ms\n", learned, missed, exact, worst);
    CHECK(learned > 5000 && exact > 2000 && missed == 0);
    return true;
}

// ---------- a contagem ----------

bool count() {
    using What = Ledger::What;
    Ledger ledger;
    const Pair pair{L"mas", L"mais"}, other{L"cloud", L"Claude"};
    CHECK(ledger.add(What::corrected, pair, 10) == 1 && ledger.add(What::corrected, {L"Mas", L"mais"}, 12) == 2);
    CHECK(ledger.add(What::restored, pair, 12) == 1);
    ledger.refuse(other, 12);
    ledger.refuse(other, 13);
    CHECK(ledger.refused(other) && !ledger.refused(pair));
    // Só as duas palavras, o número e o dia. Nada da frase.
    const auto list = ledger.list();
    CHECK(list.size() == 3 && list[0].text == L"c\t2\tmas\tmais" && list[1].text == L"r\t1\tmas\tmais" && list[2].text == L"x\t1\tcloud\tClaude");
    CHECK(list[0].count == 12);
    CHECK(Ledger(list) == ledger);
    auto broken = list;
    broken.push_back({1, 1, L"c\tmas"});
    broken.push_back({1, 1, L"z\t1\tmas\tmais"});
    broken.push_back({1, 1, L""});
    CHECK(Ledger(broken) == ledger);
    // Some em 30 dias. O par recusado continua.
    CHECK(!ledger.expire(41) && ledger.expire(42) && ledger.list().size() == 1 && ledger.refused(other));
    return true;
}

// ---------- o arquivo ----------

bool file() {
    // Pausar a única variante deixa o termo. Só Desfazer o que acabou de entrar o tira.
    {
        Words list;
        const Pair pair{L"Renan", L"Rennan"};
        CHECK(admit(list, pair, 5) == Admitted::term && expel(list, pair, false) && list.list().size() == 1 && list.list()[0].heard.empty());
        CHECK(readmit(list, pair) && list.list()[0].heard == std::vector<std::wstring>{L"Renan"} && expel(list, pair, true) && list.list().empty());
    }
    const std::string today = R"({"version":1,"terms":[
{"term":"Rennan","heard":["Renan"],"uses":3},
{"term":"Enuncy","paused":true}
]}
)";
    auto words = decode_words(today);
    CHECK(words && words->list().size() == 2 && !words->list()[0].learned);
    // Quem não aprendeu nada continua com o arquivo de antes, letra por letra.
    CHECK(encode_words(*words) == today);
    CHECK(words->put({}, {.spelling = L"Thayná", .heard = {L"Tainá"}, .learned = 20815}) == Words::Flaw::none);
    const auto text = encode_words(*words);
    CHECK(text && text->find(R"("learned":"2026-12-28")") != text->npos);
    CHECK(decode_words(*text) == words);
    for (const auto* wrong : {"2026-02-30", "2026-1-01", "", "28/12/2026", "2026-12-28 "})
        CHECK(!decode_words(std::string(R"({"version":1,"terms":[{"term":"A","learned":")") + wrong + R"("}]})"));
    return true;
}
} // namespace

int wmain(int argc, wchar_t** argv) {
    const std::wstring_view name = argc > 1 ? argv[1] : L"";
    bool passed = false;
    if (name == L"pairs" && argc > 2) passed = pairs(argv[2]);
    else if (name == L"hands") passed = hands();
    else if (name == L"random") passed = random();
    else if (name == L"count") passed = count();
    else if (name == L"file") passed = file();
    else std::fprintf(stderr, "teste desconhecido\n");
    return passed ? 0 : 1;
}
