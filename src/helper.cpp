#include "detection.hpp"
#include "protocol.hpp"
#include <cstdio>
#ifndef REVIEW_HELPER
#include <future>
#include <thread>
#endif

using namespace enuncy;
using namespace enuncy::ipc;

namespace {
bool accepted(const Header& h, const Task& task) {
    return h.matches(task) && h.kind == Kind::start && !h.size && h.id && h.end >= h.begin;
}

// O host só escreve durante o trabalho para interromper. Um canal quebrado também interrompe.
bool interrupted(HANDLE in) {
    DWORD available{};
    return !PeekNamedPipe(in, nullptr, 0, nullptr, &available, nullptr) || available;
}

// Falha geral usa error. As demais levam o motivo.
int refuse(HANDLE out, const Task& task, EngineStatus reason) {
    if (reason == EngineStatus::failed) send(out, Kind::error, task);
    else send(out, Kind::refused, task, bytes_of(reason));
    return 1;
}

#ifdef REVIEW_HELPER
constexpr auto engine = Engine::review;

#ifdef REVIEW_ENGINE
// O modelo carrega na primeira tarefa e continua residente até a liberação.
Transcript produce(HANDLE in, HANDLE, const Task&, const std::string& text) {
    static const auto reviewer = make_reviewer();
    static bool loaded = false;
    return revise(*reviewer, loaded, text, [in] { return interrupted(in); });
}
#else
// Revisor fictício. A parcial fica privada até a última unidade.
Transcript produce(HANDLE in, [[maybe_unused]] HANDLE out, [[maybe_unused]] const Task& task, const std::string& text) {
    std::string result;
    for (char unit : text) {
        if (interrupted(in)) return {EngineStatus::ready};
        result += unit;
#ifdef REVIEW_BARRIER
        if (result.size() == 1) {
            auto partial = header(Kind::result, task, text.size());
            if (!write_bytes(out, &partial, sizeof partial)) return {EngineStatus::failed};
            while (!interrupted(in)) Sleep(1);
        }
#endif
    }
    if (result.back() == ' ') result.back() = '.';
    return {EngineStatus::ready, result};
}
#endif

int serve(HANDLE in, HANDLE out, Task task) {
    Header h{};
    auto error = [&] { return refuse(out, task, EngineStatus::failed); };
    bool produced = false;
    for (;;) {
        if (!read_bytes(in, &h, sizeof h)) return error();
        if (produced && h.kind == Kind::start) {
            task = {h.id, h.draft, h.revision, h.begin, h.end, engine};
            if (!accepted(h, task) || !send(out, Kind::ready, task)) return error();
            produced = false;
            continue;
        }
        if (!h.matches(task)) return error();
        if (!h.size && (h.kind == Kind::cancel || (produced && h.kind == Kind::release)))
            return send(out, Kind::shutdown, task) ? 0 : 1;
        if (produced || h.kind != Kind::task || !h.size) return error();
        std::string text(h.size, '\0');
        if (!read_bytes(in, text.data(), static_cast<DWORD>(h.size))) return error();
        const auto made = produce(in, out, task, text);
        if (interrupted(in)) {
            if (!read_bytes(in, &h, sizeof h) || !h.matches(task) || h.kind != Kind::cancel || h.size) return error();
            return send(out, Kind::shutdown, task) ? 0 : 1;
        }
        if (made.status != EngineStatus::ready) return refuse(out, task, made.status);
        if (made.text.empty() || !send(out, Kind::result, task, made.text)) return error();
        produced = true;
    }
}
#else
constexpr auto engine = Engine::speech;

#ifndef SPEECH_WHISPER
// Detector fictício do auxiliar padrão.
std::optional<std::vector<Interval>> find_voice(std::span<const std::int16_t> audio) {
#ifdef SPEECH_DETECT
    // Quadro com amplitude média tem voz. Amplitude alta em qualquer ponto simula falha.
    std::vector<Interval> voice;
    for (std::size_t at = 0; at < audio.size(); at += Pcm{}.size()) {
        const auto end = (std::min)(at + Pcm{}.size(), audio.size());
        int peak = 0;
        for (auto i = at; i < end; ++i) peak = (std::max)(peak, std::abs(int{audio[i]}));
        if (peak >= 30000) return {};
        if (peak < 1000) continue;
        if (!voice.empty() && voice.back().end == at) voice.back().end = end;
        else voice.push_back({at, end});
    }
    return voice;
#else
    return std::vector<Interval>{{0, audio.size()}};
#endif
}
#endif

// Junta blocos numerados. Só o último pode ser menor.
struct Assembly {
    std::size_t limit;
    std::vector<std::int16_t> audio{};
    Totals received{};
    bool last = false;

    bool add(std::string_view body) {
        const auto data = numbered(body, received.count);
        if (!data || last || data->size() > block_bytes || data->size() % sizeof(std::int16_t) ||
            received.bytes + data->size() > limit) return false;
        last = data->size() < block_bytes;
        received.add(*data);
        const auto offset = audio.size();
        audio.resize(offset + data->size() / sizeof(std::int16_t));
        std::memcpy(audio.data() + offset, data->data(), data->size());
        return true;
    }
};

#ifndef SPEECH_ENGINE
// Motor fictício em CPU, usado pelo auxiliar padrão.
class Simulator final : public SpeechEngine {
public:
    Loaded load() override { return {EngineStatus::ready, Device::cpu}; }

    // Texto vazio indica falha.
    Transcript transcribe([[maybe_unused]] std::span<const std::int16_t> audio,
                          [[maybe_unused]] std::span<const Interval> voice) override {
#ifdef SPEECH_EXACT
        // Confere cada amostra do padrão de teste. Um acento cruza cada fronteira do texto.
        for (std::size_t i = 0; i < audio.size(); ++i)
            if (audio[i] != static_cast<std::int16_t>(i % 32768)) return {EngineStatus::ready};
        std::string text = "a";
        while (text.size() < 8193) text += "\xC3\xA9";
        return {EngineStatus::ready, text};
#elif defined(SPEECH_DETECT)
        // Descreve a entrada do motor para o teste comparar com o áudio enviado.
        const auto sum = totals({reinterpret_cast<const char*>(audio.data()), audio.size_bytes()}, block_bytes);
        auto text = std::to_string(sum.bytes) + " " + std::to_string(sum.digest);
        for (const auto& part : voice)
            text += " [" + std::to_string(part.begin) + "," + std::to_string(part.end) + ")";
        return {EngineStatus::ready, text};
#else
        return {EngineStatus::ready, "teste "};
#endif
    }

    Transcript preview(std::span<const std::int16_t>, std::span<const Interval>,
                       const std::function<bool()>&) override {
        return {EngineStatus::ready, "prévia simulada"};
    }
};
#endif

// O motor carrega em outra thread enquanto o áudio chega.
struct Loader {
    std::shared_ptr<EngineSetup> setup;
    std::shared_future<EngineStatus> status;
    // Só após uma prévia há contexto para limpar.
    bool previewed = false;
};

Loader begin_load() {
    auto setup = std::make_shared<EngineSetup>(make_engine());
    std::promise<EngineStatus> done;
    Loader loader{setup, done.get_future()};
    // Sem espera na saída. Um cancelamento encerra o processo no meio da carga.
    std::thread([setup, done = std::move(done)]() mutable { done.set_value(load(*setup)); }).detach();
    return loader;
}

// Atende uma janela já iniciada por h. Falso encerra o auxiliar.
bool glimpse(HANDLE in, HANDLE out, Header h, Loader& loader) {
    const Task task{h.id, h.draft, h.revision, h.begin, h.end, engine};
    auto error = [&] {
        send(out, Kind::error, task);
        return false;
    };
    Assembly window{window_limit};
    std::string body;
    for (;;) {
        if (!h.matches(task) || !h.id) return error();
        body.resize(h.size);
        if (h.size && !read_bytes(in, body.data(), static_cast<DWORD>(h.size))) return error();
        if (h.kind == Kind::preview) break;
        if (h.kind != Kind::window || !window.add(body) || !read_bytes(in, &h, sizeof h)) return error();
    }
    if (window.audio.empty() || read_totals(body) != window.received) return error();
    Transcript result{EngineStatus::ready};
    // Durante a carga ou sem motor não há prévia. A pausa informa a falha do motor.
    if (loader.status.wait_for(std::chrono::seconds(0)) == std::future_status::ready &&
        loader.status.get() == EngineStatus::ready) {
        const auto detection = detect(window.audio, make_detector());
        const auto stop = [in] { return interrupted(in); };
        if (detection.voice == Voice::present) {
            loader.previewed = true;
            result = preview(*loader.setup->engine, window.audio, detection.intervals, stop);
            if (stop()) result.text.clear();
        }
    }
    if (result.status != EngineStatus::ready || result.text.size() > limit) return error();
    if (result.text.find_first_not_of(" \t\r\n\f\v") == std::string::npos) result.text.clear();
    return send(out, Kind::glimpse, task, result.text);
}

int serve(HANDLE in, HANDLE out, Task task, Loader loader) {
    Header h{};
    std::string body;
    Assembly segment{audio_limit};
    auto& audio = segment.audio;
    const auto& received = segment.received;
    Id previews = 0;
    auto error = [&] {
        send(out, Kind::error, task);
        return 1;
    };
    auto next = [&] {
        if (!read_bytes(in, &h, sizeof h) || !h.matches(task)) return false;
        body.resize(h.size);
        return !h.size || read_bytes(in, body.data(), static_cast<DWORD>(h.size));
    };
    auto refuse = [&](EngineStatus reason) { return ::refuse(out, task, reason); };
    bool loaded = false;
    // Só libera o motor e sai após o recibo dos mesmos totais.
    auto conclude = [&](const Totals& sent) {
        if (!next()) return error();
        const bool stopped = h.kind == Kind::cancel && !h.size;
        if (!stopped && (h.kind != Kind::receipt || read_totals(body) != sent)) return error();
        if (loaded) loader.setup->engine.reset();
        return send(out, Kind::shutdown, task) ? 0 : 1;
    };
    for (;;) {
        if (!next()) return error();
        if (h.kind == Kind::cancel && !h.size) return send(out, Kind::shutdown, task) ? 0 : 1;
        if (h.kind == Kind::task || h.kind == Kind::whole) break;
        if (h.kind != Kind::block || !segment.add(body)) return error();
        // Uma prévia fictícia a cada seis segundos de áudio.
        if (received.count % 50 == 0 && !send(out, Kind::partial, task, "teste", previews++)) return 1;
    }
    if (read_totals(body) != received) return error();
    const bool whole = h.kind == Kind::whole;
    if (whole && audio.empty()) return error();
    Detection detection{Voice::present, {{0, audio.size()}}};
    // O perfil sem fonte não envia áudio e não tem o que detectar.
    if (!audio.empty() && !whole) detection = detect(audio, make_detector());
    if (detection.voice == Voice::failed) {
        // Sem motor, o detector do mesmo pacote também falha. O motivo do motor é mais útil.
        if (const auto status = loader.status.get(); status != EngineStatus::ready) return refuse(status);
        send(out, Kind::undetected, task);
        return 1;
    }
    auto silence = [&] { return send(out, Kind::silence, task, bytes_of(received)) ? conclude(received) : 1; };
    if (detection.voice == Voice::absent) return silence();
    const auto status = loader.status.get();
    if (status != EngineStatus::ready) return refuse(status);
    loaded = true;
    if (loader.previewed) {
        if (const auto clean = reset(*loader.setup->engine); clean != EngineStatus::ready) return refuse(clean);
    }
    const auto transcript = transcribe(*loader.setup->engine, audio, detection.intervals);
    if (transcript.status != EngineStatus::ready) return refuse(transcript.status);
    const auto& text = transcript.text;
    if (text.find_first_not_of(" \t\r\n\f\v") == std::string::npos) {
        // Com voz detectada, a falta de texto é um resultado inválido.
        return whole ? silence() : error();
    }
    const auto sent = totals(text, part_bytes);
    if (!send(out, Kind::result, task, bytes_of(sent))) return 1;
    for (Id i = 0; i < sent.count; ++i)
        if (!send(out, Kind::part, task, std::string_view(text).substr(i * part_bytes, part_bytes), i)) return 1;
    return conclude(sent);
}
#endif
} // namespace

#if !defined(REVIEW_HELPER) && !defined(SPEECH_WHISPER)
Detector enuncy::make_detector() { return find_voice; }
#endif
#if !defined(REVIEW_HELPER) && !defined(SPEECH_ENGINE)
EngineSetup enuncy::make_engine() { return {std::make_unique<Simulator>(), Device::cpu}; }
#endif

int main() {
    const auto in = GetStdHandle(STD_INPUT_HANDLE);
    auto out = GetStdHandle(STD_OUTPUT_HANDLE);
    if (GetFileType(in) != FILE_TYPE_PIPE || GetFileType(out) != FILE_TYPE_PIPE) return 1;
#if defined(SPEECH_WHISPER) || defined(REVIEW_ENGINE)
    // O canal fica só com o auxiliar. Uma mensagem impressa pelo motor corromperia o protocolo.
    HANDLE channel{};
    const auto self = GetCurrentProcess();
    std::FILE* ignored{};
    if (!DuplicateHandle(self, out, self, &channel, 0, FALSE, DUPLICATE_SAME_ACCESS) ||
        freopen_s(&ignored, "NUL", "w", stdout) || freopen_s(&ignored, "NUL", "w", stderr)) return 1;
    out = channel;
    const auto sink = CreateFileW(L"NUL", GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr,
                                  OPEN_EXISTING, 0, nullptr);
    if (sink == INVALID_HANDLE_VALUE || !SetStdHandle(STD_OUTPUT_HANDLE, sink) ||
        !SetStdHandle(STD_ERROR_HANDLE, sink)) return 1;
    // Uma falha nativa encerra o processo sem abrir janela.
    SetErrorMode(SEM_FAILCRITICALERRORS | SEM_NOGPFAULTERRORBOX | SEM_NOOPENFILEERRORBOX);
#endif
#ifndef REVIEW_HELPER
    // Antes da primeira tarefa, que só chega na pausa.
    auto loader = begin_load();
#endif
    Header h{};
    if (!read_bytes(in, &h, sizeof h)) return 1;
#ifndef REVIEW_HELPER
    while (h.kind == Kind::window) {
        const Task window{h.id, h.draft, h.revision, h.begin, h.end, engine};
        if (!glimpse(in, out, h, loader) || !read_bytes(in, &h, sizeof h)) return 1;
        // A interrupção pode chegar depois da resposta.
        if (h.kind == Kind::cancel && !h.size && h.matches(window) && !read_bytes(in, &h, sizeof h)) return 1;
    }
#endif
    const Task task{h.id, h.draft, h.revision, h.begin, h.end, engine};
    if (!accepted(h, task) || !send(out, Kind::ready, task)) {
        send(out, Kind::error, task);
        return 1;
    }
#ifdef REVIEW_HELPER
    return serve(in, out, task);
#else
    return serve(in, out, task, std::move(loader));
#endif
}
