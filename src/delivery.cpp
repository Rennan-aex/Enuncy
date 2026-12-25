#include "delivery.hpp"

namespace enuncy {
// O destino pode responder dentro da própria chamada, então ela é sempre a última ação de um passo.
void Delivery::ask(Step step, Id now_ms) {
    step_ = step;
    since_ = now_ms;
    target_.ask(step, *order_);
}

void Delivery::finish(Outcome outcome, Sent sent, Barrier barrier) {
    last_ = Receipt{order_->number, order_->act, outcome, sent, barrier};
    const auto number = order_->number;
    order_.reset();
    session_.settle(*last_);
    target_.end(number);
}

void Delivery::arrive(Sent sent, Barrier barrier) {
    finish(order_->act == Act::copy ? Outcome::copied : Outcome::inserted, sent, barrier);
}

void Delivery::expire(Id now_ms) {
    if (!order_ || now_ms < since_ || now_ms - since_ < limit_ms_) return;
    switch (step_) {
    case Step::check: return finish(Outcome::refused, Sent::no, Barrier::unresponsive);
    case Step::write:
    case Step::verify:
    case Step::undo: return finish(Outcome::uncertain, Sent::no, Barrier::unresponsive);
    case Step::recheck: return arrive(Sent::no, Barrier::unresponsive);
    case Step::send: return arrive(Sent::unsure, Barrier::unresponsive);
    }
}

bool Delivery::take() {
    order_ = session_.order();
    step_ = order_ && order_->act == Act::undo ? Step::undo : Step::check;
    hushed_ = false;
    return order_.has_value();
}

void Delivery::poll(Id now_ms) {
    const auto collect = [&] { while (auto reply = target_.take()) answer(*reply, now_ms); };
    collect();
    expire(now_ms);
    if (order_ || !take()) return;
    ask(step_, now_ms);
    collect();
}

bool Delivery::answer(const Reply& reply, Id now_ms) {
    // Uma resposta fora do prazo não vale, mesmo que ninguém tenha notado o prazo ainda.
    expire(now_ms);
    if (!order_ || reply.order != order_->number || reply.step != step_) return false;
    const bool ready = reply.barrier == Barrier::none;
    switch (step_) {
    case Step::check:
        if (ready) ask(Step::write, now_ms);
        else finish(Outcome::refused, Sent::no, reply.barrier);
        break;
    case Step::write:
        if (ready) ask(Step::verify, now_ms);
        else finish(reply.intact ? Outcome::refused : Outcome::uncertain, Sent::no, reply.barrier);
        break;
    case Step::verify:
        if (!ready || reply.found != order_->text) finish(Outcome::uncertain, Sent::no, reply.barrier);
        else if (order_->act != Act::send) arrive(Sent::no);
        else if (hushed_) arrive(Sent::no, Barrier::cancelled);
        else if (order_->pledge.hold != Barrier::none) arrive(Sent::no, order_->pledge.hold);
        else ask(Step::recheck, now_ms);
        break;
    case Step::recheck:
        if (ready) ask(Step::send, now_ms);
        else arrive(Sent::no, reply.barrier);
        break;
    case Step::send:
        arrive(ready ? Sent::yes : reply.intact ? Sent::no : Sent::unsure, reply.barrier);
        break;
    case Step::undo:
        finish(ready ? Outcome::undone : reply.intact ? Outcome::refused : Outcome::uncertain, Sent::no, reply.barrier);
        break;
    }
    return true;
}

bool Delivery::cancel(Id now_ms) {
    expire(now_ms);
    // Um pedido que ainda não começou também não pode sair.
    if ((!order_ && !take()) || step_ == Step::send) return false;
    if (step_ == Step::check) finish(Outcome::refused, Sent::no, Barrier::cancelled);
    else if (step_ == Step::recheck) arrive(Sent::no, Barrier::cancelled);
    else if (order_->act != Act::send || hushed_) return false;
    else hushed_ = true;
    return true;
}

void Delivery::suspend(Id now_ms) {
    expire(now_ms);
    const bool waiting = !order_;
    if (waiting && !take()) return;
    // Um pedido que ainda não começou não tocou em nada.
    if (step_ == Step::check || waiting) finish(Outcome::refused, Sent::no, Barrier::suspended);
    else finish(Outcome::uncertain, step_ == Step::send ? Sent::unsure : Sent::no, Barrier::suspended);
}
} // namespace enuncy
