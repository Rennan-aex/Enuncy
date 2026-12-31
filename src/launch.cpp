#include "launch.hpp"
#include "local.hpp"

namespace enuncy {
Request read_request(std::span<const std::wstring> arguments) {
    using Kind = Request::Kind;
    if (arguments.empty()) return {Kind::local};
    const auto& first = arguments[0];
    if (arguments.size() == 1) return {first == L"--self-test" ? Kind::self_test : first == L"--shortcut-test" ? Kind::shortcuts :
        first == L"--capture-test" ? Kind::capture : first == L"--erase-data" ? Kind::erase : first == L"--erase-own-data" ? Kind::erase_own : Kind::refused};
    // O revisor é outro pedido, com a pasta dele.
    const bool review = arguments.size() == 4 && arguments[2] == L"--review";
    if (first != L"--local" || (arguments.size() != 2 && !review)) return {};
    Request request{Kind::local, arguments[1], review ? arguments[3] : std::wstring{}};
    if (!request.engine.is_absolute() || (review && !request.reviewer.is_absolute())) return {};
    return request;
}

Shell make_shell(const Request& request, const Profile& profile, const Settings& settings, const Machine& machine) {
    Shell shell;
    const bool local = request.kind == Request::Kind::local;
    shell.mode = local ? Mode::local : Mode::test;
    // Só estes dois modos ligam a fonte real. O microfone só abre com o atalho.
    if (local || request.kind == Request::Kind::capture) {
        shell.source = machine.source(local ? settings.microphone : std::string{});
        shell.warm = machine.warm;
        if (local) {
            shell.sources = machine.source;
            shell.microphones = machine.microphones;
        }
    }
    if (!local) return shell;
    shell.sound = machine.sound;
    shell.burden = machine.burden;
    // Sem uma pasta escolhida, vale a que está ao lado do programa, se houver.
    const auto beside = [&](const wchar_t* name) {
        std::error_code error;
        const auto folder = machine.motors / name;
        return EnginePlace{!machine.motors.empty() && std::filesystem::is_directory(folder, error) ? folder : std::filesystem::path{}, machine.guarded};
    };
    if (request.engine.empty()) {
        shell.engine = engine_check(settings.engine.path, settings.engine.seal, beside(L"fala"));
        shell.speech = local_setup(shell.engine, machine.speech);
    } else shell.speech = local_setup(request.engine, machine.speech);
    shell.speech.computer = machine.computer;
    // O revisor fica sempre preparado, e quem decide se ele trabalha é o modo de revisão, a cada fala.
    if (request.reviewer.empty()) {
        shell.reviewer = reviewer_check(settings.reviewer.path, settings.reviewer.seal, beside(L"revisor"));
        add_reviewer(shell.speech, shell.reviewer, machine.review);
    } else {
        add_reviewer(shell.speech, request.reviewer, machine.review);
        shell.insist = true;
    }
    shell.look = local_file(profile, Store::look);
    shell.profiles = local_file(profile, Store::profiles);
    shell.phrases = local_file(profile, Store::phrases);
    shell.words = local_file(profile, Store::dictionary);
    shell.directory = profile.directory;
    shell.engine_given = request.engine;
    shell.reviewer_given = request.reviewer;
    return shell;
}
} // namespace enuncy
