#pragma once
// Subconjunto das expressões regulares do Python usado pelo filtro da A4, para manter os mesmos padrões nos dois lados.
#include <cstddef>
#include <functional>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace enuncy {
// Posições em caracteres inteiros, como no Python.
using Letters = std::u32string;
using LettersView = std::u32string_view;

char32_t lower(char32_t c);
Letters casefold(LettersView text);

// Aceita letras, conjuntos, \w \s \d \b, grupos, alternativas, repetição de um caractere, grupo opcional
// e vizinhança. Um padrão fora disso lança exceção ao ser criado.
class Pattern {
public:
    enum Option { none = 0, fold = 1, lines = 2 };
    struct Part { std::size_t begin = 0, end = 0; };
    // O primeiro item é o trecho inteiro. Um grupo que não participou fica vazio.
    using Match = std::vector<Part>;

    explicit Pattern(LettersView source, int options = none);
    std::optional<Match> search(LettersView text, std::size_t from = 0) const;
    // Só no início do texto, como re.match.
    std::optional<Match> match(LettersView text) const { return at(text, 0); }
    std::optional<Match> whole(LettersView text) const;
    std::vector<Match> all(LettersView text) const;
    bool in(LettersView text) const { return search(text).has_value(); }
    // \1 a \9 no texto novo trazem o grupo.
    Letters replace(LettersView text, LettersView next) const;
    static Letters expand(LettersView text, const Match& match, LettersView next);

private:
    struct Item;
    using Sequence = std::vector<Item>;
    using Next = std::function<bool(std::size_t)>;
    struct Item {
        enum Kind { set, group, look, edge, begin, end } kind = set;
        std::vector<std::pair<char32_t, char32_t>> ranges;
        std::u32string classes;
        bool negative = false, behind = false;
        std::vector<Sequence> options;
        std::size_t least = 1, most = 1;
        std::size_t capture = 0;
    };
    struct Reader;
    std::optional<Match> at(LettersView text, std::size_t begin) const;
    bool has(const Item& item, char32_t c) const;
    bool run(LettersView text, const Sequence& items, std::size_t i, std::size_t at, Match& match, const Next& next) const;
    bool any(LettersView text, const Item& item, std::size_t at, Match& match, const Next& next) const;

    std::vector<Sequence> options_;
    std::size_t groups_ = 0;
    int flags_;
};
} // namespace enuncy
