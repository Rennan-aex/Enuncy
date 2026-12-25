#pragma once
#include "session.hpp"

namespace enuncy {
// O caminho até o destino, nesta ordem. Um passo nunca se repete no mesmo pedido, então o passo identifica a resposta.
// recheck é a validação feita de novo antes de enviar. undo é o único passo de um pedido de desfazer.
enum class Step { check, write, verify, recheck, send, undo };

struct Reply {
    Id order = 0;
    Step step = Step::check;
    // Em check e recheck, none diz que o destino está pronto. Nos demais, que o passo terminou sem erro conhecido.
    Barrier barrier = Barrier::none;
    // Só em verify. O que está no destino, no lugar em que o texto foi escrito e com \n nas quebras de linha.
    std::string found{};
    // Só em write, undo e send. A falha veio antes de qualquer tentativa, então nada foi escrito, apagado nem enviado.
    bool intact = false;
};

// Quem alcança o outro programa. ask não espera: a resposta volta por Delivery::answer, na thread da sessão.
class Target {
public:
    virtual ~Target() = default;
    virtual void ask(Step step, Order order) = 0;
    // O pedido terminou, com ou sem resposta. Nada dele pode ser escrito daqui em diante.
    virtual void end(Id) {}
    // Uma resposta pronta, para quem não responde dentro da chamada.
    virtual std::optional<Reply> take() { return {}; }
    // O texto deste ditado, já conferido, ainda pode ser procurado e tirado de lá.
    virtual bool undoable(Id) const { return false; }
    // Esquece onde o último texto ficou.
    virtual void forget() {}
};

// Conduz um pedido da sessão por vez, do começo ao fim. Nada é tentado de novo.
// Não usa teclado, foco, área de transferência nem automação. Isso pertence ao destino.
class Delivery {
public:
    // limit_ms é o prazo de cada passo.
    Delivery(Session& session, Target& target, Id limit_ms) : session_(session), target_(target), limit_ms_(limit_ms) {}
    // Recolhe as respostas prontas, encerra um passo vencido e começa o pedido que estiver na sessão.
    void poll(Id now_ms);
    // Falso se a resposta for repetida, atrasada ou de outro pedido.
    bool answer(const Reply& reply, Id now_ms);
    // Esc. Antes de escrever, desiste e mantém o rascunho. Depois, só impede o envio.
    // Falso se não havia mais o que impedir.
    bool cancel(Id now_ms);
    // Ao suspender o computador ou sair, antes de Session::halt. Nada continua sozinho na volta.
    void suspend(Id now_ms);
    std::optional<Step> step() const { return order_ ? std::optional(step_) : std::nullopt; }
    // Como terminou o último pedido, inclusive uma recusa.
    const std::optional<Receipt>& last() const { return last_; }
    // Vale uma vez, e nunca depois de um envio.
    bool undoable(Id serial) const { return last_ && last_->outcome == Outcome::inserted && last_->sent == Sent::no && last_->act == Act::insert && target_.undoable(serial); }
    void forget() { target_.forget(); }

private:
    // Assume o pedido da sessão, se houver.
    bool take();
    void ask(Step step, Id now_ms);
    void expire(Id now_ms);
    // O texto já foi conferido. Diz se a tecla de envio saiu.
    void arrive(Sent sent, Barrier barrier = Barrier::none);
    void finish(Outcome outcome, Sent sent, Barrier barrier);

    Session& session_;
    Target& target_;
    Id limit_ms_;
    std::optional<Order> order_;
    std::optional<Receipt> last_;
    Step step_ = Step::check;
    Id since_ = 0;
    bool hushed_ = false;
};
} // namespace enuncy
