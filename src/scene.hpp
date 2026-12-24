#pragma once
#include "shortcuts.hpp"

#include <array>
#include <functional>
#include <map>
#include <optional>
#include <string>
#include <vector>

namespace enuncy {
// O que a janela do editor mostra. Sem ligação com o Windows, para o teste montar cada estado.
enum class Mood { idle, opening, recording, transcribing, reviewing, paused, error, done };
enum class Glyph { none, mic, pause, check, cross, copy, undo, redo, plus, layers, mini, spark, warn, down, flag, star, book, calendar, voice };
// O que a pessoa pede pelos botões que já funcionam. O host decide se vale.
enum class Command : unsigned { none, main, confirm, retry, recover, undo, redo, rules,
    // Os de baixo levam também qual rascunho, qual ditado encerrado ou qual destaque.
    add, open, drop, reopen, restore };

struct Card {
    std::wstring title, body, button;
    Command command = Command::none;
    bool operator==(const Card&) const = default;
};
struct Underline {
    Range range;
    bool attention = false;
    // Para consultar e restaurar.
    Id id = 0;
    std::wstring reason{}, original{}, suggestion{};
    // A pessoa voltou ao original. Fica pontilhado e pode trazer a sugestão de novo.
    bool restored = false;
    bool operator==(const Underline&) const = default;
};
struct DraftEntry {
    std::wstring title, place;
    Id id = 0;
    bool operator==(const DraftEntry&) const = default;
};
struct Note {
    Glyph glyph = Glyph::none;
    std::wstring title, detail, button;
    bool operator==(const Note&) const = default;
};
struct Consult {
    std::size_t mark = 0;
    // original é a versão que não está no texto.
    std::wstring reason, original;
    bool restored = false;
    bool operator==(const Consult&) const = default;
};

// Prévia mostrada no meio do texto, com os espaços em volta. Não existe no rascunho.
struct Inset {
    Range range;
    std::size_t at = 0;
    bool operator==(const Inset&) const = default;
};

// O que se sabe do destino de um ditado.
struct Aim {
    // Nome do programa. Nunca o título da janela nem um endereço.
    std::wstring name{};
    // Falso até a primeira consulta terminar.
    bool checked = false;
    // Falso quando só a janela foi reconhecida.
    bool field = false;
    // Por que o texto não poderia ser escrito ali. A janela ainda não mostra, porque nada é inserido nem copiado sozinho.
    Barrier barrier = Barrier::none;
    bool operator==(const Aim&) const = default;
};

struct Scene {
    Mood mood = Mood::idle;
    // Nenhum ditado aberto e nada a avisar. A janela não aparece.
    bool rest = false;
    // Texto do rascunho com a prévia no lugar em que ela vai entrar. provisional diz o que ainda é prévia.
    std::wstring text;
    std::vector<Range> provisional;
    // Trechos que vieram da fala, para a linha do tempo.
    std::vector<Range> spoken;
    std::vector<Inset> insets;
    // Cursor ou seleção, em posições de text.
    Range selection;
    bool editable = false;
    unsigned seconds = 0;
    // Segundos que faltam para o limite do trecho, só no fim.
    std::optional<unsigned> left;
    std::wstring hint;
    std::optional<Card> card;
    // Muda a cada ditado novo, para recomeçar a linha do tempo.
    std::uint64_t dictation = 0;
    // Devolvido com cada pedido. O host recusa o que veio de uma cena antiga.
    unsigned generation = 0;
    // De 0 a 1. A janela guarda a linha do tempo.
    float level = 0;
    // Milissegundos até a janela sair sozinha. Zero mantém.
    unsigned fleeting = 0;

    // Regras locais ligadas.
    bool review = false;
    // Revisão, desfazer, refazer, copiar, novo rascunho e rascunhos. Desligados até funcionarem.
    std::array<bool, 6> tools{};
    std::vector<Underline> marks;
    std::vector<DraftEntry> drafts;
    std::size_t draft = 0;
    bool panel = false;
    std::optional<Note> note;
    std::optional<Consult> consult;
    // Ditados ainda na memória, para a janela guardar só as linhas do tempo deles.
    std::vector<Id> alive;
    // O último ditado encerrado pode ser reaberto. O número muda a cada encerramento.
    Id closed = 0;
    std::wstring farewell;
    // Destino do ditado à vista. Sem nome, a janela diz só que o texto não é inserido.
    Aim aim;
    bool operator==(const Scene&) const = default;
};

// Posições da tela para o rascunho. Dentro de uma prévia, vale o lugar em que ela vai entrar.
Range to_document(const Scene& scene, Range shown);
Range to_scene(const std::vector<Inset>& insets, Range kept);
// O trecho sem as prévias, que ainda não são texto da pessoa.
std::wstring excerpt(const Scene& scene, Range shown);
std::size_t count_words(std::wstring_view text);
// Junta a prévia nova, que só cobre os últimos segundos, ao que já estava na tela.
// Sem trecho em comum, reticências marcam a falta.
std::wstring stitch(const std::wstring& shown, const std::wstring& next);

// O que aparece entre o botão e a abertura da fonte.
Scene opening_scene();

// Lembra só o que a sessão não guarda: as prévias dos trechos que ainda esperam texto.
class Composer {
public:
    Scene compose(Shortcuts& input);
    // Destino de um ditado, pelo número dele.
    std::function<Aim(Id serial)> place;

private:
    void list(Shortcuts& input, Scene& scene) const;

    std::map<Id, std::wstring> glimpses_;
    std::pair<Id, Id> seen_{};
    std::uint64_t dictation_ = 0;
    unsigned confirmations_ = 0;
    bool active_ = false;
    // Linha de estado do ditado em curso, para a despedida depois de confirmar.
    unsigned seconds_ = 0;
};
} // namespace enuncy
