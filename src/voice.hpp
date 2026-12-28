#pragma once
// Comandos de voz no texto final de uma fala. Sem modelo, rede ou sorteio. Nenhum confirma, insere ou envia.
#include "document.hpp"

#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace enuncy {
// Os três últimos só valem sozinhos na fala.
enum class Say { line, paragraph, open, close, item, erase, undo, all };
constexpr int say_count = 8;
const wchar_t* say_name(Say say);

// As frases que valem como comando, sem diferença de maiúscula, acento ou espaço repetido.
class Phrases {
public:
    // reserved é a que começa com a palavra que pede o texto literal.
    enum class Flaw { none, unreadable, empty, repeated, reserved };
    // Como a pessoa escreveu.
    struct Written { std::wstring text; Say say; bool operator==(const Written&) const = default; };
    // Sem nenhuma frase. As do programa vêm de standard.
    Phrases() = default;
    static Phrases standard();
    // Uma frase tem só letras, números e espaços, e não começa com a palavra que pede o texto literal. at é o lugar dela na lista.
    Flaw add(std::wstring_view phrase, Say say, std::size_t at = static_cast<std::size_t>(-1));
    // O lugar em que ela estava. Vazio se não havia.
    std::optional<std::size_t> remove(std::wstring_view phrase);
    // De qual comando a frase já é.
    std::optional<Say> owner(std::wstring_view phrase) const;
    const std::map<std::wstring, Say>& all() const { return list_; }
    const std::vector<Written>& written() const { return written_; }
    // A frase é um comando, ou começa com a palavra que pede o texto literal. O dicionário não pode ficar com ela.
    bool reserves(std::wstring_view phrase) const;
    // Uma delas como foi escrita, para ensinar. A de parágrafo, se houver.
    std::wstring example() const;
    bool operator==(const Phrases&) const = default;

private:
    std::map<std::wstring, Say> list_;
    std::vector<Written> written_;
};

struct Heard {
    // O trecho que sai, com a pontuação e os espaços que só existiam por causa do comando, e o que entra.
    Range range;
    std::wstring text;
    // Vazio quando a pessoa pediu as próprias palavras.
    std::optional<Say> say;
};

// O primeiro comando em part, que é uma fala ou o resto dela. Começo e fim de part valem como pausa.
// tight não toca nos espaços de antes nem de depois da fala.
std::optional<Heard> next_command(std::wstring_view text, Range part, const Phrases& phrases, bool tight = false);
// Alguma citação começa nesta fala.
bool cites(std::wstring_view text, Range part, const Phrases& phrases);
// Onde estão os comandos e as citações desta fala, que o dicionário não toca.
std::vector<Range> commanded(std::wstring_view text, Range part, const Phrases& phrases);
// O comando que é a fala inteira e age sobre o que já estava escrito.
std::optional<Say> lone_command(std::wstring_view text, const Phrases& phrases);
// Do começo da última frase antes de at até at. Vazio se não houver nenhuma.
Range last_sentence(std::wstring_view text, std::size_t at);
} // namespace enuncy
