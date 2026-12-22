#include "fake_source.hpp"
#include "protocol.hpp"
#include "shortcuts.hpp"

#include <algorithm>
#include <cstdio>
#include <filesystem>

using namespace enuncy;
using namespace enuncy::ipc;
#define CHECK(expr) do { if (!(expr)) { \
    std::fprintf(stderr, "falha na linha %d: %s\n", __LINE__, #expr); return __LINE__; } } while (false)

namespace enuncy {
std::wstring fixture;
std::mutex watch;
std::vector<HANDLE> children;
void observe(HANDLE process) {
    HANDLE copy{};
    DuplicateHandle(GetCurrentProcess(), process, GetCurrentProcess(), &copy, 0, FALSE, DUPLICATE_SAME_ACCESS);
    std::lock_guard lock(watch);
    children.push_back(copy);
}
void before_payload() {}
}

namespace {
namespace fs = std::filesystem;
constexpr std::size_t frame = Pcm{}.size();
const Task speech{1, 1, 1, 10, 20, Engine::speech};

bool exited() {
    std::lock_guard lock(watch);
    return std::all_of(children.begin(), children.end(),
        [](HANDLE child) { return WaitForSingleObject(child, 0) == WAIT_OBJECT_0; });
}
template<class Check>
bool until(Check check, Id limit_ms = 8000) {
    const auto end = GetTickCount64() + limit_ms;
    while (!check()) {
        if (GetTickCount64() > end) return false;
        Sleep(1);
    }
    return true;
}

// Pasta do motor com cópias da DLL falsa. O nome com acentos percorre todo o caminho do adaptador.
struct Folder {
    fs::path root = fs::temp_directory_path() /
        (L"Enuncy ação " + std::to_wstring(GetCurrentProcessId()));
    Folder() {
        wchar_t self[32768];
        GetModuleFileNameW(nullptr, self, 32768);
        const auto dll = fs::path(self).parent_path() / L"fake_whisper.dll";
        fs::create_directories(root / L"cuda");
        for (const auto name : {L"ggml-base.dll", L"ggml.dll", L"whisper.dll", L"ggml-cpu-haswell.dll",
                                L"ggml-cuda.dll"})
            fs::copy_file(dll, root / L"cuda" / name, fs::copy_options::overwrite_existing);
        fill(L"modelo.bin", 32);
        fill(L"vad.bin", 16);
        SetEnvironmentVariableW(L"ENUNCY_FAKE_BYTES", std::to_wstring(fs::file_size(dll)).c_str());
        use(root);
    }
    ~Folder() {
        until(exited);
        std::error_code ignored;
        fs::remove_all(root, ignored);
    }
    static void use(const fs::path& path) { SetEnvironmentVariableW(L"ENUNCY_ENGINE_DIR", path.c_str()); }
    void fill(const wchar_t* name, std::size_t bytes) const {
        FILE* file{};
        if (_wfopen_s(&file, (root / name).c_str(), L"wb")) return;
        const std::string content(bytes, 'x');
        std::fwrite(content.data(), 1, bytes, file);
        std::fclose(file);
    }
};

void use(const wchar_t* mode, const wchar_t* vad = L"") {
    fixture = L"whisper";
    SetEnvironmentVariableW(L"ENUNCY_FAKE", mode);
    SetEnvironmentVariableW(L"ENUNCY_VAD", vad);
}

// Voz alta entre os quadros 40 e 60 de 100, ou em todo o trecho.
Audio sound(bool all = false) {
    std::vector<std::int16_t> audio(100 * frame);
    for (std::size_t i = 0; i < audio.size(); ++i)
        audio[i] = static_cast<std::int16_t>(all || (i >= 40 * frame && i < 60 * frame) ? 8000 + i % 499 : i % 499);
    return std::make_shared<const std::vector<std::int16_t>>(std::move(audio));
}
// O que a DLL falsa responde se recebeu cada amostra e os parâmetros de A6.
std::string heard(const Audio& audio, const char* ending) {
    std::int64_t sum = 0;
    for (std::size_t i = 0; i < audio->size(); ++i) sum += std::int64_t{(*audio)[i]} * std::int64_t(i % 7 + 1);
    return "ação " + std::to_string(audio->size()) + " " + std::to_string(sum) + " A6 " + ending + " ";
}
Response run(const Audio& audio, bool whole = false) {
    auto task = speech;
    task.whole = whole;
    return run_worker(task, "", {}, 8000, audio);
}

// Áudio, parâmetros e texto conferidos, com mensagens soltas do motor fora do canal.
int flow() {
    const Folder folder;
    const auto audio = sound();
    use(L"");
    auto result = run(audio);
    CHECK(result.failure == Failure::none && result.text == heard(audio, "corte"));
    // Sem o corte interno, o trecho segue inteiro.
    use(L"", L"whole");
    CHECK(run(audio).text == heard(audio, "inteiro"));
    // Dispensar o detector também dispensa o corte.
    use(L"");
    result = run(audio, true);
    CHECK(result.failure == Failure::none && result.text == heard(audio, "inteiro") && exited());
    return 0;
}

// Falta ou troca de qualquer arquivo impede a carga.
int files() {
    const auto audio = sound();
    {
        const Folder folder;
        use(L"");
        for (const auto name : {L"modelo.bin", L"vad.bin", L"cuda/whisper.dll", L"cuda/ggml-cuda.dll"}) {
            const auto path = folder.root / name, aside = folder.root / L"guardado";
            fs::rename(path, aside);
            CHECK(run(audio).failure == Failure::missing && exited());
            fs::rename(aside, path);
        }
        folder.fill(L"modelo.bin", 31);
        CHECK(run(audio).failure == Failure::missing && exited());
        folder.fill(L"modelo.bin", 32);
        use(L"version");
        CHECK(run(audio).failure == Failure::missing && exited());
        use(L"");
        CHECK(run(audio).failure == Failure::none);
        for (const wchar_t* path : {L"", L"cuda", L"C:\\pasta que não existe"}) {
            Folder::use(path);
            CHECK(run(audio).failure == Failure::missing && exited());
        }
    }
    // O auxiliar verdadeiro, sem os artefatos, informa a ausência. Nada real é carregado.
    fixture = L"real";
    Folder::use(L"");
    CHECK(run(audio).failure == Failure::missing && exited());
    return 0;
}

// Carga em CPU nunca passa por GPU, mesmo com sucesso informado.
int device() {
    const Folder folder;
    const auto audio = sound();
    for (const auto mode : {L"nogpu", L"nocuda", L"fallback", L"halfway"}) {
        use(mode);
        const auto result = run(audio);
        if (result.failure != Failure::device) std::fprintf(stderr, "modo %ls\n", mode);
        CHECK(result.failure == Failure::device && result.text.empty() && exited());
    }
    return 0;
}

int failures() {
    const Folder folder;
    const auto audio = sound();
    const std::pair<const wchar_t*, Failure> cases[]{
        {L"broken", Failure::engine}, {L"load_memory", Failure::memory}, {L"run_memory", Failure::memory},
        {L"run_fail", Failure::engine}, {L"blank", Failure::engine}, {L"utf8", Failure::protocol},
        {L"die", Failure::disconnected}};
    for (const auto& [mode, failure] : cases) {
        use(mode);
        const auto result = run(audio);
        if (result.failure != failure) std::fprintf(stderr, "modo %ls: %d\n", mode, int(result.failure));
        CHECK(result.failure == failure && result.text.empty() && exited());
    }
    return 0;
}

// Prévia interrompida entre passos, sem deixar contexto no bruto.
int preview() {
    const Folder folder;
    const auto audio = sound();
    use(L"");
    Transcriber ready;
    CHECK(ready.launch());
    const auto window = [&](Id sequence) { return PreviewWindow{{1, 1, 10, sequence}, audio}; };
    std::string text;
    Id sequence = 0;
    // Durante a carga a resposta vem vazia.
    CHECK(until([&] { return ready.preview(window(++sequence), {}, {}, text) != Failure::none || !text.empty(); }));
    CHECK(text == heard(audio, "inteiro"));
    CHECK(ready.preview(window(++sequence), {}, {}, text) == Failure::none && text == heard(audio, "inteiro"));
    auto result = ready.run(speech, {}, 8000, audio);
    CHECK(result.failure == Failure::none && result.text == heard(audio, "corte") && exited());

    use(L"slow");
    CHECK(ready.launch());
    std::stop_source pause;
    std::jthread stopper([&] { Sleep(1500); pause.request_stop(); });
    const auto begin = GetTickCount64();
    auto failure = Failure::none;
    while (!pause.stop_requested() && failure == Failure::none)
        failure = ready.preview(window(++sequence), pause.get_token(), {}, text);
    CHECK(failure == Failure::none && text.empty() && GetTickCount64() - begin < 2400);
    // O mesmo processo transcreve depois da interrupção.
    result = ready.run(speech, {}, 8000, audio);
    CHECK(result.failure == Failure::none && result.text == heard(audio, "corte") && children.size() == 2 && exited());
    return 0;
}

int detector() {
    const Folder folder;
    use(L"");
    const auto quiet = std::make_shared<const std::vector<std::int16_t>>(100 * frame);
    auto result = run(quiet);
    CHECK(result.failure == Failure::none && result.silent && result.text.empty());
    // O último quadro do detector passa do fim do trecho.
    const auto all = sound(true);
    CHECK(all->size() % 512);
    result = run(all);
    CHECK(result.failure == Failure::none && result.text == heard(all, "inteiro"));
    for (const auto mode : {L"novad", L"vad_fail"}) {
        use(mode);
        CHECK(run(sound()).failure == Failure::detector && exited());
        // O pedido explícito ainda recupera o trecho.
        CHECK(run(sound(), true).failure == Failure::none && exited());
    }
    return 0;
}

BOOL WINAPI bind_key(HWND, int, UINT, UINT) { return TRUE; }
BOOL WINAPI release_key(HWND, int) { return TRUE; }

std::atomic<Id> ram_left, vram_left;
Memory simulated_free() { return {ram_left.load(), vram_left.load()}; }

// Cada perfil medido recusa 1 MiB abaixo do pico e aceita no limite. Sem picos, nada carrega.
int profile() {
    const Folder folder;
    use(L"");
    std::size_t expected = 0;
    for (const auto& measured : {turbo_profile, large_profile, MemoryProfile{}}) {
        const Id ram = ram_floor + measured.speech.ram.value_or(1 << 20), vram = vram_floor + measured.speech.vram.value_or(1 << 20);
        FakeDevice device;
        Shortcuts input{{bind_key, release_key}, simulated_free, measured};
        input.use_source(device.factory());
        input.use_workers(false, true);
        input.enable(nullptr, {});
        ram_left = ram - 1;
        vram_left = vram;
        input.execute(Action::start, 42, 100);
        device.feed(20, {0.5f});
        CHECK(until([&] { input.poll(42); return device.drained() && input.capture()->view().samples >= 2880; }));
        const auto refused = [&] {
            return until([&] { input.poll(42); return !input.busy(); }) && input.retained() && children.size() == expected &&
                std::wstring_view(input.status()) == L"Sem margem de memória — repita ou descarte o trecho";
        };
        input.execute(Action::pause, 42, 200);
        CHECK(refused());
        ram_left = ram;
        vram_left = vram - 1;
        input.execute(Action::pause, 42, 300);
        CHECK(refused());
        vram_left = vram;
        input.execute(Action::pause, 42, 400);
        if (measured.speech.ram) {
            CHECK(until([&] { input.poll(42); return !input.busy(); }) && !input.retained() && children.size() == ++expected);
            CHECK(input.draft().original.starts_with("ação 3200 "));
        } else {
            CHECK(refused());
        }
        CHECK(exited() && device.closed());
    }
    return 0;
}
} // namespace

int wmain(int argc, wchar_t** argv) {
    CHECK(argc == 2);
    const std::wstring_view mode = argv[1];
    int result = 1;
    if (mode == L"flow") result = flow();
    else if (mode == L"files") result = files();
    else if (mode == L"device") result = device();
    else if (mode == L"failures") result = failures();
    else if (mode == L"preview") result = preview();
    else if (mode == L"detector") result = detector();
    else if (mode == L"profile") result = profile();
    for (const auto child : children) CloseHandle(child);
    return result;
}
