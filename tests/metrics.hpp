#pragma once
#include "session.hpp"

#define WIN32_LEAN_AND_MEAN
#include <windows.h>

#include <chrono>
#include <map>
#include <string>
#include <thread>

// Coleta de bancada. Todo valor ausente é inconclusivo e nunca vira zero.
namespace measure {
using enuncy::Id;
using Clock = std::chrono::steady_clock;

// Instantes do motor, gravados pelo auxiliar em memória compartilhada. Zero indica ausência.
// steady_clock usa o mesmo contador em todos os processos do Windows.
struct Trace {
    volatile LONG64 load_begin, load_end, run_begin, run_end;
};
constexpr wchar_t trace_variable[] = L"ENUNCY_TRACE";

struct Timing {
    std::optional<double> ms;
    bool failed = false;
};
struct Summary {
    std::size_t n = 0, failures = 0, missing = 0;
    std::optional<double> median, p95, max;
};
// Falhas e ausências contam em n. Uma ausência ocupa o pior posto, e o resultado que cair nela fica ausente.
Summary summarize(const std::vector<Timing>& timings);

enum class Verdict { approved, rejected, inconclusive };
const char* name(Verdict verdict);
using Series = std::vector<std::optional<Id>>;
// Folga mínima em todas as amostras. controlled exige controle positivo do contador.
Verdict judge_floor(const Series& free, Id floor, bool controlled);
// Retorno de um processo sobrevivente até limit acima da própria base.
Verdict judge_return(std::optional<Id> base, std::optional<Id> after, Id limit, bool controlled);

// Memória em bytes. CPU e GPU em porcentagem da máquina e do motor mais ocupado.
struct Usage {
    std::optional<double> cpu, gpu;
    std::optional<Id> resident, committed, dedicated, shared;
    // Máximo registrado pelo sistema, que pega picos entre amostras.
    std::optional<Id> resident_peak, committed_peak;
};
struct Sample {
    Clock::time_point at;
    Usage system;
    std::optional<Id> ram_free, vram_free;
    std::optional<double> pages;
    // Só processos vivos no instante da amostra.
    std::map<DWORD, Usage> processes;
};

// Amostra processos e sistema em uma thread própria. O intervalo padrão deixa folga para ler os contadores
// sem passar de 100 ms entre amostras.
class Sampler {
public:
    explicit Sampler(std::chrono::milliseconds interval = std::chrono::milliseconds(80));
    ~Sampler();
    // Duplica o handle e observa a saída por ele.
    void watch(HANDLE process);
    std::vector<Sample> samples() const;
    // Instante em que o handle sinalizou.
    std::optional<Clock::time_point> exited(DWORD pid) const;
    std::chrono::milliseconds longest_gap() const;

private:
    struct State;
    std::unique_ptr<State> state_;
    std::jthread thread_;
    std::vector<std::jthread> exits_;
};
} // namespace measure
