// Bancada com o revisor real e textos fictícios. Fora do CTest, porque exige os artefatos locais e a GPU.
#include "local.hpp"
#include "metrics.hpp"
#include "changes.hpp"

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
std::string escaped(std::string_view text) {
    std::string result;
    for (const char c : text)
        if (c == '\\') result += "\\\\";
        else if (c == '\n') result += "\\n";
        else if (c == '\t') result += "\\t";
        else if (c == '\r') result += "\\r";
        else result += c;
    return result;
}
// O texto da tela depois das mudanças aceitas.
std::wstring applied(std::wstring text, const std::vector<Revision>& changes) {
    for (auto it = changes.rbegin(); it != changes.rend(); ++it) text.replace(it->range.begin, it->range.end - it->range.begin, it->text);
    return text;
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
        if (changes) shown = applied(shown, *changes);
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

// Um ditado por linha. Grava ditado, falha, resposta do modelo, saída recusada, texto entregue, motivos e tempo.
int judge(const ReviewHelper& helper, const char* path, const char* output) {
    std::ifstream file(path, std::ios::binary);
    std::ofstream out(output, std::ios::binary);
    Reviewer reviewer;
    std::string line;
    int cases = 0;
    while (std::getline(file, line)) {
        const auto text = plain(line);
        ++task.id;
        const auto begin = Clock::now();
        const auto got = reviewer.run(task, text, {}, timeout, helper);
        const auto spent = since(begin);
        const auto shown = widen(text);
        const auto changes = got.failure == Failure::none ? accepted_changes(shown, widen(got.text)) : std::nullopt;
        std::string reasons;
        if (changes) for (const auto& change : *changes) reasons += (reasons.empty() ? "" : "|") + narrow(change.reason);
        out << line << '\t' << int(got.failure) << '\t' << escaped(got.text) << '\t' << !changes << '\t'
            << escaped(changes ? narrow(applied(shown, *changes)) : text) << '\t' << escaped(reasons) << '\t' << spent << '\n';
        ++cases;
    }
    std::printf("%d ditados\n", cases);
    CHECK(cases && out.flush());
    return 0;
}

// Tira do cache do Windows os arquivos do motor. Abrir sem cache descarta as páginas que ninguém usa.
void forget(const std::filesystem::path& folder) {
    for (const auto& entry : std::filesystem::recursive_directory_iterator(folder)) {
        if (!entry.is_regular_file()) continue;
        const auto file = CreateFileW(entry.path().c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr,
            OPEN_EXISTING, FILE_FLAG_NO_BUFFERING, nullptr);
        if (file != INVALID_HANDLE_VALUE) CloseHandle(file);
    }
}

// O pior caso previsto: carga lida do disco e a maior geração aceita. Decide o prazo da revisão.
int limits(const ReviewHelper& helper, const std::filesystem::path& folder) {
    std::string longest;
    for (const bool cold : {false, true, true, true}) {
        if (cold) forget(folder);
        Reviewer reviewer;
        auto begin = Clock::now();
        CHECK(reviewer.run(task, "Oi.", {}, timeout, helper).failure == Failure::none);
        std::printf("%s: carga e primeira revisão %.0f ms\n", cold ? "arquivos fora do cache" : "arquivos em cache", since(begin));
        for (int i = 1; longest.empty(); ++i) {
            // Cresce até a recusa por tamanho. Vale o anterior.
            std::string text;
            for (int k = 0; k < 20 + i; ++k) text += "O gato " + std::to_string(k) + " subiu no telhado e desceu pela escada. ";
            const auto got = reviewer.run(task, text, {}, timeout, helper);
            if (got.failure == Failure::length) {
                text.resize(text.rfind("O gato "));
                longest = text;
            } else CHECK(got.failure == Failure::none);
        }
        begin = Clock::now();
        const auto got = reviewer.run(task, longest, {}, timeout, helper);
        std::printf("maior trecho aceito, %zu bytes: falha %d, %.0f ms\n", longest.size(), int(got.failure), since(begin));
        CHECK(got.failure == Failure::none);
    }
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
    if (mode == "judge" && argc == 5) return judge(setup.review.helper, argv[3], argv[4]) ? 1 : 0;
    if (mode == "limits") return limits(setup.review.helper, argv[2]) ? 1 : 0;
    if (mode == "interrupt") return interrupt(setup.review.helper) ? 1 : 0;
    return 1;
}
