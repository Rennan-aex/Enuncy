// Bancada com o motor real. Fora do CTest, porque exige os artefatos locais e a GPU.
#include "metrics.hpp"
#include "preview.hpp"
#include "protocol.hpp"
#include "scheduler.hpp"

#include <algorithm>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <random>

using namespace enuncy;
using namespace measure;
#define CHECK(expr) do { if (!(expr)) { \
    std::fprintf(stderr, "falha na linha %d: %s\n", __LINE__, #expr); return __LINE__; } } while (false)

namespace enuncy {
std::wstring fixture = L"real";
std::mutex watch;
std::vector<DWORD> pids;
Sampler* sampler = nullptr;
void observe(HANDLE process) {
    std::lock_guard lock(watch);
    pids.push_back(GetProcessId(process));
    if (sampler) sampler->watch(process);
}
void before_payload() {}
}

namespace {
namespace fs = std::filesystem;
constexpr Id mib = 1024 * 1024;
const Task speech{1, 1, 1, 10, 20, Engine::speech};

template<class Check>
bool until(Check check, Id limit_ms) {
    const auto end = GetTickCount64() + limit_ms;
    while (!check()) {
        if (GetTickCount64() > end) return false;
        Sleep(1);
    }
    return true;
}
double since(Clock::time_point begin) { return std::chrono::duration<double, std::milli>(Clock::now() - begin).count(); }

std::string read(const fs::path& path) {
    std::ifstream file(path, std::ios::binary);
    return {std::istreambuf_iterator<char>(file), {}};
}
Audio load(const fs::path& path) {
    const auto bytes = read(path);
    std::vector<std::int16_t> audio(bytes.size() / 2);
    std::memcpy(audio.data(), bytes.data(), audio.size() * 2);
    return std::make_shared<const std::vector<std::int16_t>>(std::move(audio));
}
// Ruído branco com semente fixa. Pico zero é silêncio digital.
Audio noise(int peak) {
    std::mt19937 random(4060);
    std::vector<std::int16_t> audio(10 * sample_rate);
    for (auto& value : audio) value = static_cast<std::int16_t>(peak ? int(random() % (2 * peak + 1)) - peak : 0);
    return std::make_shared<const std::vector<std::int16_t>>(std::move(audio));
}
std::string trimmed(std::string text) {
    while (!text.empty() && text.back() == ' ') text.pop_back();
    return text;
}
Response run(const Audio& audio, bool whole = false) {
    auto task = speech;
    task.whole = whole;
    return run_worker(task, "", {}, speech_timeout(audio->size()), audio);
}
void use(const wchar_t* vad) { SetEnvironmentVariableW(L"ENUNCY_VAD", vad); }

struct Case { const char* name; Audio audio; std::string expected; };

// Uma janela por vez até o motor responder com texto. Devolve o tempo da carga até a primeira prévia.
std::optional<double> warm(Transcriber& ready, const Audio& audio, Id& sequence, std::string& text) {
    const auto begin = Clock::now();
    auto failure = Failure::none;
    const bool shown = until([&] {
        failure = ready.preview({{1, 1, 10, ++sequence}, audio}, {}, {}, text);
        if (failure == Failure::none && text.empty()) Sleep(20);
        return failure != Failure::none || !text.empty();
    }, 60000);
    return shown && failure == Failure::none ? std::optional(since(begin)) : std::nullopt;
}

int first(const fs::path& folder) {
    Sampler sampling;
    sampler = &sampling;
    std::vector<Case> cases;
    for (const auto name : {"curto", "cotidiano", "longo"}) {
        const auto path = folder / name;
        cases.push_back({name, load(path.string() + ".pcm"), read(path.string() + ".a3")});
        CHECK(!cases.back().audio->empty() && !cases.back().expected.empty());
    }
    int divergent = 0;
    // Mesmo texto da A3. O modo inteiro é informativo.
    for (const auto& [name, audio, expected] : cases) {
        for (const auto mode : {L"", L"whole"}) {
            use(mode);
            const auto begin = Clock::now();
            const auto result = run(audio);
            const bool same = trimmed(result.text) == expected;
            std::printf("%s %ls: falha %d, igual à A3 %s, %.0f ms com processo novo\n", name,
                *mode ? mode : L"corte", int(result.failure), same ? "sim" : "não", since(begin));
            if (!same) std::printf("  obtido:   %s\n  esperado: %s\n", result.text.c_str(), expected.c_str());
            CHECK(result.failure == Failure::none && !result.text.empty());
            if (!*mode && !same) ++divergent;
        }
    }
    use(L"");
    // Controles sem fala. Nenhum pode produzir texto.
    int spoken = 0;
    for (const int peak : {0, 100, 1000, 8000}) {
        const auto result = run(noise(peak));
        std::printf("ruído com pico %d: falha %d, sem voz %s, %zu bytes de texto\n", peak, int(result.failure),
            result.silent ? "sim" : "não", result.text.size());
        spoken += !result.text.empty();
        CHECK(result.failure == Failure::none || result.failure == Failure::engine);
    }
    // Prévias antes da pausa não mudam o bruto do mesmo processo.
    int changed = 0;
    for (const auto& [name, audio, expected] : cases) {
        const std::size_t size = (std::min)(audio->size(), preview_window);
        const auto window = std::make_shared<const std::vector<std::int16_t>>(audio->begin(), audio->begin() + size);
        Transcriber ready;
        CHECK(ready.launch());
        Id sequence = 0;
        std::string text;
        const auto loaded = warm(ready, window, sequence, text);
        CHECK(loaded);
        auto begin = Clock::now();
        CHECK(ready.preview({{1, 1, 10, ++sequence}, window}, {}, {}, text) == Failure::none);
        const auto preview = since(begin);
        begin = Clock::now();
        const auto result = ready.run(speech, {}, speech_timeout(audio->size()), audio);
        const bool same = result.failure == Failure::none && trimmed(result.text) == expected;
        std::printf("%s após prévias: igual %s, primeira prévia %.0f ms após criar, janela %.0f ms, bruto %.0f ms\n",
            name, same ? "sim" : "não", *loaded, preview, since(begin));
        changed += !same;
    }
    sampler = nullptr;
    // O contador por PID mostra que o modelo ficou na placa.
    std::map<DWORD, Id> peak;
    for (const auto& sample : sampling.samples())
        for (const auto& [pid, usage] : sample.processes)
            if (usage.dedicated) peak[pid] = (std::max)(peak[pid], *usage.dedicated);
    std::size_t alive = 0;
    for (const auto pid : pids) alive += !until([&] { return sampling.exited(pid).has_value(); }, 5000);
    Id highest = 0;
    for (const auto& [pid, value] : peak) highest = (std::max)(highest, value);
    std::printf("%zu processos, %zu restantes, maior VRAM dedicada %.0f MiB\n", pids.size(), alive, double(highest) / mib);
    std::printf("divergências da A3 %d, controles com texto %d, brutos alterados por prévia %d\n", divergent, spoken, changed);
    CHECK(!alive && !divergent && !spoken && !changed && highest > 1024 * mib);
    return 0;
}

// Demora entre o pedido de pausa e a volta do motor, com janela de seis segundos.
// O que o motor escreve para cada áudio da pasta, um por linha. Só para voz sintética ou texto fictício.
int texts(const fs::path& folder) {
    use(L"");
    std::vector<fs::path> list;
    for (const auto& entry : fs::directory_iterator(folder)) if (entry.path().extension() == ".pcm") list.push_back(entry.path());
    std::ranges::sort(list);
    CHECK(!list.empty());
    for (const auto& path : list) {
        const auto result = run(load(path));
        CHECK(result.failure == Failure::none);
        std::printf("%s\t%s\n", path.stem().string().c_str(), trimmed(result.text).c_str());
    }
    return 0;
}

int interrupt(const fs::path& folder) {
    const auto audio = load(folder / "longo.pcm");
    CHECK(audio->size() > preview_window);
    const auto window = std::make_shared<const std::vector<std::int16_t>>(audio->begin(), audio->begin() + preview_window);
    std::vector<Timing> times;
    Transcriber ready;
    CHECK(ready.launch());
    Id sequence = 0;
    std::string text;
    CHECK(warm(ready, window, sequence, text));
    int cut = 0;
    for (int delay = 0; delay < 200; delay += 5) {
        std::stop_source pause;
        std::optional<Clock::time_point> asked;
        std::jthread stopper([&] {
            std::this_thread::sleep_for(std::chrono::milliseconds(delay));
            asked = Clock::now();
            pause.request_stop();
        });
        const auto failure = ready.preview({{1, 1, 10, ++sequence}, window}, pause.get_token(), {}, text);
        const auto end = Clock::now();
        stopper.join();
        CHECK(failure == Failure::none);
        if (!text.empty()) continue;
        ++cut;
        times.push_back({std::chrono::duration<double, std::milli>(end - *asked).count()});
    }
    const auto s = summarize(times);
    std::printf("interrupções %d de 40, mediana %.0f ms, p95 %.0f ms, máximo %.0f ms\n", cut, s.median.value_or(-1),
        s.p95.value_or(-1), s.max.value_or(-1));
    CHECK(cut && *s.max < 1000);
    // O mesmo processo ainda transcreve.
    CHECK(trimmed(ready.run(speech, {}, speech_timeout(window->size()), window).text).size() > 10);

    // Cancelar em qualquer ponto da carga não deixa processo.
    for (const int delay : {0, 50, 150, 300, 600, 1000}) {
        Sampler sampling;
        sampler = &sampling;
        Transcriber dropped;
        CHECK(dropped.launch());
        Sleep(delay);
        const auto begin = Clock::now();
        dropped = {};
        const auto pid = pids.back();
        const bool gone = until([&] { return sampling.exited(pid).has_value(); }, 5000);
        std::printf("cancelado após %d ms de carga: saiu %s em %.0f ms\n", delay, gone ? "sim" : "não", since(begin));
        sampler = nullptr;
        CHECK(gone);
    }
    return 0;
}
} // namespace

int wmain(int argc, wchar_t** argv) {
    SetConsoleOutputCP(CP_UTF8);
    CHECK(argc == 3);
    const std::wstring_view mode = argv[1];
    if (mode == L"first") return first(argv[2]);
    if (mode == L"texts") return texts(argv[2]);
    if (mode == L"interrupt") return interrupt(argv[2]);
    return 1;
}
