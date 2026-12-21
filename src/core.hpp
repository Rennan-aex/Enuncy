#pragma once

namespace enuncy {
class Core {
public:
    void start() noexcept;
    void stop() noexcept;
    [[nodiscard]] bool running() const noexcept { return running_; }

private:
    bool running_ = false;
};
} // namespace enuncy
