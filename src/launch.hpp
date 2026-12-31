#pragma once
#include "engine_check.hpp"
#include "host.hpp"
#include "settings.hpp"

#include <span>
#include <string>

namespace enuncy {
// O que a linha de comando pede. Sem argumento, é o modo local com as pastas guardadas.
struct Request {
    // erase apaga os dados da conta, a pedido do desinstalador, e erase_own é o mesmo já na conta da pessoa.
    enum class Kind { refused, self_test, shortcuts, capture, local, erase, erase_own } kind = Kind::refused;
    // Pedidas por argumento. Vencem as guardadas só nesta execução e nunca vão para o arquivo.
    std::filesystem::path engine{}, reviewer{};
};
Request read_request(std::span<const std::wstring> arguments);

// As peças de verdade. Os testes trocam todas.
struct Machine {
    // Recebe o identificador guardado do microfone. Vazio segue o padrão do Windows.
    std::function<SourceFactory(const std::string& microphone)> source;
    SourceWarmth warm;
    MicrophoneList microphones;
    const wchar_t* speech = L"enuncy_whisper.exe";
    const wchar_t* review = L"enuncy_llama.exe";
    // Só o programa de verdade traz os dois. Um teste que não os troca não toca nada nem pergunta à placa.
    SoundOutput sound = {};
    std::function<Burden()> burden = {};
    // O que este computador tem. Vazia, só o motor diz se serve.
    std::function<Computer()> computer = {};
    // A pasta motores que veio com a instalação, com fala e revisor. Pode não existir.
    std::filesystem::path motors = {};
    decltype(EnginePlace::guarded) guarded = guarded_folder;
};
// Só para shortcuts, capture e local. Nada aqui abre o microfone ou um motor.
Shell make_shell(const Request& request, const Profile& profile, const Settings& settings, const Machine& machine);
} // namespace enuncy
