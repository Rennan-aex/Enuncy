// Modo local explícito com a janela real, processos reais, a DLL falsa e a fonte falsa.
#include "aside.hpp"
#include "panes.hpp"
#include "fake_source.hpp"
#include "host.hpp"
#include "local.hpp"
#include "outside.hpp"
#include "panel_window.hpp"
#include "scene.hpp"
#include "settings.hpp"
#include <ole2.h>
#include "targets.hpp"

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstring>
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
// Segura a consulta do destino até a fonte abrir. Só a thread da janela e a do teste passam direto.
std::atomic<bool> holding = false;
std::atomic<int> held = 0, starved = 0;
std::atomic<DWORD> window_thread = 0, driver_thread = 0;
HWND WINAPI foreground() {
    const auto self = GetCurrentThreadId();
    if (holding && self != window_thread && self != driver_thread) {
        ++held;
        const auto end = GetTickCount64() + 5000;
        while (device.opens == device.closes && GetTickCount64() < end) Sleep(1);
        if (device.opens == device.closes) ++starved;
        holding = false;
    }
    return scenario == "live" ? GetForegroundWindow() : facing.load();
}
// Copiar não toca na área de transferência da pessoa, e nenhuma tecla é apertada de verdade.
std::wstring copied;
std::atomic<int> typed = 0, key_down = 0;
bool copy_aside(HWND, std::wstring_view text) {
    std::lock_guard lock(text_mutex);
    copied = text;
    return true;
}
std::optional<std::wstring> paste_aside(HWND) {
    std::lock_guard lock(text_mutex);
    return copied;
}
std::wstring taken() { return *paste_aside(nullptr); }
// No teste de envio, as teclas são aceitas e só contadas. Fora dele, nenhuma deveria sair.
std::atomic<bool> typing = false;
std::atomic<int> modifier = 0;
UINT WINAPI type_aside(UINT count, LPINPUT keys, int) {
    ++typed;
    if (!typing) return 0;
    modifier = count == 4 && keys[1].ki.wVk == VK_RETURN ? keys[0].ki.wVk : count == 2 && keys[0].ki.wVk == VK_RETURN ? 0 : -1;
    return count;
}
SHORT WINAPI key_aside(int code) { return key_down && code == key_down ? static_cast<SHORT>(0x8000) : 0; }
BOOL WINAPI raise_aside(HWND) { return FALSE; }
// O que a janela do editor recebeu, com uma consulta por cima se o teste pedir.
Scene staged;
std::atomic<bool> asking = false;
// O título da outra janela apareceu em algum texto.
std::atomic<bool> particular = false;
void stage(Scene& scene) {
    for (const auto* text : {&scene.text, &scene.hint, &scene.aim.name}) if (text->find(L"articular") != text->npos) particular = true;
    for (const auto& entry : scene.drafts) if ((entry.title + entry.place).find(L"articular") != std::wstring::npos) particular = true;
    if (asking && scene.text.size() > 3) {
        scene.marks = {{{0, 3}, true}};
        scene.consult = Consult{0, L"Atenção: teste", L"original"};
    }
    std::lock_guard lock(text_mutex);
    staged = scene;
}
Scene scene() {
    std::lock_guard lock(text_mutex);
    return staged;
}
// Na tela, só Ctrl+F2 é de verdade: o Windows deixa a janela pegar o foco porque a pessoa apertou uma tecla.
BOOL WINAPI bind_key(HWND window, int id, UINT with, UINT key) { return scenario != "live" || key != VK_F2 || RegisterHotKey(window, id, with, key); }
BOOL WINAPI release_key(HWND window, int id) { return scenario != "live" || UnregisterHotKey(window, id) || TRUE; }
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
    // A bancada na tela passa das 32 primeiras. Ali o pedido vale só para a cena à vista.
    const WPARAM from = scenario == "live" ? scene().generation : 0, beyond = scenario == "live" ? from + 1 : 32;
    // Do maior para o menor: a ação aceita avança a situação, e na ordem contrária o pedido seguinte também valeria.
    for (WPARAM generation = beyond; generation-- > from;)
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
    return until([&] { return device.opens == opens + 1; }) && spoken() &&
        // O título muda antes de a janela receber a cena. Sem esperar por ela, o teste leria a do ditado anterior. Fora do modo local não há janela.
        (!shows(L"Enuncy LOCAL") || until([] { return scene().mood == Mood::recording; }));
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
    // O auxiliar começa com a gravação, em outra thread.
    CHECK(dictate() && until([] { return created() == 1; }));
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
    // O auxiliar desta gravação precisa estar contado antes da conferência de que nada mais abre.
    CHECK(until([] { return created() == 2; }));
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
    // O ditado começa pequeno. Para escrever durante a fala, a pessoa abre a janela.
    CHECK(panes::press(L"Mostrar o texto", editor));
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

// Outra janela deste processo, que não é do Enuncy, com a própria thread.
struct Neighbor {
    HWND window{};
    std::thread thread;
    Neighbor() {
        std::atomic<bool> made = false;
        thread = std::thread([&] {
            window = CreateWindowExW(0, L"STATIC", L"vizinha", WS_POPUP, 0, 0, 10, 10, nullptr, nullptr, nullptr, nullptr);
            made = true;
            MSG message{};
            while (GetMessageW(&message, nullptr, 0, 0) > 0) DispatchMessageW(&message);
            DestroyWindow(window);
        });
        while (!made) Sleep(1);
    }
    ~Neighbor() {
        PostThreadMessageW(GetThreadId(thread.native_handle()), WM_QUIT, 0, 0);
        thread.join();
    }
};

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

// O tema escolhido nos painéis fica guardado na pasta indicada.
bool look() {
    const auto popup = menu();
    CHECK(popup);
    PostMessageW(popup, WM_CHAR, L'p', 0);
    CHECK(until([] { return panes::window() != nullptr; }) && panes::press(L"Aparência e sons") && until([] { return panes::enabled(L"Escuro"); }) && panes::press(L"Escuro"));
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
    // A janela 42 não existe. Sem um programa conhecido, nenhum nome aparece.
    CHECK(scene().drafts.size() == 1 && scene().tools[4] && scene().tools[5] && scene().aim.name.empty());

    // O segundo pertence a outra janela. O nome é o do programa, nunca o título.
    const Neighbor neighbor;
    facing = neighbor.window;
    manage(Command::add, 0);
    CHECK(until([] { return scene().drafts.size() == 2 && scene().draft == 1; }) && scene().text.empty());
    CHECK(until([] { return scene().drafts[1].place == L"local_tests"; }) && scene().drafts[1].title == L"Rascunho vazio");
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

    facing = neighbor.window;
    for (int i = 0; i < 10; ++i) press(confirm);
    CHECK(until([] { return shows(L"| Repouso |") && scene().rest; }));
    // A janela do rascunho não é de ninguém, então o texto é copiado, e o aviso diz isso.
    CHECK(taken() == second.substr(0, second.find_last_not_of(L" \n") + 1) && scene().note && scene().note->title == L"Copiado, não inserido" && scene().note->button == L"Reabrir");
    CHECK(quiet() && confirmations == 1 && scene().closed && !typed);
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
    // Em Direto, a estrela não liga nada. O modo é escolhido nos painéis, que ela mesma oferece.
    PostMessageW(tray, WM_APP + 3, static_cast<WPARAM>(Command::rules), scene().generation);
    CHECK(quiet() && !scene().review && scene().mode == Reviewing::direct && !fs::exists(file));
    ask(Command::panels);
    CHECK(until([] { return panes::on(L"Direto"); }) && panes::press(L"Regras locais"));
    CHECK(until([] { return scene().review; }) && until([&] { return LookFile(file).current().review; }) && shown(direct));
    // Um pedido por vez. Cada um inverte a opção.
    LPARAM current = scene().generation;
    PostMessageW(tray, WM_APP + 3, static_cast<WPARAM>(Command::rules), current - 1);
    CHECK(quiet() && scene().review);
    PostMessageW(tray, WM_APP + 3, static_cast<WPARAM>(Command::rules), current);
    CHECK(until([] { return !scene().review; }) && until([&] { return !LookFile(file).current().review; }));
    PostMessageW(tray, WM_APP + 3, static_cast<WPARAM>(Command::rules), scene().generation);
    CHECK(until([] { return scene().review; }) && until([&] { return LookFile(file).current().review; }));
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
    // Na janela pequena, o resultado toma o lugar do fio por dez segundos antes de sair.
    CHECK(until([] { return confirmations == 2; }) && until([] { return !visible(); }, 15000));
    CHECK(taken().starts_with(direct));
    return true;
}

// Os comandos de voz pelo programa inteiro: desligados por padrão, ligados pela janela, lembrados, e com a lista que a pessoa pode trocar.
bool voice() {
    SetEnvironmentVariableW(L"ENUNCY_FAKE", L"voice");
    const std::wstring said = L"Comprei arroz. Nova linha. Comprei feijão.", obeyed = L"Comprei arroz.\nComprei feijão.";
    const auto file = folder->root / L"editor.json", list = folder->root / L"commands.json";
    const auto shown = [](const std::wstring& text) {
        return until([&] { const auto now = scene(); return now.editable && now.provisional.empty() && now.text.substr(0, now.text.find_last_not_of(L' ') + 1) == text; });
    };
    const auto turn = [](LPARAM late = 0) { PostMessageW(tray, WM_APP + 3, static_cast<WPARAM>(Command::voice), scene().generation - late); };
    CHECK(dictate());
    CHECK(!scene().voice && scene().tools[6]);
    press(pause);
    CHECK(paused() && shown(said) && !scene().heard && !fs::exists(file) && !fs::exists(list));
    turn(1);
    CHECK(quiet() && !scene().voice);
    // Uma lista com defeito não liga nada, e continua como a pessoa a deixou.
    const std::string bad = R"({"version":1,"commands":{"nova linha":"line","Nova linha":"undo"}})";
    std::ofstream(list, std::ios::binary) << bad;
    turn();
    CHECK(quiet() && !scene().voice && !fs::exists(file));
    fs::remove(list);
    turn();
    CHECK(until([] { return scene().voice; }) && until([&] { return LookFile(file).current().voice; }) && shown(said));
    press(cancel);
    CHECK(until([] { return shows(L"| Repouso |"); }));

    CHECK(dictate());
    press(pause);
    CHECK(paused() && shown(obeyed) && scene().heard && scene().heard->title == L"Nova linha" && !confirmations && transcript().starts_with(said));
    PostMessageW(tray, WM_APP + 3, static_cast<WPARAM>(Command::undo), scene().generation);
    CHECK(shown(said));
    // A lista nova vale ao ligar de novo.
    turn();
    CHECK(until([] { return !scene().voice; }) && until([&] { return !LookFile(file).current().voice; }));
    std::ofstream(list, std::ios::binary) << R"({"version":1,"commands":{"comprei feijão":"item"}})";
    turn();
    CHECK(until([] { return scene().voice; }));
    press(cancel);
    CHECK(until([] { return shows(L"| Repouso |"); }) && dictate());
    press(pause);
    CHECK(paused() && shown(L"Comprei arroz. Nova linha.\n-") && scene().heard->title == L"Novo item");
    press(cancel);
    CHECK(until([] { return shows(L"| Repouso |"); }) && !confirmations && !typed);
    // Só a escolha vai para o disco.
    std::ifstream saved(file);
    const std::string content(std::istreambuf_iterator<char>(saved), {});
    CHECK(content.find("arroz") == content.npos && content.size() < 200);
    return true;
}

bool destination() {
    driver_thread = GetCurrentThreadId();
    const auto knows = [](Barrier barrier) { return until([&] { return scene().aim.checked && scene().aim.barrier == barrier; }); };
    Outside outside;
    CHECK(outside.window && outside.focus(101));
    facing = outside.window;
    // A consulta só anda depois de o microfone abrir. Se ele esperasse por ela, os dois ficariam parados.
    holding = true;
    CHECK(dictate() && until([] { return held == 1 && !holding; }) && !starved);
    CHECK(until([] { return scene().aim.name == L"destination_tests"; }) && until([] { return scene().aim.checked; }));
    press(cancel);
    CHECK(until([] { return shows(L"| Repouso |"); }));

    CHECK(dictate());
    // A fonte continua entregando áudio. Sem ele, um computador lento encerraria a gravação antes da consulta.
    device.flowing = true;
    CHECK(knows(Barrier::none) && scene().aim.field);
    // O motivo chega durante a gravação, antes de confirmar.
    CHECK(outside.focus(103) && knows(Barrier::secret) && shows(L"| Gravando |"));
    CHECK(outside.focus(102) && knows(Barrier::changed) && shows(L"| Gravando |"));
    CHECK(outside.focus(101) && knows(Barrier::none) && shows(L"| Gravando |"));
    press(pause);
    device.flowing = false;
    CHECK(paused() && until([] { return scene().editable && scene().mood == Mood::paused; }));
    // Pausado também.
    CHECK(outside.focus(102) && knows(Barrier::changed));
    // Um rascunho novo e vazio vale para o campo em que a fala começar.
    for (LPARAM generation = 0; generation < 200; ++generation) PostMessageW(tray, WM_APP + 3, static_cast<WPARAM>(Command::add), generation);
    CHECK(until([] { return scene().drafts.size() == 2 && scene().draft == 1; }) && knows(Barrier::none));
    CHECK(outside.focus(101) && knows(Barrier::changed));
    CHECK(dictate(pause));
    device.flowing = true;
    CHECK(knows(Barrier::none));
    press(pause);
    device.flowing = false;
    CHECK(paused() && until([] { return scene().editable && scene().mood == Mood::paused; }));
    // O primeiro ditado também começou neste campo. Cada um conserva o seu.
    const auto open = [](Id id) {
        for (LPARAM generation = 0; generation < 200; ++generation)
            PostMessageW(tray, WM_APP + 3, static_cast<WPARAM>(Command::open) | static_cast<WPARAM>(id) << 8, generation);
    };
    open(scene().drafts[0].id);
    CHECK(until([] { return scene().draft == 0; }) && knows(Barrier::none) && scene().drafts[0].place == L"destination_tests");
    // Uma tecla presa impede a escrita, e o texto continua na janela.
    const auto said = scene().text, before = outside.text(101);
    CHECK(scene().act == Act::insert && !scene().again);
    key_down = VK_SHIFT;
    press(confirm);
    CHECK(until([] { return scene().mood == Mood::delivering; }) && until([] { return scene().refused; }));
    CHECK(scene().card->title == L"Uma tecla ficou presa" && scene().card->command == Command::confirm && scene().text == said && scene().editable);
    // Cancelar enquanto espera também não escreve nada.
    press(confirm);
    CHECK(until([] { return scene().mood == Mood::delivering; }));
    press(cancel);
    CHECK(until([] { return scene().mood == Mood::paused; }) && !scene().card && scene().text == said);
    key_down = 0;
    CHECK(quiet() && !confirmations && outside.text(101) == before && outside.text(102).empty());
    // O texto entra uma vez no campo de outro programa, por mais que se confirme.
    for (int i = 0; i < 10; ++i) press(confirm);
    CHECK(until([] { return confirmations == 1; }) && until([] { return scene().closed != 0; }));
    CHECK(scene().note && scene().note->title == L"Inserido no destination_tests" && scene().note->button == L"Desfazer");
    const auto trimmed = said.substr(0, said.find_last_not_of(L" \n") + 1);
    CHECK(quiet() && confirmations == 1 && outside.text(101) == trimmed + before && outside.text(102).empty() && taken().empty() && !typed);
    CHECK(scene().aim == Aim{} && until([] { return !visible(); }, 5000));
    // Reaberto, ele continua no campo em que começou, e não no que está com o foco.
    CHECK(outside.focus(102));
    PostMessageW(tray, WM_APP + 3, static_cast<WPARAM>(Command::reopen) | static_cast<WPARAM>(scene().closed) << 8, 0);
    CHECK(until([] { return visible(); }) && knows(Barrier::changed) && outside.focus(101) && knows(Barrier::none) && scene().aim.name == L"destination_tests");
    CHECK(until([] { return scene().again; }) && scene().hint == L"Já inserido antes" && scene().warning);
    // Já se sabe que é senha, então confirmar só copia.
    CHECK(outside.focus(103) && until([] { return scene().act == Act::copy; }) && scene().hint == L"Campo de senha. Vai copiar");
    const auto secret = outside.text(103);
    press(confirm);
    CHECK(until([] { return confirmations == 2; }) && until([] { return scene().note.has_value(); }) && scene().note->title == L"Copiado, não inserido");
    CHECK(taken() == trimmed && outside.text(103) == secret && outside.text(101) == trimmed + before && !typed);
    CHECK(!particular);
    // Desfazer pelo botão da nota tira o texto do campo, e o ditado volta como rascunho. A área de transferência não muda.
    CHECK(outside.focus(101));
    PostMessageW(tray, WM_APP + 3, static_cast<WPARAM>(Command::reopen) | static_cast<WPARAM>(scene().closed) << 8, 0);
    CHECK(until([] { return visible(); }) && knows(Barrier::none));
    const auto undo = [] { PostMessageW(tray, WM_APP + 3, static_cast<WPARAM>(Command::withdraw) | static_cast<WPARAM>(scene().closed) << 8, 0); };
    const auto base = outside.text(101);
    press(confirm);
    CHECK(until([] { return confirmations == 3; }) && until([] { return scene().note && scene().note->button == L"Desfazer"; }) && outside.text(101) != base);
    const auto board = taken();
    for (int i = 0; i < 5; ++i) undo();
    CHECK(until([] { return visible() && scene().editable && scene().mood == Mood::paused; }) && quiet());
    CHECK(outside.text(101) == base && scene().text == said && !scene().again && !scene().card && taken() == board && !typed);
    // O texto mudou lá: nada é apagado, e a janela explica.
    press(confirm);
    CHECK(until([] { return confirmations == 4; }) && until([] { return scene().note && scene().note->button == L"Desfazer"; }));
    SendMessageW(GetDlgItem(outside.window, 101), WM_SETTEXT, 0, reinterpret_cast<LPARAM>(L"outra coisa"));
    undo();
    CHECK(until([] { return scene().refused; }) && scene().card->title == L"Não deu para desfazer" && scene().text == said && outside.text(101) == L"outra coisa");
    // O rascunho só vai para outro campo quando a pessoa pede, e entra lá.
    CHECK(outside.focus(102) && knows(Barrier::changed) && until([] { return scene().movable; }));
    PostMessageW(tray, WM_APP + 3, static_cast<WPARAM>(Command::move), static_cast<LPARAM>(scene().generation));
    CHECK(knows(Barrier::none) && until([] { return !scene().movable && !scene().again && !scene().card; }) && scene().text == said);
    press(confirm);
    const bool in = until([] { return confirmations == 5; });
    CHECK(in && outside.text(102) == trimmed && outside.text(101) == L"outra coisa" && !typed);
    return true;
}

// Inserir toca o som da entrega. Desfazer toca o contrário dele, uma vez, e só quando o texto saiu mesmo do destino.
std::mutex rung_lock;
std::vector<std::vector<BYTE>> rung;
bool sound_undo() {
    const auto rings = [](std::initializer_list<Cue> wanted) {
        const bool enough = until([&] { std::lock_guard lock(rung_lock); return rung.size() >= wanted.size(); });
        Sleep(200);
        std::lock_guard lock(rung_lock);
        return enough && std::ranges::equal(rung, wanted, [](const auto& wave, Cue cue) { return wave == cue_wave(cue); });
    };
    Outside outside;
    CHECK(outside.window && outside.focus(101));
    facing = outside.window;
    CHECK(dictate() && rings({Cue::ready}));
    press(pause);
    CHECK(paused() && until([] { return scene().editable && scene().mood == Mood::paused && scene().aim.checked; }) && rings({Cue::ready, Cue::paused}));
    const auto base = outside.text(101);
    const auto undo = [] { PostMessageW(tray, WM_APP + 3, static_cast<WPARAM>(Command::withdraw) | static_cast<WPARAM>(scene().closed) << 8, 0); };
    const auto put = [&](int count) { press(confirm); return until([&] { return confirmations == count; }) && until([] { return scene().note && scene().note->button == L"Desfazer"; }) && outside.text(101) != base; };
    CHECK(put(1) && rings({Cue::ready, Cue::paused, Cue::delivered}));
    for (int i = 0; i < 5; ++i) undo();
    CHECK(until([] { return visible() && scene().editable; }) && outside.text(101) == base && rings({Cue::ready, Cue::paused, Cue::delivered, Cue::undone}));
    // O texto mudou lá. Nada é desfeito, e nenhum som diz que foi. A atenção está desligada aqui.
    CHECK(put(2) && rings({Cue::ready, Cue::paused, Cue::delivered, Cue::undone, Cue::delivered}));
    SendMessageW(GetDlgItem(outside.window, 101), WM_SETTEXT, 0, reinterpret_cast<LPARAM>(L"outra coisa"));
    undo();
    CHECK(until([] { return scene().refused; }) && rings({Cue::ready, Cue::paused, Cue::delivered, Cue::undone, Cue::delivered}));
    return true;
}

// Quem insere direto só vê a janela pequena. Desfazer precisa estar nela, com o mouse e com um leitor de tela.
bool small_undo() {
    Outside outside;
    CHECK(outside.window && outside.focus(101));
    facing = outside.window;
    const auto base = outside.text(101);
    const auto tiny = [] { return panes::find(L"Mostrar o texto", editor).has_value(); };
    for (int turn = 1; turn <= 2; ++turn) {
        CHECK(dictate() && until([&] { return visible() && tiny(); }));
        press(confirm);
        auto absent = GetTickCount64();
        CHECK(until([&] { const auto now = GetTickCount64(); if (panes::find(L"Desfazer", editor)) return true; absent = now; return false; }) && until([&] { return confirmations == turn; }) && tiny() && visible());
        CHECK(outside.text(101) != base);
        const auto board = taken();
        if (turn == 1) CHECK(panes::press(L"Desfazer", editor));
        else {
            RECT r{}, before{};
            const auto place = [&](const wchar_t* name = L"Desfazer") {
                const auto one = panes::find(name, editor);
                if (!one || FAILED(one->element->get_CurrentBoundingRectangle(&r)) || IsRectEmpty(&r)) return false;
                return true;
            };
            const auto click = [&] {
                POINT at{(r.left + r.right) / 2, (r.top + r.bottom) / 2};
                ScreenToClient(editor, &at);
                for (const UINT message : {WM_LBUTTONDOWN, WM_LBUTTONUP}) SendMessageW(editor, message, message == WM_LBUTTONDOWN ? MK_LBUTTON : 0, MAKELPARAM(at.x, at.y));
            };
            // A janela pode estar mudando de largura. O clique vale no botão parado.
            const auto steady = [&] { before = r; Sleep(40); return place() && EqualRect(&r, &before); };
            CHECK(until(steady));
            // O segundo clique de quem confirmou com dois cai no botão que acabou de virar Desfazer, e não pode valer.
            const auto written = outside.text(101);
            click();
            if (GetTickCount64() - absent < GetDoubleClickTime()) {
                Sleep(200);
                CHECK(outside.text(101) == written && tiny() && panes::find(L"Desfazer", editor));
                Sleep(GetDoubleClickTime());
                CHECK(until(steady));
                // Daí em diante, dois cliques seguidos valem um. O segundo não abre o microfone na janela que volta.
                const int attempts = device.attempts;
                const auto began = GetTickCount64();
                click();
                click();
                CHECK(until([&] { return visible() && scene().editable && scene().mood == Mood::paused && !tiny(); }) && until([&] { return outside.text(101) == base; }));
                // O botão ainda anda enquanto a janela se abre, então o clique o persegue até o prazo.
                const auto within = [&] { return GetTickCount64() - began < GetDoubleClickTime(); };
                bool late = !within();
                while (GetTickCount64() - began + 60 < GetDoubleClickTime()) if (place(L"Retomar") && within()) {
                    click();
                    late = !within();
                }
                // Com o computador ocupado, o último clique pode chegar depois do prazo. Aí ele vale, e não há o que conferir.
                if (late) {
                    std::printf("computador lento, último clique fora do prazo\n");
                    return true;
                }
                CHECK(quiet() && attempts == device.attempts);
            } else std::printf("computador lento, clique colado sem conferir\n");
        }
        // O texto sai do campo e volta como rascunho, na janela aberta.
        CHECK(until([&] { return outside.text(101) == base; }) && until([] { return visible() && scene().editable && scene().mood == Mood::paused; }) && quiet());
        CHECK(!tiny() && !scene().text.empty() && !scene().card && taken() == board && !typed && confirmations == turn);
        press(cancel);
        CHECK(until([] { return shows(L"| Repouso |"); }) && until([] { return !visible(); }));
    }
    return true;
}

// O balão da escolha, quando aberto.
HWND selection() {
    struct Search { HWND found = nullptr; } search;
    EnumThreadWindows(window_thread, [](HWND window, LPARAM out) -> BOOL {
        wchar_t type[32]{};
        RECT r{};
        GetClassNameW(window, type, ARRAYSIZE(type));
        GetClientRect(window, &r);
        // Dos balões, só a escolha tem 372 de largura e 56 de margem.
        const auto wanted = MulDiv(372 + 2 * 56, GetDpiForWindow(editor), 96);
        if (IsWindowVisible(window) && !wcscmp(type, L"Enuncy.Aviso") && std::abs(r.right - wanted) < 3) reinterpret_cast<Search*>(out)->found = window;
        return TRUE;
    }, reinterpret_cast<LPARAM>(&search));
    return search.found;
}
// A ação escolhida na janela, pelo mesmo caminho da pessoa: Alt+D e um clique na linha.
bool pick(Act act) {
    HWND at = nullptr;
    PostMessageW(editor, WM_SYSKEYDOWN, 'D', 1 | 1 << 29);
    if (!until([&] { return (at = selection()) != nullptr; })) return false;
    const auto place = [](int v) { return MulDiv(v, GetDpiForWindow(editor), 96); };
    const auto point = MAKELPARAM(place(56 + 180), place(56 + 40 + (act == Act::copy ? 84 : 28)));
    SendMessageW(at, WM_LBUTTONDOWN, MK_LBUTTON, point);
    SendMessageW(at, WM_LBUTTONUP, 0, point);
    return until([&] { return !selection() && scene().aim.kept == act; });
}
// Escolhe enviar e depois a tecla. Sem esperar, a confirmação vem na mesma fila, antes de dar tempo de ver.
std::atomic<unsigned long long> key_chosen = 0;
bool pick_send(SendKey key, bool at_once = false) {
    HWND at = nullptr;
    PostMessageW(editor, WM_SYSKEYDOWN, 'D', 1 | 1 << 29);
    if (!until([&] { return (at = selection()) != nullptr; })) return false;
    const auto click = [&](int x, int y) {
        const auto point = MAKELPARAM(MulDiv(56 + x, GetDpiForWindow(editor), 96), MulDiv(56 + y, GetDpiForWindow(editor), 96));
        SendMessageW(at, WM_LBUTTONDOWN, MK_LBUTTON, point);
        if (at_once && y > 200) {
            PostMessageW(at, WM_LBUTTONUP, 0, point);
            press(confirm);
        } else SendMessageW(at, WM_LBUTTONUP, 0, point);
    };
    click(180, 180);
    if (!until([&] { return selection() && scene().aim.kept.act == Act::send; })) return false;
    key_chosen = GetTickCount64();
    click(key == SendKey::enter ? 68 : key == SendKey::ctrl_enter ? 146 : 238, 226);
    return at_once || until([&] { return !selection() && scene().aim.kept == Wish{Act::send, key}; });
}
std::string profiles_file() {
    std::ifstream stream(folder->root / L"profiles.json", std::ios::binary);
    return {std::istreambuf_iterator<char>(stream), {}};
}
std::wstring trim(const std::wstring& text) { return text.substr(0, text.find_last_not_of(L" \n") + 1); }

// A escolha de cada programa, do clique na janela até o destino e o arquivo.
bool profiles() {
    Outside outside;
    const auto copy = folder->root / L"outro programa.exe";
    wchar_t self[32768];
    GetModuleFileNameW(nullptr, self, 32768);
    fs::copy_file(fs::path(self).parent_path() / L"destination_tests.exe", copy);
    Outside second(copy);
    CHECK(outside.window && outside.focus(101) && second.window && second.focus(101));
    facing = outside.window;
    const auto ready = [] { return paused() && until([] { return scene().editable && scene().mood == Mood::paused && scene().aim.checked; }); };
    CHECK(dictate());
    press(pause);
    CHECK(ready() && scene().act == Act::insert && scene().aim.program == L"destination_tests" && scene().aim.lasting && profiles_file().empty());
    const auto said = trim(scene().text), first = outside.text(101), other = second.text(101);
    CHECK(pick(Act::copy) && until([] { return scene().act == Act::copy; }) && scene().hint == L"Só copia. Não insere" && !scene().warning);
    CHECK(profiles_file() == R"({"version":2,"programs":{"destination_tests":"copy"},"sites":{}})" "\n");
    press(confirm);
    CHECK(until([] { return confirmations == 1; }) && until([] { return scene().note.has_value(); }) && scene().note->title == L"Copiado" && scene().note->button.empty());
    CHECK(taken() == said && outside.text(101) == first && !typed);

    // O próximo ditado já começa com a escolha, sem esperar a consulta ao destino.
    CHECK(dictate() && scene().act == Act::copy && scene().hint == L"Mouse 4 pausa. Mouse 5 copia");
    press(pause);
    CHECK(ready());
    // O outro programa continua em inserir. Levar o rascunho troca também a ação, e trazer de volta destroca.
    const auto carry = [&](const Outside& to, Act act) {
        facing = to.window;
        if (!until([] { return scene().movable; })) return false;
        // Um pedido por cena à vista. Um que sobrasse na fila levaria o rascunho de novo na troca seguinte.
        auto asked = scene().generation;
        --asked;
        return until([&] {
            const auto now = scene();
            if (now.movable && now.generation != asked) PostMessageW(tray, WM_APP + 3, static_cast<WPARAM>(Command::move), static_cast<LPARAM>(asked = now.generation));
            return !now.movable && now.aim.checked && now.act == act;
        });
    };
    CHECK(carry(second, Act::insert) && scene().aim.program == L"outro programa");
    CHECK(carry(outside, Act::copy) && scene().aim.program == L"destination_tests" && carry(second, Act::insert));
    press(confirm);
    CHECK(until([] { return confirmations == 2; }) && until([] { return scene().note && scene().note->title.starts_with(L"Inserido"); }));
    CHECK(second.text(101) == said + other && outside.text(101) == first && !typed);

    // Uma recusa de inserir sai da tela quando a pessoa passa a copiar.
    CHECK(dictate());
    press(pause);
    CHECK(ready() && scene().act == Act::insert);
    key_down = VK_SHIFT;
    press(confirm);
    CHECK(until([] { return scene().refused; }) && scene().card->title == L"Uma tecla ficou presa");
    key_down = 0;
    CHECK(pick(Act::copy) && until([] { return !scene().refused && scene().mood == Mood::paused && scene().act == Act::copy; }));
    CHECK(profiles_file() == R"({"version":2,"programs":{"destination_tests":"copy","outro programa":"copy"},"sites":{}})" "\n");
    CHECK(pick(Act::insert) && until([] { return scene().act == Act::insert; }));
    CHECK(profiles_file() == R"({"version":2,"programs":{"destination_tests":"copy","outro programa":"insert"},"sites":{}})" "\n");
    press(cancel);
    CHECK(until([] { return shows(L"| Repouso |"); }) && confirmations == 2 && !particular);
    return true;
}

// A escolha de enviar, do clique até a tecla. Só vale depois de a pessoa ter visto a ação.
bool sending() {
    typing = true;
    Outside outside;
    CHECK(outside.window && outside.focus(101));
    facing = outside.window;
    const auto ready = [] { return paused() && until([] { return scene().editable && scene().mood == Mood::paused && scene().aim.checked; }); };
    const auto dictated = [&] { if (!dictate()) return false; press(pause); return ready(); };
    CHECK(dictated() && scene().act == Act::insert && pick_send(SendKey::ctrl_enter) && until([] { return scene().act == Act::send; }));
    CHECK(scene().hint == L"Insere e aperta Ctrl + Enter" && profiles_file() == R"({"version":2,"programs":{"destination_tests":"send:ctrl+enter"},"sites":{}})" "\n" && !typed);
    Sleep(400);
    for (int i = 0; i < 10; ++i) press(confirm);
    CHECK(until([] { return confirmations == 1; }) && until([] { return scene().note.has_value(); }) && scene().note->title == L"Inserido e Ctrl + Enter enviado");
    CHECK(quiet() && typed == 1 && modifier == VK_CONTROL && confirmations == 1 && taken().empty());
    // Confirmado durante a fala, depois de a ação ter ficado à vista.
    CHECK(dictate() && until([] { return scene().aim.checked && scene().act == Act::send; }) && scene().hint == L"Mouse 5 insere e envia");
    Sleep(400);
    press(confirm);
    CHECK(until([] { return confirmations == 2; }) && until([] { return scene().note.has_value(); }) && scene().note->glyph == Glyph::plane && typed == 2);
    // Trocar a tecla e confirmar sem dar tempo de ver só insere. Se o computador demorou, a tentativa não conta.
    bool hasty = false;
    for (int turn = 0; turn < 6 && !hasty; ++turn) {
        CHECK(dictated() && until([] { return scene().act == Act::send; }));
        const int before = typed, done = confirmations;
        CHECK(pick_send(turn % 2 ? SendKey::ctrl_enter : SendKey::alt_enter, true));
        CHECK(until([&] { return scene().mood == Mood::delivering || confirmations > done; }));
        const bool quick = GetTickCount64() - key_chosen < 200;
        CHECK(until([&] { return confirmations > done; }) && until([] { return scene().note.has_value(); }));
        if (!quick) continue;
        hasty = true;
        CHECK(typed == before && scene().note->title == L"Inserido, mas não enviado" && scene().note->detail == L"A ação mudou logo antes do Mouse 5. Envie você");
    }
    CHECK(hasty);
    // Uma tecla presa depois de o texto entrar impede o envio.
    CHECK(dictated() && until([] { return scene().act == Act::send; }));
    Sleep(400);
    const int before = typed, done = confirmations;
    key_down = 'A';
    press(confirm);
    CHECK(until([&] { return confirmations > done; }) && until([] { return scene().note.has_value(); }) && scene().note->detail == L"Houve uma tecla ou um clique. Envie você" && typed == before);
    key_down = 0;
    return true;
}

// Confirmado durante a fala, o texto ainda demora. Escolher outra ação nesse meio tempo vale só na próxima.
bool profiles_pending() {
    SetEnvironmentVariableW(L"ENUNCY_FAKE", L"slow");
    // O texto espera a escolha. Sem isso, em um computador lento ele chegaria antes dela.
    const auto name = L"Local\\Enuncy.Pendente." + std::to_wstring(GetCurrentProcessId());
    const auto gate = CreateEventW(nullptr, TRUE, FALSE, name.c_str());
    CHECK(gate && SetEnvironmentVariableW(L"ENUNCY_GATE", name.c_str()));
    Outside outside;
    CHECK(outside.window && outside.focus(101));
    facing = outside.window;
    const auto empty = outside.text(101);
    CHECK(dictate() && until([] { return scene().aim.checked; }) && scene().act == Act::insert);
    // A lista de ações só existe na janela grande.
    CHECK(panes::press(L"Mostrar o texto", editor));
    press(confirm);
    CHECK(until([] { return device.closed(); }) && !confirmations && pick(Act::copy));
    CHECK(scene().act == Act::insert && scene().aim.wanted == Act::insert && !confirmations && SetEvent(gate));
    CHECK(until([] { return confirmations == 1; }, 20000) && until([] { return scene().note && scene().note->title.starts_with(L"Inserido"); }));
    CHECK(outside.text(101) != empty && taken().empty() && !typed);
    const auto before = outside.text(101);
    CHECK(dictate() && until([] { return scene().act == Act::copy; }));
    press(confirm);
    CHECK(until([] { return confirmations == 2; }, 20000) && until([] { return scene().note && scene().note->title == L"Copiado"; }) && outside.text(101) == before && !taken().empty());
    return true;
}

// Com um arquivo que não se entende, tudo é inserir. A escolha vale até fechar, e o arquivo fica como está.
bool profiles_broken() {
    const auto before = profiles_file();
    Outside outside;
    const auto field = outside.text(101);
    CHECK(!before.empty() && outside.window && outside.focus(101));
    facing = outside.window;
    CHECK(dictate());
    press(pause);
    CHECK(paused() && until([] { return scene().editable && scene().mood == Mood::paused && scene().aim.checked; }));
    CHECK(scene().act == Act::insert && !scene().aim.lasting && pick(Act::copy) && until([] { return scene().act == Act::copy; }) && profiles_file() == before);
    press(confirm);
    CHECK(until([] { return confirmations == 1; }) && !taken().empty() && outside.text(101) == field && profiles_file() == before);
    return true;
}

// Uma inserção de verdade na janela em uso, conferida por outra leitura que não a do produto.
void insertion(int number, std::string_view kind, HWND expected) {
    static proof::Automation reader;
    static proof::Board board;
    const auto window = GetForegroundWindow();
    if (window != expected) {
        std::printf("%02d | outra janela na frente\n", number);
        return;
    }
    const auto focus = [&] {
        GUITHREADINFO info{sizeof(info)};
        return GetGUIThreadInfo(GetWindowThreadProcessId(window, nullptr), &info) ? info.hwndFocus : nullptr;
    };
    const auto read = [&]() -> std::optional<std::wstring> {
        proof::Field field;
        if (proof::identify(reader, window, focus(), field) != proof::Refusal::none || !field.editable()) return {};
        return proof::read(reader, field);
    };
    // Sem os espaços, porque o campo pode trocar as quebras de linha.
    const auto times = [](std::wstring all, std::wstring part) {
        const auto tight = [](std::wstring& s) { std::erase_if(s, [](wchar_t c) { return c <= L' ' || c == 0xA0; }); };
        tight(all);
        tight(part);
        int count = 0;
        for (auto at = all.find(part); at != all.npos; at = all.find(part, at + 1)) ++count;
        return count;
    };
    const auto settled = [] { return until([] { return scene().editable && scene().provisional.empty() && scene().mood == Mood::paused; }); };
    const auto say = [&](const char* what) { std::printf("%02d | %s\n", number, what); std::fflush(stdout); };
    press(start);
    speak();
    if (!spoken()) return say("a fala falsa falhou");
    press(pause);
    if (!paused() || !settled() || !until([] { return scene().aim.checked && scene().mood == Mood::paused; })) return say("sem texto");
    const auto barrier = scene().aim.barrier;
    auto more = (kind == "lines" ? L"\r" : L" ") + std::wstring(L"Teste ") + std::to_wstring(number / 10) + std::to_wstring(number % 10) + L" à noite.";
    for (const auto c : more) PostMessageW(editor, WM_CHAR, c, 1);
    if (!until([&] { return scene().text.ends_with(L"à noite."); })) return say("edição perdida");
    const auto text = scene().text;
    const auto before = read();
    const auto kept = board.keep();
    // enter, ctrl e alt escolhem enviar com aquela tecla. away troca de aba logo depois de confirmar.
    const std::string_view keys_of[]{"enter", "ctrl", "alt"};
    const auto key_at = std::ranges::find(keys_of, kind) - keys_of;
    const bool sends = key_at < 3, choosing = kind == "copy" || kind == "insert" || sends;
    if (kind == "front" || choosing) {
        INPUT keys[4]{};
        for (int i = 0; i < 4; ++i) {
            keys[i].type = INPUT_KEYBOARD;
            keys[i].ki.wVk = i == 0 || i == 3 ? VK_CONTROL : VK_F2;
            keys[i].ki.dwFlags = i > 1 ? KEYEVENTF_KEYUP : 0;
        }
        SendInput(4, keys, sizeof(INPUT));
        if (!until([] { return GetForegroundWindow() == editor; }, 2000)) return say("o editor não veio para a frente");
    }
    if (choosing) {
        // Só teclas de verdade: Alt+D abre, a seta anda e Enter escolhe.
        const Act order[]{Act::insert, Act::copy, Act::send};
        const Wish wanted = sends ? Wish{Act::send, static_cast<SendKey>(key_at)} : kind == "copy" ? Act::copy : Act::insert;
        const auto type = [](std::initializer_list<int> codes) {
            std::vector<INPUT> keys;
            for (const bool up : {false, true}) {
                std::vector<int> order(codes);
                if (up) std::reverse(order.begin(), order.end());
                for (const int code : order) {
                    INPUT key{INPUT_KEYBOARD, {}};
                    key.ki.wVk = static_cast<WORD>(code);
                    key.ki.dwFlags = up ? KEYEVENTF_KEYUP : 0;
                    keys.push_back(key);
                }
            }
            // Fora do editor, nenhuma tecla é enviada.
            return GetForegroundWindow() == editor && SendInput(static_cast<UINT>(keys.size()), keys.data(), sizeof(INPUT)) == keys.size();
        };
        if (scene().aim.kept == wanted) return say("a ação já era a pedida");
        if (!type({VK_MENU, 'D'}) || !until([] { return selection() != nullptr; }, 2000)) return say("Alt+D não abriu a escolha");
        Sleep(700);
        for (auto from = std::ranges::find(order, scene().aim.kept.act) - order, to = std::ranges::find(order, wanted.act) - order; from != to; from += from < to ? 1 : -1) {
            if (!type({from < to ? VK_DOWN : VK_UP})) return say("outra janela na frente");
            Sleep(200);
        }
        if (sends) {
            // A linha abre as teclas, e a escolha continua aberta.
            if (!type({VK_RETURN}) || !until([] { return selection() && scene().aim.kept.act == Act::send; }, 2000)) {
                const auto seen = scene();
                std::printf("%02d | site '%ls' incerto %d | consultado %d | motivo %d | campo %d\n", number, seen.aim.site.name.c_str(), seen.aim.site.vague, seen.aim.checked, static_cast<int>(seen.aim.barrier), seen.aim.field);
                PostMessageW(editor, WM_KEYDOWN, VK_ESCAPE, 1);
                press(cancel);
                until([] { return shows(L"| Repouso |"); });
                return say("a linha de enviar não valeu");
            }
            Sleep(300);
            if (!type({VK_DOWN})) return say("outra janela na frente");
            for (auto i = key_at; i > 0; --i) { Sleep(200); if (!type({VK_RIGHT})) return say("outra janela na frente"); }
            Sleep(200);
        }
        if (!type({VK_RETURN}) || !until([&] { return !selection() && scene().aim.kept == wanted && scene().act == wanted.act; }, 2000)) {
            const auto seen = scene();
            std::printf("%02d | aberta %d | guardada %d | ação %d | frente %s | texto %s | consultado %d | programa %ls | arquivo %s\n", number, selection() != nullptr, static_cast<int>(seen.aim.kept.act), static_cast<int>(seen.act),
                        GetForegroundWindow() == editor ? "editor" : "outra", seen.text == text ? "igual" : "DIFERENTE", seen.aim.checked, seen.aim.program.c_str(), profiles_file().c_str());
            press(cancel);
            until([] { return shows(L"| Repouso |"); });
            return say("Enter não escolheu");
        }
        if (GetForegroundWindow() != editor || scene().text != text) return say("a escolha mexeu no foco ou no texto");
        std::printf("%02d | escolhido por teclado: %s | arquivo %s", number, kind.data(), profiles_file().c_str());
    }
    const auto act = scene().act;
    // A ação precisa ter ficado à vista.
    if (act == Act::send) Sleep(350);
    const auto began = proof::Clock::now();
    press(confirm);
    if (kind == "away") {
        // Em volta do momento em que a tecla sai.
        Sleep(400 + number * 71 % 1300);
        INPUT keys[4]{};
        for (int i = 0; i < 4; ++i) {
            keys[i].type = INPUT_KEYBOARD;
            keys[i].ki.wVk = i == 0 || i == 3 ? VK_CONTROL : VK_TAB;
            keys[i].ki.dwFlags = i > 1 ? KEYEVENTF_KEYUP : 0;
        }
        if (GetForegroundWindow() == window) SendInput(4, keys, sizeof(INPUT));
    }
    const bool ended = until([] { return scene().note || scene().refused; }, 9000);
    const auto took = proof::since(began);
    const auto now = scene();
    const char* result = !ended ? "SEM FIM" : now.refused ? "não inserido" : now.note->glyph == Glyph::check ? "inserido" : now.note->glyph == Glyph::plane ? "enviado" : now.note->title == L"Inserido, mas não enviado" ? "retido" : now.note->glyph == Glyph::eye ? "não conferido" : "copiado";
    // Sem confirmação, a área demora mais a voltar.
    Sleep(ended && !now.refused && now.note->glyph == Glyph::eye ? 2200 : 300);
    if (kind == "undo" || kind == "typed") {
        // Desfaz pelo mesmo pedido do botão. O campo tem de voltar ao que era, ou ficar intacto se o trecho mudou.
        if (!now.note || now.note->button != L"Desfazer") return say("sem o botão Desfazer");
        if (kind == "typed") {
            // A pessoa mexe no trecho antes de desfazer. Só vale na janela esperada.
            if (GetForegroundWindow() != window) return say("outra janela na frente");
            INPUT key[4]{};
            for (int i = 0; i < 4; ++i) { key[i].type = INPUT_KEYBOARD; key[i].ki.wVk = i < 2 ? VK_LEFT : 'X'; key[i].ki.dwFlags = (i % 2 ? KEYEVENTF_KEYUP : 0) | (i < 2 ? KEYEVENTF_EXTENDEDKEY : 0); }
            SendInput(4, key, sizeof(INPUT));
            Sleep(400);
        }
        const auto between = read();
        const auto started = proof::Clock::now();
        PostMessageW(tray, WM_APP + 3, static_cast<WPARAM>(Command::withdraw) | static_cast<WPARAM>(now.closed) << 8, 0);
        const bool done = until([] { return scene().editable && (scene().mood == Mood::paused || scene().refused); }, 9000);
        const auto lasted = proof::since(started);
        const auto shown = scene();
        const auto later = read();
        const auto same = board.keep();
        std::printf("%02d | %s | %s | campo %s | %.0f ms | área %s | foco %s | rascunho %s\n", number, std::string(kind).c_str(),
                    !done ? "SEM FIM" : !shown.refused ? "desfeito" : shown.card->title == L"Desfazer não conferido" ? "não conferido" : "recusado",
                    !before || !later || !between ? "sem leitura" : *later == *before ? "como antes" : *later == *between ? "intacto" : "DIFERENTE", lasted,
                    proof::Board::same(kept, same) ? "igual" : "DIFERENTE", GetForegroundWindow() == window ? "certo" : "ERRADO", shown.text == text ? "igual" : "DIFERENTE");
        std::fflush(stdout);
        press(cancel);
        until([] { return shows(L"| Repouso |"); });
        Sleep(500);
        return;
    }
    const bool returned = GetForegroundWindow() == window;
    const auto after = read();
    const auto left = board.keep();
    if (act == Act::send && now.note) std::printf("%02d | site %ls | %ls | %ls\n", number, now.aim.site.name.c_str(), now.note->title.c_str(), now.note->detail.c_str());
    std::printf("%02d | %s | motivo %d, antes %d | %.0f ms | %d vez | área %s | foco %s\n", number, result, static_cast<int>(now.refused ? now.aim.barrier : Barrier::none),
                static_cast<int>(barrier), took, before && after ? times(*after, text) - times(*before, text) : -1,
                proof::Board::same(kept, left) ? "igual" : "DIFERENTE", returned ? "certo" : "ERRADO");
    std::fflush(stdout);
    if (now.refused) { press(cancel); until([] { return shows(L"| Repouso |"); }); }
    Sleep(900);
}

// Bancada de E4 na tela em uso, com as janelas verdadeiras e a fonte falsa. Só roda com a pessoa avisada.
// Recebe um comando por linha e mostra o que se sabe do destino. Só insert escreve, e só envia quando a escolha é enviar.
bool live() {
    SetEnvironmentVariableW(L"ENUNCY_FAKE", L"rules");
    CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    const auto now = [] { return std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now().time_since_epoch()).count(); };
    std::atomic<bool> over = false;
    std::atomic<double> origin = now();
    std::thread watcher([&] {
        for (Aim before; !over; Sleep(1)) {
            const auto aim = scene().aim;
            if (aim == before) continue;
            before = aim;
            std::printf("destino %.0f ms | %ls | %s | %s | %d\n", now() - origin, aim.name.c_str(), aim.checked ? "consultado" : "consultando",
                        aim.field ? "campo" : "janela", static_cast<int>(aim.barrier));
            std::fflush(stdout);
        }
    });
    const auto open = [&]() -> double {
        const int opens = device.opens;
        origin = now();
        press(start);
        return until([&] { return device.opens > opens; }) ? now() - origin : -1;
    };
    char line[64]{};
    while (std::fgets(line, sizeof(line), stdin)) {
        const std::string_view command(line, std::strcspn(line, "\r\n"));
        origin = now();
        if (command == "start") std::printf("microfone falso aberto em %.1f ms\n", open());
        else if (command == "pause") press(pause);
        else if (command == "cancel") press(cancel);
        else if (command.starts_with("insert ")) {
            // insert número tipo janela
            int number = 0;
            char kind[16]{};
            unsigned long long window = 0;
            if (sscanf_s(line, "insert %d %15s %llu", &number, kind, static_cast<unsigned>(sizeof(kind)), &window) == 3)
                insertion(number, kind, reinterpret_cast<HWND>(static_cast<ULONG_PTR>(window)));
            std::printf("pronto\n");
        }
        else if (command == "measure") {
            std::vector<double> times;
            for (int i = 0; i < 40; ++i) {
                times.push_back(open());
                Sleep(60);
                press(cancel);
                if (!until([] { return shows(L"| Repouso |") && device.closed(); })) break;
                Sleep(60);
            }
            std::sort(times.begin(), times.end());
            std::printf("abertura em %zu vezes: mediana %.1f, p95 %.1f, maior %.1f ms\n", times.size(), times[times.size() / 2], times[times.size() * 19 / 20], times.back());
        } else break;
        std::fflush(stdout);
    }
    press(cancel);
    Sleep(200);
    over = true;
    watcher.join();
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
    // Com um campo pronto, a dica fala do revisor. Sem ele, falaria do destino.
    Outside outside;
    CHECK(outside.window && outside.focus(101));
    facing = outside.window;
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
    if (scenario == "voice") return voice();
    if (scenario == "review") return review();
    if (scenario == "isolation") return isolation();
    if (scenario == "destination") return destination();
    if (scenario == "small_undo") return small_undo();
    if (scenario == "sound_undo") return sound_undo();
    if (scenario == "profiles") return profiles();
    if (scenario == "profiles_pending") return profiles_pending();
    if (scenario == "profiles_broken") return profiles_broken();
    if (scenario == "sending") return sending();
    if (scenario == "live") return live();
    return false;
}
} // namespace

int main(int argc, char** argv) {
    // Em uma tela dividida com outros testes, o Windows fecha o menu da bandeja quando outro programa pega a frente, e a escolha se perde.
    // "live" é a prova na tela em uso, só com autorização.
    if (argc == 2 && argv[1] != std::string_view("live")) return aside(std::wstring(argv[1], argv[1] + std::strlen(argv[1])));
    if (argc != 2 && (argc != 3 || argv[1] != std::string_view("run"))) return 1;
    scenario = argv[argc - 1];
    if (scenario == "arguments") return arguments() ? 0 : 1;
    Folder engine;
    folder = &engine;
    const auto name = L"Local\\Enuncy.Local." + std::to_wstring(GetCurrentProcessId());
    Shell shell{name.c_str(), register_message, notify};
    shell.mode = scenario == "isolation" ? Mode::test : Mode::local;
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
        shell.insist = true;
    }
    shell.look = engine.root / L"editor.json";
    shell.profiles = engine.root / L"profiles.json";
    shell.phrases = engine.root / L"commands.json";
    if (scenario == "profiles_broken") std::ofstream(shell.profiles, std::ios::binary) << R"({"version":1,"programs":{"destination_tests":"send"}})";
    if (scenario == "sound_undo") {
        // Só os sons do ditado.
        std::ofstream(shell.look, std::ios::binary) << R"({"version":1,"theme":"system","compact":false,"width":660,"height":0,"sounds":true,"soundDictation":true})";
        shell.sound = [](const BYTE* wave) {
            DWORD size = 0;
            if (wave) std::memcpy(&size, wave + 4, 4);
            std::lock_guard lock(rung_lock);
            if (wave) rung.emplace_back(wave, wave + size + 8);
            return true;
        };
    }
    shell.staged = stage;
    // Na tela, só o teclado e a área de transferência da inserção são de verdade. Copiar a pedido continua de lado.
    if (scenario == "live") shell.hands.copy = copy_aside, shell.hands.paste = paste_aside;
    if (scenario != "live") {
        shell.aiming = {5000, 300, 20000, 0, 100};
        shell.hands = {nullptr, raise_aside, key_aside, type_aside, copy_aside, paste_aside};
        shell.inserting = {1000, 1000, 5000, 5000, 5000, 1000, 5000, 100, 10000};
    }
    window_thread = GetCurrentThreadId();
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
