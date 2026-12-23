// Primeira sílaba de C10.6. Só roda em bancada autorizada, com a pessoa presente, porque toca som e abre o microfone.
// O programa inteiro roda aqui dentro, com indicador, gancho de mouse, fonte WASAPI e motor de verdade.
// O áudio captado fica só em memória, e a saída traz medidas, nunca o texto.
#include "clips.hpp"
#include "host.hpp"
#include "local.hpp"
#include "wasapi.hpp"

#include <audioclient.h>
#include <mmdeviceapi.h>
#include <mmsystem.h>
#include <wrl/client.h>

#include <algorithm>
#include <cstdio>
#include <cwctype>

using namespace enuncy;
using Microsoft::WRL::ComPtr;
using Clock = std::chrono::steady_clock;
#define CHECK(expr) do { if (!(expr)) { \
    std::printf("falha na linha %d: %s\n", __LINE__, #expr); return false; } } while (false)

namespace {
double ms(Clock::duration time) { return std::chrono::duration<double, std::milli>(time).count(); }
Clock::duration milliseconds(double value) {
    return std::chrono::duration_cast<Clock::duration>(std::chrono::duration<double, std::milli>(value));
}
double decibels(double value) { return 20 * std::log10((std::max)(value, 1e-6)); }
template<class Check>
bool until(Check check, int limit_ms) {
    const auto end = Clock::now() + std::chrono::milliseconds(limit_ms);
    while (!check()) {
        if (Clock::now() > end) return false;
        Sleep(1);
    }
    return true;
}

// Cópia do que a fonte do programa entregou, desde a primeira amostra de cada abertura.
struct Take {
    Clock::time_point first;
    unsigned rate = 0;
    std::vector<float> samples;
};
std::mutex lock;
std::vector<Take> takes;

class Tee final : public CaptureSource {
    std::unique_ptr<CaptureSource> source_ = wasapi_source();
    SourceFormat format_{};
    std::size_t index_ = 0;
    bool started_ = false;
public:
    CaptureError open(SourceFormat& format) override {
        const auto error = source_->open(format);
        format_ = format;
        return error;
    }
    SourceReading read() override {
        auto reading = source_->read();
        if (reading.error != CaptureError::none || !reading.packet) return reading;
        const auto& packet = *reading.packet;
        std::lock_guard guard(lock);
        if (!started_) {
            started_ = true;
            index_ = takes.size();
            takes.push_back({packet.first_sample, format_.rate, {}});
        }
        auto& samples = takes[index_].samples;
        for (std::size_t i = 0; i < packet.frames; ++i) {
            float sum = 0;
            for (unsigned c = 0; !packet.silent && c < format_.channels; ++c) {
                const auto at = i * format_.channels + c;
                if (format_.encoding == SampleEncoding::float32) {
                    float value;
                    std::memcpy(&value, packet.data.data() + at * 4, 4);
                    sum += value;
                } else {
                    std::int16_t value;
                    std::memcpy(&value, packet.data.data() + at * 2, 2);
                    sum += value / 32768.f;
                }
            }
            samples.push_back(sum / float(format_.channels));
        }
        return reading;
    }
    void close() override { source_->close(); }
};
std::size_t taken() { std::lock_guard guard(lock); return takes.size(); }
Take take(std::size_t index) { std::lock_guard guard(lock); return takes[index]; }

// Saída aberta em silêncio o tempo todo. O relógio do fluxo diz quando cada quadro toca.
class Speaker {
    ComPtr<IAudioClient> client_;
    ComPtr<IAudioRenderClient> render_;
    ComPtr<IAudioClock> clock_;
    HANDLE ready_ = CreateEventW(nullptr, FALSE, FALSE, nullptr);
    UINT32 buffer_ = 0;
    unsigned rate_ = 0, channels_ = 0;
    std::vector<float> sound_;
    std::mutex lock_;
    std::uint64_t written_ = 0;
    std::optional<std::uint64_t> begin_;
    std::atomic<bool> failed_ = false;
    std::jthread thread_;

    void run(std::stop_token stop) {
        while (!stop.stop_requested()) {
            WaitForSingleObject(ready_, 100);
            UINT32 padding = 0;
            BYTE* data = nullptr;
            std::lock_guard guard(lock_);
            if (FAILED(client_->GetCurrentPadding(&padding))) { failed_ = true; return; }
            const auto frames = buffer_ - padding;
            if (!frames) continue;
            if (FAILED(render_->GetBuffer(frames, &data))) { failed_ = true; return; }
            auto* out = reinterpret_cast<float*>(data);
            for (UINT32 i = 0; i < frames; ++i) {
                const auto now = written_ + i;
                const float value = begin_ && now >= *begin_ && now - *begin_ < sound_.size() ? sound_[now - *begin_] : 0.f;
                for (unsigned c = 0; c < channels_; ++c) *out++ = value;
            }
            written_ += frames;
            if (FAILED(render_->ReleaseBuffer(frames, 0))) { failed_ = true; return; }
        }
    }
public:
    bool open(const std::vector<float>& audio) {
        ComPtr<IMMDeviceEnumerator> all;
        ComPtr<IMMDevice> device;
        WAVEFORMATEX* mix = nullptr;
        CHECK(SUCCEEDED(CoCreateInstance(__uuidof(MMDeviceEnumerator), nullptr, CLSCTX_ALL, IID_PPV_ARGS(&all))));
        CHECK(SUCCEEDED(all->GetDefaultAudioEndpoint(eRender, eConsole, &device)));
        CHECK(SUCCEEDED(device->Activate(__uuidof(IAudioClient), CLSCTX_ALL, nullptr, &client_)));
        CHECK(SUCCEEDED(client_->GetMixFormat(&mix)));
        rate_ = mix->nSamplesPerSec;
        channels_ = mix->nChannels;
        const bool usable = mix->wBitsPerSample == 32;
        const auto result = client_->Initialize(AUDCLNT_SHAREMODE_SHARED, AUDCLNT_STREAMFLAGS_EVENTCALLBACK, 400'000, 0, mix, nullptr);
        CoTaskMemFree(mix);
        CHECK(usable && SUCCEEDED(result));
        CHECK(SUCCEEDED(client_->GetBufferSize(&buffer_)) && SUCCEEDED(client_->SetEventHandle(ready_)));
        CHECK(SUCCEEDED(client_->GetService(IID_PPV_ARGS(&render_))) && SUCCEEDED(client_->GetService(IID_PPV_ARGS(&clock_))));
        // De 48 kHz para a taxa da saída.
        for (std::size_t i = 0;; ++i) {
            const double at = double(i) * 48000 / rate_;
            const auto k = std::size_t(at);
            if (k + 1 >= audio.size()) break;
            sound_.push_back(float(audio[k] + (audio[k + 1] - audio[k]) * (at - double(k))));
        }
        thread_ = std::jthread([this](std::stop_token stop) { run(stop); });
        return SUCCEEDED(client_->Start());
    }
    ~Speaker() {
        thread_.request_stop();
        if (thread_.joinable()) thread_.join();
        if (client_) client_->Stop();
        CloseHandle(ready_);
    }
    // Marca o começo da frase, com folga para o que já está no buffer.
    void schedule(int ahead_ms) {
        std::lock_guard guard(lock_);
        begin_ = written_ + rate_ * std::uint64_t(ahead_ms) / 1000;
    }
    // Quando o primeiro quadro da frase toca, segundo o relógio da saída.
    std::optional<Clock::time_point> starts() {
        UINT64 frequency = 0, position = 0, ticks = 0;
        std::lock_guard guard(lock_);
        if (!begin_ || FAILED(clock_->GetFrequency(&frequency)) || FAILED(clock_->GetPosition(&position, &ticks)) || !frequency) return {};
        const double left = double(*begin_) / rate_ - double(position) / double(frequency);
        return Clock::time_point(std::chrono::duration_cast<Clock::duration>(
            std::chrono::duration<std::int64_t, std::ratio<1, 10'000'000>>(ticks))) + milliseconds(left * 1000);
    }
    bool failed() const { return failed_; }
    unsigned rate() const { return rate_; }
};

std::vector<float> to16(const std::vector<float>& audio, unsigned rate) {
    std::vector<float> result(std::size_t(double(audio.size()) * 16000 / rate));
    const double step = rate / 16000.;
    for (std::size_t i = 0; i < result.size(); ++i) {
        const auto begin = std::size_t(double(i) * step), end = (std::min)(audio.size(), std::size_t(double(i + 1) * step));
        for (auto k = begin; k < end; ++k) result[i] += audio[k] / float(end - begin);
    }
    return result;
}
struct Match { double at_ms = 0, likeness = 0; };
// Onde a frase começa na captura, por correlação. Negativo quando o começo ficou de fora.
Match locate(const std::vector<float>& heard, const std::vector<float>& voice, double from_ms, double to_ms) {
    Match best;
    for (auto lag = std::ptrdiff_t(from_ms * 16); lag <= std::ptrdiff_t(to_ms * 16); ++lag) {
        double cross = 0, a = 0, b = 0;
        const auto begin = (std::max)(std::ptrdiff_t{0}, -lag);
        const auto end = (std::min)(std::ssize(voice), std::ssize(heard) - lag);
        for (auto i = begin; i < end; ++i) {
            cross += double(voice[i]) * heard[i + lag];
            a += double(voice[i]) * voice[i];
            b += double(heard[i + lag]) * heard[i + lag];
        }
        // O fone pode inverter a fase.
        const double likeness = end - begin > 8000 && a > 0 && b > 0 ? std::abs(cross) / std::sqrt(a * b) : 0;
        if (likeness > best.likeness) best = {double(lag) / 16, likeness};
    }
    return best;
}
double level(const std::vector<float>& audio, double from_ms, double to_ms) {
    double sum = 0;
    const auto begin = std::size_t((std::max)(0., from_ms * 16)), end = (std::min)(audio.size(), std::size_t((std::max)(0., to_ms * 16)));
    for (auto i = begin; i < end; ++i) sum += double(audio[i]) * audio[i];
    return end > begin ? decibels(std::sqrt(sum / double(end - begin))) : -120;
}

HWND own(const wchar_t* name) {
    struct Search { const wchar_t* name; HWND found; } search{name, nullptr};
    EnumWindows([](HWND window, LPARAM value) -> BOOL {
        auto& s = *reinterpret_cast<Search*>(value);
        DWORD owner = 0;
        wchar_t text[64]{};
        GetWindowThreadProcessId(window, &owner);
        GetClassNameW(window, text, 64);
        if (owner != GetCurrentProcessId() || std::wcscmp(text, s.name)) return TRUE;
        s.found = window;
        return FALSE;
    }, reinterpret_cast<LPARAM>(&search));
    return search.found;
}
std::wstring shown() {
    wchar_t text[2048]{};
    static HWND indicator = nullptr;
    if (!IsWindow(indicator)) indicator = own(L"Enuncy.Editor");
    if (indicator) InternalGetWindowText(indicator, text, 2048);
    return text;
}
bool shows(const wchar_t* state) { return shown().find(std::wstring(L"MICROFONE | ") + state) != std::wstring::npos; }
std::wstring said() {
    const auto text = shown();
    const auto at = text.find(L"\n\n");
    return at == text.npos ? L"" : text.substr(at + 2);
}
// Letras minúsculas e espaços, para comparar palavras.
std::vector<std::wstring> words(const std::wstring& text) {
    std::vector<std::wstring> result(1);
    for (const auto c : text) {
        if (std::iswalpha(c)) result.back() += wchar_t(std::towlower(c));
        else if (!result.back().empty()) result.emplace_back();
    }
    if (result.back().empty()) result.pop_back();
    return result;
}

// O botão entra pelo Windows e passa pelo gancho do programa.
Clock::time_point press(bool ctrl) {
    INPUT inputs[4]{};
    int count = 0;
    const auto key = [&](DWORD flags) { inputs[count].type = INPUT_KEYBOARD; inputs[count].ki.wVk = VK_CONTROL; inputs[count++].ki.dwFlags = flags; };
    const auto button = [&](DWORD flags) { inputs[count].type = INPUT_MOUSE; inputs[count].mi.mouseData = XBUTTON1; inputs[count++].mi.dwFlags = flags; };
    if (ctrl) key(0);
    button(MOUSEEVENTF_XDOWN);
    button(MOUSEEVENTF_XUP);
    if (ctrl) key(KEYEVENTF_KEYUP);
    const auto now = Clock::now();
    SendInput(UINT(count), inputs, sizeof(INPUT));
    return now;
}

std::filesystem::path engine;
std::vector<float> voice48, voice16;
std::vector<std::wstring> expected;
double phrase_ms = 0;

// Dez frases com o microfone já aberto. Mede o caminho pelo ar e quanto ele varia.
bool calibrate(Speaker& speaker) {
    press(true);
    CHECK(until([] { return taken() == 1 && shows(L"Gravando"); }, 5000));
    Sleep(700);
    std::vector<Clock::time_point> played;
    for (int i = 0; i < 10; ++i) {
        speaker.schedule(200);
        Sleep(DWORD(phrase_ms) + 600);
        const auto start = speaker.starts();
        CHECK(start && !speaker.failed());
        played.push_back(*start);
    }
    const auto heard = take(0);
    const auto audio = to16(heard.samples, heard.rate);
    std::printf("saída %u Hz, entrada %u Hz, %.1f s ouvidos\n", speaker.rate(), heard.rate, double(audio.size()) / 16000);
    std::vector<double> paths;
    double peak = 0, weakest = 1;
    for (const auto value : heard.samples) peak = (std::max)(peak, double(std::abs(value)));
    for (const auto start : played) {
        const double at = ms(start - heard.first);
        const auto match = locate(audio, voice16, at - 50, at + 400);
        paths.push_back(match.at_ms - at);
        weakest = (std::min)(weakest, match.likeness);
        std::printf("  caminho %.1f ms, semelhança %.2f, frase %.0f dB, silêncio antes %.0f dB\n", paths.back(), match.likeness,
            level(audio, match.at_ms, match.at_ms + phrase_ms), level(audio, match.at_ms - 250, match.at_ms - 50));
    }
    std::sort(paths.begin(), paths.end());
    const double spread = paths.back() - paths.front();
    std::printf("caminho mediano %.1f ms, variação %.1f ms, pico %.0f dB, pior semelhança %.2f\n", (paths[4] + paths[5]) / 2, spread,
        decibels(peak), weakest);
    return spread <= 10 && weakest >= 0.3;
}

// Uma abertura com a frase chegando ao microfone delay ms depois do comando.
bool measure(Speaker& speaker, const char* kind, bool ctrl, double delay, double path) {
    const auto before = taken();
    const auto old = words(said()).size();
    speaker.schedule(300);
    Sleep(60);
    const auto planned = speaker.starts();
    CHECK(planned);
    const auto due = *planned + milliseconds(path - delay);
    CHECK(Clock::now() < due);
    while (Clock::now() < due) if (due - Clock::now() > std::chrono::milliseconds(3)) Sleep(1);
    const auto pressed = press(ctrl);
    std::optional<double> opening, recording;
    while (Clock::now() - pressed < std::chrono::milliseconds(800) && !recording) {
        if (!opening && shows(L"Abrindo microfone")) opening = ms(Clock::now() - pressed);
        if (shows(L"Gravando")) recording = ms(Clock::now() - pressed);
    }
    CHECK(recording && until([&] { return taken() == before + 1; }, 3000));
    Sleep(DWORD(phrase_ms + delay) + 500);
    const auto start = speaker.starts();
    CHECK(start && !speaker.failed());
    press(false);
    CHECK(until([] { return shows(L"Pausa"); }, 20000));
    const auto text = words(said());
    const auto heard = take(before);
    const auto audio = to16(heard.samples, heard.rate);
    const double arrives = ms(*start - heard.first) + path;
    const auto match = locate(audio, voice16, arrives - 60, arrives + 60);
    const bool first = text.size() > old && text[old] == expected.front();
    const bool all = text.size() == old + expected.size() && std::equal(expected.begin(), expected.end(), text.begin() + old);
    // Colunas para o roteiro: tipo, atraso pedido e real, primeira amostra, avisos, falta do começo, semelhança, palavra e frase.
    std::printf("medida\t%s\t%.0f\t%.1f\t%.1f\t%.1f\t%.1f\t%.1f\t%.2f\t%d\t%d\n", kind, delay, ms(*start - pressed) + path,
        ms(heard.first - pressed), opening.value_or(-1), *recording, (std::max)(0., -match.at_ms), match.likeness, first, all);
    return true;
}

HWND WINAPI target() { return GetDesktopWindow(); }
} // namespace

int wmain(int argc, wchar_t** argv) {
    // onset_tests <motor> <voz> --calibrate  ou  onset_tests <motor> <voz> <caminho em ms> <atraso> <atraso da retomada>
    const bool calibration = argc == 4 && std::wstring_view(argv[3]) == L"--calibrate";
    if (!calibration && argc != 6) return 2;
    engine = argv[1];
    const std::filesystem::path sounds = argv[2];
    SetErrorMode(SEM_FAILCRITICALERRORS | SEM_NOGPFAULTERRORBOX | SEM_NOOPENFILEERRORBOX);
    timeBeginPeriod(1);
    CoInitializeEx(nullptr, COINIT_MULTITHREADED);
    // A frase curta, sem o silêncio das pontas. Começa na vogal da primeira palavra.
    auto pcm = load_pcm(sounds / "curto.pcm");
    if (pcm.size() < 38400) return 2;
    pcm = {pcm.begin() + 1760, pcm.begin() + 38400};
    voice48 = upsample(pcm);
    for (const auto value : pcm) voice16.push_back(value / 32768.f);
    phrase_ms = double(pcm.size()) / 16;
    const auto reference = load_file(sounds / "curto.a3");
    std::wstring wide(reference.size(), L'\0');
    wide.resize(MultiByteToWideChar(CP_UTF8, 0, reference.data(), int(reference.size()), wide.data(), int(wide.size())));
    expected = words(wide);

    bool ok = false;
    {
        Speaker speaker;
        if (!speaker.open(voice48)) return 1;
        std::thread driver([&] {
            if (until([] { return shows(L"Repouso"); }, 10000)) {
                Sleep(500);
                ok = calibration ? calibrate(speaker) :
                    measure(speaker, "inicio", true, _wtof(argv[4]), _wtof(argv[3])) &&
                    measure(speaker, "retomada", false, _wtof(argv[5]), _wtof(argv[3]));
            } else std::puts("o programa não abriu em repouso");
            until([] { return own(L"Enuncy.Host") != nullptr; }, 2000);
            PostMessageW(own(L"Enuncy.Host"), WM_CLOSE, 0, 0);
        });
        Shell shell;
        shell.test_profile = true;
        shell.source = [] { return std::make_unique<Tee>(); };
        shell.speech = local_setup(engine);
        shell.foreground = target;
        const int code = run_host(shell);
        if (code) std::printf("o programa saiu com %d\n", code);
        // Sem programa, a espera de cada passo termina no próprio prazo.
        driver.join();
        ok = ok && !code;
    }
    CoUninitialize();
    timeEndPeriod(1);
    std::printf("%s\n", ok ? "concluído" : "não concluído");
    return ok ? 0 : 1;
}
