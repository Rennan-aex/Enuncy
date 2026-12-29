#pragma once
// O dicionário da pessoa. Troca o que o motor costuma errar pela grafia que ela ensinou. Sem modelo, rede ou sorteio.
#include "document.hpp"

#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

namespace enuncy {
struct Term {
    // A grafia certa, como a pessoa escreveu, e o que o motor escreve no lugar dela.
    std::wstring spelling{};
    std::vector<std::wstring> heard{};
    // Só neste programa. Vazio vale em todos.
    std::wstring program{};
    bool paused = false;
    // Quantas trocas já fez.
    std::uint64_t uses = 0;
    // O dia em que entrou por uma correção, contado desde 1970. Zero se a pessoa o escreveu.
    int learned = 0;
    bool operator==(const Term&) const = default;
};
constexpr std::size_t term_limit = 5000, term_letters = 64, heard_limit = 10;

// Como duas grafias são comparadas: sem diferença de maiúscula ou de espaço repetido. O acento faz diferença.
std::wstring word_key(std::wstring_view text);
// Os dois termos valem juntos em algum programa. Um pausado não disputa.
bool meet(const Term& a, const Term& b);

// Os termos, na ordem em que entraram. Dois nunca têm a mesma grafia certa, nem disputam uma palavra no mesmo programa.
class Words {
public:
    // empty não tem letra nem número. marks tem aspas ou quebra de linha. known já é um termo. taken já é de outro termo,
    // e repeated, deste mesmo.
    enum class Flaw { none, empty, longer, marks, known, taken, repeated, crowded, full };
    const std::vector<Term>& list() const { return list_; }
    // Pela grafia certa.
    std::optional<std::size_t> find(std::wstring_view spelling) const;
    // Põe um termo no lugar do que está em at, ou acrescenta um. Uma recusa não muda nada, e rival recebe o outro termo.
    Flaw put(std::optional<std::size_t> at, Term next, std::wstring* rival = nullptr);
    // Acrescenta um termo em certo lugar da lista.
    Flaw insert(std::size_t at, Term next, std::wstring* rival = nullptr);
    void remove(std::size_t at);
    void clear() { list_.clear(); keys_.clear(); }
    void count(std::size_t at, std::uint64_t uses);
    // A lista inteira de uma vez. Vazio se algum não puder entrar.
    static std::optional<Words> of(std::vector<Term> list);
    bool operator==(const Words& other) const { return list_ == other.list_; }

private:
    static Flaw check(const Term& term, std::vector<std::wstring>& keys);
    Flaw rivals(std::optional<std::size_t> skip, const Term& next, const std::vector<std::wstring>& keys, std::wstring* rival) const;
    std::vector<Term> list_;
    // As grafias de cada termo como são comparadas. A primeira é a certa.
    std::vector<std::vector<std::wstring>> keys_;
};

// Uma palavra do dicionário no texto. Sem troca, ela já está como deve.
struct Spotted {
    Range range;
    std::wstring spelling;
    bool swap = false;
};
// Os termos em uso, prontos para procurar. Não muda depois de feito.
class Speller {
public:
    explicit Speller(const Words& words);
    bool empty() const { return entries_.empty(); }
    // Os termos dentro de part, em ordem, sem sobreposição. O resto do texto só decide se a palavra é inteira e se está em uma citação.
    // Uma troca nunca cai dentro de outra palavra, de um endereço, de aspas ou de um dos intervalos em apart.
    std::vector<Spotted> spot(std::wstring_view text, Range part, std::wstring_view program, const std::vector<Range>& apart = {}) const;

private:
    struct Entry { std::wstring key; std::size_t term; bool own; };
    // Em ordem de key.
    std::vector<Entry> entries_;
    struct Goal { std::wstring spelling, program; };
    std::vector<Goal> goals_;
};

// O que uma sessão precisa para usar o dicionário.
struct Lexicon {
    std::shared_ptr<const Speller> speller{};
    // O programa em que um ditado começou. Vazio se ainda não se sabe.
    std::function<std::wstring(std::uint64_t serial)> program{};
    // As grafias que acabaram de entrar no lugar de outra.
    std::function<void(const std::vector<std::wstring>&)> used{};
    explicit operator bool() const { return speller && !speller->empty(); }
};
} // namespace enuncy
