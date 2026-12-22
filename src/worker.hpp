#pragma once
#include "session.hpp"
#include <stop_token>

namespace enuncy {
enum class Failure { none, launch, protocol, disconnected, timeout, cancelled, engine, shutdown };
struct Response {
    Failure failure;
    std::string text{};
};

// Executar fora da thread de mensagens. A cópia recebida pertence ao host.
Response run_worker(Task task, const std::string& input, std::stop_token stop = {},
                    unsigned timeout_ms = 5000);
} // namespace enuncy
