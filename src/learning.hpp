#pragma once
// O que uma correção da pessoa ensina ao dicionário. Sem modelo, rede ou sorteio. Só conhece pares de palavras, nunca a frase.
#include "document.hpp"
#include "vault.hpp"
#include "words.hpp"

#include <string>
#include <string_view>
#include <vector>

namespace enuncy {
// none não ensina nada. ask é palavra comum ou dúvida, que só entra com o sim da pessoa. learn é nome ou sigla com o mesmo som.
enum class Verdict { none, ask, learn };
// text é o texto final, e one, uma correção dele.
Verdict judge(std::wstring_view text, const Correction& one);
// Como a palavra soa, em letras. Duas grafias do mesmo nome dão o mesmo resultado.
std::wstring sound_of(std::wstring_view word);

// Um par de palavras: a que o motor escreve e a que a pessoa quer.
struct Pair {
    std::wstring said, fixed;
    bool operator==(const Pair&) const = default;
};
// Correções iguais até a pergunta, e restaurações até a pausa.
constexpr unsigned enough_times = 2;

// O que admit fez: nada, uma variante em um termo que já existia, ou um termo novo.
enum class Admitted { no, variant, term };
// Põe o par no dicionário, com o dia de hoje. Não mexe no que a pessoa pausou nem no que já é de outro termo.
Admitted admit(Words& list, const Pair& pair, int day);
// Tira o par. whole tira o termo inteiro, e sem ele sai só a variante, ou o termo pausa se a troca é só de maiúsculas. Falso se não estava lá.
bool expel(Words& list, const Pair& pair, bool whole);
// Desfaz um expel sem whole.
bool readmit(Words& list, const Pair& pair);

// As contagens e os pares que a pessoa recusou. Cada item é um Stowed, para o cofre guardar como guarda os rascunhos.
class Ledger {
public:
    // Também o nome do item no arquivo. refused não tem prazo.
    enum class What : wchar_t { corrected = L'c', restored = L'r', refused = L'x' };
    Ledger() = default;
    // Um item que não se entende sai.
    explicit Ledger(const std::vector<Stowed>& list);
    std::vector<Stowed> list() const;
    // Soma e devolve o total. today é a contagem de dias do cofre.
    unsigned add(What what, const Pair& pair, Id today);
    void refuse(const Pair& pair, Id today);
    bool refused(const Pair& pair) const;
    void forget(What what, const Pair& pair);
    // Tira as contagens vencidas. Verdadeiro se alguma saiu.
    bool expire(Id today);
    bool operator==(const Ledger&) const = default;

private:
    struct Item { What what; Pair pair; unsigned times; Id id, day; bool operator==(const Item&) const = default; };
    std::vector<Item>::iterator find(What what, const Pair& pair);
    std::vector<Item> items_;
};
} // namespace enuncy
