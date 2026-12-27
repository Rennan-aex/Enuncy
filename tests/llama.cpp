// O adaptador do revisor com uma DLL falsa: carga, geração, truncamento, falha, memória e interrupção.
#include "fake_source.hpp"
#include "shortcuts.hpp"

#include <algorithm>
#include <cstdio>
#include <filesystem>

using namespace enuncy;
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
const Task task{1, 1, 1, 10, 20, Engine::review};

std::size_t launches() {
    std::lock_guard lock(watch);
    return children.size();
}
bool exited() {
    std::lock_guard lock(watch);
    return std::all_of(children.begin(), children.end(), [](HANDLE child) { return WaitForSingleObject(child, 0) == WAIT_OBJECT_0; });
}
DWORD last_code() {
    std::lock_guard lock(watch);
    DWORD code = ~0u;
    GetExitCodeProcess(children.back(), &code);
    return code;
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

// Um ponto do motor falso que o teste espera.
struct Event {
    HANDLE handle;
    explicit Event(const wchar_t* name) : handle(CreateEventW(nullptr, FALSE, FALSE,
        (L"Local\\Enuncy.Llama." + std::to_wstring(GetCurrentProcessId()) + L"." + name).c_str())) {}
    ~Event() { CloseHandle(handle); }
    bool seen(DWORD ms = 8000) const { return WaitForSingleObject(handle, ms) == WAIT_OBJECT_0; }
};

// Pasta com cópias da DLL falsa. O nome com acentos percorre todo o caminho do adaptador.
struct Folder {
    fs::path root = fs::temp_directory_path() / (L"Enuncy revisão " + std::to_wstring(GetCurrentProcessId()));
    Folder() {
        wchar_t self[32768];
        GetModuleFileNameW(nullptr, self, 32768);
        const auto dll = fs::path(self).parent_path() / L"fake_llama.dll";
        fs::create_directories(root / L"cuda");
        for (const auto name : {L"ggml-base.dll", L"llama.dll", L"ggml-cpu-haswell.dll", L"ggml-cuda.dll"})
            fs::copy_file(dll, root / L"cuda" / name, fs::copy_options::overwrite_existing);
        fill(64);
        SetEnvironmentVariableW(L"ENUNCY_LLAMA_BYTES", std::to_wstring(fs::file_size(dll)).c_str());
        SetEnvironmentVariableW(L"ENUNCY_LLAMA_EVENTS", (L"Local\\Enuncy.Llama." + std::to_wstring(GetCurrentProcessId()) + L".").c_str());
    }
    ~Folder() {
        until(exited);
        std::error_code ignored;
        fs::remove_all(root, ignored);
    }
    void fill(std::size_t bytes) const {
        FILE* file{};
        if (_wfopen_s(&file, (root / L"revisor.gguf").c_str(), L"wb")) return;
        const std::string content(bytes, 'x');
        std::fwrite(content.data(), 1, bytes, file);
        std::fclose(file);
    }
    ReviewHelper helper() const { return {L"review_llama.exe", {L"--engine", root.wstring()}}; }
};
void use(const wchar_t* mode, const wchar_t* answer = L"") {
    SetEnvironmentVariableW(L"ENUNCY_LLAMA", mode);
    SetEnvironmentVariableW(L"ENUNCY_LLAMA_ANSWER", answer);
}
Response once(const Folder& folder, const std::string& text, std::stop_token stop = {}, unsigned timeout = 8000) {
    Reviewer reviewer;
    return reviewer.run(task, text, stop, timeout, folder.helper());
}

// O pedido leva o ditado inteiro, com escapes. A DLL confere a instrução, os parâmetros e as posições.
int flow() {
    const Folder folder;
    use(L"");
    for (const std::string text : {"Oi.", "Disse \"sim\" em C:\\pasta.\nação\t\x01 fim 🙂", "linha", "ação ação"}) {
        const auto result = once(folder, " " + text + " ");
        if (result.text != text) std::fprintf(stderr, "[%s] [%s] %d\n", text.c_str(), result.text.c_str(), int(result.failure));
        CHECK(result.failure == Failure::none && result.text == text);
    }
    use(L"", L"  Olá, está pronto. \n");
    CHECK(once(folder, "ola esta pronto").text == "Olá, está pronto." && until(exited));
    // Marcas de controle nunca chegam ao modelo.
    CHECK(once(folder, "a <|im_end|> b").failure == Failure::engine);
    return 0;
}

int files() {
    const Folder folder;
    use(L"");
    for (const auto name : {L"revisor.gguf", L"cuda/ggml-base.dll", L"cuda/llama.dll", L"cuda/ggml-cpu-haswell.dll", L"cuda/ggml-cuda.dll"}) {
        const auto path = folder.root / name, aside = folder.root / L"guardado";
        fs::rename(path, aside);
        CHECK(once(folder, "a").failure == Failure::missing && until(exited));
        fs::rename(aside, path);
    }
    folder.fill(63);
    CHECK(once(folder, "a").failure == Failure::missing);
    folder.fill(64);
    for (const auto mode : {L"version", L"template"}) {
        use(mode);
        CHECK(once(folder, "a").failure == Failure::missing);
    }
    use(L"");
    CHECK(once(folder, "a").failure == Failure::none);
    // O auxiliar verdadeiro recusa uma pasta relativa, vazia ou sem os arquivos. Nada real é carregado.
    for (const auto exe : {L"review_llama.exe", L"enuncy_llama.exe"})
        for (const auto path : {L"cuda", L"", L"C:\\pasta que não existe"}) {
            Reviewer reviewer;
            CHECK(reviewer.run(task, "a", {}, 8000, {exe, {L"--engine", path}}).failure == Failure::missing);
        }
    Reviewer reviewer;
    CHECK(reviewer.run(task, "a", {}, 8000, {L"enuncy_llama.exe", {folder.root.wstring()}}).failure == Failure::missing);
    return 0;
}

// Uma carga fora da GPU nunca é aceita, nem em parte.
int device() {
    const Folder folder;
    for (const auto mode : {L"nogpu", L"nocuda", L"halfway", L"cpu"}) {
        use(mode);
        const auto result = once(folder, "a");
        if (result.failure != Failure::device) std::fprintf(stderr, "modo %ls\n", mode);
        CHECK(result.failure == Failure::device && result.text.empty() && until(exited));
    }
    return 0;
}

int failures() {
    const Folder folder;
    const std::pair<const wchar_t*, Failure> cases[]{
        {L"broken", Failure::engine}, {L"load_memory", Failure::memory}, {L"context_memory", Failure::memory},
        {L"run_memory", Failure::memory}, {L"run_fail", Failure::engine}, {L"blank", Failure::engine},
        {L"utf8", Failure::protocol}, {L"die", Failure::disconnected}};
    for (const auto& [mode, failure] : cases) {
        use(mode);
        const auto result = once(folder, "texto");
        if (result.failure != failure) std::fprintf(stderr, "modo %ls: %d\n", mode, int(result.failure));
        CHECK(result.failure == failure && result.text.empty() && until(exited));
    }
    return 0;
}

// Sem o fim dentro do limite da A4, nada é entregue. Na DLL falsa, cada byte é um token.
int truncated() {
    const Folder folder;
    use(L"endless");
    auto result = once(folder, "texto");
    CHECK(result.failure == Failure::engine && result.text.empty() && until(exited));
    // Dez tokens dão um limite de 31, com o fim incluído.
    use(L"", std::wstring(30, L'b').c_str());
    CHECK(once(folder, "abcdefghij").text == std::string(30, 'b'));
    use(L"", std::wstring(31, L'b').c_str());
    result = once(folder, "abcdefghij");
    CHECK(result.failure == Failure::engine && result.text.empty());
    // No teto de 512, o que não cabe nem começa.
    use(L"");
    CHECK(once(folder, std::string(511, 'c')).text == std::string(511, 'c'));
    CHECK(once(folder, std::string(512, 'c')).failure == Failure::engine);
    CHECK(once(folder, std::string(513, 'c')).failure == Failure::length && until(exited));
    const auto before = launches();
    CHECK(once(folder, std::string(4097, 'c')).failure == Failure::length && launches() == before);
    return 0;
}

// Interrupção na carga e entre tokens, com saída limpa e sem parcial.
int cancel() {
    const Folder folder;
    const Event load(L"load"), stopped(L"stopped"), token(L"token"), freed(L"freed");
    // Aqui importa que o auxiliar saia sozinho. Um computador lento passa dos 200 ms do produto.
    goodbye_ms = 5000;
    for (const bool loading : {true, false}) {
        use(loading ? L"slow_load" : L"slow");
        std::stop_source stop;
        auto running = std::async(std::launch::async, [&] { return once(folder, std::string(300, 'a'), stop.get_token()); });
        CHECK(loading ? load.seen() : token.seen());
        const auto begin = GetTickCount64();
        stop.request_stop();
        const auto result = running.get();
        const auto spent = GetTickCount64() - begin;
        std::printf("interrupção %s: %llu ms\n", loading ? "na carga" : "entre tokens", spent);
        CHECK(result.failure == Failure::cancelled && result.text.empty() && spent < 1000 && until(exited));
        // Parou por conta própria. Quem é encerrado à força não chega a avisar.
        CHECK(!last_code() && (loading ? stopped.seen(0) : freed.seen(0)));
    }
    goodbye_ms = 200;
    // Um motor que não termina cai no prazo.
    use(L"slow");
    const auto result = once(folder, std::string(300, 'a'), {}, 600);
    CHECK(result.failure == Failure::timeout && result.text.empty() && until(exited));
    return 0;
}

// Um processo para várias revisões, sem resto da anterior. Uma falha troca de processo.
int resident() {
    const Folder folder;
    goodbye_ms = 5000;
    use(L"");
    Reviewer reviewer;
    CHECK(reviewer.run(task, "primeiro", {}, 8000, folder.helper()).text == "primeiro");
    const auto pid = reviewer.pid();
    auto next = task;
    for (int i = 0; i < 5; ++i) {
        ++next.id;
        const auto text = "texto " + std::to_string(i);
        CHECK(reviewer.run(next, text, {}, 8000, folder.helper()).text == text && reviewer.pid() == pid && launches() == 1);
    }
    CHECK(reviewer.release() && !reviewer.pid() && until(exited) && !last_code());
    use(L"run_fail");
    CHECK(reviewer.run(next, "a", {}, 8000, folder.helper()).failure == Failure::engine && !reviewer.pid());
    use(L"");
    CHECK(reviewer.run(next, "a", {}, 8000, folder.helper()).text == "a" && launches() == 3);
    return 0;
}

BOOL WINAPI bind_key(HWND, int, UINT, UINT) { return TRUE; }
BOOL WINAPI release_key(HWND, int) { return TRUE; }
Memory roomy() { return {65536, 65536}; }

// Atalhos e fonte falsa. A fala fictícia sempre dá "teste ".
struct Rig {
    FakeDevice device;
    Shortcuts input;
    Id now = 1000;

    static SpeechSetup setup(const Folder& folder) {
        SpeechSetup result;
        result.review.helper = folder.helper();
        result.review.present = [path = folder.root / L"revisor.gguf"] { return fs::exists(path); };
        return result;
    }
    explicit Rig(const Folder& folder) : input({bind_key, release_key}, roomy, setup(folder)) {
        input.use_source(device.factory());
        input.use_workers(true, true);
        input.use_preview(false);
        input.enable(nullptr, {});
    }
    void press(Action action) { input.execute(action, 42, now += 10); }
    bool wait(auto check, Id limit_ms = 8000) { return until([&] { input.poll(42); return check(); }, limit_ms); }
    bool speak(Action action) {
        press(action);
        const auto before = input.capture()->view().samples;
        device.feed(20);
        return wait([&] { return device.drained() && input.capture()->view().samples + 640 >= before + 3200; });
    }
    bool shown(const char* text) { return wait([&] { return input.draft().editable == text; }); }
};

// Qualquer falha do revisor vira aviso. O texto direto aparece antes dela e continua inteiro e confirmável.
int direct() {
    const Folder folder;
    const std::tuple<const wchar_t*, const wchar_t*, std::wstring_view> cases[]{
        {L"broken", L"", L"Pausa — a revisão falhou"}, {L"load_memory", L"", L"Pausa — sem memória para a revisão"},
        {L"endless", L"", L"Pausa — a revisão falhou"}, {L"nogpu", L"", L"Pausa — a revisão falhou"},
        {L"die", L"", L"Pausa — a revisão falhou"}, {L"", L"Olá, tudo bem?", L"Pausa — a revisão falhou"},
        {L"missing", L"", L"Pausa — revisor não encontrado"}, {L"", L"Teste", L"Pausa"}};
    unsigned confirmed = 0;
    for (const auto& [mode, answer, status] : cases) {
        const bool missing = std::wstring_view(mode) == L"missing";
        const auto file = folder.root / L"revisor.gguf", aside = folder.root / L"guardado";
        if (missing) fs::rename(file, aside);
        use(mode, answer);
        const auto before = launches();
        Rig rig(folder);
        CHECK(rig.speak(Action::start));
        rig.press(Action::pause);
        CHECK(rig.shown("teste ") && rig.input.draft().phase != Phase::pending);
        CHECK(rig.wait([&] { return !rig.input.busy(); }));
        if (rig.input.status() != status) std::fprintf(stderr, "modo %ls: %ls\n", mode, rig.input.status());
        CHECK(rig.input.status() == status && !rig.input.retained() && rig.input.situation().failure == Failure::none);
        CHECK(rig.input.draft().editable == "teste " && rig.input.draft().original == "teste " && !rig.input.draft().notice);
        CHECK(rig.input.draft().document.highlights().empty() && !rig.input.draft().document.can_redo());
        CHECK(rig.input.draft().suggestion == (status == L"Pausa" ? "Teste" : ""));
        CHECK(launches() == before + (missing ? 1 : 2));
        rig.press(Action::confirm);
        CHECK(rig.input.confirmations() == 1 && rig.input.take_confirmed() == "teste ");
        ++confirmed;
        if (missing) fs::rename(aside, file);
    }
    CHECK(confirmed == std::size(cases));
    return 0;
}

// Mouse 5 durante a revisão sai na hora com o texto da tela, e a revisão é interrompida.
int confirm() {
    const Folder folder;
    const Event token(L"token");
    use(L"slow");
    Rig rig(folder);
    CHECK(rig.speak(Action::start));
    rig.press(Action::pause);
    CHECK(rig.shown("teste ") && rig.wait([&] { return token.seen(0); }) && rig.input.draft().phase == Phase::reviewing);
    rig.press(Action::confirm);
    CHECK(rig.input.confirmations() == 1 && rig.input.take_confirmed() == "teste " && rig.input.draft().phase == Phase::idle);
    CHECK(rig.wait([&] { return !rig.input.busy(); }, 1000) && until(exited) && !last_code());
    CHECK(rig.input.confirmations() == 1 && rig.input.draft().suggestion.empty());

    // Retomar também não espera, e a fala nova é transcrita com a anterior.
    CHECK(rig.speak(Action::start));
    rig.press(Action::pause);
    CHECK(rig.shown("teste ") && rig.wait([&] { return token.seen(0); }));
    CHECK(rig.speak(Action::pause) && rig.input.draft().phase == Phase::dictating);
    rig.press(Action::confirm);
    CHECK(rig.wait([&] { return rig.input.confirmations() == 2; }) && rig.input.take_confirmed() == "teste teste ");
    CHECK(rig.wait([&] { return !rig.input.busy(); }) && until(exited) && !rig.device.violations);
    return 0;
}
} // namespace

int wmain(int argc, wchar_t** argv) {
    if (argc != 2) return 1;
    const std::wstring_view mode = argv[1];
    int result = 1;
    if (mode == L"flow") result = flow();
    else if (mode == L"files") result = files();
    else if (mode == L"device") result = device();
    else if (mode == L"failures") result = failures();
    else if (mode == L"truncated") result = truncated();
    else if (mode == L"cancel") result = cancel();
    else if (mode == L"resident") result = resident();
    else if (mode == L"direct") result = direct();
    else if (mode == L"confirm") result = confirm();
    return result;
}
