// Modo local explícito com a janela real, processos reais, a DLL falsa e a fonte falsa.
#include "fake_source.hpp"
#include "host.hpp"
#include "local.hpp"
#include "scene.hpp"
#include "settings.hpp"

#include <algorithm>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <map>

using namespace enuncy;
#define CHECK(expr) do { if (!(expr)) { std::fprintf(stderr, "falha na linha %d: %s\n[%ls]\n", \
    __LINE__, #expr, seen().c_str()); return false; } } while (false)

namespace enuncy {
std::wstring fixture;
std::mutex watch;
std::vector<HANDLE> children;
std::vector<std::wstring> images;
void observe(HANDLE process) {
    HANDLE copy{};
    DuplicateHandle(GetCurrentProcess(), process, GetCurrentProcess(), &copy, 0, FALSE, DUPLICATE_SAME_ACCESS);
    wchar_t path[32768]{};
    DWORD size = 32768;
    QueryFullProcessImageNameW(process, 0, path, &size);
    std::lock_guard lock(watch);
    children.push_back(copy);
    images.push_back(std::filesystem::path(path).filename().wstring());
}
void before_payload() {}
}

namespace {
namespace fs = std::filesystem;
enum { start, pause, confirm, cancel };
constexpr auto absent_start = L"Motor de fala ausente — retome ou cancele";

std::string_view scenario;
FakeDevice device;
std::atomic<HWND> tray = nullptr;
std::atomic<bool> hidden = false, invalid = false;
std::atomic<int> confirmations = 0;
std::atomic<Id> ram_left = 8192, vram_left = 8192;
std::mutex text_mutex;
std::wstring last;
std::atomic<HWND> editor = nullptr;
std::atomic<int> uncovered = 0;
std::atomic<bool> destroy = false;

std::wstring seen() {
    std::lock_guard lock(text_mutex);
    return last;
}
bool shows(const wchar_t* part) { return seen().find(part) != std::wstring::npos; }
// O bruto vem depois de uma linha vazia. A prévia nunca usa esse lugar.
std::wstring transcript() {
    const auto text = seen();
    const auto at = text.find(L"\n\n");
    return at == text.npos ? std::wstring{} : text.substr(at + 2);
}

Memory simulated_free() { return {ram_left.load(), vram_left.load()}; }
// A janela da frente. O destino de sempre é a 42.
std::atomic<HWND> facing = reinterpret_cast<HWND>(42);
HWND WINAPI foreground() { return facing; }
// O que a janela do editor recebeu, com uma consulta por cima se o teste pedir.
Scene staged;
// A despedida chega à janela uma vez só. Procurar por ela em intervalos poderia perdê-la.
Scene parting;
std::atomic<bool> asking = false;
void stage(Scene& scene) {
    if (asking && scene.text.size() > 3) {
        scene.marks = {{{0, 3}, true}};
        scene.consult = Consult{0, L"Atenção: teste", L"original"};
    }
    std::lock_guard lock(text_mutex);
    staged = scene;
    if (scene.mood == Mood::done) parting = scene;
}
Scene scene() {
    std::lock_guard lock(text_mutex);
    return staged;
}
BOOL WINAPI bind_key(HWND, int, UINT, UINT) { return TRUE; }
BOOL WINAPI release_key(HWND, int) { return TRUE; }
UINT WINAPI register_message(LPCWSTR) { return WM_APP + 50; }
BOOL WINAPI notify(DWORD action, PNOTIFYICONDATAW icon) {
    if (action == NIM_SETVERSION) tray = icon->hWnd;
    return TRUE;
}
BOOL WINAPI indicate(HWND window, LPCWSTR text) {
    if (hidden) return FALSE;
    const std::wstring_view view(text);
    // O texto direto nunca aparece com o microfone aberto nem em repouso.
    for (const auto state : {L"| Gravando", L"| Abrindo microfone |", L"| Finalizando captura |", L"| Repouso |"})
        if (view.find(state) != view.npos && view.find(L"\n\n") != view.npos) invalid = true;
    if (const auto at = view.find(L"Confirmações: "); at != view.npos) confirmations = _wtoi(text + at + 14);
    // O microfone nunca fica aberto por duas atualizações com a janela fora da tela.
    static int unseen = 0;
    unseen = view.find(L"| Gravando") != view.npos && !IsWindowVisible(window) ? unseen + 1 : 0;
    if (unseen > 1) ++uncovered;
    if (window) editor = window;
    // O aviso continua dizendo que deu certo. Quem percebe a falta é a própria janela.
    if (destroy) {
        if (window && IsWindow(window)) DestroyWindow(window);
        return TRUE;
    }
    {
        std::lock_guard lock(text_mutex);
        last = view;
    }
    return SetWindowTextW(window, text);
}

template<class Check>
bool until(Check check, Id limit_ms = 10000) {
    const auto end = GetTickCount64() + limit_ms;
    while (!check()) {
        if (GetTickCount64() > end) return false;
        Sleep(2);
    }
    return true;
}
bool exited() {
    std::lock_guard lock(watch);
    return std::all_of(children.begin(), children.end(),
        [](HANDLE child) { return WaitForSingleObject(child, 0) == WAIT_OBJECT_0; });
}
std::size_t created(const wchar_t* image = nullptr) {
    std::lock_guard lock(watch);
    return image ? std::count(images.begin(), images.end(), image) : images.size();
}
// Só a geração vigente do mapa aceita a mensagem interna de atalho.
void press(unsigned action) {
    for (WPARAM generation = 0; generation < 32; ++generation)
        PostMessageW(tray, WM_APP + 2, generation << 8 | action, reinterpret_cast<LPARAM>(foreground()));
}

struct Folder {
    fs::path root = fs::temp_directory_path() / (L"Enuncy modo ação " + std::to_wstring(GetCurrentProcessId()));
    Folder() {
        wchar_t self[32768];
        GetModuleFileNameW(nullptr, self, 32768);
        const auto dll = fs::path(self).parent_path() / L"fake_whisper.dll";
        fs::create_directories(root / L"cuda");
        for (const auto name : {L"ggml-base.dll", L"ggml.dll", L"whisper.dll", L"ggml-cpu-haswell.dll", L"ggml-cuda.dll"})
            fs::copy_file(dll, root / L"cuda" / name, fs::copy_options::overwrite_existing);
        fill(L"modelo.bin", 32);
        fill(L"vad.bin", 16);
        SetEnvironmentVariableW(L"ENUNCY_FAKE_BYTES", std::to_wstring(fs::file_size(dll)).c_str());
        // Restos de bancada que o modo local deve ignorar.
        SetEnvironmentVariableW(L"ENUNCY_ENGINE_DIR", L"C:\\pasta que não existe");
        SetEnvironmentVariableW(L"ENUNCY_MODEL", L"large");
        SetEnvironmentVariableW(L"ENUNCY_VAD", L"whole");
    }
    ~Folder() {
        until(exited);
        std::error_code ignored;
        fs::remove_all(root, ignored);
    }
    // A pasta do revisor é outra, com DLLs e arquivo próprios.
    void reviewer() const {
        wchar_t self[32768];
        GetModuleFileNameW(nullptr, self, 32768);
        const auto dll = fs::path(self).parent_path() / L"fake_llama.dll";
        fs::create_directories(root / L"revisor" / L"cuda");
        for (const auto name : {L"ggml-base.dll", L"llama.dll", L"ggml-cpu-haswell.dll", L"ggml-cuda.dll"})
            fs::copy_file(dll, root / L"revisor" / L"cuda" / name, fs::copy_options::overwrite_existing);
        fill(L"revisor/revisor.gguf", 64);
        SetEnvironmentVariableW(L"ENUNCY_LLAMA_BYTES", std::to_wstring(fs::file_size(dll)).c_str());
    }
    void fill(const wchar_t* name, std::size_t bytes) const {
        FILE* file{};
        if (_wfopen_s(&file, (root / name).c_str(), L"wb")) return;
        const std::string content(bytes, 'x');
        std::fwrite(content.data(), 1, bytes, file);
        std::fclose(file);
    }
};
Folder* folder = nullptr;

// Um segundo, com voz só no meio.
void speak() {
    device.feed(40, {0.f});
    device.feed(20, {0.5f});
    device.feed(40, {0.f});
}
// O conversor retém o fim do trecho até a fonte fechar.
bool spoken() { return until([] { return device.drained() && shows(L"| Gravando | 00:00,9 |"); }, 4000); }
bool dictate(unsigned action = start) {
    speak();
    const int opens = device.opens;
    press(action);
    return until([&] { return device.opens == opens + 1; }) && spoken();
}
bool paused(const wchar_t* status = L"| Pausa |") {
    return until([&] { return device.closed() && shows(status); });
}
bool quiet() {
    const int attempts = device.attempts, reads = device.reads;
    const auto processes = created();
    Sleep(150);
    return attempts == device.attempts && reads == device.reads && device.closed() && processes == created();
}

// Pasta com espaço e acentos, ambiente de bancada definido, prévia ligada.
bool bundle() {
    CHECK(dictate());
    press(pause);
    CHECK(paused());
    // Todas as amostras, parâmetros de A6 e corte, apesar de ENUNCY_VAD e ENUNCY_MODEL.
    CHECK(transcript().starts_with(L"ação 16000 ") && transcript().ends_with(L" A6 corte "));
    CHECK(created() == 1 && created(L"speech_whisper.exe") == 1 && until(exited));
    CHECK(shows(L"Enuncy LOCAL | Turbo | nada é enviado\nMICROFONE | Pausa |"));
    return true;
}

bool margin() {
    const Id ram = ram_floor + *turbo_profile.speech.ram, vram = vram_floor + *turbo_profile.speech.vram;
    ram_left = ram - 1;
    vram_left = vram;
    const auto refused = L"| Sem margem de memória — repita ou descarte o trecho |";
    CHECK(dictate());
    press(pause);
    CHECK(paused(refused) && !created());
    ram_left = ram;
    vram_left = vram - 1;
    press(pause);
    Sleep(200);
    CHECK(paused(refused) && !created());
    vram_left = vram;
    press(pause);
    CHECK(until([] { return shows(L"| Pausa |"); }) && transcript().starts_with(L"ação 16000 "));
    CHECK(created() == 1 && device.attempts == 1);
    return true;
}

bool files() {
    const auto& root = folder->root;
    const auto aside = root / L"guardado";
    for (const auto name : {L"modelo.bin", L"vad.bin", L"cuda/ggml-base.dll", L"cuda/ggml.dll", L"cuda/whisper.dll",
                            L"cuda/ggml-cpu-haswell.dll", L"cuda/ggml-cuda.dll"}) {
        fs::rename(root / name, aside);
        press(start);
        CHECK(until([] { return shows(absent_start); }));
        // Retomar também confere antes de abrir.
        press(pause);
        CHECK(quiet() && shows(absent_start) && !device.attempts && !created());
        press(cancel);
        CHECK(until([] { return shows(L"| Repouso |"); }));
        fs::rename(aside, root / name);
    }
    folder->fill(L"modelo.bin", 31);
    press(start);
    CHECK(until([] { return shows(absent_start); }) && quiet() && !device.attempts && !created());
    folder->fill(L"modelo.bin", 32);

    // Sem margem para a carga antecipada, o arquivo some antes de o auxiliar nascer na pausa.
    ram_left = 0;
    CHECK(dictate(pause));
    fs::rename(root / L"modelo.bin", aside);
    ram_left = 8192;
    press(pause);
    CHECK(paused(L"| Motor de fala ausente — repita ou descarte o trecho |") && created() == 1);
    fs::rename(aside, root / L"modelo.bin");
    press(pause);
    CHECK(until([] { return shows(L"| Pausa |"); }) && transcript().starts_with(L"ação 16000 "));
    CHECK(device.attempts == 1 && created() == 2);
    return true;
}

bool flow() {
    CHECK(dictate());
    press(pause);
    CHECK(paused() && transcript().starts_with(L"ação 16000 "));
    const auto first = transcript();
    CHECK(dictate(pause) && transcript().empty());
    press(pause);
    CHECK(paused() && until([&] { return transcript().size() > first.size(); }));
    // Dois trechos na ordem, sem contexto do anterior.
    CHECK(transcript() == first + first);
    press(cancel);
    CHECK(until([] { return shows(L"| Repouso |"); }) && transcript().empty() && !confirmations);
    // Um processo por trecho e nenhum revisor.
    CHECK(created() == 2 && created(L"speech_whisper.exe") == 2 && until(exited) && quiet());
    return true;
}

bool confirmation() {
    CHECK(dictate());
    press(pause);
    CHECK(paused());
    for (int i = 0; i < 10; ++i) press(confirm);
    CHECK(until([] { return confirmations == 1 && shows(L"| Repouso |"); }) && transcript().empty());
    // Confirmar durante a gravação também espera o texto.
    CHECK(dictate());
    for (int i = 0; i < 10; ++i) press(confirm);
    CHECK(until([] { return confirmations == 2; }) && quiet() && confirmations == 2);
    CHECK(created() == 2 && created(L"enuncy_review.exe") == 0);
    return true;
}

bool text() {
    SetEnvironmentVariableW(L"ENUNCY_FAKE", L"lines");
    CHECK(dictate());
    press(pause);
    CHECK(paused() && transcript() == L"primeira ação\nsegunda linha ");
    press(cancel);
    CHECK(until([] { return shows(L"| Repouso |"); }) && transcript().empty());
    SetEnvironmentVariableW(L"ENUNCY_FAKE", L"long");
    CHECK(dictate());
    press(pause);
    CHECK(paused());
    // O título leva só o fim, sem partir palavra. A janela rola o texto inteiro.
    const auto shown = transcript();
    CHECK(shown.starts_with(L"… fração ") && shown.ends_with(L" fração fim ") && shown.size() <= 601 && shown.size() > 580);
    return true;
}

bool indicator() {
    CHECK(dictate());
    hidden = true;
    CHECK(until([] { return device.closed(); }) && quiet());
    press(pause);
    CHECK(quiet() && device.attempts == 1);
    hidden = false;
    CHECK(quiet() && device.attempts == 1 && until(exited));
    return true;
}

bool visible() { return IsWindowVisible(editor) != FALSE; }

// A janela do editor aparece com o ditado, atende aos botões e some em repouso.
bool window() {
    wchar_t name[32]{};
    CHECK(GetClassNameW(editor, name, 32) && !std::wcscmp(name, L"Enuncy.Editor") && !visible());
    CHECK(dictate() && visible());
    const auto front = GetForegroundWindow();
    CHECK(front != editor);
    press(pause);
    CHECK(paused() && visible() && !transcript().empty());
    // Pedidos de uma cena antiga não valem. O vigente confirma uma vez só.
    PostMessageW(tray, WM_APP + 3, 2, 0xFFFFFF);
    CHECK(quiet() && shows(L"| Pausa |") && !confirmations);
    for (int round = 0; round < 3; ++round)
        for (LPARAM generation = 0; generation < 200; ++generation) PostMessageW(tray, WM_APP + 3, 2, generation);
    CHECK(until([] { return confirmations == 1 && shows(L"| Repouso |"); }) && quiet() && confirmations == 1);
    CHECK(until([] { return !visible(); }, 5000));
    // Retomar pelo botão, sem ditado aberto, não abre o microfone.
    for (LPARAM generation = 0; generation < 200; ++generation) PostMessageW(tray, WM_APP + 3, 1, generation);
    CHECK(quiet() && device.attempts == 1);
    // A janela some no meio da gravação. O microfone fecha e não abre de novo sem ela.
    CHECK(dictate() && visible());
    destroy = true;
    CHECK(until([] { return !IsWindow(editor); }) && until([] { return device.closed(); }));
    const int attempts = device.attempts;
    press(start);
    press(pause);
    CHECK(quiet() && device.attempts == attempts && until(exited));
    return true;
}

// Editar, retomar e confirmar com o editor na frente. O destino memorizado continua o mesmo.
bool edit() {
    CHECK(dictate());
    // O que se digita durante a gravação fica depois da fala.
    CHECK(scene().editable);
    PostMessageW(editor, WM_CHAR, L'x', 1);
    press(pause);
    // O título muda um instante antes da cena, que ainda pode ter só a letra digitada. Espera a fala entrar.
    CHECK(paused() && until([] { return scene().editable && scene().text.ends_with(L" x") && scene().provisional.empty(); }));
    const auto first = scene().text;
    CHECK(first.size() > 2);

    // Ctrl+F2 leva o foco ao texto e o devolve.
    const auto focused = [] {
        GUITHREADINFO info{sizeof(info)};
        return GetGUIThreadInfo(GetWindowThreadProcessId(editor, nullptr), &info) && info.hwndFocus == editor;
    };
    CHECK(!focused());
    PostMessageW(tray, WM_HOTKEY, 5, MAKELPARAM(MOD_CONTROL, VK_F2));
    CHECK(until(focused));
    facing = editor.load();

    for (const auto c : {L'a', L'b'}) PostMessageW(editor, WM_CHAR, c, 1);
    CHECK(until([&] { return scene().text == first + L"ab"; }) && scene().tools[1] && !scene().tools[2]);
    const auto ask = [](Command command) { for (LPARAM generation = 0; generation < 200; ++generation) PostMessageW(tray, WM_APP + 3, static_cast<WPARAM>(command), generation); };
    ask(Command::undo);
    CHECK(until([&] { return scene().text == first; }) && scene().tools[2]);
    ask(Command::redo);
    CHECK(until([&] { return scene().text == first + L"ab"; }));

    // Mouse 4 com o editor na frente dita no cursor.
    CHECK(dictate(pause));
    press(pause);
    CHECK(paused() && until([&] { return scene().editable && scene().text.size() > first.size() + 2 && scene().provisional.empty(); }));
    CHECK(scene().text.starts_with(first + L"ab"));
    press(confirm);
    CHECK(until([] { return confirmations == 1 && shows(L"| Repouso |"); }));

    // Esc fecha primeiro a consulta aberta. Só o seguinte cancela.
    facing = reinterpret_cast<HWND>(42);
    asking = true;
    CHECK(dictate());
    press(pause);
    CHECK(paused() && until([] { return scene().consult.has_value() && scene().editable; }));
    const auto kept = scene().text;
    press(cancel);
    CHECK(quiet() && shows(L"| Pausa |") && scene().text == kept);
    press(cancel);
    CHECK(until([] { return shows(L"| Repouso |"); }) && until([] { return !visible(); }, 5000) && confirmations == 1);
    return true;
}

HWND menu() {
    PostMessageW(tray, WM_APP + 1, 0, MAKELPARAM(NIN_SELECT, 1));
    HWND menu = nullptr;
    const auto find = [](HWND w, LPARAM found) -> BOOL {
        wchar_t name[32]{};
        DWORD owner = 0;
        GetWindowThreadProcessId(w, &owner);
        GetClassNameW(w, name, 32);
        if (owner == GetCurrentProcessId() && !std::wcscmp(name, L"#32768") && IsWindowVisible(w)) *reinterpret_cast<HWND*>(found) = w;
        return TRUE;
    };
    until([&] { EnumWindows(find, reinterpret_cast<LPARAM>(&menu)); return menu != nullptr; });
    return menu;
}

// O tema escolhido na bandeja fica guardado na pasta indicada.
bool look() {
    const auto menu = ::menu();
    CHECK(menu);
    // T abre o submenu Tema e E escolhe Escuro.
    PostMessageW(menu, WM_CHAR, L't', 0);
    Sleep(300);
    PostMessageW(menu, WM_CHAR, L'e', 0);
    const auto file = folder->root / L"editor.json";
    CHECK(until([&] { return fs::exists(file); }));
    Sleep(100);
    CHECK(LookFile(file).current().theme == Theme::dark && quiet() && !device.attempts);
    return true;
}

// Vários rascunhos pelo programa inteiro, com a bandeja e sem nada em disco.
bool drafts() {
    const auto list = [] {
        std::map<std::wstring, std::uintmax_t> files;
        for (const auto& entry : fs::recursive_directory_iterator(folder->root)) if (entry.is_regular_file()) files[entry.path().wstring()] = entry.file_size();
        return files;
    };
    const auto before = list();
    const auto manage = [](Command command, Id id) {
        for (LPARAM generation = 0; generation < 200; ++generation)
            PostMessageW(tray, WM_APP + 3, static_cast<WPARAM>(command) | static_cast<WPARAM>(id) << 8, generation);
    };
    const auto choose = [](wchar_t key) {
        const auto popup = menu();
        if (popup) PostMessageW(popup, WM_CHAR, key, 0);
        return popup && until([&] { return !IsWindow(popup) || !IsWindowVisible(popup); });
    };
    const auto settled = [] { return until([] { return scene().editable && scene().provisional.empty() && scene().mood == Mood::paused; }); };
    CHECK(dictate());
    press(pause);
    CHECK(paused() && settled());
    const auto first = scene().text;
    const auto one = scene().drafts.at(0).id;
    // O texto ainda não vai para outro programa, e a janela não promete isso.
    CHECK(scene().drafts.size() == 1 && scene().tools[4] && scene().tools[5] && scene().place.empty());

    // O segundo pertence a outra janela. O nome é o do programa, nunca o título.
    facing = tray.load();
    manage(Command::add, 0);
    CHECK(until([] { return scene().drafts.size() == 2 && scene().draft == 1; }) && scene().text.empty());
    CHECK(scene().drafts[1].place == L"local_tests" && scene().drafts[1].title == L"Rascunho vazio");
    for (const wchar_t c : std::wstring_view(L"segundo")) PostMessageW(editor, WM_CHAR, c, 1);
    CHECK(until([] { return scene().text == L"segundo"; }));
    CHECK(dictate(pause));
    press(pause);
    CHECK(paused() && until([] { return scene().text.size() > 7; }) && settled() && scene().text.starts_with(L"segundo"));
    const auto second = scene().text;

    // Na janela errada, Mouse 4 não abre o microfone.
    facing = reinterpret_cast<HWND>(42);
    const int attempts = device.attempts;
    press(pause);
    press(confirm);
    CHECK(quiet() && device.attempts == attempts && !confirmations && scene().text == second);
    manage(Command::open, one);
    CHECK(until([&] { return scene().text == first && scene().draft == 0; }));
    manage(Command::open, scene().drafts[1].id);
    CHECK(until([&] { return scene().text == second; }));

    facing = tray.load();
    for (int i = 0; i < 10; ++i) press(confirm);
    CHECK(until([] { return shows(L"| Repouso |") && scene().rest; }));
    const auto last_seen = [] {
        std::lock_guard lock(text_mutex);
        return parting;
    }();
    CHECK(last_seen.text == second && last_seen.hint == L"Texto confirmado. Ainda sem inserção");
    CHECK(quiet() && confirmations == 1 && scene().closed && scene().farewell == L"Confirmado");
    CHECK(until([] { return !visible(); }, 5000));

    // O que sobrou volta pela bandeja, e o confirmado também. Um pedido com número antigo não vale.
    CHECK(choose(L'u') && until([&] { return visible() && scene().text == first; }));
    manage(Command::reopen, scene().closed + 7);
    CHECK(quiet() && scene().drafts.size() == 1);
    CHECK(choose(L'b') && until([&] { return scene().text == second && scene().drafts.size() == 2; }));

    // Esc por engano tem volta. O texto e o destino são os mesmos.
    press(cancel);
    CHECK(until([] { return shows(L"| Repouso |"); }) && until([] { return scene().closed != 0; }) && scene().farewell == L"Ditado cancelado");
    manage(Command::reopen, scene().closed);
    CHECK(until([&] { return visible() && scene().text == second; }));
    press(confirm);
    CHECK(until([] { return confirmations == 2; }) && until([] { return scene().closed != 0; }));

    // Apagar o último e descartar o outro esvazia a memória do programa.
    CHECK(choose(L'o') && until([] { return !scene().closed; }));
    CHECK(choose(L'u') && until([&] { return visible() && scene().text == first; }));
    manage(Command::drop, one);
    CHECK(until([] { return shows(L"| Repouso |"); }) && until([] { return scene().drafts.empty() && scene().alive.empty() && !scene().closed; }));
    CHECK(until([] { return !visible(); }, 5000) && quiet() && confirmations == 2);

    // Nenhum arquivo novo, maior ou menor.
    CHECK(list() == before);
    return true;
}

// As regras pelo programa inteiro: desligadas por padrão, ligadas pela janela e lembradas no arquivo dela, sem o texto.
bool rules() {
    SetEnvironmentVariableW(L"ENUNCY_FAKE", L"rules");
    const std::wstring direct = L"Marque na terça, não, na quinta. Houveram problemas , viu.", ruled = L"Marque na quinta. Houve problemas, viu.";
    const auto file = folder->root / L"editor.json";
    const auto ask = [](Command command, Id id = 0) {
        for (LPARAM generation = 0; generation < 200; ++generation)
            PostMessageW(tray, WM_APP + 3, static_cast<WPARAM>(command) | static_cast<WPARAM>(id) << 8, generation);
    };
    const auto shown = [](const std::wstring& text) {
        return until([&] { const auto now = scene(); return now.editable && now.provisional.empty() && now.text.substr(0, now.text.find_last_not_of(L' ') + 1) == text; });
    };
    CHECK(dictate());
    CHECK(!scene().review && scene().tools[0]);
    press(pause);
    CHECK(paused() && shown(direct) && scene().marks.empty() && !fs::exists(file));
    // Um pedido por vez. Cada um inverte a opção.
    LPARAM current = scene().generation;
    PostMessageW(tray, WM_APP + 3, static_cast<WPARAM>(Command::rules), current - 1);
    CHECK(quiet() && !scene().review);
    PostMessageW(tray, WM_APP + 3, static_cast<WPARAM>(Command::rules), current);
    CHECK(until([] { return scene().review; }) && until([&] { return LookFile(file).current().review; }) && shown(direct));
    press(cancel);
    CHECK(until([] { return shows(L"| Repouso |"); }));

    CHECK(dictate());
    press(pause);
    CHECK(paused() && shown(ruled) && scene().marks.size() == 2);
    const auto marks = scene().marks;
    CHECK(marks[0].attention && marks[0].reason.starts_with(L"Atenção") && !marks[1].attention && marks[1].original == L"Houveram" && !confirmations);
    // O texto direto continua inteiro para quem lê o título da janela.
    CHECK(transcript().starts_with(direct));
    ask(Command::restore, marks[0].id + 50);
    CHECK(quiet() && scene().text.starts_with(ruled));
    ask(Command::restore, marks[0].id);
    CHECK(shown(L"Marque na terça, não, na quinta. Houve problemas, viu.") && scene().marks.size() == 2 && scene().marks[0].restored);
    PostMessageW(tray, WM_APP + 3, static_cast<WPARAM>(Command::undo), scene().generation);
    CHECK(shown(ruled) && scene().marks == marks);
    press(confirm);
    CHECK(until([] { return confirmations == 1; }));
    // Só a escolha vai para o disco.
    std::ifstream saved(file);
    const std::string content(std::istreambuf_iterator<char>(saved), {});
    CHECK(content.find("quinta") == content.npos && content.find("problemas") == content.npos && content.size() < 200);
    // Confirmar durante a gravação leva o texto direto.
    CHECK(dictate());
    press(confirm);
    CHECK(until([] { return confirmations == 2; }) && until([] { return !visible(); }, 5000));
    const auto last_seen = [] {
        std::lock_guard lock(text_mutex);
        return parting.text;
    }();
    CHECK(last_seen.starts_with(direct));
    return true;
}

bool idle() {
    PostMessageW(tray, WM_APP + 1, 0, MAKELPARAM(NIN_SELECT, 1));
    Sleep(100);
    PostMessageW(tray, WM_CANCELMODE, 0, 0);
    CHECK(quiet() && !device.attempts && !created() && shows(L"Enuncy LOCAL | Turbo | nada é enviado"));
    return true;
}

// Sem o pedido explícito, os restos de bancada não ligam o motor.
bool isolation() {
    CHECK(dictate());
    press(pause);
    CHECK(paused() && transcript().empty());
    CHECK(shows(L"Enuncy MICROFONE | Pausa |") && !shows(L"LOCAL") && !shows(L"Turbo"));
    CHECK(created(L"enuncy_speech.exe") == 1 && created(L"enuncy_review.exe") == 1 && created() == 2);
    return true;
}

// O revisor pedido por argumento. A sugestão vira destaque, e a falta dele vira aviso sem mexer no texto.
bool review() {
    const auto file = folder->root / L"revisor" / L"revisor.gguf", aside = folder->root / L"guardado";
    SetEnvironmentVariableW(L"ENUNCY_FAKE", L"rules");
    const std::wstring said = L"Marque na terça, não, na quinta. Houveram problemas , viu.";
    const auto hint = [](const wchar_t* text) { return until([&] { return scene().hint == text; }); };
    fs::rename(file, aside);
    CHECK(dictate());
    press(pause);
    CHECK(paused(L"| Pausa — revisor não encontrado |") && !created(L"review_llama.exe"));
    const auto direct = transcript();
    CHECK(direct.starts_with(said) && hint(L"Revisor não encontrado. Vale o texto direto"));
    press(confirm);
    CHECK(until([] { return confirmations == 1; }) && until([] { return shows(L"| Repouso |"); }));
    fs::rename(aside, file);
    // O motor abre e falha. O auxiliar sai, e a próxima revisão abre outro.
    SetEnvironmentVariableW(L"ENUNCY_LLAMA", L"broken");
    CHECK(dictate());
    press(pause);
    CHECK(paused(L"| Pausa — a revisão falhou |") && transcript() == direct && hint(L"A revisão falhou. Vale o texto direto"));
    press(confirm);
    CHECK(until([] { return confirmations == 2; }) && until([] { return shows(L"| Repouso |"); }));
    SetEnvironmentVariableW(L"ENUNCY_LLAMA", nullptr);
    // A mudança reconhecida aparece com cor e motivo. O texto direto volta com restaurar.
    SetEnvironmentVariableW(L"ENUNCY_LLAMA_ANSWER", L"Marque na quinta. Houve problemas, viu.");
    CHECK(dictate());
    press(pause);
    CHECK(paused() && created(L"review_llama.exe") == 2 && hint(L"Edite à vontade ou volte a falar"));
    CHECK(until([] { return scene().marks.size() == 2; }) && scene().text.starts_with(L"Marque na quinta. Houve problemas") && transcript().starts_with(said));
    CHECK(scene().marks[0].reason.starts_with(L"Atenção") && scene().marks[0].attention && !scene().marks[1].attention && confirmations == 2);
    const auto id = scene().marks[1].id;
    for (LPARAM generation = 0; generation < 200; ++generation)
        PostMessageW(tray, WM_APP + 3, static_cast<WPARAM>(Command::restore) | static_cast<WPARAM>(id) << 8, generation);
    CHECK(until([] { return scene().text.starts_with(L"Marque na quinta. Houveram problemas"); }));
    press(cancel);
    CHECK(until([] { return shows(L"| Repouso |"); }));
    // Com folga só para a fala, o revisor nem abre.
    const auto opened = created(L"review_llama.exe");
    vram_left = vram_floor + *turbo_profile.speech.vram;
    ram_left = ram_floor + *turbo_profile.speech.ram;
    CHECK(dictate());
    press(pause);
    CHECK(paused(L"| Pausa — sem memória para a revisão |") && transcript() == direct && created(L"review_llama.exe") == opened);
    return true;
}

bool arguments() {
    wchar_t self[32768];
    GetModuleFileNameW(nullptr, self, 32768);
    const auto program = fs::path(self).parent_path() / L"enuncy.exe";
    for (const auto line : {L"--local", L"--local pasta", L"--local \"\"", L"--local \\pasta", L"--local C:pasta",
                            L"--local C:\\pasta sobra", L"--Local C:\\pasta", L"C:\\pasta --local", L"--local=C:\\pasta",
                            L"--capture-test C:\\pasta", L"--review C:\\pasta", L"--local C:\\pasta --review", L"--local C:\\pasta --review pasta",
                            L"--local pasta --review C:\\pasta", L"--review C:\\pasta --local C:\\pasta",
                            L"--local C:\\pasta --review C:\\pasta sobra", L"--capture-test --review C:\\pasta"}) {
        auto command = L"\"" + program.wstring() + L"\" " + line;
        STARTUPINFOW startup{sizeof startup};
        PROCESS_INFORMATION child{};
        CHECK(CreateProcessW(program.c_str(), command.data(), nullptr, nullptr, FALSE, 0, nullptr, nullptr, &startup, &child));
        DWORD code = 0;
        const bool ended = WaitForSingleObject(child.hProcess, 5000) == WAIT_OBJECT_0;
        if (ended) GetExitCodeProcess(child.hProcess, &code);
        else TerminateProcess(child.hProcess, 1);
        CloseHandle(child.hThread);
        CloseHandle(child.hProcess);
        if (code != 2) std::fprintf(stderr, "argumentos %ls\n", line);
        CHECK(ended && code == 2);
    }
    return true;
}

bool drive() {
    CHECK(until([] { return tray != nullptr && shows(L"| Repouso |"); }) && quiet() && !device.attempts && !created());
    if (scenario == "bundle") return bundle();
    if (scenario == "margin") return margin();
    if (scenario == "files") return files();
    if (scenario == "flow") return flow();
    if (scenario == "confirm") return confirmation();
    if (scenario == "text") return text();
    if (scenario == "indicator") return indicator();
    if (scenario == "idle") return idle();
    if (scenario == "window") return window();
    if (scenario == "edit") return edit();
    if (scenario == "drafts") return drafts();
    if (scenario == "look") return look();
    if (scenario == "rules") return rules();
    if (scenario == "review") return review();
    if (scenario == "isolation") return isolation();
    return false;
}
} // namespace

int main(int argc, char** argv) {
    if (argc != 2) return 1;
    scenario = argv[1];
    if (scenario == "arguments") return arguments() ? 0 : 1;
    Folder engine;
    folder = &engine;
    const auto name = L"Local\\Enuncy.Local." + std::to_wstring(GetCurrentProcessId());
    Shell shell{name.c_str(), register_message, notify};
    shell.test_profile = true;
    shell.source = device.factory();
    shell.foreground = foreground;
    shell.indicate = indicate;
    shell.bind = bind_key;
    shell.release = release_key;
    shell.mouse = false;
    shell.memory = simulated_free;
    if (scenario != "isolation") shell.speech = local_setup(engine.root, L"speech_whisper.exe");
    if (scenario == "review") {
        engine.reviewer();
        add_reviewer(shell.speech, engine.root / L"revisor", L"review_llama.exe");
    }
    shell.look = engine.root / L"editor.json";
    shell.staged = stage;
    bool driven = false;
    std::thread driver([&] {
        driven = drive();
        until([] { return tray != nullptr; });
        PostMessageW(tray, WM_CLOSE, 0, 0);
    });
    const int result = run_host(shell);
    driver.join();
    const bool clean = until(exited) && device.closed() && !device.violations && !invalid && !uncovered;
    if (!clean) std::fprintf(stderr, "saída com processo, fonte ou texto fora de hora\n");
    for (const auto child : children) CloseHandle(child);
    // A pasta espera os processos ao sair. Com identificadores já fechados, ela esperaria dez segundos à toa.
    children.clear();
    return result || !driven || !clean;
}
