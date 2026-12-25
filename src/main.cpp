#include "core.hpp"
#include "host.hpp"
#include "local.hpp"
#include "settings.hpp"
#include "wasapi.hpp"

#include <string_view>
#include <werapi.h>

int WINAPI wWinMain(HINSTANCE, HINSTANCE, PWSTR, int) {
    int argc = 0;
    auto argv = CommandLineToArgvW(GetCommandLineW(), &argc);
    if (!argv) return 1;
    const bool test = argc == 2 && std::wstring_view{argv[1]} == L"--self-test";
    const bool shortcuts = argc == 2 && std::wstring_view{argv[1]} == L"--shortcut-test";
    // Só estes dois modos ligam a fonte real. O microfone só abre com o atalho.
    const bool capture = argc == 2 && std::wstring_view{argv[1]} == L"--capture-test";
    // Único caminho que une o microfone ao motor real. Exige a pasta do motor a cada execução.
    // O revisor real é outro pedido explícito, com a pasta dele.
    const bool review = argc == 5 && std::wstring_view{argv[3]} == L"--review";
    const bool local = (argc == 3 || review) && std::wstring_view{argv[1]} == L"--local";
    const std::filesystem::path folder = local ? argv[2] : L"", reviewer = local && review ? argv[4] : L"";
    LocalFree(argv);
    if (local) {
        if (!folder.is_absolute() || (review && !reviewer.is_absolute())) return 2;
        // Uma falha não pode levar áudio ou texto da memória para um relatório do Windows.
        SetErrorMode(SEM_FAILCRITICALERRORS | SEM_NOGPFAULTERRORBOX | SEM_NOOPENFILEERRORBOX);
        if (FAILED(WerSetFlags(WER_FAULT_REPORTING_FLAG_NOHEAP))) return 1;
        enuncy::Shell shell;
        shell.test_profile = true;
        shell.source = enuncy::wasapi_source;
        shell.warm = enuncy::wasapi_warm;
        shell.speech = enuncy::local_setup(folder);
        if (review) enuncy::add_reviewer(shell.speech, reviewer);
        shell.look = enuncy::user_profile().directory / L"editor.json";
        shell.profiles = enuncy::user_profile().directory / L"profiles.json";
        shell.phrases = enuncy::user_profile().directory / L"commands.json";
        return enuncy::run_host(shell);
    }
    if (shortcuts || capture) {
        enuncy::Shell shell;
        shell.test_profile = true;
        if (capture) {
            shell.source = enuncy::wasapi_source;
            shell.warm = enuncy::wasapi_warm;
        }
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
