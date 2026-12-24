// O Turbo e o revisor Qwen juntos na placa, com a fila, a sessão e os prazos do programa. Só em bancada autorizada.
// Voz sintética e textos fictícios, sem microfone e fora do CTest.
#include "bench.hpp"

namespace {
std::filesystem::path pair;
std::vector<std::string> everyday;
// Folga escondida da consulta para simular outros programas na placa, sem ocupar nada.
Id hidden = 0;
Memory crowded() {
    auto memory = available_memory();
    if (memory.vram) memory.vram = *memory.vram > hidden ? *memory.vram - hidden : 0;
    return memory;
}

std::size_t count(bool review) {
    std::lock_guard lock(watch);
    return std::ranges::count(children, review, &Child::review);
}
// O revisor residente, se houver.
std::optional<Child> resident() {
    std::lock_guard lock(watch);
    for (const auto& child : children) if (child.review && alive(child)) return child;
    return {};
}
Clock::time_point pressed;
bool stop_speaking(Bench& bench) {
    pressed = Clock::now();
    return bench.pause();
}
std::string visible(const Bench& bench) { return bench.input.draft().editable; }
bool confirm(Bench& bench) {
    const auto before = bench.input.confirmations();
    bench.press(Action::confirm);
    return bench.input.confirmations() == before + 1;
}

// Um ditado inteiro. Com o revisor, exige o bruto primeiro e a sugestão depois.
bool dictate(Bench& bench, const std::string& name, const char* kind, bool show = false) {
    const auto first = bench.received.size();
    CHECK(bench.speak(Action::start, name.c_str()) && stop_speaking(bench));
    CHECK(bench.wait([&] { return bench.received.size() > first; }, 60000));
    const auto speech = bench.received[first];
    CHECK(!speech.review && speech.response.failure == Failure::none);
    // O texto já está na tela enquanto a revisão corre.
    CHECK(visible(bench) == bench.input.draft().original.substr(bench.input.draft().original.find_first_not_of(' ')));
    note(std::string(kind) + ": pausa ao bruto", ms(speech.at - pressed));
    auto& expected = clips.at(name).expected;
    if (expected.empty()) expected = bench.input.draft().original;
    CHECK(bench.input.draft().original == expected);
    if (!reviewer.empty()) {
        CHECK(bench.settle() && bench.received.size() == first + 2);
        const auto& review = bench.received[first + 1];
        CHECK(review.review && review.at > speech.at && review.response.failure == Failure::none);
        note(std::string(kind) + ": pausa à sugestão", ms(review.at - pressed));
        note(std::string(kind) + ": bruto à sugestão", ms(review.at - speech.at));
        CHECK(bench.input.draft().original == expected);
        if (show) std::printf("%s %s\n  direto   [%s]\n  modelo   [%s]\n  entregue [%s]\n", name.c_str(), review.changes ? "mudou" : "igual",
            expected.c_str(), review.response.text.c_str(), visible(bench).c_str());
    }
    CHECK(bench.settle() && confirm(bench));
    return true;
}

// Passagens alternadas com e sem revisor. O primeiro ditado carrega o modelo e fica separado.
bool pauses(int passes, bool both) {
    for (int pass = 0; pass < passes; ++pass) {
        for (const bool review : {false, true}) {
            if (!review && !both) continue;
            reviewer = review ? pair : std::filesystem::path{};
            Bench bench;
            for (std::size_t i = 0; i < everyday.size(); ++i)
                CHECK(dictate(bench, everyday[(i + pass * 5) % everyday.size()], !review ? "sem revisor" : i ? "com revisor" : "carga do revisor", !pass));
            CHECK(!review || resident());
        }
        CHECK(until(exited));
        std::printf("passagem %d concluída\n", pass + 1);
        std::fflush(stdout);
    }
    return true;
}

// Retomar e confirmar no meio de uma revisão longa.
bool interruption(int times) {
    for (int i = 0; i < times; ++i) {
        for (const bool review : {false, true}) {
            reviewer = review ? pair : std::filesystem::path{};
            const std::string kind = review ? "com revisor" : "sem revisor";
            Bench bench;
            // Deixa o modelo residente antes do trecho longo.
            CHECK(dictate(bench, "breve", "preparo"));
            const auto first = bench.received.size();
            CHECK(bench.speak(Action::start, "longo", 10) && stop_speaking(bench));
            CHECK(bench.wait([&] { return bench.received.size() > first; }, 60000));
            note(kind + ", longo: pausa ao bruto", ms(bench.received[first].at - pressed));
            const auto original = bench.input.draft().original;
            bench.rest(500);
            const auto before = resident();
            CHECK(!review || (bench.input.busy() && before && bench.received.size() == first + 1));
            CHECK(bench.speak(Action::pause, "breve") && stop_speaking(bench));
            CHECK(bench.wait([&] { return bench.received.size() > first + 1; }, 60000));
            // A revisão antiga nunca volta. O próximo resultado é a fala nova.
            CHECK(!bench.received[first + 1].review && bench.received[first + 1].response.failure == Failure::none);
            note(kind + ", retomada: pausa ao bruto", ms(bench.received[first + 1].at - pressed));
            CHECK(!review || !alive(*before));
            CHECK(bench.settle() && bench.input.draft().original == original + clips.at("breve").expected);
            if (review) {
                CHECK(bench.received.size() == first + 3 && bench.received.back().review && bench.received.back().response.failure == Failure::none);
                note(kind + ", retomada: pausa à sugestão, com recarga", ms(bench.received.back().at - pressed));
            }
            CHECK(confirm(bench));
            if (!review) continue;
            const auto next = bench.received.size();
            CHECK(bench.speak(Action::start, "longo", 10) && stop_speaking(bench));
            CHECK(bench.wait([&] { return bench.received.size() > next; }, 60000));
            bench.rest(500);
            CHECK(bench.input.busy());
            const auto shown = visible(bench);
            const auto begin = Clock::now();
            CHECK(confirm(bench) && bench.input.take_confirmed() == shown);
            note("confirmar durante a revisão", ms(Clock::now() - begin));
            CHECK(bench.settle() && bench.received.size() == next + 1);
        }
        CHECK(until(exited));
    }
    return true;
}

// Com a placa cheia para os dois, a fala fica e o revisor sai ou nem entra. Motores reais e folga escondida.
bool priority(int times) {
    reviewer = pair;
    const auto free = available_memory().vram.value_or(0);
    const auto review = vram_floor + *qwen_review.vram, speech = vram_floor + *turbo_profile.speech.vram;
    for (int i = 0; i < times; ++i) {
        CHECK(free > review + 256);
        hidden = free - review - 256;
        {
            Bench bench(crowded);
            CHECK(dictate(bench, everyday[0], "placa disputada, primeiro"));
            for (int next = 1; next < 4; ++next) {
                const auto before = resident();
                const auto made_before = count(true);
                CHECK(before);
                CHECK(dictate(bench, everyday[next], "placa disputada, revisor cede"));
                // Um revisor saiu para a fala entrar e outro veio depois dela.
                CHECK(!alive(*before) && count(true) == made_before + 1);
            }
        }
        CHECK(until(exited));
        CHECK(free > speech + 512);
        hidden = free - speech - 512;
        Bench bench(crowded);
        const auto before = count(true);
        CHECK(bench.speak(Action::start, everyday[0].c_str()) && stop_speaking(bench) && bench.settle());
        CHECK(bench.received.size() == 2 && bench.received[1].response.failure == Failure::resources && count(true) == before);
        CHECK(std::wstring_view(bench.input.status()) == L"Pausa — sem memória para a revisão");
        note("placa disputada, sem revisão: pausa ao bruto", ms(bench.received[0].at - pressed));
        CHECK(bench.input.draft().original == clips.at(everyday[0]).expected && confirm(bench));
    }
    return true;
}

// Ciclos com o relógio do Windows e o prazo padrão das preferências.
bool cycles(int times) {
    reviewer = pair;
    std::this_thread::sleep_for(std::chrono::seconds(2));
    const auto base = sampler->samples().back();
    const auto self = GetCurrentProcessId();
    Bench bench;
    for (int i = 0; i < times; ++i) {
        CHECK(dictate(bench, everyday[i], "ciclo: carga ou recarga"));
        const auto child = resident();
        CHECK(child);
        const auto idle = Clock::now();
        const auto quiet = [&](double from_s, double to_s, auto check) {
            while (ms(Clock::now() - idle) < to_s * 1000) {
                if (ms(Clock::now() - idle) >= from_s * 1000 && check()) return true;
                bench.input.poll(42);
                bench.input.maintain(GetTickCount64());
                Sleep(20);
            }
            return false;
        };
        CHECK(!quiet(0, 299, [&] { return !alive(*child); }));
        CHECK(quiet(299, 310, [&] { return !alive(*child); }));
        const auto spent = ms(Clock::now() - idle);
        note("ciclo: ociosidade até a saída", spent);
        DWORD code = ~0u;
        CHECK(GetExitCodeProcess(child->process, &code) && !code && exited());
        quiet(0, spent / 1000 + 30, [] { return false; });
        const auto after = sampler->samples().back();
        const auto host = judge_return(base.processes.at(self).resident, after.processes.at(self).resident, 256 * mib, true);
        const auto card = judge_return(base.system.dedicated, after.system.dedicated, 256 * mib, true);
        std::printf("ciclo %d: saída em %.1f s, código %lu. Host %.1f para %.1f MiB, %s. VRAM do sistema %.1f para %.1f MiB, %s\n", i + 1,
            spent / 1000, code, double(base.processes.at(self).resident.value_or(0)) / mib, double(after.processes.at(self).resident.value_or(0)) / mib,
            name(host), double(base.system.dedicated.value_or(0)) / mib, double(after.system.dedicated.value_or(0)) / mib, name(card));
        std::fflush(stdout);
        CHECK(host == Verdict::approved);
    }
    // A recarga depois do último ciclo.
    return dictate(bench, everyday[times], "ciclo: carga ou recarga");
}

// Pisos em todas as amostras, com atenção às que têm os dois motores vivos.
bool floors(const Sampler& sampling) {
    Series ram, vram;
    std::size_t both = 0;
    Id ram_both = ~Id{0}, vram_both = ~Id{0}, peak[2][2]{}, shared[2][2]{};
    std::map<DWORD, bool> kinds;
    {
        std::lock_guard lock(watch);
        for (const auto& child : children) kinds[GetProcessId(child.process)] = child.review;
    }
    for (const auto& sample : sampling.samples()) {
        ram.push_back(sample.ram_free);
        vram.push_back(sample.vram_free);
        bool seen[2]{};
        for (const auto& [pid, usage] : sample.processes) {
            const auto kind = kinds.find(pid);
            // Um processo que ainda não carregou nada não ocupa a placa.
            if (kind == kinds.end()) continue;
            seen[kind->second] |= usage.dedicated.value_or(0) > 512 * mib;
            peak[kind->second][0] = (std::max)(peak[kind->second][0], usage.resident_peak.value_or(0));
            peak[kind->second][1] = (std::max)(peak[kind->second][1], usage.dedicated.value_or(0));
        }
        // Memória compartilhada sozinho e em par. Um aumento em par indicaria migração.
        const bool pair_seen = seen[0] && seen[1];
        for (const auto& [pid, usage] : sample.processes)
            if (const auto kind = kinds.find(pid); kind != kinds.end())
                shared[kind->second][pair_seen] = (std::max)(shared[kind->second][pair_seen], usage.shared.value_or(0));
        if (!pair_seen) continue;
        ++both;
        ram_both = (std::min)(ram_both, sample.ram_free.value_or(0));
        vram_both = (std::min)(vram_both, sample.vram_free.value_or(0));
    }
    const auto low_ram = judge_floor(ram, ram_floor * mib, true), low_vram = judge_floor(vram, vram_floor * mib, true);
    std::printf("%zu amostras, maior intervalo %lld ms. Piso de RAM %s, de VRAM %s\n", ram.size(), sampling.longest_gap().count(),
        name(low_ram), name(low_vram));
    if (both) std::printf("%zu amostras com os dois motores. Menor folga %llu MiB de RAM e %llu MiB de VRAM\n", both, ram_both / mib, vram_both / mib);
    for (const int kind : {0, 1})
        std::printf("pico %s: %llu MiB de RAM e %llu MiB de VRAM. Compartilhada %llu MiB sozinho e %llu MiB em par\n", kind ? "do revisor" : "da fala",
            peak[kind][0] / mib, peak[kind][1] / mib, shared[kind][0] / mib, shared[kind][1] / mib);
    return low_ram == Verdict::approved && low_vram == Verdict::approved;
}
} // namespace

int wmain(int argc, wchar_t** argv) {
    if (argc != 7) return 2;
    SetConsoleOutputCP(CP_UTF8);
    // <pasta da fala> <pasta do revisor> <vozes de C9> <vozes de D9> <grupo> <repetições>
    engine = argv[1];
    pair = argv[2];
    const std::filesystem::path folder = argv[3], daily = argv[4];
    const std::wstring_view group = argv[5];
    const int times = _wtoi(argv[6]);
    SetThreadExecutionState(ES_CONTINUOUS | ES_SYSTEM_REQUIRED);
    for (const auto name : {L"ENUNCY_ENGINE_DIR", L"ENUNCY_MODEL", L"ENUNCY_VAD"}) SetEnvironmentVariableW(name, nullptr);
    cut(folder, "breve", "cotidiano", 0, 1.3);
    cut(folder, "longo", "longo", 0, 0);
    for (int i = 1; i <= 14; ++i) {
        everyday.push_back((i < 10 ? "d0" : "d") + std::to_string(i));
        cut(daily, everyday.back().c_str(), everyday.back().c_str(), 0, 0);
    }
    if (std::any_of(clips.begin(), clips.end(), [](const auto& c) { return !c.second.samples; })) return 1;
    const auto free = available_memory();
    std::printf("livres antes: %llu MiB de RAM e %llu MiB de VRAM\n", free.ram.value_or(0), free.vram.value_or(0));
    const auto needed = turbo_profile.speech + turbo_profile.preview + qwen_review;
    if (margin(free, needed.ram, needed.vram) != Margin::sufficient) {
        std::printf("sem folga para os dois motores\n");
        return 1;
    }
    arm(0);
    Sampler sampling;
    sampler = &sampling;
    sampling.watch(GetCurrentProcess());
    bool ok = false;
    if (group == L"pauses") ok = pauses(times, true);
    else if (group == L"reviewed") ok = pauses(times, false);
    else if (group == L"interrupt") ok = interruption(times);
    else if (group == L"priority") ok = priority(times);
    else if (group == L"cycles") ok = cycles(times);
    else return 2;
    ok = until(exited) && ok;
    ok = floors(sampling) && ok;
    report(sampling, ok);
    sampler = nullptr;
    return ok && !together ? 0 : 1;
}
