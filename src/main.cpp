#include "core.hpp"
#include "launch.hpp"
#include "removal.hpp"
#include "transfer.hpp"
#include "wasapi.hpp"

#include <vector>
#include <werapi.h>

int WINAPI wWinMain(HINSTANCE, HINSTANCE, PWSTR, int) {
    using namespace enuncy;
    int argc = 0;
    auto argv = CommandLineToArgvW(GetCommandLineW(), &argc);
    if (!argv) return 1;
    const std::vector<std::wstring> arguments(argv + (argc ? 1 : 0), argv + argc);
    LocalFree(argv);
    const auto request = read_request(arguments);
    if (request.kind == Request::Kind::refused) return 2;
    if (request.kind == Request::Kind::self_test) {
        Core core;
        core.start();
        const bool started = core.running();
        core.stop();
        return started && !core.running() ? 0 : 1;
    }
    if (request.kind == Request::Kind::erase || request.kind == Request::Kind::erase_own)
        return static_cast<int>(request.kind == Request::Kind::erase && elevated() ? as_person(L"--erase-own-data") : erase_own_data(user_profile().directory, Shell{}.instance));
    // O microfone só abre com o atalho, o botão ou o menu, em qualquer modo.
    Machine machine{[](const std::string& microphone) -> SourceFactory {
        return [id = std::wstring(microphone.begin(), microphone.end())] { return wasapi_source(id); };
    }, wasapi_warm, wasapi_microphones};
    machine.sound = windows_sound;
    machine.burden = current_burden;
    machine.computer = this_computer;
    wchar_t self[32768]{};
    if (const auto size = GetModuleFileNameW(nullptr, self, 32768); size && size < 32768) machine.motors = std::filesystem::path(self).parent_path() / L"motores";
    if (request.kind != Request::Kind::local) return run_host(make_shell(request, {}, {}, machine));
    // Uma falha não pode levar áudio ou texto da memória para um relatório do Windows.
    SetErrorMode(SEM_FAILCRITICALERRORS | SEM_NOGPFAULTERRORBOX | SEM_NOOPENFILEERRORBOX);
    if (FAILED(WerSetFlags(WER_FAULT_REPORTING_FLAG_NOHEAP))) return 1;
    const auto profile = user_profile();
    // Uma importação que caiu no meio volta ao que era antes de qualquer arquivo ser lido.
    recover_import(profile.directory);
    Preferences preferences(profile);
    auto shell = make_shell(request, profile, preferences.current(), machine);
    // Com argumentos, é uma bancada.
    shell.greet = arguments.empty() && preferences.fresh();
    if (arguments.empty()) preferences.keep_startup();
    return run_host(std::move(shell), &preferences);
}
