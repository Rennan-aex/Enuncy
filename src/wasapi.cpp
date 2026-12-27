#include "wasapi.hpp"

#include <audioclient.h>
#include <ks.h>
#include <ksmedia.h>
#include <mmdeviceapi.h>
#include <functiondiscoverykeys_devpkey.h>
#include <wrl/client.h>

#include <cstring>
#include <utility>

namespace enuncy {
namespace {
using Microsoft::WRL::ComPtr;

std::optional<SampleEncoding> encoding(const WAVEFORMATEX& format) {
    auto tag = format.wFormatTag;
    if (tag == WAVE_FORMAT_EXTENSIBLE) {
        if (format.cbSize < sizeof(WAVEFORMATEXTENSIBLE) - sizeof(WAVEFORMATEX)) return {};
        const auto& wide = reinterpret_cast<const WAVEFORMATEXTENSIBLE&>(format);
        if (wide.Samples.wValidBitsPerSample != format.wBitsPerSample) return {};
        if (wide.SubFormat == KSDATAFORMAT_SUBTYPE_PCM) tag = WAVE_FORMAT_PCM;
        else if (wide.SubFormat == KSDATAFORMAT_SUBTYPE_IEEE_FLOAT) tag = WAVE_FORMAT_IEEE_FLOAT;
    }
    if (tag == WAVE_FORMAT_PCM && format.wBitsPerSample == 16) return SampleEncoding::pcm16;
    if (tag == WAVE_FORMAT_IEEE_FLOAT && format.wBitsPerSample == 32) return SampleEncoding::float32;
    return {};
}

class WasapiSource final : public CaptureSource {
public:
    explicit WasapiSource(std::wstring microphone) : microphone_(std::move(microphone)) {}
    ~WasapiSource() override { release(); }

    CaptureError open(SourceFormat& format) override {
        const auto result = connect(format);
        if (SUCCEEDED(result)) return CaptureError::none;
        release();
        return capture_error(result);
    }

    SourceReading read() override {
        UINT32 frames = 0;
        auto result = capture_->GetNextPacketSize(&frames);
        if (SUCCEEDED(result) && !frames) {
            // Limita a espera para que pausa e Esc fechem a entrada logo.
            if (WaitForSingleObject(ready_, 20) == WAIT_FAILED) return {CaptureError::failed};
            result = capture_->GetNextPacketSize(&frames);
        }
        if (FAILED(result)) return {capture_error(result)};
        if (!frames) return {};

        BYTE* data = nullptr;
        DWORD flags = 0;
        UINT64 position = 0, ticks = 0;
        result = capture_->GetBuffer(&data, &frames, &flags, &position, &ticks);
        if (FAILED(result)) return {capture_error(result)};
        if (result == AUDCLNT_S_BUFFER_EMPTY) return {};
        const bool silent = flags & AUDCLNT_BUFFERFLAGS_SILENT;
        try {
            buffer_.resize(silent ? 0 : std::size_t{frames} * frame_bytes_);
        } catch (...) {
            capture_->ReleaseBuffer(frames);
            throw;
        }
        if (!buffer_.empty()) std::memcpy(buffer_.data(), data, buffer_.size());
        result = capture_->ReleaseBuffer(frames);
        if (FAILED(result)) return {capture_error(result)};

        AudioPacket packet{};
        // Com conversão, a unidade da posição não está confirmada para a entrada.
        // Contar os quadros entregues e confiar no aviso de descontinuidade.
        packet.position = converted_ ? delivered_ : position;
        delivered_ += frames;
        // O WASAPI entrega QPC em unidades de 100 ns, mesma base de steady_clock no MSVC.
        packet.first_sample = AudioTime{std::chrono::duration_cast<AudioTime::duration>(
            std::chrono::duration<std::int64_t, std::ratio<1, 10'000'000>>(ticks))};
        packet.frames = frames;
        packet.data = buffer_;
        packet.silent = silent;
        packet.discontinuity = flags & AUDCLNT_BUFFERFLAGS_DATA_DISCONTINUITY;
        return {CaptureError::none, packet, !(flags & AUDCLNT_BUFFERFLAGS_TIMESTAMP_ERROR)};
    }

    void close() override { release(); }

private:
    HRESULT connect(SourceFormat& format) {
        auto result = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
        if (FAILED(result)) return result;
        com_ = true;
        ComPtr<IMMDeviceEnumerator> devices;
        ComPtr<IMMDevice> device;
        result = CoCreateInstance(__uuidof(MMDeviceEnumerator), nullptr, CLSCTX_ALL, IID_PPV_ARGS(&devices));
        // Um dispositivo escolhido assim não acompanha mudanças do padrão.
        if (SUCCEEDED(result)) result = microphone_.empty() ? devices->GetDefaultAudioEndpoint(eCapture, eConsole, &device) : devices->GetDevice(microphone_.c_str(), &device);
        // Desligado, ele ainda existe para o Windows, e abrir daria o erro de quem some no meio da fala.
        if (DWORD state = 0; SUCCEEDED(result) && !microphone_.empty() && SUCCEEDED(result = device->GetState(&state)) && state != DEVICE_STATE_ACTIVE)
            result = HRESULT_FROM_WIN32(ERROR_NOT_FOUND);
        if (SUCCEEDED(result)) result = device->Activate(__uuidof(IAudioClient), CLSCTX_ALL, nullptr,
                                                         reinterpret_cast<void**>(client_.GetAddressOf()));
        WAVEFORMATEX* mix = nullptr;
        if (SUCCEEDED(result)) result = client_->GetMixFormat(&mix);
        if (FAILED(result)) return result;
        const auto plan = plan_stream(*mix);
        CoTaskMemFree(mix);

        DWORD flags = AUDCLNT_STREAMFLAGS_EVENTCALLBACK;
        if (plan.converted)
            flags |= AUDCLNT_STREAMFLAGS_AUTOCONVERTPCM | AUDCLNT_STREAMFLAGS_SRC_DEFAULT_QUALITY;
        // 200 ms absorvem atrasos de agendamento da thread.
        result = client_->Initialize(AUDCLNT_SHAREMODE_SHARED, flags, 2'000'000, 0,
                                     &plan.request.Format, nullptr);
        if (FAILED(result)) return result;
        ready_ = CreateEventW(nullptr, FALSE, FALSE, nullptr);
        if (!ready_) return HRESULT_FROM_WIN32(GetLastError());
        result = client_->SetEventHandle(ready_);
        if (SUCCEEDED(result)) result = client_->GetService(IID_PPV_ARGS(&capture_));
        if (SUCCEEDED(result)) result = client_->Start();
        if (FAILED(result)) return result;
        frame_bytes_ = plan.request.Format.nBlockAlign;
        converted_ = plan.converted;
        format = plan.output;
        return S_OK;
    }

    void release() {
        if (client_) client_->Stop();
        capture_.Reset();
        client_.Reset();
        if (ready_) CloseHandle(ready_);
        ready_ = nullptr;
        if (com_) CoUninitialize();
        com_ = false;
    }

    const std::wstring microphone_;
    ComPtr<IAudioClient> client_;
    ComPtr<IAudioCaptureClient> capture_;
    HANDLE ready_{};
    std::vector<std::byte> buffer_;
    std::size_t frame_bytes_ = 0;
    std::uint64_t delivered_ = 0;
    bool com_ = false, converted_ = false;
};
} // namespace

StreamPlan plan_stream(const WAVEFORMATEX& mix) {
    StreamPlan plan{};
    const auto native = encoding(mix);
    if (native && (mix.nSamplesPerSec == 44100 || mix.nSamplesPerSec == 48000)
        && (mix.nChannels == 1 || mix.nChannels == 2)) {
        const bool wide = mix.wFormatTag == WAVE_FORMAT_EXTENSIBLE;
        std::memcpy(&plan.request, &mix, wide ? sizeof(WAVEFORMATEXTENSIBLE) : sizeof(WAVEFORMATEX));
        if (!wide) plan.request.Format.cbSize = 0;
        plan.output = {*native, mix.nSamplesPerSec, mix.nChannels};
        return plan;
    }
    // Para o restante, pedir ao Windows float de 32 bits em 48 kHz.
    const WORD channels = mix.nChannels == 1 ? 1 : 2;
    auto& format = plan.request.Format;
    format.wFormatTag = WAVE_FORMAT_EXTENSIBLE;
    format.nChannels = channels;
    format.nSamplesPerSec = 48000;
    format.wBitsPerSample = 32;
    format.nBlockAlign = channels * 4;
    format.nAvgBytesPerSec = 48000 * format.nBlockAlign;
    format.cbSize = sizeof(WAVEFORMATEXTENSIBLE) - sizeof(WAVEFORMATEX);
    plan.request.Samples.wValidBitsPerSample = 32;
    plan.request.dwChannelMask = channels == 1 ? SPEAKER_FRONT_CENTER
                                               : SPEAKER_FRONT_LEFT | SPEAKER_FRONT_RIGHT;
    plan.request.SubFormat = KSDATAFORMAT_SUBTYPE_IEEE_FLOAT;
    plan.output = {SampleEncoding::float32, 48000, channels};
    plan.converted = true;
    return plan;
}

CaptureError capture_error(HRESULT result) {
    switch (result) {
    case E_ACCESSDENIED: return CaptureError::denied;
    case HRESULT_FROM_WIN32(ERROR_NOT_FOUND): return CaptureError::missing;
    case AUDCLNT_E_UNSUPPORTED_FORMAT: return CaptureError::unsupported;
    case AUDCLNT_E_DEVICE_INVALIDATED:
    case AUDCLNT_E_RESOURCES_INVALIDATED:
    case AUDCLNT_E_SERVICE_NOT_RUNNING: return CaptureError::lost;
    default: return CaptureError::failed;
    }
}

std::unique_ptr<CaptureSource> wasapi_source(const std::wstring& microphone) { return std::make_unique<WasapiSource>(microphone); }

namespace {
std::wstring name_of(IMMDevice* device) {
    ComPtr<IPropertyStore> store;
    PROPVARIANT value;
    PropVariantInit(&value);
    std::wstring name;
    if (SUCCEEDED(device->OpenPropertyStore(STGM_READ, &store)) && SUCCEEDED(store->GetValue(PKEY_Device_FriendlyName, &value)) &&
        value.vt == VT_LPWSTR && value.pwszVal) name = value.pwszVal;
    PropVariantClear(&value);
    return name;
}
} // namespace

Microphones wasapi_microphones(const std::string& chosen) {
    Microphones found;
    const auto started = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
    {
        ComPtr<IMMDeviceEnumerator> devices;
        ComPtr<IMMDeviceCollection> all;
        ComPtr<IMMDevice> device;
        UINT count = 0;
        if (SUCCEEDED(CoCreateInstance(__uuidof(MMDeviceEnumerator), nullptr, CLSCTX_ALL, IID_PPV_ARGS(&devices))) &&
            SUCCEEDED(devices->EnumAudioEndpoints(eCapture, DEVICE_STATE_ACTIVE, &all)) && SUCCEEDED(all->GetCount(&count))) {
            for (UINT i = 0; i < count; ++i) {
                LPWSTR id = nullptr;
                if (FAILED(all->Item(i, &device)) || FAILED(device->GetId(&id))) continue;
                // O identificador só tem letras, números, chaves e pontos.
                const std::wstring wide(id);
                CoTaskMemFree(id);
                std::string plain;
                for (const auto c : wide) plain += c < 128 ? static_cast<char>(c) : '?';
                found.list.push_back({std::move(plain), name_of(device.Get())});
            }
            if (SUCCEEDED(devices->GetDefaultAudioEndpoint(eCapture, eConsole, &device))) found.usual = name_of(device.Get());
            if (!chosen.empty() && SUCCEEDED(devices->GetDevice(std::wstring(chosen.begin(), chosen.end()).c_str(), &device))) found.chosen = name_of(device.Get());
        }
    }
    if (SUCCEEDED(started)) CoUninitialize();
    return found;
}

void wasapi_warm() {
    if (FAILED(CoInitializeEx(nullptr, COINIT_MULTITHREADED))) return;
    {
        ComPtr<IMMDeviceEnumerator> devices;
        ComPtr<IMMDevice> device;
        ComPtr<IAudioClient> client;
        WAVEFORMATEX* mix = nullptr;
        if (SUCCEEDED(CoCreateInstance(__uuidof(MMDeviceEnumerator), nullptr, CLSCTX_ALL, IID_PPV_ARGS(&devices))) &&
            SUCCEEDED(devices->GetDefaultAudioEndpoint(eRender, eConsole, &device)) &&
            SUCCEEDED(device->Activate(__uuidof(IAudioClient), CLSCTX_ALL, nullptr, reinterpret_cast<void**>(client.GetAddressOf()))) &&
            SUCCEEDED(client->GetMixFormat(&mix))) CoTaskMemFree(mix);
    }
    // O COM continua aberto nesta thread, que dura o programa inteiro. Fechado, e sem uma saída de som,
    // ele descarrega as DLLs de áudio, e a abertura do microfone volta a esperar.
}
} // namespace enuncy
