#pragma once
// Bancada com os atalhos, a fila e o auxiliar do modo local. Uma unidade de compilação por executável.
#include "clips.hpp"
#include "local.hpp"
#include "metrics.hpp"
#include "shortcuts.hpp"

#include <algorithm>
#include <cstdio>
#include <functional>

using namespace enuncy;
using namespace measure;
#define CHECK(expr) do { if (!(expr)) { \
    std::printf("falha na linha %d: %s\n", __LINE__, #expr); return false; } } while (false)

namespace {
struct Child {
    HANDLE process;
    HANDLE mapping;
    Trace* trace;
    Clock::time_point born;
    bool review;
};
std::mutex watch;
std::vector<Child> children;
Sampler* sampler = nullptr;
// Processos criados com outro do mesmo motor ainda vivo. O revisor residente convive com a fala.
int together = 0;
// Chamado uma vez, logo após criar o próximo processo.
std::function<void(HANDLE)> born;
HANDLE next_mapping;
Trace* next_trace;

// O auxiliar abre a medição pelo nome. Cada processo recebe a sua.
void arm(std::size_t index) {
    const auto name = L"Local\\Enuncy.Overlap." + std::to_wstring(GetCurrentProcessId()) + L"." + std::to_wstring(index);
    next_mapping = CreateFileMappingW(INVALID_HANDLE_VALUE, nullptr, PAGE_READWRITE, 0, sizeof(Trace), name.c_str());
    next_trace = static_cast<Trace*>(MapViewOfFile(next_mapping, FILE_MAP_WRITE, 0, 0, sizeof(Trace)));
    SetEnvironmentVariableW(trace_variable, name.c_str());
}
bool alive(const Child& child) { return WaitForSingleObject(child.process, 0) == WAIT_TIMEOUT; }
bool reviewing(HANDLE process) {
    wchar_t path[32768]{};
    DWORD size = 32768;
    return QueryFullProcessImageNameW(process, 0, path, &size) && std::wstring_view(path).ends_with(L"enuncy_llama.exe");
}
} // namespace

namespace enuncy {
std::wstring fixture;
void observe(HANDLE process) {
    HANDLE copy{};
    DuplicateHandle(GetCurrentProcess(), process, GetCurrentProcess(), &copy, 0, FALSE, DUPLICATE_SAME_ACCESS);
    std::function<void(HANDLE)> hook;
    {
        std::lock_guard lock(watch);
        const bool review = reviewing(process);
        together += static_cast<int>(std::count_if(children.begin(), children.end(),
            [&](const Child& c) { return c.review == review && alive(c); }));
        children.push_back({copy, next_mapping, next_trace, Clock::now(), review});
        if (sampler) sampler->watch(process);
        // O filho já herdou o nome anterior.
        arm(children.size());
        hook = std::exchange(born, {});
    }
    if (hook) hook(process);
}
void before_payload() {}
}

namespace {
constexpr Id mib = 1024 * 1024;
std::filesystem::path engine;
// O adaptador real, com ou sem os instantes registrados.
const wchar_t* helper = L"whisper_measured.exe";
// Pasta do revisor real. Vazia, a bancada só transcreve.
std::filesystem::path reviewer;
SpeechSetup bench_setup() {
    auto setup = local_setup(engine, helper);
    if (!reviewer.empty()) add_reviewer(setup, reviewer);
    return setup;
}

std::size_t made() {
    std::lock_guard lock(watch);
    return children.size();
}
Child child(std::size_t index) {
    std::lock_guard lock(watch);
    return children[index];
}
bool exited() {
    std::lock_guard lock(watch);
    return std::none_of(children.begin(), children.end(), alive);
}
std::optional<Clock::time_point> at(std::size_t index, volatile LONG64 Trace::* field) {
    if (index >= made()) return {};
    const auto value = InterlockedCompareExchange64(&(child(index).trace->*field), 0, 0);
    return value ? std::optional(Clock::time_point(Clock::duration(value))) : std::nullopt;
}
double ms(Clock::duration time) { return std::chrono::duration<double, std::milli>(time).count(); }

template<class Check>
bool until(Check check, Id limit_ms = 20000) {
    const auto end = GetTickCount64() + limit_ms;
    while (!check()) {
        if (GetTickCount64() > end) return false;
        Sleep(1);
    }
    return true;
}

// Trechos cortados das três falas sintéticas de C9.2.
struct Clip {
    std::size_t samples = 0;
    std::vector<float> audio;
    Audio pcm;
    std::string expected;
};
std::map<std::string, Clip> clips;
void cut(const std::filesystem::path& folder, const char* name, const char* file, double from_s, double to_s) {
    auto pcm = load_pcm(folder / (std::string(file) + ".pcm"));
    const auto begin = (std::min)(pcm.size(), std::size_t(from_s * sample_rate));
    const auto end = to_s ? (std::min)(pcm.size(), std::size_t(to_s * sample_rate)) : pcm.size();
    std::vector<std::int16_t> part(pcm.begin() + begin, pcm.begin() + end);
    auto& clip = clips[name];
    clip.samples = part.size();
    clip.audio = upsample(part);
    clip.pcm = std::make_shared<const std::vector<std::int16_t>>(std::move(part));
}

std::map<std::string, std::vector<Timing>> table;
void note(const std::string& step, std::optional<double> value, bool failed = false) { table[step].push_back({value, failed}); }

BOOL WINAPI bind_key(HWND, int, UINT, UINT) { return TRUE; }
BOOL WINAPI release_key(HWND, int) { return TRUE; }

struct Received {
    Clock::time_point at;
    Clock::duration queue;
    Response response;
    bool review;
    std::size_t changes;
};

// Os atalhos, a sessão, a fila e o auxiliar do programa, com a configuração do modo local.
struct Bench {
    const Clip* playing = nullptr;
    int speed = 1, opened = 0;
    std::atomic<bool> played = false;
    std::vector<Received> received;
    Shortcuts input;
    explicit Bench(Memory (*probe)() = available_memory)
        : input({bind_key, release_key}, probe, bench_setup()) {
        input.use_source([this] {
            ++opened;
            return std::make_unique<Player>(playing->audio, played, speed);
        });
        input.use_workers(!reviewer.empty(), true);
        input.use_preview(true);
        input.enable(nullptr, {});
        input.observe([this](const Scheduler::Completion& done) { 
            received.push_back({Clock::now(), done.queue, done.response, done.task.engine == Engine::review, done.changes.size()});
        });
    }
    void press(Action action) { input.execute(action, 42, GetTickCount64()); }
    bool wait(std::function<bool()> check, Id limit_ms = 20000) {
        return until([&] { input.poll(42); return check(); }, limit_ms);
    }
    bool recording() { return input.capture()->view().state == CaptureState::recording; }
    // Inicia ou retoma e espera a fala inteira chegar ao host.
    bool speak(Action action, const char* name, int faster = 1) {
        playing = &clips.at(name);
        speed = faster;
        played = false;
        const int before = opened;
        press(action);
        return wait([&] {
            return opened == before + 1 && played && recording() &&
                input.capture()->view().samples + 640 >= playing->samples;
        }, playing->samples / 16 + 10000);
    }
    bool pause() {
        const auto total = playing->samples;
        press(Action::pause);
        // Nenhuma amostra perdida entre a fonte e o trecho.
        return wait([&] { return !input.capture()->active(); }) && input.capture()->view().samples == total;
    }
    void rest(int time_ms) {
        const auto end = Clock::now() + std::chrono::milliseconds(time_ms);
        wait([&] { return Clock::now() >= end; });
    }
    bool settle(Id limit_ms = 90000) { return wait([&] { return !input.busy(); }, limit_ms); }
};

// O mesmo caminho, com um trecho isolado.
bool references(std::initializer_list<const char*> names, int speed = 1) {
    for (const auto name : names) {
        auto& clip = clips.at(name);
        if (!clip.expected.empty()) continue;
        Bench bench;
        CHECK(bench.speak(Action::start, name, speed) && bench.pause() && bench.settle());
        clip.expected = bench.input.draft().original;
        std::printf("referência %s: %.2f s, %zu bytes de texto\n", name, clip.samples / 16000., clip.expected.size());
        CHECK(!clip.expected.empty() && bench.received.size() == 1 && until(exited));
    }
    return true;
}
std::string joined(std::initializer_list<const char*> names) {
    std::string text;
    for (const auto name : names) text += clips.at(name).expected;
    return text;
}

void report(const Sampler& sampling, bool ok) {
    for (const auto& [step, times] : table) {
        const auto s = summarize(times);
        std::printf("%-48s n %zu, falhas %zu, mediana %.0f, p95 %.0f, máximo %.0f ms\n", step.c_str(), s.n, s.failures,
                    s.median.value_or(-1), s.p95.value_or(-1), s.max.value_or(-1));
    }
    Id ram = ~Id{0}, vram = ~Id{0}, dedicated = 0, shared = 0;
    for (const auto& sample : sampling.samples()) {
        if (sample.ram_free) ram = (std::min)(ram, *sample.ram_free);
        if (sample.vram_free) vram = (std::min)(vram, *sample.vram_free);
        for (const auto& [pid, usage] : sample.processes) {
            dedicated = (std::max)(dedicated, usage.dedicated.value_or(0));
            shared = (std::max)(shared, usage.shared.value_or(0));
        }
    }
    std::printf("processos %zu, simultâneos %d, mínimo livre %llu MiB de RAM e %llu MiB de VRAM, pico por processo %llu dedicada "
                "e %llu compartilhada\n%s\n", made(), together, ram / mib, vram / mib, dedicated / mib, shared / mib,
                ok && !together ? "aprovado" : "reprovado");
}
} // namespace
