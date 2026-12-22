// Motor real residente em um processo isolado, só em bancada. Mede repetições quentes sem canal nem saída.
#include "engine.hpp"
#include "metrics.hpp"

#include <cstdio>
#include <filesystem>
#include <fstream>

using namespace enuncy;
using namespace measure;

namespace {
double since(Clock::time_point begin) { return std::chrono::duration<double, std::milli>(Clock::now() - begin).count(); }
void show(const char* name, const std::vector<Timing>& times) {
    const auto s = summarize(times);
    std::printf("  %-10s n %zu, mediana %.1f, máximo %.1f ms\n", name, s.n, s.median.value_or(-1), s.max.value_or(-1));
}
}

int wmain(int argc, wchar_t** argv) {
    SetConsoleOutputCP(CP_UTF8);
    if (argc != 2) return 1;
    const auto setup = make_engine();
    const auto detector = make_detector();
    auto begin = Clock::now();
    if (load(setup) != EngineStatus::ready) return 2;
    std::printf("carga %.1f ms\n", since(begin));
    for (const auto name : {"curto", "cotidiano", "longo"}) {
        std::ifstream file(std::filesystem::path(argv[1]) / (std::string(name) + ".pcm"), std::ios::binary);
        const std::string bytes{std::istreambuf_iterator<char>(file), {}};
        std::vector<std::int16_t> audio(bytes.size() / 2);
        std::memcpy(audio.data(), bytes.data(), audio.size() * 2);
        std::vector<Timing> found, run;
        std::string first;
        // A primeira passagem aquece e é descartada.
        for (int i = 0; i < 6; ++i) {
            if (reset(*setup.engine) != EngineStatus::ready) return 3;
            begin = Clock::now();
            const auto detection = detect(audio, detector);
            const auto detected = since(begin);
            if (detection.voice != Voice::present) return 4;
            begin = Clock::now();
            const auto result = transcribe(*setup.engine, audio, detection.intervals);
            const auto ran = since(begin);
            if (result.status != EngineStatus::ready || (i && result.text != first)) return 5;
            first = result.text;
            if (!i) continue;
            found.push_back({detected});
            run.push_back({ran});
        }
        std::printf("%s, %.2f s\n", name, double(audio.size()) / 16000);
        show("detecção", found);
        show("inferência", run);
    }
    return 0;
}
