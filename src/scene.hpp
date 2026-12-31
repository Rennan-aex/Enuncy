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
enum class Mood { idle, opening, recording, transcribing, reviewing, paused, error, done, delivering };
enum class Glyph { none, mic, pause, check, cross, copy, undo, redo, plus, layers, mini, spark, warn, down, flag, star, book, calendar, voice, eye, plane,
    // Só na bandeja e nos painéis. gleam é a segunda estrela, cheia, de quando o modelo também revisa.
    folder, info, lock, play, chip, trash, sliders, power, gleam,
    // As conquistas: uma para cada marco de palavras, na ordem deles, e as primeiras vezes.
    note, mail, sheet, sheets, newspaper, open_book, read_book, quill, notebook, thin_book, novel, pile, shelf, speech, sun, letters, hour, medal,
    // O canto da barra de tarefas, nas boas-vindas.
    chevron, network, speaker, count };
// O que a pessoa pede pelos botões que já funcionam. O host decide se vale.
enum class Command : unsigned { none, main, confirm, retry, recover, undo, redo, rules, voice,
    // Copia o texto e tira o aviso da recusa. A janela copia antes de pedir.
    copy,
    // Os de baixo levam também qual rascunho, qual ditado encerrado ou qual destaque.
    // withdraw desfaz a última inserção, e move leva o rascunho para o campo em uso.
    add, open, drop, reopen, restore, withdraw, move,
    // Abre os painéis na página da revisão, ou na dos microfones.
    panels, microphones,
    // Tira o aviso de que a gravação parou no limite.
    noted,
    // O que o dicionário aprendeu, com o número do aviso: desfazer, trocar sempre, não trocar, e voltar a trocar.
    unlearn, always, never, resume };

struct Card {
    std::wstring title, body, button;
    Command command = Command::none;
    bool operator==(const Card&) const = default;
};
// Por que o motor de fala não funciona neste computador agora. Vazio sem nada faltando.
std::optional<Card> explain(Lack lack);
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
    // Pede para olhar o destino. Fica até a próxima ação.
    bool attention = false;
    // Título do modo pequeno, quando o outro não cabe.
    std::wstring brief{};
    Command command = Command::reopen;
    // Saiu como a pessoa pediu. Ela pode preferir não ver.
    bool fine = false;
    // Outra resposta, à direita da primeira.
    std::wstring other{};
    Command second = Command::none;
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
    // Por que o texto não poderia ser escrito ali.
    Barrier barrier = Barrier::none;
    // Uma quebra de linha ali poderia executar um comando.
    bool terminal = false;
    // Letras a partir das quais o programa troca o texto por um anexo. Zero se não troca.
    std::size_t longest = 0;
    // Arquivo do programa, sem pasta nem extensão. É a chave da escolha.
    std::wstring program{};
    // A escolha que vale para esta confirmação, e a que vale para a próxima. Só diferem com uma confirmação em curso.
    Wish wanted{}, kept{};
    // Falso quando a escolha só vale até o programa fechar.
    bool lasting = true;
    // Site da página do campo. Identificado, a escolha é dele e não do programa.
    Site site{};
    // O navegador ainda não disse onde está o cursor. Sair do campo e voltar resolve.
    bool dozing = false;
    bool operator==(const Aim&) const = default;
};
// O que confirmar faz com este texto. Copia por escolha da pessoa, ou quando já se sabe que não dá para inserir.
// again diz que este texto já foi, ou pode ter ido. Repetir nunca envia.
Act planned(const Aim& aim, std::wstring_view text, bool again = false);
// Por que o envio não vale ali. Nulo se vale.
const wchar_t* unsendable(const Aim& aim);
// O texto deste rascunho já foi, ou pode ter ido, para o destino.
bool repeated(const Draft& draft);
// O site, quando foi identificado, ou o programa.
const std::wstring& place_of(const Aim& aim);
const wchar_t* key_name(SendKey key);
const wchar_t* mode_name(Reviewing mode);
// Limite medido em E2, pelo arquivo do programa.
std::size_t longest_paste(std::wstring_view program);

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
    // Falta no máximo um minuto para esse limite.
    bool soon = false;
    // A gravação parou no limite, e a pessoa ainda não disse que viu.
    bool limited = false;
    // A confirmação já foi pedida. A janela não muda de tamanho sozinha.
    bool leaving = false;
    std::wstring hint;
    // A dica pede atenção.
    bool warning = false;
    // O microfone nem abriu, por falta do motor ou do que ele precisa. Só há o motivo para ler.
    bool barred = false;
    std::optional<Card> card;
    // O cartão explica por que o texto não foi inserido, ou por que não foi desfeito.
    bool refused = false;
    Act tried = Act::insert;
    // O rascunho pode ir para o campo em uso, que não é o dele.
    bool movable = false;
    // Escolha da ação aberta. Só nas imagens; no uso, quem abre é a janela.
    bool choosing = false;
    // O que confirmar faz, e se este texto já foi ou pode ter ido para o destino.
    Act act = Act::insert;
    bool again = false;
    // A tecla já saiu. Só a janela usa, para contar a saída.
    bool sent = false;
    // Muda a cada ditado novo, para recomeçar a linha do tempo.
    std::uint64_t dictation = 0;
    // Devolvido com cada pedido. O host recusa o que veio de uma cena antiga.
    unsigned generation = 0;
    // De 0 a 1. A janela guarda a linha do tempo.
    float level = 0;
    // Nomes dos atalhos de pausar, confirmar e cancelar.
    std::array<std::wstring, 3> keys{L"Mouse 4", L"Mouse 5", L"Esc"};
    // Milissegundos até a janela sair sozinha. Zero mantém.
    unsigned fleeting = 0;

    // Revisão ligada, e o modo que a estrela suspende e religa.
    bool review = false;
    Reviewing mode = Reviewing::rules;
    // Comandos de voz ligados.
    bool voice = false;
    // Revisão, desfazer, refazer, copiar, novo rascunho, rascunhos e comandos de voz. Desligados até funcionarem.
    std::array<bool, 7> tools{};
    // O aviso dos comandos da última fala. A janela mostra cada número uma vez só.
    Id echo = 0;
    std::optional<Note> heard{};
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
    // Destino do ditado à vista.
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

// O aviso dos comandos reconhecidos em uma fala.
Note heard_note(const std::vector<Say>& said);
// O que aparece entre o botão e a abertura da fonte.
Scene opening_scene();
// O aviso de como a entrega terminou. confirm é a tecla de confirmar, como a pessoa a vê.
Note outcome_note(const Conclusion& done, const Aim& aim, const std::wstring& confirm);

// Lembra só o que a sessão não guarda: as prévias dos trechos que ainda esperam texto.
class Composer {
public:
    Scene compose(Shortcuts& input);
    // Destino de um ditado, pelo número dele.
    std::function<Aim(Id serial)> place;
    // A janela em uso não é a do ditado à vista.
    std::function<bool()> strayed;
    // Por que uma pasta guardada ainda não serve. Título e explicação, ou vazio sem nada a dizer além do de sempre.
    std::function<std::optional<Card>()> engine;
    // Há um microfone escolhido, e não o padrão do Windows.
    std::function<bool()> picked;
    // O modo escolhido nos painéis. Sem isto, só existem as regras locais.
    std::function<Reviewing()> mode;
    // Por que o revisor não veio. Vazio usa a frase de sempre.
    std::function<std::wstring()> reviewer;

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
