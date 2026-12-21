#include "core.hpp"
#include "host.hpp"
#include "settings.hpp"

#include <string_view>

int WINAPI wWinMain(HINSTANCE, HINSTANCE, PWSTR, int) {
    int argc = 0;
    auto argv = CommandLineToArgvW(GetCommandLineW(), &argc);
    if (!argv) return 1;
    const bool test = argc == 2 && std::wstring_view{argv[1]} == L"--self-test";
    LocalFree(argv);
    if (argc == 1) {
        enuncy::Preferences preferences(enuncy::user_profile());
        return enuncy::run_host({}, &preferences);
    }
    if (!test) {
        return 2;
    }

    enuncy::Core core;
    core.start();
    const bool started = core.running();
    core.stop();
    return started && !core.running() ? 0 : 1;
}
