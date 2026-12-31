#pragma once
#include "delivery.hpp"
#include "scheduler.hpp"
#include "resources.hpp"
#include "settings.hpp"
#include "host.hpp"
#include <algorithm>
#include <string_view>
#include <utility>

namespace enuncy {
enum class Action : unsigned { start, pause, confirm, cancel };
// Trechos na fila de transcrição antes de recusar outra retomada. Com o que está em gravação,
// limita o áudio dos rascunhos a quatro vezes dez minutos. O último ditado encerrado pode guardar outro tanto.
constexpr std::size_t piece_limit = 3;
// Segurar por menos que isto foi um toque, e não uma fala.
constexpr Id shortest_hold = 300;
// Intervalo máximo entre os dois toques rápidos, igual ao do Windows de fábrica.
constexpr Id double_tap = 500;

struct Keys {
    decltype(&RegisterHotKey) bind = RegisterHotKey;
    decltype(&UnregisterHotKey) release = UnregisterHotKey;
};

// O mesmo que status(), em partes, para a janela do editor.
struct Situation {
    // Há um ditado aberto, mesmo com os atalhos suspensos pelo Windows.
    bool active = false, conflict = false;
    bool opening = false, stopping = false, limited = false, silent = false;
    // A tecla de iniciar está presa, e soltar pausa.
    bool holding = false;
    // Por que a última revisão não veio.
    Failure waived = Failure::none;
    CaptureError capture = CaptureError::none;
    // O que falta no computador, com CaptureError::computer.
    Lack lack = Lack::none;
    Failure failure = Failure::none;
    // Fala retida sem texto, em milissegundos.
    Id retained_ms = 0;
    bool retained = false;
    // Início do trecho em gravação.
    Id begin_ms = 0;
    // O texto está indo para o destino, ou sendo copiado. act diz qual dos dois.
    bool delivering = false;
    Act act = Act::insert;
    // Por que a última entrega não aconteceu. Some quando o texto muda ou em outra tentativa.
    Barrier refused = Barrier::none;
    // O que foi recusado. Um desfazer pode também ficar sem confirmação.
    Act tried = Act::insert;
    bool unsure = false;
};

// Como terminou a última entrega, para o aviso que fica depois da janela.
struct Conclusion {
    Receipt receipt;
    // O ditado, e o número com que ele pode ser reaberto.
    Id serial = 0, closed = 0;
    std::string text;
    // O texto ainda pode ser tirado do destino.
    bool undoable = false;
    // A cópia foi escolha da pessoa, e não falta de opção.
    bool chosen = false;
    // A tecla de um envio.
    SendKey key = SendKey::enter;
};
// Passar disto é defeito. Os prazos de cada passo são do destino.
constexpr Id delivery_limit = 10000;

// Motivo de um comando sem efeito, para a janela explicar.
enum class Refusal { none, elsewhere, recording, crowded, waiting, unresolved, cancelled };
// Rascunhos abertos ao mesmo tempo. A lista inteira cabe na menor janela.
constexpr std::size_t draft_limit = 5;
// Fala mais curta que isto, sem texto nenhum, não substitui o último ditado guardado.
constexpr std::size_t kept_speech = sample_rate;

struct DraftView {
    Id id = 0, serial = 0, destination = 0;
    const Document* document = nullptr;
    bool current = false, waiting = false, failed = false;
};

class Shortcuts {
public:
    explicit Shortcuts(Keys keys = {}, Memory (*probe)() = available_memory,
                       SpeechSetup setup = {})
        : resources_(probe, std::move(setup)), scheduler_([this](Task task, const std::string& input,
                                              std::stop_token stop, unsigned timeout,
                                              const Audio& audio) {
            return resources_.run(task, input, stop, timeout, audio);
        }), keys_(keys) {}
    void suspend();
    void wake();
    void unload() { resources_.request(); resources_.spent(); warmed_ = false; }
    // Depois de cada fala, deixa a próxima pronta pelo tempo ocioso escolhido. Sem isto, o auxiliar sai e a próxima carrega de novo.
    void use_upkeep(bool enabled) { upkeep_ = enabled; }
    // Vale na hora, sem mexer no ditado aberto.
    void use_idle(int seconds, bool keep_reviewer) { settings_.idle_seconds = seconds; settings_.keep_reviewer = keep_reviewer; resources_.spent(); }
    bool maintain(Id now);
    // Deixa a fala pronta para o próximo ditado, sem abrir o microfone. Falso durante uma gravação ou sem motor aceito.
    bool load();
    // O mesmo ao abrir o programa, sem avisar se não couber. Espera a primeira fala, seja qual for o tempo ocioso.
    bool warm();
    bool loadable() const { return external_ && preload_ && resources_.capable() && !sleeping_ && !busy() && session_.current().phase != Phase::dictating; }
    // Confere se o computador serve para o motor. ended roda em outra thread.
    void inspect(std::function<void()> ended) { resources_.inspect(std::move(ended)); }
    std::optional<Lack> lack() const { return resources_.found(); }
    bool loaded() { return resources_.loaded(); }
    // Verdadeiro uma vez quando o que foi pedido não coube ou não abriu.
    bool take_load_failure() { return resources_.take_failed(); }
    // Troca os quadros fictícios por uma fonte real ou de teste.
    void use_source(SourceFactory factory, CaptureLimits limits = {}, SourceWarmth warm = {}) {
        capture_ = std::make_unique<Capture>(std::move(factory), limits, std::move(warm));
    }
    const Capture* capture() const { return capture_.get(); }
    // Fecha a fonte e conserva o rascunho.
    void interrupt(CaptureError error);
    // Retomada pedida enquanto o trecho anterior ainda drena. A fonte abre assim que ele fechar.
    bool resuming() const { return resume_.has_value(); }
    // Desiste dessa retomada e conserva o trecho que drena.
    void stay() { resume_.reset(); }
    // Algum trecho sem texto aguarda repetição ou descarte. Só fica em memória.
    bool retained() const { return find(Piece::State::failed) != nullptr; }
    // Descarta todos os trechos sem texto. Os que ainda transcrevem continuam.
    void discard();
    // O detector não encontrou voz em um trecho. O áudio fica até a próxima decisão.
    bool omitted() const { return find(Piece::State::silent) != nullptr; }
    // O detector errou ou pode ter errado. A pessoa decide se transcreve mesmo assim.
    bool recoverable() const;
    // Transcreve esses trechos inteiros sem consultar o detector.
    void recover();
    // preload cria o auxiliar de fala ao abrir a fonte, em paralelo à captura.
    void use_workers(bool review, bool preload = false) {
        external_ = true;
        review_ = review;
        preload_ = preload;
    }
    // Liga ou dispensa o revisor com o programa aberto. Dispensado, a revisão em curso para, o texto direto fica e o auxiliar sai.
    void use_review(bool enabled);
    // Um revisor trabalha agora em algum rascunho.
    bool reviewing() const {
        return std::any_of(session_.drafts().begin(), session_.drafts().end(), [](const auto& d) { return d.second.task && d.second.task->engine == Engine::review; });
    }
    // Se confirmar exige pausa. Vale na hora, sem mexer no ditado aberto.
    void require_pause(bool required) { settings_.require_pause = required; session_.require_pause(required); }
    // Prévia durante a fala, com o auxiliar preparado. Vale a partir do próximo trecho.
    void use_preview(bool enabled) { previews_ = enabled; }
    // Só para exibição. Vazia fora da gravação e nunca entra no rascunho.
    const Preview& preview() const { return preview_; }
    // Oferece as regras locais e diz se estão ligadas. Valem para as falas cujo texto ainda não chegou.
    void use_rules(bool enabled) { rules_ = enabled; session_.use_rules(enabled); }
    // Vazio se não forem oferecidas.
    std::optional<bool> rules() const { return rules_; }
    // O dicionário, também só para o texto que ainda não chegou.
    void use_words(Lexicon words) { words_ = std::move(words); session_.use_words(words_); }
    // Oferece os comandos de voz, ligados com estas frases ou desligados sem elas. Também só para o texto que ainda não chegou.
    void use_commands(std::optional<Phrases> phrases) {
        phrases_ = std::move(phrases);
        offered_ = true;
        session_.use_commands(phrases_);
    }
    // Vazio se não forem oferecidos.
    std::optional<bool> commands() const { return offered_ ? std::optional(phrases_.has_value()) : std::nullopt; }
    // Uma frase para ensinar na janela. A de parágrafo, se houver.
    std::wstring example() const { return phrases_ ? phrases_->example() : std::wstring(); }
    // Edições da janela. Falso se o rascunho não aceita mudança agora, como durante a gravação.
    bool editable() const;
    bool replace(Range range, std::wstring_view text, bool typed) { return editable() && session_.replace(range, text, typed); }
    bool undo() { return editable() && session_.undo(); }
    bool redo() { return editable() && session_.redo(); }
    // Volta ao que a pessoa falou em um destaque.
    bool restore(Id highlight) { return editable() && session_.restore(highlight); }
    // Confirmar passa a entregar neste destino. Sem isto, só simula. Chamar antes de enable.
    void use_target(Target& target) {
        delivery_ = std::make_unique<Delivery>(session_, target, delivery_limit);
        session_.deliver(act_, pledge_);
    }
    // O que a próxima confirmação faz, e se foi a pessoa que escolheu. Sem compromisso, um envio só insere.
    void deliver(Act act, bool chosen = false, Pledge pledge = {}) {
        act_ = act;
        chosen_ = chosen;
        pledge_ = std::move(pledge);
        if (delivery_) session_.deliver(act_, pledge_);
    }
    // O rascunho não muda enquanto isto for verdade.
    bool delivering() const { return session_.order().has_value(); }
    // A pessoa já confirmou, e o texto ainda não terminou de sair daqui.
    bool confirming() const { return confirm_ || delivering() || session_.current().phase == Phase::pending; }
    // Vale até o próximo ditado.
    const std::optional<Conclusion>& conclusion() const { return conclusion_; }
    // Quantas inserções saíram do destino a pedido, e quantas revisões chegaram ao rascunho à vista.
    Id undone() const { return undone_; }
    Id reviewed() const { return reviewed_; }
    // O destino recusou o texto deste ditado.
    std::function<void(Id serial, Barrier)> declined;
    // Tira o aviso da última recusa.
    void excuse() { signs().refused = Barrier::none; }
    // A pessoa viu que a gravação parou no limite.
    void noted() { signs().limited = false; }
    // O próximo ditado entra aqui. Vale também durante a gravação, sem mover o trecho em curso.
    bool select(Range range) { return active_ && session_.select_text(range); }
    std::optional<Range> dictating_at() const { return session_.dictating_at(); }
    // Vários rascunhos e reabertura do último ditado, só em memória. Sem isto, cada ditado substitui o anterior.
    // Chamar antes de enable.
    void use_drafts(bool enabled);
    bool drafting() const { return keep_; }
    // Os rascunhos com conteúdo e o atual, na ordem em que nasceram.
    std::vector<DraftView> drafts() const;
    // Início dos trechos de qualquer rascunho que ainda esperam texto.
    std::vector<Id> expected() const;
    bool pristine() const { return session_.pristine(); }
    // Cada troca muda a geração, para um comando atrasado não valer em outro rascunho.
    void add_draft(Id focus);
    void open_draft(Id draft);
    // Apaga o texto e o áudio, sem volta.
    void drop_draft(Id draft);
    // Um rascunho novo e vazio, para escrever ou falar depois. Não abre o microfone.
    bool open_blank(Id focus);
    // Mostra os rascunhos guardados, sem abrir o microfone.
    bool open_drafts();
    // Zero se não houver ditado encerrado guardado.
    Id closed() const { return keep_ && session_.closed() ? session_.closed()->number : 0; }
    Id closed_serial() const { return closed() ? session_.closed()->draft.serial : 0; }
    // O último ditado encerrado, como ficou. Nulo se não houver.
    const Draft* closed_draft() const { return closed() ? &session_.closed()->draft : nullptr; }
    bool closed_confirmed() const { return closed() && session_.closed()->confirmed; }
    // Junta aos rascunhos um que estava no disco, sem mostrar a janela nem o confirmar. Zero se não houver lugar.
    Id revive(std::wstring_view text) { return keep_ && drafts().size() < draft_limit ? session_.revive(text) : 0; }
    // Abre um texto do histórico como rascunho novo, sem destino e sem entregar nada.
    Refusal recall(std::wstring_view text);
    // Volta como estava, pausado, com o destino, o histórico e a fala sem texto.
    bool reopen();
    void forget_closed();
    // O que a pessoa corrigiu no último ditado confirmado, uma vez só.
    Lessons lessons() { return closed() ? session_.lessons() : Lessons{}; }
    // Reabre o ditado que acabou de ser inserido e tira o texto do destino. Se não der, nada muda lá, e o rascunho fica aberto com o motivo.
    bool withdraw(Id closed);
    // O último ditado inserido ainda pode ser desfeito.
    bool undoable() const { return conclusion_ && conclusion_->undoable && conclusion_->closed == closed(); }
    // Leva o rascunho aberto para esta janela. O campo é escolhido por quem guarda os destinos.
    bool move(Id focus);
    bool enabled() const { return enabled_; }
    Refusal take_refusal() { return std::exchange(refusal_, Refusal::none); }
    // Tecla que leva o foco ao editor, só com ditado aberto. Ocupada por outro programa, o ditado segue sem ela.
    void use_summon(bool enabled) { summon_ = enabled; }
    bool summoned(WPARAM id, LPARAM key) const;
    // Texto direto para leitura, só entre uma pausa e a próxima gravação, confirmação ou saída.
    std::string_view transcript() const {
        const auto phase = session_.current().phase;
        return !active_ || phase == Phase::dictating || phase == Phase::idle || phase == Phase::cancelled ?
            std::string_view{} : session_.current().original;
    }
    const Draft& draft() const { return session_.current(); }
    bool busy() const { return delivering() || scheduler_.busy() || (capture_ && capture_->engaged()); }
    // Recebe cada resultado antes da sessão, só para medir em bancada.
    void observe(std::function<void(const Scheduler::Completion&)> observer) { observer_ = std::move(observer); }
    void poll(Id focus);
    void enable(HWND window, const Settings& settings);
    void disable();
    std::optional<Action> mouse(unsigned button, bool ctrl, bool other) const { return other ? std::nullopt : mouse(button, ctrl ? MOD_CONTROL : 0u); }
    // Só um botão lateral escolhido, com exatamente os modificadores escolhidos.
    std::optional<Action> mouse(unsigned button, UINT mods) const;
    std::optional<Action> keyboard(WPARAM id, LPARAM key) const;
    void execute(Action action, Id focus, Id now);
    // O mesmo comando vindo de uma tecla, que segue o jeito de iniciar escolhido.
    void press(Action action, Id focus, Id now);
    // A tecla que começou a gravar, enquanto está presa. O microfone fecha ao soltar, em qualquer janela.
    const Chord* held() const { return held_ ? &held_->chord : nullptr; }
    void let_go(Id now);
    // Alguma das quatro já está registrada aqui, e não em outro programa.
    // Qual das quatro o Windows recusou por estar com outro programa. Só vale com conflict.
    int clash() const { return clash_; }
    bool owns(const Chord& chord) const { return std::ranges::find(registered_, chord) != registered_.end(); }
    const wchar_t* status() const;
    Situation situation() const;
    // Entrega uma vez o texto da última confirmação, para a janela se despedir dele.
    std::string take_confirmed() { return std::exchange(confirmed_, {}); }
    unsigned confirmations() const { return confirmations_; }
    unsigned generation() const { return generation_; }
    // Nome de um atalho para mostrar à pessoa.
    std::wstring key(Action action) const;

private:
    void renew() {
        const auto echoes = session_.echoes();
        session_ = Session(settings_.require_pause, review_, keep_);
        session_.echoes(echoes);
        session_.use_rules(rules_.value_or(false));
        session_.use_commands(phrases_);
        session_.use_words(words_);
        if (delivery_) session_.deliver(act_, pledge_);
    }
    // Trecho gravado cujo texto ainda não entrou no rascunho.
    struct Piece {
        enum class State { waiting, failed, silent };
        Task task;
        // Ausente no perfil sem fonte, que não tem o que repetir.
        Audio audio;
        State state = State::waiting;
        Failure failure = Failure::none;
    };
    // Avisos desde a última decisão. Um trecho posterior com sucesso não os apaga.
    struct Signs {
        Failure failure = Failure::none;
        bool silent = false;
        // Por que a última revisão não veio. Nunca é falha do ditado.
        Failure waived = Failure::none;
        bool limited = false;
        CaptureError capture = CaptureError::none;
        Lack lack = Lack::none;
        // A última entrega recusada, e a versão do texto dela.
        Barrier refused = Barrier::none;
        Act tried = Act::insert;
        bool unsure = false;
        Id version = 0;
    };
    // Cada rascunho tem os próprios avisos.
    Signs& signs() { return signs_[session_.draft()]; }
    Signs signs() const {
        const auto it = signs_.find(session_.draft());
        return it == signs_.end() ? Signs{} : it->second;
    }
    // Só no rascunho atual.
    const Piece* find(Piece::State state) const;
    bool here(const Piece& piece) const { return piece.task.draft == session_.draft(); }
    // Guarda como trecho sem texto o que já foi falado na gravação em curso.
    void salvage();
    void shelve();
    // Interrompe tudo e conserva os textos e os áudios.
    void halt();
    // Esquece áudio e avisos de rascunhos que não existem mais.
    void prune();
    void context(bool active);
    void release();
    void confirmed(SimulatedIntent intent);
    // O ditado saiu da tela, confirmado.
    void gone();
    // Leva a entrega adiante e trata o resultado, uma vez só.
    void deliver_on(Id now);
    void conclude();
    // Guarda o motivo no rascunho atual, para a janela explicar.
    void refuse(const Receipt& receipt);
    // O resultado da última entrega deixa de valer, e com ele o desfazer.
    void dismiss() { conclusion_.reset(); if (delivery_) delivery_->forget(); }
    void forget() { std::erase_if(pieces_, [&](const Piece& p) { return here(p); }); signs_.erase(session_.draft()); }
    void aim(Id focus);
    // Por que não cabe mais um trecho.
    Refusal full() const;
    // Uma retomada adiada conserva os avisos que surgiram durante a espera.
    void resume(Id now, bool seen = true);
    // Repete os trechos escolhidos, na ordem da fala.
    template<class Choice> void repeat(bool whole, Choice choice);
    void settle(const Scheduler::Completion& done);
    // Encerra o auxiliar preparado, exceto se ele já pertence a um trecho na fila.
    void drop_prepared();
    void prepare();
    void reset_capture();
    void open_source();
    void listen();
    // Fim da fala. A drenagem e a transcrição integral não esperam uma prévia.
    void hush();
    // Entrega a tarefa recém-criada, com o áudio do trecho.
    std::optional<SimulatedIntent> advance(Audio audio = {});
    Audio current_audio() const;
    Resources resources_;
    Scheduler scheduler_;
    bool sleeping_ = false;
    bool external_ = false, review_ = false, preload_ = false, previews_ = false, upkeep_ = false;
    // O que warm preparou ainda não foi usado.
    bool warmed_ = false;
    Preview preview_;
    std::map<Id, Signs> signs_;
    std::function<void(const Scheduler::Completion&)> observer_;
    std::unique_ptr<Capture> capture_;
    // Instante da pausa pedida, aplicada à sessão após a drenagem.
    std::optional<Id> stopping_;
    bool confirm_ = false;
    // Instante da retomada pedida durante a drenagem.
    std::optional<Id> resume_;
    // O auxiliar deste trecho espera a fala anterior terminar. Só um motor por vez.
    bool prepare_ = false;
    // Na ordem da fala. A cópia do áudio dura até o bruto entrar no rascunho.
    std::vector<Piece> pieces_;
    // O áudio sem texto do último ditado encerrado.
    std::vector<Piece> shelf_;
    Signs shelf_signs_;
    Id begin_ = 0;
    bool keep_ = false;
    std::optional<bool> rules_;
    std::optional<Phrases> phrases_;
    Lexicon words_;
    bool offered_ = false;
    Refusal refusal_ = Refusal::none;
    Keys keys_;
    HWND window_{};
    Settings settings_;
    Session session_{false};
    std::unique_ptr<Delivery> delivery_;
    Act act_ = Act::insert;
    Pledge pledge_;
    std::optional<Order> ordered_;
    bool chosen_ = false, ordered_chosen_ = false;
    std::optional<Conclusion> conclusion_;
    Id undone_ = 0, reviewed_ = 0;
    std::array<Chord, 4> registered_{};
    // fresh diz que o ditado nasceu desta vez que a tecla foi presa. toggled, que foi a de pausar, e um toque nela só retoma.
    struct Hold { Chord chord; Id since; bool fresh; bool toggled = false; };
    std::optional<Hold> held_;
    // O primeiro de dois toques.
    std::optional<Id> tapped_;
    int clash_ = -1;
    unsigned generation_ = 0, confirmations_ = 0;
    std::string confirmed_;
    bool enabled_ = false, active_ = false, conflict_ = false;
    bool summon_ = false, summoning_ = false;
};

// Cada botão conserva a decisão do primeiro down até o up, mesmo após mudar de contexto.
class Buttons {
public:
    template<class Queue>
    bool event(unsigned button, bool down, Queue queue) {
        auto& state = states_[button - 1];
        if (!down) {
            const bool consumed = state == State::consumed;
            state = State::up;
            return consumed;
        }
        if (state == State::up) state = queue() ? State::consumed : State::passed;
        return state == State::consumed;
    }
private:
    enum class State { up, passed, consumed };
    State states_[2]{};
};
} // namespace enuncy
