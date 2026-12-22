#pragma once
#include "session.hpp"
#include <stop_token>
#include <memory>

namespace enuncy {
enum class Failure { none, launch, protocol, disconnected, timeout, cancelled, engine, shutdown, resources };
struct Response {
    Failure failure;
    std::string text{};
};

// A fila de revisão tem acesso exclusivo até devolver o resultado ao host.
class Reviewer {
    struct State;
    std::shared_ptr<State> state_;
public:
    Reviewer() = default;
    Reviewer(Reviewer&&) = default;
    unsigned long pid() const;
    Response run(Task task, const std::string& input, std::stop_token stop, unsigned timeout_ms);
    bool release();
};

// Executar fora da thread de mensagens. A cópia recebida pertence ao host.
Response run_worker(Task task, const std::string& input, std::stop_token stop = {},
                    unsigned timeout_ms = 5000);
} // namespace enuncy
