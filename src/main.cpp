#include "core.hpp"

#include <string_view>

int wmain(int argc, wchar_t* argv[]) {
    if (argc != 2 || std::wstring_view{argv[1]} != L"--self-test") {
        return 2;
    }

    enuncy::Core core;
    core.start();
    const bool started = core.running();
    core.stop();
    return started && !core.running() ? 0 : 1;
}
