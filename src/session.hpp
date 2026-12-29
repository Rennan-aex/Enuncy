#pragma once

#include "voice.hpp"
#include "words.hpp"

#include <cstdint>
#include <map>
#include <optional>
#include <string>
#include <vector>

namespace enuncy {
using Id = std::uint64_t;
enum class Phase { idle, dictating, paused, reviewing, editing, pending, cancelled, delivering };
enum class Engine { speech, review };

struct Task {
    Id id, draft, version, begin_ms, end_ms;
    Engine engine;
    // Transcreve sem consultar o detector de fala. Só por pedido explícito.
    bool whole = false;
    bool operator==(const Task&) const = default;
};

// Um intervalo entre início ou retomada e pausa. A posição na lista é a ordem da fala.
struct Segment {
    // Muda a cada repetição. Um retorno só entra se coincidir por inteiro.
    Task task;
    std::string text{};
    bool waiting = true;
    // Verdadeiro quando o texto entrou no editável e nenhuma troca integral veio depois.
    bool shown = false;
    // Lugar em que foi ditado. Continua reservado depois de uma falha, para repetir.
    Id slot = 0;
    // Edições da pessoa quando a fala começou.
    Id edits = 0;
};

// Os comandos de voz de uma fala, na ordem. O número só cresce.
struct Echo {
    Id number = 0;
    std::vector<Say> list;
};

// O que fazer com o texto confirmado. undo tira do destino o que acabou de entrar.
enum class Act { copy, insert, send, undo };
// A tecla que envia. Só importa quando a ação é enviar.
// Enter com Ctrl (1), Alt (2) e Shift (4), em qualquer junção.
enum class SendKey : unsigned { enter, ctrl_enter, alt_enter, ctrl_alt_enter, shift_enter, ctrl_shift_enter, alt_shift_enter, ctrl_alt_shift_enter };
constexpr unsigned send_key_count = 8;
constexpr bool presses(SendKey key, SendKey with) { return (static_cast<unsigned>(key) & static_cast<unsigned>(with)) != 0; }
struct Wish {
    Act act = Act::insert;
    SendKey key = SendKey::enter;
    constexpr Wish() = default;
    constexpr Wish(Act action, SendKey with = SendKey::enter) : act(action), key(with) {}
    constexpr bool operator==(const Wish& other) const { return act == other.act && (act != Act::send || key == other.key); }
};
// Por que a entrega parou. As primeiras vêm do destino.
enum class Barrier { none, closed, changed, secret, elevated, unsupported, unresponsive, cancelled, suspended,
    // O Windows não trouxe o destino para a frente. Uma tecla continuou presa. Quebra de linha em um terminal.
    // A área de transferência não pode ser usada sem perder o que estava nela.
    behind, held, breaks, clipboard,
    // Só ao desfazer. O trecho não está mais lá, igual e no mesmo lugar.
    edited,
    // Só ao enviar. A pessoa não viu a ação antes de confirmar. O site não é o que ela viu, ou não foi identificado.
    // Há uma lista de sugestões aberta, e a tecla escolheria um item dela.
    unseen, site, list };
// refused: nada foi escrito. uncertain: pode ter sido, e ninguém confirmou. undone: o trecho saiu do destino.
enum class Outcome { refused, uncertain, inserted, copied, undone };
// unsure: a tecla foi pedida, e o destino não respondeu.
enum class Sent { no, yes, unsure };

// O que a pessoa viu antes de confirmar um envio. Sem isso, nada é enviado.
struct Pledge {
    SendKey key = SendKey::enter;
    // O nome exato do site mostrado. Vazio quando o destino é um programa.
    std::wstring site{};
    // Por que o texto deve ficar sem envio, mesmo que tudo no destino esteja certo.
    Barrier hold = Barrier::unseen;
    bool operator==(const Pledge&) const = default;
};

// Um pedido de entrega. O número nunca se repete na mesma sessão.
struct Order {
    Id number = 0, draft = 0, destination = 0, version = 0;
    std::string text;
    Act act = Act::insert;
    // O ditado, que tem o destino memorizado.
    Id serial = 0;
    Pledge pledge{};
};

// Como um pedido terminou.
struct Receipt {
    Id order = 0;
    Act act = Act::insert;
    Outcome outcome = Outcome::refused;
    Sent sent = Sent::no;
    Barrier barrier = Barrier::none;
    bool operator==(const Receipt&) const = default;
};

struct Draft {
    Phase phase = Phase::idle;
    Id destination = 0;
    Id version = 0;
    std::string original, suggestion, editable;
    // A tarefa pendente mais recente. Outros trechos podem estar em segments.
    std::optional<Task> task;
    // O trecho em revisão. Só vale para a versão da tarefa.
    Range reviewed;
    std::vector<Segment> segments;
    // Texto com cursor, histórico, lugares reservados e destaques. editable é a cópia em UTF-8.
    Document document;
    // Identifica o ditado por toda a vida dele, inclusive depois de reaberto.
    Id serial = 0;
    // Um trecho falhou ou veio sem fala desde a última decisão. Impede confirmar enquanto houver espera.
    bool notice = false;
    // Como terminou a última entrega que chegou a escrever. Continua depois de reabrir, para avisar antes de repetir.
    std::optional<Receipt> delivered;
    // Quantas vezes a pessoa mudou o texto. Um comando de voz não conta.
    Id edits = 0;
    // Os da última fala que tinha algum.
    Echo echo;
    // O que este ditado já ensinou. Reaberto e confirmado de novo, ele não conta duas vezes.
    std::vector<std::wstring> taught;
};

struct SimulatedIntent {
    Id draft, destination, version;
    std::string text;
};

// O último ditado encerrado, só em memória. Outro encerramento o substitui.
struct Closed {
    Draft draft;
    bool confirmed = false;
    // Muda a cada encerramento, para um pedido atrasado não reabrir outro ditado.
    Id number = 0;
};

// O que a pessoa corrigiu em um ditado confirmado, no texto final.
struct Lessons {
    std::wstring text;
    std::vector<Correction> corrections;
    // Trocas do dicionário que ela desfez: o que voltou e a grafia que saiu.
    std::vector<Correction> restored;
};

// O host serializa comandos e eventos. Destino zero indica perda de foco.
class Session {
public:
    // Com keep, o último ditado encerrado pode ser reaberto.
    explicit Session(bool require_pause, bool review = false, bool keep = false)
        : require_pause_(require_pause), review_(review), keep_(keep) {}
    void require_pause(bool value) { require_pause_ = value; }
    // Revisor em cada fala que chegar daqui em diante. Uma revisão já pedida continua até waive.
    void use_review(bool value) { review_ = value; }
    // Regras locais sobre cada fala que chegar daqui em diante. O texto direto continua em original e no desfazer.
    void use_rules(bool value) { rules_ = value; }
    // Comandos de voz em cada fala que chegar daqui em diante. Vazio deixa o texto como veio.
    // Nenhum deles confirma. Os que mudam o que já estava escrito ainda desfazem uma confirmação que espera a fala.
    void use_commands(std::optional<Phrases> phrases) { phrases_ = std::move(phrases); }
    // O dicionário em cada fala que chegar daqui em diante, antes das regras locais. O revisor não muda uma palavra dele.
    void use_words(Lexicon words) { words_ = std::move(words); }
    // Quantas falas já tiveram comando. Uma sessão nova continua a contagem, para a janela não confundir as duas.
    Id echoes() const { return echoes_; }
    void echoes(Id value) { echoes_ = value; }

    // Com uma ação, confirmar cria um pedido e guarda o rascunho até settle. Sem ela, a confirmação é só simulada.
    // Vale para a próxima confirmação.
    // Enviar só vale com um compromisso sem impedimento.
    void deliver(std::optional<Act> act, Pledge pledge = {}) { act_ = act; pledge_ = std::move(pledge); }
    // O pedido em entrega. Só há um por vez.
    const std::optional<Order>& order() const { return order_; }
    // Pede para tirar do destino o texto do rascunho atual, reaberto logo depois de inserido. Falso se isso não vale para ele.
    bool withdraw();
    // Encerra o pedido. Uma recusa ou um desfazer mantém o rascunho aberto. Os outros resultados o guardam para reabrir.
    // Falso se o recibo não for deste pedido.
    bool settle(const Receipt& receipt);

    const Draft& current() const { return drafts_.at(active_); }
    Id draft() const { return active_; }
    std::optional<Task> pending(Id draft) const {
        const auto it = drafts_.find(draft);
        return it == drafts_.end() ? std::nullopt : it->second.task;
    }
    // Inclui o lugar vazio do repouso, na fase idle.
    const std::map<Id, Draft>& drafts() const { return drafts_; }
    // Rascunho novo, vazio e já editável. Zero durante a gravação.
    Id create(Id destination);
    // Um rascunho que estava no disco, sem destino. Fica guardado, e o atual não muda. Devolve o número do ditado, ou zero se o texto não serve.
    Id revive(std::wstring_view text);
    // Deixa os rascunhos guardados e abre um lugar vazio para o próximo ditado.
    void vacate() { if (current().phase != Phase::idle) select(next_draft_); }
    // Sem texto, fala nem histórico. Pode mudar de destino.
    bool pristine() const;
    void retarget(Id destination) { if (pristine()) active().destination = destination; }
    // Leva o rascunho atual para outra janela, com o texto, a pedido da pessoa. Falso durante a gravação ou a entrega.
    bool move(Id destination);
    // Apaga da memória, sem volta. O atual dá lugar ao vizinho. Recusado durante a gravação.
    bool discard(Id draft);
    // Encerra a gravação e as tarefas de todos os rascunhos. Os textos continuam.
    void halt();
    // Cancela o rascunho atual e o guarda para reabrir. speech diz que há fala sem texto a conservar.
    // Falso se não havia nada para guardar. O último encerrado continua valendo.
    bool shelve(bool speech);
    const std::optional<Closed>& closed() const { return closed_; }
    // Devolve o último encerrado como rascunho atual, com outro ID. Zero se não for possível.
    Id reopen();
    void forget_closed() { closed_.reset(); }
    // As correções do último ditado encerrado que ainda não foram contadas. Vazio se ele foi cancelado.
    Lessons lessons();
    // Falso para retorno repetido, cancelado, substituído ou de outra versão.
    bool expects(const Task& task) const;
    // Texto do último trecho do rascunho. Durante a revisão, como ele aparece na tela.
    std::string latest(Id draft) const;
    bool select(Id draft);
    void start(Id now_ms);
    // Verdadeiro se o trecho tem fala e aguarda transcrição.
    bool pause(Id now_ms);
    // Substitui o texto inteiro. Trechos pendentes entram só no original.
    void edit(std::string text);
    // Edições por intervalo. Trechos pendentes e o que está em gravação conservam o lugar.
    bool replace(Range range, std::wstring_view text, bool typed = false);
    // Lugar do trecho em gravação, que não acompanha o cursor.
    std::optional<Range> dictating_at() const {
        return current().phase == Phase::dictating ? current().document.reserved(slot_) : std::nullopt;
    }
    bool restore(Id highlight);
    bool undo();
    bool redo();
    // O próximo ditado entra aqui. Não muda o texto nem a confirmação.
    bool select_text(Range range);
    // Mostra uma sugestão no texto atual. Recusada depois do pedido de confirmação.
    std::optional<Id> suggest(Range range, std::wstring_view original, std::wstring_view suggestion,
                              std::wstring_view reason = {}, bool attention = false);
    // Não espera os trechos anteriores, que continuam válidos.
    // seen indica que a pessoa já podia ver os avisos anteriores.
    void resume(Id now_ms, bool seen = true);
    // Repete a fala de um trecho que ainda não entrou no rascunho, na posição original.
    bool retry(Id begin_ms, Id end_ms, bool whole = false);
    void cancel();
    // Encerra só o trecho em gravação.
    void abandon();
    // Encerra a gravação e todas as tarefas do rascunho atual.
    void interrupt();
    // Um erro exige nova confirmação, mesmo com texto aproveitado.
    void hold(Id draft);
    // Uma revisão em curso não atrasa. Vale o texto que está na tela.
    std::optional<SimulatedIntent> confirm(Id now_ms);

    void focus_changed(Id destination);
    void frame(bool voiced);
    // Encerra uma revisão dispensada ou que falhou. O texto direto não muda.
    void waive(Task review);
    // Ausência de resultado indica falha do motor. changes vêm do revisor e entram no texto como destaques.
    std::optional<SimulatedIntent> complete(Task task, std::optional<std::string> result, const std::vector<Revision>& changes = {});

private:
    Draft& active() { return drafts_.at(active_); }
    void invalidate(Phase next);
    bool editing() const { return writing() && current().phase != Phase::dictating; }
    bool writing() const { return current().phase != Phase::idle && !delivering(current()); }
    static bool delivering(const Draft& draft) { return draft.phase == Phase::delivering; }
    bool changed(bool done);
    static void refresh(Draft& draft);
    std::optional<SimulatedIntent> finish();
    // Aplica os comandos do trecho que acabou de entrar e devolve o trecho como ficou.
    Range obey(Draft& draft, Range part, std::vector<Say>& said);
    // As palavras do dicionário em um intervalo deste rascunho.
    std::vector<Spotted> spot(const Draft& draft, Range part) const;
    // Troca as que chegaram com outra grafia, em um só passo de desfazer.
    void swap_words(Draft& draft, Range part);
    static void stop(Draft& draft);
    void close(Draft draft, bool confirmed);

    bool require_pause_, review_, keep_, rules_ = false;
    std::optional<Phrases> phrases_;
    Lexicon words_;
    Id echoes_ = 0, edits_ = 0;
    std::optional<Closed> closed_;
    std::optional<Act> act_;
    Pledge pledge_;
    std::optional<Order> order_;
    Id orders_ = 0;
    Id closings_ = 0, serials_ = 0, next_draft_ = 2;
    std::map<Id, Draft> drafts_{{1, Draft{}}};
    Id active_ = 1;
    Id focus_ = 0;
    Id next_task_ = 1;
    Id begin_ms_ = 0;
    // Lugar do trecho em gravação.
    Id slot_ = 0;
    bool voiced_ = false;
};
} // namespace enuncy
