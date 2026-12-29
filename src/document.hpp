#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace enuncy {
std::wstring widen(std::string_view text);
std::string narrow(std::wstring_view text);

// Posições em unidades UTF-16. O fim não faz parte do intervalo.
struct Range {
    std::size_t begin = 0, end = 0;
    bool empty() const { return begin == end; }
    bool operator==(const Range&) const = default;
};

// Um trecho com duas versões. Mostra a sugestão ou, se a pessoa restaurou, o original.
struct Highlight {
    std::uint64_t id = 0;
    Range range;
    std::wstring original, suggestion;
    // Por que mudou, em texto curto. attention pede conferência e aparece em laranja. O resto é azul.
    std::wstring reason{};
    bool attention = false;
    bool restored = false;
    bool operator==(const Highlight&) const = default;
};

// Uma mudança proposta para um intervalo. Sem motivo, é um ajuste simples e não deixa destaque.
struct Revision {
    Range range;
    std::wstring text, reason{};
    bool attention = false;
    bool operator==(const Revision&) const = default;
};

// Uma palavra da fala que a pessoa trocou por outra, letra por letra. range é onde a nova está no texto.
struct Correction {
    std::wstring said, fixed;
    Range range;
    bool operator==(const Correction&) const = default;
};

// O texto editável de um rascunho. Toda quebra de linha vira \n, que ocupa uma posição.
// Operações com intervalo inválido, par substituto partido ou UTF-16 malformado não mudam nada.
class Document {
public:
    const std::wstring& text() const { return text_; }
    Range selection() const { return selection_; }
    // Em ordem de posição, sem sobreposição.
    const std::vector<Highlight>& highlights() const { return highlights_; }
    bool can_undo() const { return !done_.empty(); }
    bool can_redo() const { return !undone_.empty(); }

    bool select(Range range);
    // Edição da pessoa. Um destaque tocado por dentro deixa de existir.
    // Com typed, letras digitadas ou apagadas em sequência formam um só passo de desfazer, palavra por palavra.
    bool replace(Range range, std::wstring_view text, bool typed = false);
    // Troca tudo. Os lugares reservados vão para o fim e ficam fechados até reopen.
    bool rewrite(std::wstring_view text);
    // O texto de agora passa a ser o começo, sem passos a desfazer.
    void settle() { done_.clear(); undone_.clear(); }

    // Guarda o cursor ou a seleção para um ditado cujo texto ainda não chegou.
    // Se a seleção guardada for editada antes, nada mais é substituído e só o ponto continua valendo.
    std::uint64_t reserve();
    std::optional<Range> reserved(std::uint64_t slot) const;
    void reopen(std::uint64_t slot);
    void release(std::uint64_t slot);
    // O ditado deixa de substituir a seleção e entra depois dela.
    void collapse(std::uint64_t slot);
    // Falso se nada entrou. Texto vazio conserva o lugar e a seleção.
    bool fill(std::uint64_t slot, std::wstring_view text);

    // Recusa se o texto do intervalo não for mais o original ou se houver destaque ou ditado pendente dentro dele.
    std::optional<std::uint64_t> suggest(Range range, std::wstring_view original, std::wstring_view suggestion,
                                         std::wstring_view reason = {}, bool attention = false);
    // Aplica tudo em um só passo de desfazer. Recusa por inteiro se algo for inválido, estiver fora de ordem
    // se tocar em um destaque ou se houver ditado pendente entre a primeira e a última mudança.
    bool revise(const std::vector<Revision>& list);
    // Um comando de voz sobre as palavras que acabaram de entrar, em um só passo de desfazer, que as devolve.
    // O cursor da pessoa fica onde estava, a não ser que selection diga outro lugar no texto novo.
    // Falso se houver ditado pendente dentro do trecho.
    bool command(Range range, std::wstring_view text, std::optional<Range> selection = {});
    // Troca a versão que aparece, com o mesmo número. A segunda vez traz a sugestão de volta.
    bool restore(std::uint64_t highlight);

    // Trechos que vieram da fala, também depois de corrigidos. O que foi digitado ou colado fica de fora.
    std::vector<Range> spoken() const;

    // As correções que continuam no texto. Só faz a conta quando alguém pergunta, a partir dos passos de desfazer.
    // Palavra colada, ditada de novo ou escrita do zero não é correção, nem mais de uma palavra de uma vez.
    std::vector<Correction> corrections() const;

    // Quantas palavras do texto vieram da fala, também depois de corrigidas. Palavra é o que há entre dois espaços e tem letra ou número.
    // Uma palavra ditada que a pessoa partiu em duas conta uma. Uma digitada ou colada, nenhuma.
    std::size_t dictated() const;

    bool undo();
    bool redo();

private:
    // Em ordem de posição. Na mesma posição, a ordem é a da fala.
    struct Slot {
        std::uint64_t id = 0;
        Range range;
        bool closed = false;
    };
    // O que um lado da mudança tem de próprio. O texto fora do intervalo é igual nos dois.
    struct Side {
        std::wstring text;
        // Uma marca para cada posição de text. 1 veio da fala.
        std::string voice;
        std::vector<Highlight> highlights;
        std::vector<Slot> slots;
        Range selection;
    };
    // De onde veio uma mudança. typed é tecla por tecla, e program, uma sugestão, um comando ou a volta a um original.
    enum class Hand { typed, pasted, speech, program };
    struct Change {
        std::size_t begin = 0;
        Side before, after;
        Hand hand = Hand::program;
    };

    bool valid(Range range) const;
    std::vector<Slot>::iterator find(std::uint64_t slot);
    bool voiced(Range range) const { return voice_.find('\1', range.begin) < range.end; }
    void commit(Hand hand, Range range, std::wstring text, std::string voice, Range selection, std::vector<Slot> slots,
                std::vector<Highlight> added = {});
    // Junta o último passo ao anterior, se os dois forem a mesma sequência de teclas.
    void join();
    std::vector<Highlight> splice(Range range, const Side& next);
    void exchange(std::size_t begin, Side& from, const Side& to);
    // O texto e as marcas antes do primeiro passo.
    std::pair<std::wstring, std::string> origin() const;

    std::wstring text_;
    std::string voice_;
    Range selection_;
    std::vector<Highlight> highlights_;
    std::vector<Slot> slots_;
    std::vector<Change> done_, undone_;
    // O último passo ainda pode receber a tecla seguinte.
    bool flowing_ = false;
    std::uint64_t next_ = 1;
};
} // namespace enuncy
