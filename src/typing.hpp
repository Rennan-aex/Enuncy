#pragma once
// O teste de digitação das estatísticas. A pessoa copia um texto por um minuto, e só a velocidade fica.
// Nada aqui guarda o que ela digitou. O texto vem da página a cada tecla e some com ela.
#include "document.hpp"

#include <cstddef>
#include <cstdint>
#include <span>
#include <string_view>
#include <vector>

namespace enuncy {
// Os textos para copiar, todos inventados. As palavras de cada um são separadas por um espaço.
std::span<const std::wstring_view> samples();
// Onde cada palavra está no texto.
std::vector<Range> words_in(std::wstring_view text);

// O que foi digitado, comparado com o texto. Acento e pontuação contam. Maiúscula, não.
struct Copied {
    // Uma para cada palavra do texto.
    std::vector<bool> right{};
    // Palavras digitadas, e quantas delas estão certas.
    std::size_t typed = 0, correct = 0;
    // A palavra do texto que a pessoa copia agora. Depois da última, o texto acabou.
    std::size_t at = 0;
    // A última palavra ainda pode estar pela metade, então não é um erro.
    bool open = false;
    std::size_t wrong() const { return typed - correct - open; }
    // Tudo copiado, com a última palavra certa ou já fechada por um espaço.
    bool whole() const { return at >= right.size() || (!right.empty() && right.back()); }
    bool operator==(const Copied&) const = default;
};
Copied compare_copy(std::wstring_view typed, std::wstring_view sample);

// Um teste, do convite ao resultado. O tempo vem de quem chama, em milissegundos.
class Trial {
public:
    static constexpr std::uint64_t whole_ms = 60'000;
    static constexpr std::size_t least = 10;
    // short_one: poucas palavras certas, e nada vale.
    enum class Stage { none, ready, running, done, short_one };
    // Por que o último acabou sem resultado.
    enum class Stopped { no, person, dictation };

    Stage stage() const { return stage_; }
    // Há um campo aberto para digitar.
    bool open() const { return stage_ == Stage::ready || stage_ == Stage::running; }
    Stopped stopped() const { return stopped_; }
    std::wstring_view sample() const { return samples()[sample_]; }
    const Copied& copied() const { return copied_; }
    // Colou, e nada entrou.
    bool pasted() const { return pasted_; }
    std::uint64_t spent() const { return spent_; }
    unsigned seconds_left() const { return static_cast<unsigned>((whole_ms - spent_) / 1000 + ((whole_ms - spent_) % 1000 != 0)); }
    // Palavras certas por minuto, só em done.
    std::uint64_t speed() const { return speed_; }

    // Cada começo usa o texto seguinte.
    void begin();
    // O texto inteiro do campo depois de uma tecla. O minuto começa na primeira. Verdadeiro se o teste acabou agora.
    bool write(std::wstring_view typed, std::uint64_t now);
    void refuse_paste() { pasted_ = open(); }
    // Verdadeiro se o minuto acabou.
    bool tick(std::uint64_t now);
    void stop(Stopped why);
    // Volta à página.
    void leave() { *this = Trial(sample_, begun_); }
    Trial() = default;

private:
    Trial(std::size_t sample, bool begun) : sample_(sample), begun_(begun) {}
    void finish();
    std::size_t sample_ = 0;
    bool begun_ = false, pasted_ = false;
    Stage stage_ = Stage::none;
    Stopped stopped_ = Stopped::no;
    std::uint64_t from_ = 0, spent_ = 0, speed_ = 0;
    Copied copied_{};
};
} // namespace enuncy
