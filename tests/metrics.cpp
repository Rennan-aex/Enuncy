#include "metrics.hpp"
#include "resources.hpp"

#include <psapi.h>
#include <pdh.h>
#include <pdhmsg.h>

#include <algorithm>
#include <cmath>
#include <limits>

namespace measure {
Summary summarize(const std::vector<Timing>& timings) {
    Summary result;
    constexpr auto absent = std::numeric_limits<double>::infinity();
    std::vector<double> sorted;
    for (const auto& timing : timings) {
        ++result.n;
        result.failures += timing.failed;
        result.missing += !timing.ms;
        sorted.push_back(timing.ms.value_or(absent));
    }
    if (sorted.empty()) return result;
    std::sort(sorted.begin(), sorted.end());
    const auto known = [](double value) { return std::isinf(value) ? std::nullopt : std::optional(value); };
    const auto n = sorted.size();
    result.median = known((sorted[(n - 1) / 2] + sorted[n / 2]) / 2);
    result.p95 = known(sorted[(n * 95 + 99) / 100 - 1]);
    result.max = known(sorted.back());
    return result;
}

const char* name(Verdict verdict) {
    return verdict == Verdict::approved ? "aprovado" : verdict == Verdict::rejected ? "reprovado" : "inconclusivo";
}

Verdict judge_floor(const Series& free, Id floor, bool controlled) {
    if (!controlled || free.empty()) return Verdict::inconclusive;
    bool whole = true;
    for (const auto& value : free) {
        if (value && *value < floor) return Verdict::rejected;
        whole &= value.has_value();
    }
    return whole ? Verdict::approved : Verdict::inconclusive;
}

Verdict judge_return(std::optional<Id> base, std::optional<Id> after, Id limit, bool controlled) {
    if (!controlled || !base || !after) return Verdict::inconclusive;
    return *after <= *base || *after - *base <= limit ? Verdict::approved : Verdict::rejected;
}

namespace {
Id ticks(FILETIME time) { return Id(time.dwHighDateTime) << 32 | time.dwLowDateTime; }

// Uma consulta PDH aberta durante toda a coleta.
class Counters {
    PDH_HQUERY query_{};
    PDH_HCOUNTER add(const wchar_t* path) {
        PDH_HCOUNTER counter{};
        return query_ && !PdhAddEnglishCounterW(query_, path, 0, &counter) ? counter : nullptr;
    }
public:
    PDH_HCOUNTER dedicated{}, shared{}, engine{}, all_dedicated{}, all_shared{}, pages{};
    bool collected = false;

    Counters() {
        if (PdhOpenQueryW(nullptr, 0, &query_)) query_ = nullptr;
        dedicated = add(L"\\GPU Process Memory(*)\\Dedicated Usage");
        shared = add(L"\\GPU Process Memory(*)\\Shared Usage");
        engine = add(L"\\GPU Engine(*)\\Utilization Percentage");
        all_dedicated = add(L"\\GPU Adapter Memory(*)\\Dedicated Usage");
        all_shared = add(L"\\GPU Adapter Memory(*)\\Shared Usage");
        pages = add(L"\\Memory\\Pages/sec");
        collect();
    }
    ~Counters() { if (query_) PdhCloseQuery(query_); }
    void collect() { collected = query_ && !PdhCollectQueryData(query_); }

    // Instâncias com valor válido.
    std::vector<std::pair<std::wstring, double>> read(PDH_HCOUNTER counter) const {
        std::vector<std::pair<std::wstring, double>> result;
        DWORD bytes{}, count{};
        if (!collected || !counter ||
            PdhGetFormattedCounterArrayW(counter, PDH_FMT_DOUBLE | PDH_FMT_NOCAP100, &bytes, &count, nullptr)
                != PDH_MORE_DATA) return result;
        std::vector<unsigned char> buffer(bytes);
        const auto items = reinterpret_cast<PDH_FMT_COUNTERVALUE_ITEM_W*>(buffer.data());
        if (PdhGetFormattedCounterArrayW(counter, PDH_FMT_DOUBLE | PDH_FMT_NOCAP100, &bytes, &count, items))
            return result;
        for (DWORD i = 0; i < count; ++i)
            if (items[i].FmtValue.CStatus <= PDH_CSTATUS_NEW_DATA && items[i].FmtValue.doubleValue >= 0)
                result.emplace_back(items[i].szName, items[i].FmtValue.doubleValue);
        return result;
    }
    std::optional<double> single(PDH_HCOUNTER counter) const {
        PDH_FMT_COUNTERVALUE value{};
        if (!collected || !counter || PdhGetFormattedCounterValue(counter, PDH_FMT_DOUBLE, nullptr, &value) ||
            value.CStatus > PDH_CSTATUS_NEW_DATA) return {};
        return value.doubleValue;
    }
};

using Instances = std::vector<std::pair<std::wstring, double>>;
std::optional<Id> total(const Instances& instances, const std::wstring& prefix = {}) {
    std::optional<Id> sum;
    for (const auto& [instance, value] : instances)
        if (instance.starts_with(prefix)) sum = sum.value_or(0) + static_cast<Id>(value);
    return sum;
}
// Soma os processos em cada motor físico e devolve o mais ocupado.
std::optional<double> busiest(const Instances& instances, const std::wstring& prefix = {}) {
    std::map<std::wstring, double> engines;
    for (const auto& [instance, value] : instances)
        if (instance.starts_with(prefix)) engines[instance.substr((std::min)(instance.find(L"luid_"), instance.size()))] += value;
    std::optional<double> most;
    for (const auto& [engine, value] : engines) most = (std::max)(most.value_or(0), value);
    return most;
}
} // namespace

struct Sampler::State {
    struct Process {
        HANDLE handle;
        Id used;
        Clock::time_point at;
    };
    mutable std::mutex mutex;
    std::map<DWORD, Process> processes;
    std::map<DWORD, Clock::time_point> exits;
    std::vector<Sample> samples;
    ~State() { for (const auto& [pid, process] : processes) CloseHandle(process.handle); }

    static std::optional<Id> cpu_time(HANDLE process) {
        FILETIME created, ended, kernel, user;
        if (!GetProcessTimes(process, &created, &ended, &kernel, &user)) return {};
        return ticks(kernel) + ticks(user);
    }
};

Sampler::Sampler(std::chrono::milliseconds interval) : state_(std::make_unique<State>()) {
    thread_ = std::jthread([state = state_.get(), interval](std::stop_token stop) {
        // Temporizador próprio. A resolução normal, perto de 15 ms, atrasaria as amostras.
        const auto timer = CreateWaitableTimerExW(nullptr, nullptr, CREATE_WAITABLE_TIMER_HIGH_RESOLUTION,
                                                  TIMER_ALL_ACCESS);
        const auto sleep = [timer](Clock::time_point until) {
            LARGE_INTEGER due;
            due.QuadPart = -std::chrono::duration_cast<std::chrono::nanoseconds>(until - Clock::now()).count() / 100;
            if (due.QuadPart >= 0) return;
            if (timer && SetWaitableTimer(timer, &due, 0, nullptr, nullptr, FALSE)) WaitForSingleObject(timer, INFINITE);
            else std::this_thread::sleep_until(until);
        };
        SYSTEM_INFO machine{};
        GetSystemInfo(&machine);
        Counters counters;
        FILETIME idle{}, kernel{}, user{};
        bool timed = GetSystemTimes(&idle, &kernel, &user);
        for (auto next = Clock::now() + interval; !stop.stop_requested(); next = (std::max)(next + interval, Clock::now())) {
            sleep(next);
            counters.collect();
            Sample sample{Clock::now()};
            const auto dedicated = counters.read(counters.dedicated), shared = counters.read(counters.shared),
                       engine = counters.read(counters.engine);
            sample.system.dedicated = total(counters.read(counters.all_dedicated));
            sample.system.shared = total(counters.read(counters.all_shared));
            sample.system.gpu = busiest(engine);
            sample.pages = counters.single(counters.pages);
            MEMORYSTATUSEX memory{};
            memory.dwLength = sizeof memory;
            if (GlobalMemoryStatusEx(&memory)) {
                sample.ram_free = memory.ullAvailPhys;
                sample.system.resident = memory.ullTotalPhys - memory.ullAvailPhys;
                sample.system.committed = memory.ullTotalPageFile - memory.ullAvailPageFile;
            }
            if (const auto free = enuncy::available_memory().vram) sample.vram_free = *free << 20;
            const auto before = std::array{ticks(idle), ticks(kernel) + ticks(user)};
            const bool again = GetSystemTimes(&idle, &kernel, &user);
            const auto spent = ticks(kernel) + ticks(user) - before[1];
            if (timed && again && spent) sample.system.cpu = 100. * (1 - double(ticks(idle) - before[0]) / double(spent));
            timed = again;

            std::lock_guard lock(state->mutex);
            for (auto& [pid, process] : state->processes) {
                PROCESS_MEMORY_COUNTERS_EX counted{};
                const bool read = GetProcessMemoryInfo(process.handle,
                    reinterpret_cast<PROCESS_MEMORY_COUNTERS*>(&counted), sizeof counted);
                const auto used = State::cpu_time(process.handle);
                const auto now = Clock::now();
                // Um processo encerrado não tem uso zero. Ele sai da série.
                if (WaitForSingleObject(process.handle, 0) != WAIT_TIMEOUT) continue;
                Usage usage;
                if (read) {
                    usage.resident = counted.WorkingSetSize;
                    usage.committed = counted.PrivateUsage;
                    usage.resident_peak = counted.PeakWorkingSetSize;
                    usage.committed_peak = counted.PeakPagefileUsage;
                }
                const auto elapsed = std::chrono::duration<double>(now - process.at).count();
                if (used && elapsed > 0)
                    usage.cpu = 100. * double(*used - process.used) / 1e7 / elapsed / machine.dwNumberOfProcessors;
                if (used) {
                    process.used = *used;
                    process.at = now;
                }
                const auto prefix = L"pid_" + std::to_wstring(pid) + L"_";
                usage.dedicated = total(dedicated, prefix);
                usage.shared = total(shared, prefix);
                usage.gpu = busiest(engine, prefix);
                sample.processes[pid] = usage;
            }
            state->samples.push_back(std::move(sample));
        }
        if (timer) CloseHandle(timer);
    });
}

Sampler::~Sampler() {
    exits_.clear();
    thread_.request_stop();
    thread_.join();
}

void Sampler::watch(HANDLE process) {
    HANDLE copy{};
    if (!DuplicateHandle(GetCurrentProcess(), process, GetCurrentProcess(), &copy, 0, FALSE, DUPLICATE_SAME_ACCESS))
        return;
    const auto pid = GetProcessId(copy);
    {
        std::lock_guard lock(state_->mutex);
        // Um PID reutilizado apagaria a série anterior.
        if (!pid || !state_->processes.try_emplace(pid, copy, State::cpu_time(copy).value_or(0), Clock::now()).second) {
            CloseHandle(copy);
            return;
        }
    }
    exits_.emplace_back([state = state_.get(), copy, pid](std::stop_token stop) {
        while (!stop.stop_requested())
            if (WaitForSingleObject(copy, 20) == WAIT_OBJECT_0) {
                const auto now = Clock::now();
                std::lock_guard lock(state->mutex);
                state->exits[pid] = now;
                return;
            }
    });
}

std::vector<Sample> Sampler::samples() const {
    std::lock_guard lock(state_->mutex);
    return state_->samples;
}

std::optional<Clock::time_point> Sampler::exited(DWORD pid) const {
    std::lock_guard lock(state_->mutex);
    const auto it = state_->exits.find(pid);
    return it == state_->exits.end() ? std::nullopt : std::optional(it->second);
}

std::chrono::milliseconds Sampler::longest_gap() const {
    const auto all = samples();
    Clock::duration gap{};
    for (std::size_t i = 1; i < all.size(); ++i) gap = (std::max)(gap, all[i].at - all[i - 1].at);
    return std::chrono::duration_cast<std::chrono::milliseconds>(gap);
}
} // namespace measure
