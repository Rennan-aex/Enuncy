#include "typing.hpp"
#include "letters.hpp"

#include <algorithm>
#include <cmath>

namespace enuncy {
namespace {
constexpr std::wstring_view texts[]{
    L"A feira da praça começa cedo. Às seis da manhã, as barracas já estão montadas e o cheiro de pão quente chega "
        L"até a esquina. Marina compra tomate, queijo e um maço de coentro. Depois senta no banco perto da fonte e toma "
        L"um café com leite. Quando o sol aparece por cima dos telhados, a praça inteira já está cheia de gente "
        L"conversando, e ninguém parece ter pressa de voltar para casa.",
    L"O trem para a serra sai às nove e leva duas horas. No começo, a janela mostra só galpões e ruas largas. "
        L"Depois vêm os campos, um rio estreito e algumas casas com varanda azul. Caio gosta de viajar do lado "
        L"esquerdo, porque dali dá para ver a ponte antiga. Na última curva, o ar fica mais frio, e quase todo mundo "
        L"veste o casaco antes de descer na estação.",
    L"Na oficina do bairro, cada ferramenta tem o seu lugar. O martelo fica na parede, as chaves ficam na gaveta de "
        L"cima e os parafusos, em potes de vidro. Lúcia conserta cadeiras, rádios e até guarda-chuvas. Ela diz que "
        L"quase nada está perdido quando alguém tem paciência. No fim da tarde, varre o chão, apaga a luz e deixa a "
        L"porta encostada para o gato entrar."};
// Quantas palavras à frente do que já foi digitado ainda são comparadas. É o quanto dá para pular de uma vez.
constexpr std::size_t ahead = 8;

// Sem maiúsculas e com cada acento junto da letra dele. Os sinais ficam.
std::wstring plain(std::wstring_view word) {
    std::wstring joined(word.size() * 3 + 8, L'\0');
    const int size = word.empty() ? 0 : NormalizeString(NormalizationC, word.data(), static_cast<int>(word.size()), joined.data(), static_cast<int>(joined.size()));
    // Uma letra pela metade não se normaliza, e vale como veio.
    if (size > 0) joined.resize(static_cast<std::size_t>(size));
    else joined = word;
    if (!joined.empty()) LCMapStringEx(LOCALE_NAME_INVARIANT, LCMAP_LOWERCASE, joined.data(), static_cast<int>(joined.size()), joined.data(), static_cast<int>(joined.size()), nullptr, nullptr, 0);
    return joined;
}
} // namespace

std::span<const std::wstring_view> samples() { return texts; }

std::vector<Range> words_in(std::wstring_view text) {
    std::vector<Range> found;
    for (std::size_t at = 0; at < text.size();) {
        while (at < text.size() && is_space(text[at])) ++at;
        const auto begin = at;
        while (at < text.size() && !is_space(text[at])) ++at;
        if (at > begin) found.push_back({begin, at});
    }
    return found;
}

Copied compare_copy(std::wstring_view typed, std::wstring_view sample) {
    std::vector<std::wstring> mine, theirs;
    // Um sinal solto não é uma palavra. A que ficou sem ele é que está errada.
    for (const auto& r : words_in(typed)) if (auto word = plain(typed.substr(r.begin, r.end - r.begin)); std::ranges::any_of(word, [](wchar_t c) { return c != L'_' && is_word(c); })) mine.push_back(std::move(word));
    const auto wanted = words_in(sample);
    const bool closed = typed.empty() || is_space(typed.back());
    // O começo da palavra esperada ainda não é outra palavra. Sem isto, o "a" de "até" valeria como o "a" que vem depois.
    if (!closed && !mine.empty()) {
        auto begun = typed.size();
        while (begun && !is_space(typed[begun - 1])) --begun;
        auto before = compare_copy(typed.substr(0, begun), sample);
        if (before.at < wanted.size()) {
            const auto next = plain(sample.substr(wanted[before.at].begin, wanted[before.at].end - wanted[before.at].begin));
            const auto word = plain(typed.substr(begun));
            if (word == mine.back() && next.size() > word.size() && next.starts_with(word)) return ++before.typed, before.open = true, before;
        }
    }
    for (const auto& r : wanted) { if (theirs.size() == mine.size() + ahead) break; theirs.push_back(plain(sample.substr(r.begin, r.end - r.begin))); }

    // A maior sequência em comum, então uma palavra pulada, repetida ou errada não estraga as seguintes.
    const auto n = mine.size(), m = theirs.size();
    std::vector<unsigned> best((n + 1) * (m + 1));
    const auto cell = [&](std::size_t i, std::size_t j) -> unsigned& { return best[i * (m + 1) + j]; };
    for (auto i = n; i-- > 0;) for (auto j = m; j-- > 0;) cell(i, j) = mine[i] == theirs[j] ? 1 + cell(i + 1, j + 1) : std::max(cell(i + 1, j), cell(i, j + 1));
    Copied out{.right = std::vector<bool>(wanted.size()), .typed = n};
    // Logo depois da última certa, no texto e no que foi digitado.
    std::size_t i = 0, j = 0, there = 0, here = 0;
    while (i < n && j < m) {
        if (mine[i] == theirs[j]) out.right[j] = true, ++out.correct, there = ++j, here = ++i;
        else if (cell(i + 1, j) >= cell(i, j + 1)) ++i;
        else ++j;
    }
    out.open = !closed && here < n;
    out.at = there + (n - here);
    // A palavra que ainda está sendo escrita é a de agora.
    if (!closed && out.at) --out.at;
    return out;
}

void Trial::begin() {
    *this = Trial(begun_ ? (sample_ + 1) % samples().size() : sample_, true);
    stage_ = Stage::ready;
    copied_ = compare_copy({}, sample());
}
bool Trial::write(std::wstring_view typed, std::uint64_t now) {
    if (!open()) return false;
    // O que chega depois do minuto não conta.
    if (tick(now)) return true;
    pasted_ = false;
    if (stage_ == Stage::ready) {
        if (typed.empty()) return false;
        stage_ = Stage::running;
        from_ = now;
    }
    copied_ = compare_copy(typed, sample());
    if (!copied_.whole()) return false;
    finish();
    return true;
}
bool Trial::tick(std::uint64_t now) {
    if (stage_ != Stage::running) return false;
    spent_ = std::min(whole_ms, now > from_ ? now - from_ : 0);
    if (spent_ < whole_ms) return false;
    finish();
    return true;
}
void Trial::finish() {
    pasted_ = false;
    stage_ = copied_.correct < least ? Stage::short_one : Stage::done;
    // Menos de um segundo vale um segundo.
    if (stage_ == Stage::done) speed_ = static_cast<std::uint64_t>(std::llround(static_cast<double>(copied_.correct) * whole_ms / static_cast<double>(std::max<std::uint64_t>(1000, spent_))));
}
void Trial::stop(Stopped why) {
    if (!open()) return;
    leave();
    stopped_ = why;
}
} // namespace enuncy
