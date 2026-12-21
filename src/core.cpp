#include "core.hpp"

namespace enuncy {
void Core::start() noexcept {
    running_ = true;
}

void Core::stop() noexcept {
    running_ = false;
}
} // namespace enuncy
