#include "core.hpp"

int main() {
    enuncy::Core core;
    if (core.running()) {
        return 1;
    }
    for (int cycle = 0; cycle < 2; ++cycle) {
        core.start();
        if (!core.running()) {
            return 2;
        }
        core.stop();
        if (core.running()) {
            return 3;
        }
    }
    return 0;
}
