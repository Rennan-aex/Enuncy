// Bancada com o revisor real e textos fictícios. Fora do CTest, porque exige os artefatos locais e a GPU.
#include "local.hpp"
#include "metrics.hpp"
#include "review.hpp"

#include <algorithm>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <future>

using namespace enuncy;
using namespace measure;
#define CHECK(expr) do { if (!(expr)) { \
    std::fprintf(stderr, "falha na linha %d: %s\n", __LINE__, #expr); return __LINE__; } } while (false)

namespace enuncy {
std::wstring fixture = L"real";
std::vector<HANDLE> children;
Sampler* sampler = nullptr;
void observe(HANDLE process) {
    HANDLE copy{};
    DuplicateHandle(GetCurrentProcess(), process, GetCurrentProcess(), &copy, 0, FALSE, DUPLICATE_SAME_ACCESS);
    children.push_back(copy);
    if (sampler) sampler->watch(process);
}
void before_payload() {}
}

namespace {
constexpr Id mib = 1024 * 1024;
constexpr unsigned timeout = 60000;
Task task{1, 1, 1, 10, 20, Engine::review};

double since(Clock::time_point begin) { return std::chrono::duration<double, std::milli>(Clock::now() - begin).count(); }
bool gone() { return WaitForSingleObject(children.back(), 5000) == WAIT_OBJECT_0; }

std::string plain(std::string_view text) {
    std::string result;
    for (std::size_t i = 0; i < text.size(); ++i) {
        if (text[i] != '\\') result += text[i];
        else { ++i; result += text[i] == 'n' ? '\n' : text[i] == 't' ? '\t' : text[i] == 'r' ? '\r' : text[i]; }
    }
    return result;
}
std::wstring packed(std::wstring text) {
    std::erase(text, L' ');
    return text;
}

// Cada linha tem o ditado, a resposta e o texto entregue pelo adaptador da A4. "!" marca uma saída recusada.
int compare(const ReviewHelper& helper, const char* path) {
    Sampler sampling;
    sampler = &sampling;
    std::ifstream file(path, std::ios::binary);
    Reviewer reviewer;
    std::string line;
    int cases = 0, answers = 0, delivered = 0, refused = 0;
    std::vector<Timing> times;
    while (std::getline(file, line)) {
        const auto a = line.find('\t'), b = line.find('\t', a + 1);
        const auto text = plain(line.substr(0, a)), answer = plain(line.substr(a + 1, b - a - 1)), result = plain(line.substr(b + 1));
        ++task.id;
        const auto begin = Clock::now();
        const auto got = reviewer.run(task, text, {}, timeout, helper);
        if (cases++) times.push_back({since(begin)});
        else std::printf("carga e primeira revisão %.0f ms\n", since(begin));
        if (answer == "!") {
            ++refused;
            CHECK(got.failure == Failure::engine && got.text.empty() && gone());
            continue;
        }
        // O que passa do teto nem começa. A A4 gerava até o fim e recusava a saída.
        if (result == "!" && got.failure == Failure::length) {
            ++refused;
            CHECK(got.text.empty() && gone());
            continue;
        }
        CHECK(got.failure == Failure::none);
        auto shown = widen(text);
        const auto changes = review_changes(shown, widen(got.text));
        if (changes) for (auto it = changes->rbegin(); it != changes->rend(); ++it)
            shown.replace(it->range.begin, it->range.end - it->range.begin, it->text);
        const bool same = got.text == answer, equal = result == "!" ? !changes : changes && packed(shown) == packed(widen(result));
        answers += same;
        delivered += equal;
        if (!same || !equal) std::printf("[%s]\n  resposta [%s]\n  A4       [%s]\n  entregue [%s]\n  A4       [%s]\n", text.c_str(),
            got.text.c_str(), answer.c_str(), narrow(shown).c_str(), result.c_str());
    }
    reviewer.release();
    CHECK(gone());
    sampler = nullptr;
    const auto s = summarize(times);
    Id vram = 0, ram = 0, ram_free = ~0ull, vram_free = ~0ull;
    for (const auto& sample : sampling.samples()) {
        if (sample.ram_free) ram_free = (std::min)(ram_free, *sample.ram_free);
        if (sample.vram_free) vram_free = (std::min)(vram_free, *sample.vram_free);
        for (const auto& [pid, usage] : sample.processes) {
            vram = (std::max)(vram, usage.dedicated.value_or(0));
            ram = (std::max)(ram, usage.resident_peak.value_or(0));
        }
    }
    std::printf("%d textos, %d respostas e %d entregas iguais, %d saídas inválidas recusadas, %zu processos\n", cases, answers, delivered, refused, children.size());
    std::printf("revisão: mediana %.0f ms, p95 %.0f ms, máximo %.0f ms\n", s.median.value_or(-1), s.p95.value_or(-1), s.max.value_or(-1));
    std::printf("pico do auxiliar: %llu MiB de VRAM e %llu MiB de RAM. Menor folga: %llu e %llu MiB\n", vram / mib, ram / mib, vram_free / mib, ram_free / mib);
    CHECK(cases && answers + refused == cases && delivered + refused == cases && vram > 1024 * mib);
    return 0;
}

// Interromper na carga e no meio da geração. Nunca há texto parcial nem processo restante.
int interrupt(const ReviewHelper& helper) {
    std::string text;
    for (int i = 0; i < 25; ++i) text += "O gato " + std::to_string(i) + " subiu no telhado e desceu pela escada. ";
    for (const int delay : {100, 700}) {
        Reviewer reviewer;
        std::stop_source stop;
        auto running = std::async(std::launch::async, [&] { return reviewer.run(task, text, stop.get_token(), timeout, helper); });
        Sleep(delay);
        const auto begin = Clock::now();
        stop.request_stop();
        const auto result = running.get();
        const auto spent = since(begin);
        DWORD code = ~0u;
        CHECK(result.failure == Failure::cancelled && result.text.empty() && gone() && GetExitCodeProcess(children.back(), &code));
        std::printf("interrompido após %d ms de carga: %.0f ms, código %lu\n", delay, spent, code);
        CHECK(!code);
    }
    Reviewer reviewer;
    CHECK(reviewer.run(task, "Oi.", {}, timeout, helper).failure == Failure::none);
    auto begin = Clock::now();
    const auto whole = reviewer.run(task, text, {}, timeout, helper);
    std::printf("geração inteira: falha %d, %zu bytes em %.0f ms\n", int(whole.failure), whole.text.size(), since(begin));
    CHECK(whole.failure == Failure::none);
    for (const int delay : {40, 400, 1000}) {
        std::stop_source stop;
        auto running = std::async(std::launch::async, [&] { return reviewer.run(task, text, stop.get_token(), timeout, helper); });
        // Depois de uma interrupção o processo é outro, e a espera inclui a carga.
        Sleep(delay + (reviewer.pid() ? 0 : 3000));
        begin = Clock::now();
        stop.request_stop();
        const auto result = running.get();
        std::printf("interrompido na geração: falha %d, %.0f ms\n", int(result.failure), since(begin));
        CHECK(result.failure == Failure::cancelled && result.text.empty() && gone());
    }
    return 0;
}
} // namespace

int main(int argc, char** argv) {
    SetConsoleOutputCP(CP_UTF8);
    CHECK(argc >= 3);
    const std::string_view mode = argv[1];
    SpeechSetup setup;
    add_reviewer(setup, argv[2]);
    CHECK(setup.review.present());
    // Sem a folga do aplicativo, nada é carregado.
    const auto free = available_memory();
    CHECK(margin(free, setup.profile.review.ram, setup.profile.review.vram) == Margin::sufficient);
    if (mode == "compare" && argc == 4) return compare(setup.review.helper, argv[3]) ? 1 : 0;
    if (mode == "interrupt") return interrupt(setup.review.helper) ? 1 : 0;
    return 1;
}
