// O conjunto verdadeiro do modo local, conferido só por nomes e tamanhos. Nenhum motor é aberto.
#include "local.hpp"
#include "whisper_engine.hpp"

#include <windows.h>
#include <cstdio>

using namespace enuncy;
#define CHECK(expr) do { if (!(expr)) { \
    std::fprintf(stderr, "falha na linha %d: %s\n", __LINE__, #expr); return __LINE__; } } while (false)

int main() {
    // O ambiente da bancada não muda o pedido do host.
    SetEnvironmentVariableW(L"ENUNCY_MODEL", L"large");
    SetEnvironmentVariableW(L"ENUNCY_VAD", L"whole");
    SetEnvironmentVariableW(L"ENUNCY_ENGINE_DIR", L"C:\\outra pasta");
    const std::filesystem::path folder = L"C:\\pasta de ação";
    const auto setup = local_setup(folder);
    CHECK(setup.helper.executable == L"enuncy_whisper.exe" && setup.model == L"Turbo");
    CHECK((setup.helper.arguments == std::vector<std::wstring>{L"--engine", folder.wstring(), L"turbo"}));
    CHECK(setup.profile.speech.ram == turbo_profile.speech.ram && setup.profile.speech.vram == turbo_profile.speech.vram);
    CHECK(setup.profile.preview.ram == turbo_profile.preview.ram && !setup.profile.review.ram);
    CHECK(setup.present && !setup.present());

    const auto turbo = whisper_setup(folder, L"turbo");
    CHECK(turbo.folder == folder && turbo.cut && turbo.device == Device::gpu);
    CHECK(turbo.files.model.name == std::wstring_view(L"ggml-large-v3-turbo.bin"));
    CHECK(whisper_setup(folder, L"outro").folder.empty());
    // A bancada continua lendo o ambiente.
    const auto bench = whisper_setup();
    CHECK(bench.folder == L"C:\\outra pasta" && !bench.cut);
    CHECK(bench.files.model.name == std::wstring_view(L"ggml-large-v3-q8_0.bin"));

    // Os auxiliares fictícios seguem como padrão.
    const SpeechSetup standard;
    CHECK(standard.helper.executable == L"enuncy_speech.exe" && standard.helper.arguments.empty());
    CHECK(standard.model.empty() && !standard.present && standard.profile.speech.vram == Id{0});
    return 0;
}
