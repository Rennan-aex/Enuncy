#include "core.hpp"
#include "host.hpp"
#include "settings.hpp"
#include "wasapi.hpp"

#include <string_view>

int WINAPI wWinMain(HINSTANCE, HINSTANCE, PWSTR, int) {
    int argc = 0;
    auto argv = CommandLineToArgvW(GetCommandLineW(), &argc);
    if (!argv) return 1;
    const bool test = argc == 2 && std::wstring_view{argv[1]} == L"--self-test";
    const bool shortcuts = argc == 2 && std::wstring_view{argv[1]} == L"--shortcut-test";
    // Único caminho que liga a fonte real. O microfone só abre com o atalho.
    const bool capture = argc == 2 && std::wstring_view{argv[1]} == L"--capture-test";
    LocalFree(argv);
    if (shortcuts || capture) {
        enuncy::Shell shell;
        shell.test_profile = true;
        if (capture) shell.source = enuncy::wasapi_source;
        return enuncy::run_host(shell);
    }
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
