#include "fake_source.hpp"
#include "loader.hpp"
#include "shortcuts.hpp"
#include "wasapi.hpp"

#include <audioclient.h>
#include <ks.h>
#include <ksmedia.h>
#include <mmdeviceapi.h>
#include <wrl/client.h>

#include <cstdio>
#include <string_view>

using namespace enuncy;
namespace {
UINT keys[5]{};
UINT conflict{};
BOOL WINAPI bind_key(HWND, int id, UINT, UINT vk) {
    if (vk == conflict) return FALSE;
    keys[id] = vk;
    return TRUE;
}
BOOL WINAPI release_key(HWND, int id) {
    keys[id] = 0;
    return TRUE;
}

template<class Check>
bool until(Check check) {
    const auto limit = std::chrono::steady_clock::now() + std::chrono::seconds(5);
    while (!check()) {
        if (std::chrono::steady_clock::now() > limit) return false;
        Sleep(1);
    }
    return true;
}

#define CHECK(expr) do { if (!(expr)) { \
    std::fprintf(stderr, "falha na linha %d: %s\n", __LINE__, #expr); return __LINE__; } } while (false)

// Percorre os atalhos sem janela, com auxiliares fictícios embutidos.
struct Rig {
    FakeDevice device;
    Shortcuts input{{bind_key, release_key}, [] { return Memory{4096, 2048}; }};
    Settings settings;
    Id focus = 42, now = 100;

    explicit Rig(CaptureLimits limits = {}) {
        input.use_source(device.factory(), limits);
        input.enable(nullptr, settings);
    }
    void press(Action action) { input.execute(action, focus, now += 10); }
    bool status(std::wstring_view text) { return input.status() == text; }
    bool settle(std::wstring_view text) {
        return until([&] { input.poll(focus); return status(text) && !input.busy(); });
    }
    // Espera também a fonte entregar tudo, para não sobrar áudio para o próximo trecho.
    bool heard(std::uint64_t samples) {
        return until([&] {
            input.poll(focus);
            return input.capture()->view().samples >= samples && device.drained();
        });
    }
    // Inicia ou retoma e recebe 100 ms.
    bool speak(Action action) {
        press(action);
        device.feed(10);
        return heard(1280) && status(L"Gravando");
    }
    // Repouso real: nenhum acesso ao dispositivo em 50 ms de consultas.
    bool quiet() {
        const int attempts = device.attempts, reads = device.reads;
        for (int i = 0; i < 10; ++i) {
            input.poll(focus);
            Sleep(5);
        }
        return attempts == device.attempts && reads == device.reads && device.closed()
            && !device.violations;
    }
};

int flow() {
    Rig rig;
    auto& device = rig.device;
    CHECK(rig.status(L"Repouso") && rig.quiet() && !device.attempts);
    rig.press(Action::start);
    CHECK(rig.input.busy());
    device.feed(10);
    CHECK(rig.heard(1280) && rig.status(L"Gravando") && keys[4] == VK_ESCAPE);
    const auto view = rig.input.capture()->view();
    CHECK(view.peak > 15000 && view.peak < 18000 && view.latency && view.latency->count() >= 0);
    rig.press(Action::pause);
    CHECK(rig.status(L"Finalizando captura"));
    CHECK(rig.settle(L"Pausa") && device.opens == 1 && device.closes == 1);
    // A drenagem entrega os 100 ms completos.
    CHECK(rig.input.capture()->view().samples == 1600 && !rig.input.capture()->view().peak);
    CHECK(rig.quiet());
    CHECK(rig.speak(Action::pause) && device.opens == 2);
    rig.press(Action::confirm);
    CHECK(rig.settle(L"Repouso") && rig.input.confirmations() == 1);
    CHECK(device.closes == 2 && rig.quiet() && !keys[4]);
    return 0;
}

int confirm() {
    Rig rig;
    auto& device = rig.device;
    // Repetir durante a drenagem gera uma única intenção.
    CHECK(rig.speak(Action::start));
    for (int i = 0; i < 10; ++i) rig.press(Action::confirm);
    CHECK(rig.settle(L"Repouso") && rig.input.confirmations() == 1);

    // Sem áudio no trecho, o texto anterior não é confirmado.
    CHECK(rig.speak(Action::start));
    rig.press(Action::pause);
    CHECK(rig.settle(L"Pausa"));
    rig.press(Action::pause);
    CHECK(until([&] { rig.input.poll(rig.focus); return rig.status(L"Gravando"); }));
    rig.press(Action::confirm);
    CHECK(rig.settle(L"Pausa") && rig.input.confirmations() == 1);

    // Perder o foco durante a drenagem revoga a confirmação.
    CHECK(rig.speak(Action::pause));
    rig.press(Action::confirm);
    rig.focus = 43;
    CHECK(rig.settle(L"Pausa") && rig.input.confirmations() == 1);
    rig.focus = 42;
    rig.press(Action::cancel);

    // Com pausa obrigatória, Mouse 5 não interrompe a gravação.
    rig.settings.require_pause = true;
    rig.input.enable(nullptr, rig.settings);
    CHECK(rig.speak(Action::start));
    rig.press(Action::confirm);
    rig.input.poll(rig.focus);
    CHECK(rig.status(L"Gravando") && !device.closed());
    rig.press(Action::pause);
    rig.press(Action::confirm);
    CHECK(rig.settle(L"Repouso") && rig.input.confirmations() == 2);
    CHECK(rig.quiet());
    return 0;
}

int cancel() {
    Rig rig;
    auto& device = rig.device;
    CHECK(rig.speak(Action::start));
    rig.press(Action::cancel);
    CHECK(rig.settle(L"Repouso") && device.closes == 1 && rig.quiet());

    // Esc durante uma abertura lenta não bloqueia nem chega a ler.
    device.hold_open = true;
    const int reads = device.reads;
    rig.press(Action::start);
    CHECK(until([&] { return device.attempts == 2; }) && rig.status(L"Abrindo microfone"));
    const auto before = GetTickCount64();
    rig.press(Action::cancel);
    rig.input.poll(rig.focus);
    CHECK(GetTickCount64() - before < 500 && rig.status(L"Fechando microfone") && rig.input.busy());
    // Outro início espera a fonte anterior fechar.
    rig.press(Action::start);
    Sleep(30);
    CHECK(device.attempts == 2 && rig.status(L"Abrindo microfone"));
    device.hold_open = false;
    device.feed(10);
    CHECK(rig.heard(1280) && device.opens == 3 && device.closes == 2 && device.reads > reads);
    rig.press(Action::cancel);
    CHECK(rig.settle(L"Repouso") && device.closes == 3 && rig.quiet());

    // Cancelar antes da vez impede a abertura.
    device.hold_open = true;
    rig.press(Action::start);
    CHECK(until([&] { return device.attempts == 4; }));
    rig.press(Action::cancel);
    rig.press(Action::start);
    rig.press(Action::cancel);
    const int last = device.reads;
    device.hold_open = false;
    CHECK(rig.settle(L"Repouso") && rig.quiet());
    CHECK(device.attempts == 4 && device.opens == 4 && device.reads == last);
    CHECK(!rig.input.confirmations());

    // Sem Esc registrado, o microfone não abre.
    conflict = VK_ESCAPE;
    rig.press(Action::start);
    CHECK(rig.status(L"Conflito de teclado — atalhos desativados") && rig.quiet() && device.attempts == 4);
    return 0;
}

int suspend() {
    Rig rig;
    auto& device = rig.device;
    CHECK(rig.speak(Action::start));
    rig.press(Action::pause);
    CHECK(rig.settle(L"Pausa"));
    CHECK(rig.speak(Action::pause));
    rig.input.suspend();
    CHECK(rig.settle(L"Atalhos suspensos") && device.closes == 2 && rig.quiet());
    rig.input.wake();
    CHECK(rig.settle(L"Pausa") && rig.quiet() && device.opens == 2);
    // O rascunho do primeiro trecho continua disponível.
    rig.press(Action::confirm);
    CHECK(rig.settle(L"Repouso") && rig.input.confirmations() == 1 && device.opens == 2);
    return 0;
}

int leave() {
    FakeDevice device;
    device.flowing = true;
    {
        Shortcuts input({bind_key, release_key});
        input.use_source(device.factory());
        input.enable(nullptr, {});
        input.execute(Action::start, 42, 1);
        CHECK(until([&] { input.poll(42); return input.capture()->view().samples > 0; }));
        input.disable();
    }
    // O destrutor já esperou o fechamento.
    CHECK(device.opens == 1 && device.closes == 1 && !device.violations);
    const int reads = device.reads;
    Sleep(50);
    CHECK(reads == device.reads);
    return 0;
}

int refused(CaptureError error, std::wstring_view text) {
    Rig rig;
    auto& device = rig.device;
    CHECK(rig.speak(Action::start));
    rig.press(Action::pause);
    CHECK(rig.settle(L"Pausa"));
    const int reads = device.reads;
    device.refusal = error;
    rig.press(Action::pause);
    CHECK(rig.settle(text) && rig.input.capture()->view().error == error);
    CHECK(device.attempts == 2 && device.opens == 1 && device.closes == 1 && device.reads == reads);
    CHECK(rig.quiet());
    // Só uma nova ação volta a tentar. O rascunho continua válido.
    device.refusal = CaptureError::none;
    CHECK(rig.speak(Action::pause) && device.opens == 2);
    rig.press(Action::confirm);
    CHECK(rig.settle(L"Repouso") && rig.input.confirmations() == 1 && rig.quiet());
    return 0;
}

int removal() {
    Rig rig;
    auto& device = rig.device;
    CHECK(rig.speak(Action::start));
    rig.press(Action::pause);
    CHECK(rig.settle(L"Pausa"));
    device.removal = CaptureError::lost;
    device.feed(10);
    rig.press(Action::pause);
    CHECK(rig.settle(L"Microfone desconectado — retome ou cancele"));
    // O áudio aceito antes da remoção chegou inteiro ao consumidor.
    CHECK(rig.input.capture()->view().samples == 1600);
    CHECK(device.opens == 2 && device.closes == 2 && rig.quiet() && !rig.input.confirmations());
    device.removal = CaptureError::none;
    CHECK(rig.quiet() && device.attempts == 2);
    rig.press(Action::confirm);
    CHECK(rig.settle(L"Repouso") && rig.input.confirmations() == 1);
    return 0;
}

int standard() {
    Rig rig;
    auto& device = rig.device;
    CHECK(rig.speak(Action::start) && device.heard == 1);
    device.standard = 2;
    device.feed(10);
    CHECK(rig.heard(2880) && device.heard == 1 && device.attempts == 1);
    rig.press(Action::pause);
    CHECK(rig.settle(L"Pausa"));
    // Só a próxima abertura escolhe o novo padrão.
    CHECK(rig.speak(Action::pause) && device.heard == 2);
    rig.press(Action::cancel);
    CHECK(rig.settle(L"Repouso") && rig.quiet());
    return 0;
}

int format() {
    Rig rig;
    rig.device.format.rate = 96000;
    rig.press(Action::start);
    CHECK(rig.settle(L"Formato do microfone recusado — retome ou cancele"));
    CHECK(rig.device.opens == 1 && rig.device.closes == 1 && !rig.device.reads && rig.quiet());
    return 0;
}

int warning() {
    Rig rig;
    auto& device = rig.device;
    // No início, aviso e posição inicial são só informados.
    device.feed(1, {0.5f, true, 960});
    CHECK(rig.speak(Action::start));
    CHECK(rig.input.capture()->view().initial_warning && rig.input.capture()->view().initial_position == 960);
    device.feed(1, {0.5f, true});
    CHECK(rig.settle(L"Falha de continuidade do áudio — retome ou cancele"));
    CHECK(rig.input.capture()->view().samples == 1760 && device.closes == 1 && rig.quiet());

    // Salto de posição sem aviso também interrompe.
    CHECK(rig.speak(Action::pause) && !rig.input.capture()->view().initial_warning);
    device.feed(1, {0.5f, false, 480});
    CHECK(rig.settle(L"Falha de continuidade do áudio — retome ou cancele") && rig.quiet());

    // Instante incerto não interrompe se a posição continua.
    device.feed(1, {0.5f, false, 0, false});
    device.feed(3);
    device.feed(2, {0.5f, false, 0, false});
    CHECK(rig.speak(Action::pause));
    rig.press(Action::cancel);
    CHECK(rig.settle(L"Repouso") && rig.quiet());
    return 0;
}

int stall() {
    Rig rig({3000, std::chrono::milliseconds(50)});
    rig.press(Action::start);
    CHECK(rig.settle(L"Microfone sem resposta — retome ou cancele"));
    CHECK(rig.device.closes == 1 && rig.quiet());
    return 0;
}

int overflow() {
    Rig rig({4});
    rig.press(Action::start);
    rig.device.feed(20);
    // Sem consumo pelo host, a fonte fecha ao lotar a fila.
    CHECK(until([&] { return rig.device.closes == 1; }));
    CHECK(rig.settle(L"Limite de áudio em memória — retome ou cancele"));
    CHECK(rig.input.capture()->view().samples == 1280 && rig.quiet());
    return 0;
}

int order() {
    FakeDevice device;
    Capture capture(device.factory());
    // A abertura encontra a fila armada pelo início.
    device.armed = [&] { return capture.active(); };
    capture.start();
    device.feed(3);
    CHECK(until([&] { return device.drained(); }));
    capture.stop();
    CHECK(until([&] { return capture.poll().state == CaptureState::done; }));
    // O fim só aparece depois do fechamento.
    CHECK(capture.view().samples == 480 && device.closes == 1 && !capture.engaged() && !device.violations);

    // Falha ao criar a fonte também vira erro visível.
    Capture broken([]() -> std::unique_ptr<CaptureSource> { throw std::bad_alloc(); });
    broken.start();
    CHECK(until([&] { return broken.poll().state == CaptureState::failed; }));
    CHECK(broken.view().error == CaptureError::failed);
    return 0;
}

// Com o processador cheio, uma thread do driver de vídeo segura essa trava por segundos. O microfone abre assim mesmo.
int loader() {
    using Microsoft::WRL::ComPtr;
    FakeDevice device;
    std::atomic<bool> warm = false, rendered = false;
    std::atomic<HRESULT> audio = E_PENDING;
    const auto inner = device.factory();
    // Os passos da abertura real, na saída de som e sem iniciar o fluxo. Nenhum microfone.
    const auto factory = [&]() -> std::unique_ptr<CaptureSource> {
        HRESULT result = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
        const bool com = SUCCEEDED(result);
        {
            ComPtr<IMMDeviceEnumerator> devices;
            ComPtr<IMMDevice> output;
            ComPtr<IAudioClient> client;
            WAVEFORMATEX* mix = nullptr;
            if (com) result = CoCreateInstance(__uuidof(MMDeviceEnumerator), nullptr, CLSCTX_ALL, IID_PPV_ARGS(&devices));
            // O CI pode não ter saída de som.
            if (SUCCEEDED(result) && SUCCEEDED(devices->GetDefaultAudioEndpoint(eRender, eConsole, &output))) {
                result = output->Activate(__uuidof(IAudioClient), CLSCTX_ALL, nullptr, reinterpret_cast<void**>(client.GetAddressOf()));
                if (SUCCEEDED(result)) result = client->GetMixFormat(&mix);
                if (SUCCEEDED(result)) result = client->Initialize(AUDCLNT_SHAREMODE_SHARED, AUDCLNT_STREAMFLAGS_EVENTCALLBACK, 2'000'000, 0, mix, nullptr);
                CoTaskMemFree(mix);
                rendered = SUCCEEDED(result);
            }
        }
        if (com) CoUninitialize();
        audio = result;
        return inner();
    };
    Capture capture(factory, {}, [&] {
        wasapi_warm();
        warm = true;
    });
    CHECK(until([&] { return warm.load(); }) && !device.attempts);
    {
        Loader busy;
        CHECK(busy.held());
        for (int round = 1; round <= 2; ++round) {
            device.feed(10);
            capture.start();
            const bool heard = until([&] { return capture.poll().samples >= 1280; });
            if (!heard) std::fprintf(stderr, "volta %d, áudio %08lx\n", round, static_cast<unsigned long>(audio.load()));
            CHECK(heard && SUCCEEDED(audio.load()));
            capture.stop();
            CHECK(until([&] { return capture.poll().state == CaptureState::done; }));
        }
    }
    CHECK(device.opens == 2 && device.closes == 2 && !device.violations);
    std::printf("saída de som consultada: %s\n", rendered ? "sim" : "não");
    return 0;
}

// Pausar um trecho que ainda espera a fonte anterior fechar não espera por ela.
int queued() {
    FakeDevice device;
    device.hold_close = true;
    Capture capture(device.factory());
    capture.start();
    CHECK(until([&] { return capture.poll().state == CaptureState::recording; }));
    capture.cancel();
    capture.start();
    Sleep(30);
    CHECK(device.attempts == 1 && capture.poll().state == CaptureState::opening);
    capture.stop();
    CHECK(until([&] { return capture.poll().state == CaptureState::done; }) && !capture.view().samples && !device.closes && capture.engaged());
    // Os cancelados não ocupam a vez.
    for (int i = 0; i < 20; ++i) { capture.start(); capture.cancel(); }
    capture.start();
    device.hold_close = false;
    device.feed(10);
    CHECK(until([&] { return capture.poll().samples >= 1280; }) && device.attempts == 2 && device.closes == 1);
    capture.cancel();
    CHECK(until([&] { return !capture.engaged(); }) && device.closes == 2 && !device.violations);

    // Sair espera uma fonte que demora a fechar.
    std::thread closer;
    {
        Capture last(device.factory());
        last.start();
        CHECK(until([&] { return last.poll().state == CaptureState::recording; }));
        device.hold_close = true;
        closer = std::thread([&] { Sleep(100); device.hold_close = false; });
    }
    const bool closed = device.closes == 3;
    closer.join();
    CHECK(closed && !device.violations);
    return 0;
}

int plan() {
    WAVEFORMATEXTENSIBLE mix{};
    auto set = [&](DWORD rate, WORD channels, WORD bits, WORD valid, const GUID& type) {
        mix.Format = {WAVE_FORMAT_EXTENSIBLE, channels, rate, rate * channels * bits / 8,
                      static_cast<WORD>(channels * bits / 8), bits, 22};
        mix.Samples.wValidBitsPerSample = valid;
        mix.SubFormat = type;
        return plan_stream(mix.Format);
    };
    for (DWORD rate : {44100, 48000}) {
        auto direct = set(rate, 2, 32, 32, KSDATAFORMAT_SUBTYPE_IEEE_FLOAT);
        CHECK(!direct.converted && direct.output.rate == rate && direct.output.channels == 2);
        CHECK(direct.request.Format.nSamplesPerSec == rate && direct.output.encoding == SampleEncoding::float32);
        direct = set(rate, 1, 16, 16, KSDATAFORMAT_SUBTYPE_PCM);
        CHECK(!direct.converted && direct.output.encoding == SampleEncoding::pcm16);
    }
    auto converted = [](const StreamPlan& p, unsigned channels) {
        const auto& f = p.request.Format;
        return p.converted && p.output.rate == 48000 && p.output.channels == channels
            && p.output.encoding == SampleEncoding::float32 && f.nSamplesPerSec == 48000
            && f.nChannels == channels && f.nBlockAlign == channels * 4
            && f.nAvgBytesPerSec == 192000 * channels;
    };
    for (DWORD rate : {8000, 16000, 32000, 96000, 192000})
        CHECK(converted(set(rate, 1, 32, 32, KSDATAFORMAT_SUBTYPE_IEEE_FLOAT), 1));
    CHECK(converted(set(48000, 4, 32, 32, KSDATAFORMAT_SUBTYPE_IEEE_FLOAT), 2));
    CHECK(converted(set(48000, 2, 32, 24, KSDATAFORMAT_SUBTYPE_PCM), 2));
    WAVEFORMATEX simple{WAVE_FORMAT_PCM, 1, 44100, 88200, 2, 16, 0};
    CHECK(!plan_stream(simple).converted);

    CHECK(capture_error(E_ACCESSDENIED) == CaptureError::denied);
    CHECK(capture_error(HRESULT_FROM_WIN32(ERROR_NOT_FOUND)) == CaptureError::missing);
    CHECK(capture_error(AUDCLNT_E_UNSUPPORTED_FORMAT) == CaptureError::unsupported);
    CHECK(capture_error(AUDCLNT_E_DEVICE_INVALIDATED) == CaptureError::lost);
    CHECK(capture_error(E_FAIL) == CaptureError::failed);
    return 0;
}
} // namespace

int main(int argc, char** argv) {
    if (argc != 2) return 1;
    const std::string_view scenario = argv[1];
    if (scenario == "flow") return flow();
    if (scenario == "confirm") return confirm();
    if (scenario == "cancel") return cancel();
    if (scenario == "suspend") return suspend();
    if (scenario == "exit") return leave();
    if (scenario == "denied") return refused(CaptureError::denied, L"Microfone sem permissão — retome ou cancele");
    if (scenario == "missing") return refused(CaptureError::missing, L"Nenhum microfone disponível — retome ou cancele");
    if (scenario == "removal") return removal();
    if (scenario == "default") return standard();
    if (scenario == "format") return format();
    if (scenario == "warning") return warning();
    if (scenario == "stall") return stall();
    if (scenario == "overflow") return overflow();
    if (scenario == "order") return order();
    if (scenario == "loader") return loader();
    if (scenario == "queued") return queued();
    if (scenario == "plan") return plan();
    return 1;
}
