// O programa inteiro, comandado pelos painéis, com o Turbo e o revisor Qwen reais na placa. Só em bancada autorizada.
// Voz sintética, sem microfone, em área de trabalho e pasta próprias. Fora do CTest.
#include "opened.hpp"
#include "clips.hpp"

namespace {
using Clock = std::chrono::steady_clock;
constexpr auto direct = L"Direto", rules = L"Regras locais", model = L"Regras e modelo, Experimental";
std::vector<float> voice;
std::atomic<bool> played = false;
std::atomic<int> opened = 0;

double seconds(Clock::time_point since) { return std::chrono::duration<double>(Clock::now() - since).count(); }
// Memória da placa em uso por todo o computador, em MiB. Um residente aparece aqui.
unsigned long long busy_mib() {
    FILE* pipe = _popen("nvidia-smi --query-gpu=memory.used --format=csv,noheader,nounits", "r");
    char text[64]{};
    if (pipe) { std::fgets(text, 64, pipe); _pclose(pipe); }
    return std::strtoull(text, nullptr, 10);
}
bool living(const wchar_t* image) {
    std::lock_guard lock(watch);
    for (std::size_t i = 0; i < children.size(); ++i) if (images[i] == image && WaitForSingleObject(children[i], 0) == WAIT_TIMEOUT) return true;
    return false;
}
std::string narrow(const std::wstring& text) {
    std::string out(text.size() * 3 + 1, 0);
    out.resize(WideCharToMultiByte(CP_UTF8, 0, text.data(), static_cast<int>(text.size()), out.data(), static_cast<int>(out.size()), nullptr, nullptr));
    return out;
}
Settings kept() { return Preferences(folder->profile).current(); }
// Uma fala inteira pela janela, até o texto e a revisão terminarem.
bool speak(const char* what, bool reviewed, bool keep = false) {
    const int before = opened, reviews = static_cast<int>(created(review_exe));
    played = false;
    press(start);
    CHECK(until([&] { return opened == before + 1 && played.load(); }, 60000));
    Sleep(100);
    const auto stopped = Clock::now();
    press(pause);
    CHECK(until([] { return !scene().text.empty() && scene().mood != Mood::recording && scene().mood != Mood::transcribing; }, 60000));
    const double text = seconds(stopped);
    CHECK(until([] { return scene().mood == Mood::paused; }, 90000));
    std::printf("%s: texto em %.2f s, tudo em %.2f s, revisor %s\n", what, text, seconds(stopped), living(review_exe) ? "na memória" : "fora");
    CHECK(living(review_exe) == reviewed && (reviewed || static_cast<int>(created(review_exe)) == reviews));
    if (keep) return true;
    press(cancel);
    return resting();
}
bool cycle(const fs::path& engine, const fs::path& reviewer) {
    write_bytes(folder->file(Store::settings), third({{"engine", json(engine)}, {"reviewer", json(reviewer)}}));
    const auto empty = busy_mib();
    adjust = [](Shell& shell) {
        shell.memory = available_memory;
        shell.source = [] { ++opened; return std::make_unique<Player>(voice, played); };
    };
    Opened app;
    auto since = Clock::now();
    CHECK(until([] { return shows(L"| Turbo |") && shows(L"| Repouso |"); }, 120000));
    std::printf("primeira conferência do motor de fala: %.1f s\n", seconds(since));
    CHECK(panel(speaking));
    since = Clock::now();
    CHECK(panes::press(model) && until([] { return panes::on(model); }) && until([] { return !kept().reviewer.seal.empty(); }, 120000));
    std::printf("primeira conferência do revisor: %.1f s\n", seconds(since));
    // Carregar os dois, sem abrir a fonte.
    since = Clock::now();
    CHECK(choose(L'c') && until([] { return living(speech_exe); }) && until([] { return look_at_menu().has(L"Liberar modelos"); }, 60000));
    Sleep(6000);
    std::printf("carregados pelo menu: %llu MiB na placa, eram %llu, fala %d, revisor %d, fonte aberta %d vezes\n", busy_mib(), empty, living(speech_exe), living(review_exe), opened.load());
    CHECK(!opened);
    CHECK(speak("com o modelo", true) && speak("com o modelo, de novo", true));
    const auto both = busy_mib();
    // Direto desliga o revisor e devolve a memória.
    since = Clock::now();
    CHECK(panel(speaking) && panes::press(direct) && until([] { return panes::on(direct); }) && until([] { return !living(review_exe); }, 15000));
    const double left = seconds(since);
    Sleep(1000);
    std::printf("Direto nos painéis: revisor saiu em %.2f s, placa de %llu para %llu MiB\n", left, both, busy_mib());
    CHECK(speak("em Direto", false));
    // De volta ao modelo, e a estrela suspende.
    CHECK(panes::press(model) && until([] { return panes::on(model); }) && speak("religado", true, true));
    since = Clock::now();
    ask(Command::rules);
    CHECK(until([] { return !living(review_exe); }, 15000) && until([] { return panes::says(L"Suspendeu Regras e modelo"); }));
    std::printf("estrela suspensa: revisor saiu em %.2f s, e os painéis dizem\n", seconds(since));
    press(cancel);
    CHECK(resting() && speak("com a estrela suspensa", false));
    CHECK(app.close() && until(exited, 20000));
    Sleep(1000);
    std::printf("no fim: %llu MiB na placa\n", busy_mib());
    return true;
}
} // namespace

// Quem chama cria a área de trabalho. Na tela em uso, não abre nada.
int wmain(int argc, wchar_t** argv) {
    setvbuf(stdout, nullptr, _IONBF, 0);
    if (argc != 4) return 2;
    wchar_t place[128]{};
    if (!GetUserObjectInformationW(GetThreadDesktop(GetCurrentThreadId()), UOI_NAME, place, sizeof(place), nullptr) || !_wcsicmp(place, L"Default")) {
        std::printf("abra em uma área de trabalho própria\n");
        return 3;
    }
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    voice = upsample(load_pcm(argv[3]));
    Folder mine;
    folder = &mine;
    const bool ok = cycle(argv[1], argv[2]);
    std::printf("%s\n", ok ? "aprovado" : "reprovado");
    return ok ? 0 : 1;
}
