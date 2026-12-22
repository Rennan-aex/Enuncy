#include "fake_source.hpp"
#include "metrics.hpp"
#include "protocol.hpp"
#include "shortcuts.hpp"

#include <d3d11.h>
#include <wrl/client.h>

#include <algorithm>
#include <cstdio>

using namespace enuncy;
using namespace measure;
#define CHECK(expr) do { if (!(expr)) { \
    std::fprintf(stderr, "falha na linha %d: %s\n", __LINE__, #expr); return __LINE__; } } while (false)

namespace enuncy {
std::wstring fixture;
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
constexpr Id mib = 1024 * 1024;
// Tamanho conhecido dos controles de memória.
constexpr Id block = 64 * mib;

template<class Check>
bool until(Check check, Id limit_ms = 15000) {
    const auto end = GetTickCount64() + limit_ms;
    while (!check()) {
        if (GetTickCount64() > end) return false;
        Sleep(1);
    }
    return true;
}

// Amostra que começou e terminou depois desta chamada.
Sample fresh(const Sampler& source) {
    const auto count = source.samples().size();
    until([&] { return source.samples().size() >= count + 2; });
    return source.samples().back();
}

std::string text(std::optional<double> value) {
    char out[32]{};
    if (value) std::snprintf(out, sizeof out, "%.1f", *value);
    return value ? out : "inconclusivo";
}
std::string in_mib(std::optional<Id> bytes) {
    return text(bytes ? std::optional(double(*bytes) / mib) : std::nullopt);
}

// Estatística e decisões, sem processo.
int summary() {
    std::vector<Timing> times;
    for (int i = 20; i >= 1; --i) times.push_back({double(i)});
    auto s = summarize(times);
    CHECK(s.n == 20 && !s.failures && !s.missing && s.median == 10.5 && s.p95 == 19. && s.max == 20.);
    // Posto superior. Com 21 valores, o p95 é o vigésimo. Com sete, é o máximo.
    times.push_back({21.});
    s = summarize(times);
    CHECK(s.median == 11. && s.p95 == 20. && s.max == 21.);
    s = summarize({{1.}, {2.}, {3.}, {4.}, {5.}, {6.}, {7.}});
    CHECK(s.median == 4. && s.p95 == 7.);
    // Um prazo esgotado entra com o tempo gasto. Sem tempo, ocupa o pior posto.
    s = summarize({{1.}, {165000., true}, {3.}});
    CHECK(s.n == 3 && s.failures == 1 && s.median == 3. && s.max == 165000.);
    s = summarize({{1.}, {{}, true}, {3.}});
    CHECK(s.n == 3 && s.failures == 1 && s.missing == 1 && s.median == 3. && !s.p95 && !s.max);
    s = summarize({{{}, true}, {{}, false}});
    CHECK(s.missing == 2 && !s.median && !s.max && !summarize({}).median);

    using enum Verdict;
    CHECK(judge_floor({2048, 4096}, 2048, true) == approved && judge_floor({4096, 2047}, 2048, true) == rejected);
    // Zero medido reprova. Ausência não aprova nem reprova.
    CHECK(judge_floor({0}, 2048, true) == rejected && judge_floor({std::nullopt}, 2048, true) == inconclusive);
    CHECK(judge_floor({4096, {}}, 2048, true) == inconclusive && judge_floor({{}, 1}, 2048, true) == rejected);
    CHECK(judge_floor({}, 2048, true) == inconclusive && judge_floor({4096}, 2048, false) == inconclusive);
    CHECK(judge_return(100, 356, 256, true) == approved && judge_return(100, 357, 256, true) == rejected);
    CHECK(judge_return(100, 50, 256, true) == approved);
    CHECK(judge_return({}, 0, 256, true) == inconclusive && judge_return(0, {}, 256, true) == inconclusive);
    CHECK(judge_return(100, 100, 256, false) == inconclusive);
    return 0;
}

struct Steps {
    HANDLE go, done;
    explicit Steps(const std::wstring& prefix)
        : go(CreateEventW(nullptr, FALSE, FALSE, (prefix + L"go").c_str())),
          done(CreateEventW(nullptr, FALSE, FALSE, (prefix + L"done").c_str())) {}
    bool wait() { return WaitForSingleObject(go, 30000) == WAIT_OBJECT_0; }
    bool next() { return SetEvent(go) && WaitForSingleObject(done, 30000) == WAIT_OBJECT_0; }
};

// Processo de controle com memória e CPU conhecidas.
int control(const std::wstring& prefix) {
    Steps steps(prefix);
    SetEvent(steps.done);
    CHECK(steps.wait());
    const auto memory = VirtualAlloc(nullptr, block, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
    CHECK(memory);
    std::memset(memory, 1, block);
    SetEvent(steps.done);
    CHECK(steps.wait());
    VirtualFree(memory, 0, MEM_RELEASE);
    SetEvent(steps.done);
    CHECK(steps.wait());
    SetEvent(steps.done);
    // Ocupa um núcleo até a próxima ordem.
    while (WaitForSingleObject(steps.go, 0) == WAIT_TIMEOUT)
        for (volatile int i = 0; i < 100000;) i = i + 1;
    return 0;
}

int process() {
    const auto prefix = L"Local\\Enuncy.Measure." + std::to_wstring(GetCurrentProcessId()) + L".";
    Steps steps(prefix);
    wchar_t path[32768]{};
    GetModuleFileNameW(nullptr, path, 32768);
    auto command = L"\"" + std::wstring(path) + L"\" --control " + prefix;
    STARTUPINFOW startup{sizeof startup};
    PROCESS_INFORMATION child{};
    CHECK(CreateProcessW(path, command.data(), nullptr, nullptr, FALSE, CREATE_NO_WINDOW, nullptr, nullptr,
                         &startup, &child));
    CloseHandle(child.hThread);
    CHECK(WaitForSingleObject(steps.done, 30000) == WAIT_OBJECT_0);
    const auto pid = child.dwProcessId;
    Sampler sampling;
    sampling.watch(child.hProcess);
    const auto base = fresh(sampling);
    CHECK(steps.next());
    const auto held = fresh(sampling);
    CHECK(steps.next());
    const auto freed = fresh(sampling);
    CHECK(steps.next());
    fresh(sampling);
    const auto busy = fresh(sampling);
    for (const auto* sample : {&base, &held, &freed, &busy}) {
        CHECK(sample->processes.contains(pid) && sample->ram_free && sample->system.committed && sample->system.cpu);
        const auto& usage = sample->processes.at(pid);
        CHECK(usage.resident && *usage.resident && usage.committed && *usage.committed && usage.cpu);
        // Este processo não usa GPU. O contador fica ausente ou mede o próprio valor, sem ser preenchido.
        if (!usage.dedicated) CHECK(judge_return(base.processes.at(pid).dedicated, usage.dedicated, 256 * mib, true) ==
                                    Verdict::inconclusive);
    }
    const auto at = [pid](const Sample& sample) { return sample.processes.at(pid); };
    std::printf("controle: residente %s, %s, %s MiB. comprometida %s, %s, %s MiB. cpu %s e %s %%\n",
        in_mib(at(base).resident).c_str(), in_mib(at(held).resident).c_str(), in_mib(at(freed).resident).c_str(),
        in_mib(at(base).committed).c_str(), in_mib(at(held).committed).c_str(), in_mib(at(freed).committed).c_str(),
        text(at(freed).cpu).c_str(), text(at(busy).cpu).c_str());
    for (const auto field : {&Usage::resident, &Usage::committed}) {
        const auto before = *(at(base).*field), peak = *(at(held).*field), after = *(at(freed).*field);
        CHECK(peak >= before + block - mib && peak <= before + block + 8 * mib && after <= before + 8 * mib);
        // O mesmo controle reprova e aprova o retorno conforme o limite.
        CHECK(judge_return(before, peak, block / 2, true) == Verdict::rejected);
        CHECK(judge_return(before, after, block / 2, true) == Verdict::approved);
    }
    // Um núcleo ocupado, com tolerância para uma máquina disputada.
    SYSTEM_INFO machine{};
    GetSystemInfo(&machine);
    const double core = 100. / machine.dwNumberOfProcessors;
    CHECK(*at(busy).cpu > core / 4 && *at(busy).cpu < core * 1.5 && *at(freed).cpu < *at(busy).cpu / 2);

    // Depois da saída não há amostra do processo, nem com valor zero.
    CHECK(!sampling.exited(pid));
    SetEvent(steps.go);
    CHECK(WaitForSingleObject(child.hProcess, 30000) == WAIT_OBJECT_0 && until([&] { return sampling.exited(pid).has_value(); }));
    CHECK(!fresh(sampling).processes.contains(pid));
    for (const auto& sample : sampling.samples())
        if (sample.processes.contains(pid)) CHECK(sample.processes.at(pid).resident != Id{0});
    CHECK(judge_return(at(base).resident, {}, 256 * mib, true) == Verdict::inconclusive);
    std::printf("maior intervalo entre amostras %lld ms\n", static_cast<long long>(sampling.longest_gap().count()));
    CloseHandle(child.hProcess);
    return 0;
}

// Controle positivo da VRAM por processo. Sem ele, qualquer conclusão sobre VRAM fica inconclusiva.
struct Graphics {
    std::optional<Id> base, held, after;
    bool controlled = false;
};
Graphics graphics_control(Sampler& sampling) {
    using Microsoft::WRL::ComPtr;
    Graphics result;
    const auto create = [](ComPtr<ID3D11Device>& device, ComPtr<ID3D11DeviceContext>& context) {
        return SUCCEEDED(D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_HARDWARE, nullptr, 0, nullptr, 0,
                                           D3D11_SDK_VERSION, &device, nullptr, &context));
    };
    // O primeiro dispositivo mantém a instância do contador depois que o segundo sai.
    ComPtr<ID3D11Device> anchor, device;
    ComPtr<ID3D11DeviceContext> idle, context;
    if (!create(anchor, idle) || !create(device, context)) return result;
    const auto pid = GetCurrentProcessId();
    const auto read = [&] {
        const auto sample = fresh(sampling);
        return sample.processes.contains(pid) ? sample.processes.at(pid).dedicated : std::nullopt;
    };
    fresh(sampling);
    result.base = read();
    std::vector<ComPtr<ID3D11Buffer>> buffers(4);
    const std::vector<unsigned char> content(block / buffers.size(), 1);
    bool made = true;
    for (auto& buffer : buffers) {
        D3D11_BUFFER_DESC desc{static_cast<UINT>(content.size()), D3D11_USAGE_DEFAULT, D3D11_BIND_VERTEX_BUFFER};
        D3D11_SUBRESOURCE_DATA data{content.data()};
        made &= SUCCEEDED(device->CreateBuffer(&desc, &data, &buffer));
    }
    context->Flush();
    fresh(sampling);
    result.held = read();
    // O driver pode adiar a devolução enquanto o dispositivo existir.
    buffers.clear();
    context.Reset();
    device.Reset();
    const auto returned = [&] { return result.held && result.after && *result.after + block / 2 <= *result.held; };
    until([&] { result.after = read(); return returned() || !result.after; }, 3000);
    result.controlled = made && result.base && result.held && *result.held >= *result.base + block - mib && returned();
    return result;
}

int graphics() {
    Sampler sampling;
    sampling.watch(GetCurrentProcess());
    const auto vram = graphics_control(sampling);
    std::printf("VRAM dedicada por PID: base %s, com 64 MiB %s, após liberar %s MiB. Controle %s\n",
        in_mib(vram.base).c_str(), in_mib(vram.held).c_str(), in_mib(vram.after).c_str(),
        vram.controlled ? "positivo" : "ausente");
    const auto verdict = judge_return(vram.base, vram.after, 256 * mib, vram.controlled);
    std::printf("retorno: %s\n", name(verdict));
    CHECK(vram.controlled ? verdict != Verdict::inconclusive : verdict == Verdict::inconclusive);
    return 0;
}

BOOL WINAPI bind_key(HWND, int, UINT, UINT) { return TRUE; }
BOOL WINAPI release_key(HWND, int) { return TRUE; }

// Duração conhecida de cada controle do motor falso.
constexpr int load_ms = 300, run_ms = 150;
void delays(int load, int run) {
    SetEnvironmentVariableW(L"ENUNCY_LOAD_MS", std::to_wstring(load).c_str());
    SetEnvironmentVariableW(L"ENUNCY_RUN_MS", std::to_wstring(run).c_str());
}

struct Tracing {
    HANDLE mapping;
    Trace* trace;
    explicit Tracing(int index) {
        const auto name = L"Local\\Enuncy.Trace." + std::to_wstring(GetCurrentProcessId()) + L"." + std::to_wstring(index);
        mapping = CreateFileMappingW(INVALID_HANDLE_VALUE, nullptr, PAGE_READWRITE, 0, sizeof(Trace), name.c_str());
        trace = static_cast<Trace*>(MapViewOfFile(mapping, FILE_MAP_WRITE, 0, 0, sizeof(Trace)));
        SetEnvironmentVariableW(trace_variable, name.c_str());
    }
    ~Tracing() {
        UnmapViewOfFile(trace);
        CloseHandle(mapping);
    }
    std::optional<Clock::time_point> at(volatile LONG64 Trace::* field) const {
        const auto value = InterlockedCompareExchange64(&(trace->*field), 0, 0);
        return value ? std::optional(Clock::time_point(Clock::duration(value))) : std::nullopt;
    }
};

struct Received {
    Clock::time_point at;
    Clock::duration queue;
    Failure failure;
    std::string text;
};

struct Bench {
    FakeDevice device;
    Shortcuts input{{bind_key, release_key}, [] { return Memory{8192, 8192}; }};
    std::vector<Received> received;
    Bench() {
        fixture = L"measured";
        input.use_source(device.factory());
        input.use_workers(false, true);
        input.use_preview(true);
        input.enable(nullptr, {});
        input.observe([this](const Scheduler::Completion& done) {
            received.push_back({Clock::now(), done.queue, done.response.failure, done.response.text});
        });
    }
    void press(Action action) { input.execute(action, 42, GetTickCount64()); }
    void poll() { input.poll(42); }
    bool settle() { return until([&] { poll(); return !input.busy(); }); }
};

constexpr const char* metrics[]{"primeiro quadro", "carga", "primeira prévia", "drenagem", "fila", "inferência",
                                "pausa ao bruto", "pausa à saída"};
using Trial = std::map<std::string, Timing>;

std::optional<double> span(std::optional<Clock::time_point> from, std::optional<Clock::time_point> to) {
    if (!from || !to) return {};
    return std::chrono::duration<double, std::milli>(*to - *from).count();
}

// Um trecho com processo novo, alimentado em tempo real. Falso se o áudio ou o bruto divergir.
bool trial(int index, int packets, const wchar_t* mode, Trial& times) {
    SetEnvironmentVariableW(L"ENUNCY_ENGINE", mode);
    Tracing tracing(index);
    Bench bench;
    const auto made = pids.size();
    const auto start = Clock::now();
    std::optional<Clock::time_point> preview, drained;
    const auto look = [&] {
        bench.poll();
        const auto& shown = bench.input.preview();
        if (preview || shown.text().empty()) return;
        // Só conta a prévia com o conteúdo certo da janela.
        const auto end = std::size_t(shown.sequence()) * preview_step;
        const auto audio = bench.input.capture()->copy(end > preview_window ? end - preview_window : 0, end);
        if (!audio) return;
        const auto sum = ipc::totals({reinterpret_cast<const char*>(audio->data()), audio->size() * 2}, ipc::block_bytes);
        if (shown.text() == std::to_string(sum.bytes) + " " + std::to_string(sum.digest)) preview = Clock::now();
    };
    bench.press(Action::start);
    for (int fed = 0; fed < packets;) {
        for (; fed < packets && Clock::now() - start >= std::chrono::milliseconds(fed * 10); ++fed) bench.device.feed(1);
        look();
        Sleep(2);
    }
    // A fonte precisa entregar tudo antes da pausa. O filtro guarda a cauda.
    const auto expected = std::uint64_t(packets) * 160;
    if (!until([&] { look(); return bench.device.drained() && bench.input.capture()->view().samples + 640 >= expected; }))
        return false;
    const auto latency = bench.input.capture()->view().latency;
    const auto pause = Clock::now();
    bench.press(Action::pause);
    if (!until([&] {
            bench.poll();
            if (!drained && !bench.input.capture()->active()) drained = Clock::now();
            return !bench.input.busy();
        }) || bench.received.size() != 1 || pids.size() != made + 1) return false;
    const auto& done = bench.received.front();
    const bool failed = done.failure != Failure::none;
    std::optional<Clock::time_point> exit;
    until([&] { exit = sampler->exited(pids.back()); return exit.has_value(); });
    const std::optional<double> values[]{
        latency ? std::optional(double(latency->count())) : std::nullopt,
        span(tracing.at(&Trace::load_begin), tracing.at(&Trace::load_end)),
        span(start, preview), span(pause, drained),
        std::chrono::duration<double, std::milli>(done.queue).count(),
        span(tracing.at(&Trace::run_begin), tracing.at(&Trace::run_end)),
        failed ? std::nullopt : span(pause, done.at), span(pause, exit)};
    for (std::size_t i = 0; i < std::size(metrics); ++i) times[metrics[i]] = {values[i], failed};
    // Ordem dos instantes nos dois processos.
    const auto loaded = tracing.at(&Trace::load_end), begun = tracing.at(&Trace::run_begin),
               ended = tracing.at(&Trace::run_end);
    if (!loaded || !begun || !ended || !drained || !exit) return false;
    if (!(start < *loaded && *loaded < *begun && pause < *begun && *begun < *ended && *ended < *exit &&
          *ended < done.at && *drained < *begun)) return false;
    if (failed) return bench.input.retained() && bench.input.draft().original.empty();
    // Zero perda, da fonte ao motor.
    return bench.input.capture()->view().samples == expected &&
        done.text.starts_with(std::to_string(expected * 2) + " ");
}

int times(int repetitions, int packets, int rest_s) {
    Sampler sampling;
    sampler = &sampling;
    sampling.watch(GetCurrentProcess());
    const auto vram = graphics_control(sampling);
    const auto self = GetCurrentProcessId();
    const auto base = fresh(sampling).processes.at(self);
    SetEnvironmentVariableW(L"ENUNCY_LOAD_MIB", L"64");
    SetEnvironmentVariableW(L"ENUNCY_PREVIEW", L"20");
    delays(load_ms, run_ms);
    std::vector<Trial> trials(repetitions + 1);
    for (int i = 0; i < repetitions; ++i) CHECK(trial(i, packets, L"", trials[i]));
    // Uma falha conhecida entra na contagem e não vira zero.
    CHECK(trial(repetitions, packets, L"run_throw", trials.back()));

    std::printf("%-18s %3s %6s %9s %10s %10s %10s\n", "ms", "n", "falhas", "ausentes", "mediana", "p95", "maximo");
    for (const auto metric : metrics) {
        std::vector<Timing> column;
        for (const auto& row : trials) column.push_back(row.at(metric));
        const auto s = summarize(column);
        std::printf("%-18s %3zu %6zu %9zu %10s %10s %10s\n", metric, s.n, s.failures, s.missing,
            text(s.median).c_str(), text(s.p95).c_str(), text(s.max).c_str());
        CHECK(s.n == trials.size() && s.failures == 1);
        CHECK(s.missing == (metric == std::string_view("pausa ao bruto") ? 1u : 0u) && s.max.has_value() == !s.missing);
    }
    for (const auto& row : trials) {
        const auto value = [&](const char* metric) { return *row.at(metric).ms; };
        // Os atrasos injetados aparecem na medida certa. O teto só acusa troca de unidade ou de instante.
        CHECK(value("carga") >= load_ms - 1 && value("carga") < load_ms + 5000);
        CHECK(value("inferência") >= run_ms - 1 && value("inferência") < run_ms + 5000);
        CHECK(value("primeira prévia") >= 2000 && value("fila") >= 0 && value("drenagem") >= 0);
        if (!row.at("carga").failed) CHECK(value("pausa ao bruto") >= value("inferência") + value("drenagem"));
    }

    // Trechos sobrepostos. O segundo espera na fila enquanto o primeiro transcreve.
    {
        SetEnvironmentVariableW(L"ENUNCY_ENGINE", L"");
        delays(100, 700);
        Tracing tracing(repetitions + 1);
        Bench bench;
        const auto speak = [&](Action action) {
            bench.press(action);
            bench.device.feed(30);
            return until([&] {
                bench.poll();
                return bench.device.drained() && bench.input.capture()->view().state == CaptureState::recording &&
                    bench.input.capture()->view().samples + 640 >= 4800;
            });
        };
        CHECK(speak(Action::start));
        bench.press(Action::pause);
        CHECK(speak(Action::pause));
        bench.press(Action::pause);
        CHECK(bench.settle() && bench.received.size() == 2);
        const auto wait = std::chrono::duration<double, std::milli>(bench.received[1].queue).count();
        std::printf("fila do segundo trecho sobreposto %.1f ms\n", wait);
        CHECK(wait > 100 && bench.received[0].at < bench.received[1].at);
    }
    // Repouso após a última saída, para medir o retorno do host.
    std::this_thread::sleep_for(std::chrono::seconds(rest_s));
    const auto last = fresh(sampling);
    sampler = nullptr;
    Series ram, free_vram;
    std::map<DWORD, Usage> peaks;
    for (const auto& sample : sampling.samples()) {
        ram.push_back(sample.ram_free);
        free_vram.push_back(sample.vram_free);
        for (const auto& [pid, usage] : sample.processes)
            if (usage.resident > peaks[pid].resident) peaks[pid] = usage;
    }
    for (const auto pid : pids) {
        // O pico artificial do motor falso é o controle da coleta por PID.
        CHECK(peaks.contains(pid) && peaks[pid].resident && *peaks[pid].resident >= block && !last.processes.contains(pid));
        CHECK(sampling.exited(pid));
        std::printf("fala: pico residente %s MiB, comprometida %s MiB, VRAM %s\n", in_mib(peaks[pid].resident).c_str(),
            in_mib(peaks[pid].committed).c_str(), in_mib(peaks[pid].dedicated).c_str());
    }
    const auto after = last.processes.at(self);
    std::printf("amostras %zu, maior intervalo %lld ms\n", ram.size(),
                static_cast<long long>(sampling.longest_gap().count()));
    // Informativo. Um motor falso não aprova requisitos de recursos.
    std::printf("só para conferir a coleta: folga de RAM %s, folga de VRAM %s, retorno de RAM %s, retorno de VRAM %s\n",
        name(judge_floor(ram, ram_floor * mib, true)), name(judge_floor(free_vram, vram_floor * mib, vram.controlled)),
        name(judge_return(base.resident, after.resident, 256 * mib, true)),
        name(judge_return(base.dedicated, after.dedicated, 256 * mib, vram.controlled)));
    return 0;
}
} // namespace

int wmain(int argc, wchar_t** argv) {
    SetConsoleOutputCP(CP_UTF8);
    CHECK(argc >= 2);
    const std::wstring_view mode = argv[1];
    if (mode == L"--control" && argc == 3) return control(argv[2]);
    if (mode == L"summary") return summary();
    if (mode == L"process") return process();
    if (mode == L"graphics") return graphics();
    // Repetições, pacotes de 10 ms por trecho e segundos de repouso no fim.
    if (mode == L"times") return times(argc > 2 ? _wtoi(argv[2]) : 2, argc > 3 ? _wtoi(argv[3]) : 230,
                                       argc > 4 ? _wtoi(argv[4]) : 0);
    return 1;
}
