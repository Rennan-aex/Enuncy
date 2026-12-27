// Preferências do programa inteiro, com a janela real, processos reais, as DLLs falsas e a fonte falsa.
// Cada execução usa uma pasta e uma chave do registro próprias, nunca as da pessoa.
#include "fake_source.hpp"
#include "launch.hpp"
#include "local.hpp"
#include "scene.hpp"

#include <bcrypt.h>
#include <winioctl.h>
#include <algorithm>
#include <chrono>
#include <cstdio>
#include <fstream>
#include <iterator>
#include <map>
#include <set>

using namespace enuncy;
using namespace std::literals;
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
using Kind = Request::Kind;
constexpr UINT toggle = 1, startup = 3, pausing = 4, glimpse = 8;
constexpr auto speech_exe = L"speech_whisper.exe", review_exe = L"review_llama.exe";

std::mutex text_mutex;
std::wstring last;
std::wstring seen() {
    std::lock_guard lock(text_mutex);
    return last;
}
bool shows(std::wstring_view part) { return seen().find(part) != std::wstring::npos; }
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
    return std::ranges::all_of(children, [](HANDLE child) { return WaitForSingleObject(child, 0) == WAIT_OBJECT_0; });
}
std::size_t created(const wchar_t* image = nullptr) {
    std::lock_guard lock(watch);
    return image ? std::ranges::count(images, std::wstring(image)) : images.size();
}

std::string read_bytes(const fs::path& file) {
    std::ifstream stream(file, std::ios::binary);
    return {std::istreambuf_iterator<char>(stream), {}};
}
void write_bytes(const fs::path& file, std::string_view text) { std::ofstream(file, std::ios::binary) << text; }
std::string hash_of(const std::string& bytes) {
    UCHAR digest[32]{};
    BCryptHash(BCRYPT_SHA256_ALG_HANDLE, nullptr, 0, reinterpret_cast<PUCHAR>(const_cast<char*>(bytes.data())), static_cast<ULONG>(bytes.size()), digest, 32);
    std::string text;
    char pair[3]{};
    for (const auto byte : digest) { sprintf_s(pair, "%02x", byte); text += pair; }
    return text;
}

struct Folder {
    fs::path root = fs::temp_directory_path() / (L"Enuncy F3 ação " + std::to_wstring(GetCurrentProcessId()));
    Profile profile{root / L"perfil", L"Software\\Enuncy F3 " + std::to_wstring(GetCurrentProcessId())};
    HKEY key{};
    Folder() {
        fs::create_directories(profile.directory);
        DWORD fresh{};
        if (RegCreateKeyExW(HKEY_CURRENT_USER, profile.run_key.c_str(), 0, nullptr, REG_OPTION_VOLATILE, KEY_ALL_ACCESS, nullptr, &key, &fresh) != ERROR_SUCCESS) std::abort();
        speech(L"motor");
        reviewer(L"revisor");
    }
    ~Folder() {
        until(exited);
        std::error_code ignored;
        fs::remove_all(root, ignored);
        RegCloseKey(key);
        RegDeleteKeyW(HKEY_CURRENT_USER, profile.run_key.c_str());
    }
    static fs::path beside(const wchar_t* name) {
        wchar_t self[32768];
        GetModuleFileNameW(nullptr, self, 32768);
        return fs::path(self).parent_path() / name;
    }
    void set(const fs::path& to, const wchar_t* dll, std::initializer_list<const wchar_t*> names, const wchar_t* prefix) const {
        const auto from = beside(dll);
        fs::create_directories(to / L"cuda");
        for (const auto name : names) fs::copy_file(from, to / L"cuda" / name, fs::copy_options::overwrite_existing);
        const auto hash = hash_of(read_bytes(from));
        SetEnvironmentVariableW((prefix + L"BYTES"s).c_str(), std::to_wstring(fs::file_size(from)).c_str());
        SetEnvironmentVariableW((prefix + L"HASH"s).c_str(), std::wstring(hash.begin(), hash.end()).c_str());
    }
    fs::path speech(const wchar_t* name) const {
        set(root / name, L"fake_whisper.dll", {L"ggml-base.dll", L"ggml.dll", L"whisper.dll", L"ggml-cpu-haswell.dll", L"ggml-cuda.dll"}, L"ENUNCY_FAKE_");
        write_bytes(root / name / L"modelo.bin", std::string(32, 'x'));
        write_bytes(root / name / L"vad.bin", std::string(16, 'x'));
        return root / name;
    }
    fs::path reviewer(const wchar_t* name) const {
        set(root / name, L"fake_llama.dll", {L"ggml-base.dll", L"llama.dll", L"ggml-cpu-haswell.dll", L"ggml-cuda.dll"}, L"ENUNCY_LLAMA_");
        write_bytes(root / name / L"revisor.gguf", std::string(64, 'x'));
        return root / name;
    }
    fs::path file(Store id) const { return local_file(profile, id); }
    std::set<std::wstring> names() const {
        std::set<std::wstring> all;
        for (const auto& entry : fs::directory_iterator(profile.directory)) all.insert(entry.path().filename().wstring());
        return all;
    }
    // O que está registrado para abrir com o Windows, nesta chave de teste. "" sem nada.
    std::wstring registered() const {
        wchar_t value[MAX_PATH]{};
        DWORD bytes = sizeof(value);
        return RegGetValueW(key, nullptr, L"Enuncy", RRF_RT_REG_SZ, nullptr, value, &bytes) == ERROR_SUCCESS ? value : L"";
    }
};
Folder* folder = nullptr;

// Muda a data do arquivo, como uma troca feita depois.
void touch(const fs::path& file) { fs::last_write_time(file, fs::last_write_time(file) + 5s); }

// O que a pessoa escreveria à mão. Os valores trocados substituem os padrões.
std::string third(const std::map<std::string, std::string>& changed = {}) {
    std::vector<std::pair<std::string, std::string>> fields{{"version", "3"}, {"start", "\"Ctrl+Mouse4\""}, {"pause", "\"Mouse4\""}, {"confirm", "\"Mouse5\""}, {"cancel", "\"Esc\""},
        {"suspended", "false"}, {"requirePause", "false"}, {"idleSeconds", "300"}, {"startup", "false"}, {"microphone", "\"\""}, {"review", "\"direct\""}, {"preview", "true"},
        {"power", "\"balanced\""}, {"engine", "\"\""}, {"engineSeal", "\"\""}, {"reviewer", "\"\""}, {"reviewerSeal", "\"\""}};
    std::string text;
    for (auto& [name, value] : fields) text += (text.empty() ? "{\"" : ",\"") + name + "\":" + (changed.contains(name) ? changed.at(name) : value);
    return text + "}\n";
}
// Com barras normais, como o README sugere para quem escreve à mão.
std::string json(const fs::path& path) {
    const auto text = path.generic_u8string();
    return "\"" + std::string(text.begin(), text.end()) + "\"";
}

// Uma abertura do programa, do começo ao fim.
struct Tip { std::wstring tip, title, body; };
FakeDevice device;
std::atomic<HWND> tray = nullptr, editor = nullptr;
Scene staged;
std::vector<Tip> balloons;
std::wstring tooltip;
std::map<int, UINT> bound;
std::vector<std::string> microphones;
Scene scene() {
    std::lock_guard lock(text_mutex);
    return staged;
}
Tip balloon() {
    std::lock_guard lock(text_mutex);
    return balloons.empty() ? Tip{} : balloons.back();
}
std::size_t announced() {
    std::lock_guard lock(text_mutex);
    return balloons.size();
}
bool holds(int id, UINT key) {
    std::lock_guard lock(text_mutex);
    return bound.contains(id) && bound[id] == key;
}
HWND WINAPI front() { return reinterpret_cast<HWND>(42); }
UINT WINAPI register_message(LPCWSTR) { return WM_APP + 50; }
BOOL WINAPI notify(DWORD action, PNOTIFYICONDATAW icon) {
    std::lock_guard lock(text_mutex);
    if (action == NIM_ADD || action == NIM_MODIFY) {
        tooltip = icon->szTip;
        if (icon->uFlags & NIF_INFO) balloons.push_back({icon->szTip, icon->szInfoTitle, icon->szInfo});
    }
    if (action == NIM_SETVERSION) tray = icon->hWnd;
    return TRUE;
}
BOOL WINAPI indicate(HWND window, LPCWSTR text) {
    if (window) editor = window;
    {
        std::lock_guard lock(text_mutex);
        last = text;
    }
    return SetWindowTextW(window, text);
}
BOOL WINAPI bind_key(HWND, int id, UINT, UINT key) {
    std::lock_guard lock(text_mutex);
    bound[id] = key;
    return TRUE;
}
BOOL WINAPI release_key(HWND, int id) {
    std::lock_guard lock(text_mutex);
    bound.erase(id);
    return TRUE;
}
Memory plenty() { return {8192, 8192}; }
std::wstring copied;
bool copy_aside(HWND, std::wstring_view text) { copied = text; return true; }
std::optional<std::wstring> paste_aside(HWND) { return copied; }
UINT WINAPI type_aside(UINT, LPINPUT, int) { return 0; }
SHORT WINAPI key_aside(int) { return 0; }
BOOL WINAPI raise_aside(HWND) { return FALSE; }

const Machine machine{[](const std::string& microphone) {
    microphones.push_back(microphone);
    return device.factory();
}, {}, speech_exe, review_exe};

class Opened {
public:
    explicit Opened(const Request& request = {Kind::local}) : preferences_(folder->profile) {
        tray = nullptr;
        shell_ = make_shell(request, folder->profile, preferences_.current(), machine);
        shell_.instance = name_.c_str();
        shell_.register_message = register_message;
        shell_.notify = notify;
        shell_.foreground = front;
        shell_.indicate = indicate;
        shell_.bind = bind_key;
        shell_.release = release_key;
        shell_.mouse = false;
        shell_.memory = plenty;
        shell_.aiming = {5000, 300, 20000, 0, 100};
        shell_.hands = {nullptr, raise_aside, key_aside, type_aside, copy_aside, paste_aside};
        shell_.staged = [](Scene& now) {
            std::lock_guard lock(text_mutex);
            staged = now;
        };
        {
            std::lock_guard lock(text_mutex);
            balloons.clear();
            last.clear();
            staged = {};
        }
        // Os modos de teste não recebem preferências, como em main.
        thread_ = std::thread([this, kept = request.kind == Kind::local ? &preferences_ : nullptr] { result_ = run_host(shell_, kept); ended_ = true; });
        until([this] { return ended_ || (tray && !seen().empty()); });
    }
    ~Opened() { close(); }
    // Verdadeiro se saiu bem, sem microfone aberto.
    bool close() {
        if (!thread_.joinable()) return true;
        if (!ended_) PostMessageW(tray, WM_CLOSE, 0, 0);
        thread_.join();
        return !result_ && device.closed() && !device.violations;
    }
    const Shell& shell() const { return shell_; }

private:
    const std::wstring name_ = L"Local\\Enuncy.Prefs." + std::to_wstring(GetCurrentProcessId());
    Preferences preferences_;
    Shell shell_;
    std::thread thread_;
    std::atomic<bool> ended_ = false;
    int result_ = 1;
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
bool leave(HWND popup, WPARAM key) {
    PostMessageW(popup, WM_CHAR, key, 0);
    return until([&] { return !IsWindow(popup) || !IsWindowVisible(popup); });
}
// Escolhe um item pela letra sublinhada.
bool choose(WPARAM key) {
    const auto popup = menu();
    return popup && leave(popup, key);
}
// O que o menu mostra: linhas e estados. Fecha sem escolher.
struct Shown {
    std::vector<std::wstring> lines;
    std::map<UINT, UINT> states;
    bool has(std::wstring_view part) const { return std::ranges::any_of(lines, [&](const auto& line) { return line.find(part) != line.npos; }); }
    bool ticked(UINT id) const { return states.contains(id) && states.at(id) & MF_CHECKED; }
    bool grayed(UINT id) const { return !states.contains(id) || states.at(id) & MF_GRAYED; }
};
Shown look_at_menu() {
    Shown shown;
    const auto popup = menu();
    if (!popup) return shown;
    const auto handle = reinterpret_cast<HMENU>(SendMessageW(popup, 0x01E1 /* MN_GETHMENU */, 0, 0));
    for (int i = 0; i < GetMenuItemCount(handle); ++i) {
        wchar_t text[256]{};
        GetMenuStringW(handle, i, text, 256, MF_BYPOSITION);
        shown.lines.emplace_back(text);
        if (const auto id = GetMenuItemID(handle, i); id && id != UINT(-1)) shown.states[id] = GetMenuState(handle, i, MF_BYPOSITION);
    }
    PostMessageW(popup, WM_KEYDOWN, VK_ESCAPE, 0);
    until([&] { return !IsWindow(popup) || !IsWindowVisible(popup); });
    return shown;
}

enum { start, pause, confirm, cancel };
void press(unsigned action) {
    for (WPARAM generation = 0; generation < 64; ++generation) PostMessageW(tray, WM_APP + 2, generation << 8 | action, 42);
}
bool resting() { return until([] { return shows(L"| Repouso |"); }); }
bool dictate(unsigned action = start) {
    device.feed(40, {0.f});
    device.feed(20, {0.5f});
    device.feed(40, {0.f});
    const int opens = device.opens;
    press(action);
    return until([&] { return device.opens == opens + 1; }) && until([] { return device.drained() && shows(L"| Gravando | 00:00,9 |"); }) &&
        until([] { return scene().mood == Mood::recording; });
}
bool paused(const wchar_t* status = L"| Pausa |") { return until([&] { return device.closed() && shows(status); }); }
// Ditado curto do começo ao fim, só para provar que o motor certo respondeu.
bool speaks() {
    if (!dictate()) return false;
    press(pause);
    if (!paused() || !shows(L"\n\nação 16000 ")) return false;
    press(cancel);
    return resting();
}
bool silent() {
    const int attempts = device.attempts;
    const auto processes = created();
    Sleep(150);
    return attempts == device.attempts && device.closed() && processes == created();
}
// O pedido da janela, só para a cena à vista.
void ask(Command command) { PostMessageW(tray, WM_APP + 3, static_cast<WPARAM>(command), scene().generation); }
bool stored(const Settings& expected) { return until([&] { return Preferences(folder->profile).current() == expected; }); }

const std::string first_version = R"({"suspended":true, "version":1})";
const std::string second_version = R"({"version":2,"start":"F9","pause":"F10","confirm":"F11","cancel":"F12","suspended":true,"requirePause":true,"idleSeconds":60,"startup":false})" "\n";

// Versões anteriores sem perder valor, com cópia só na primeira gravação.
bool upgrade() {
    const auto file = folder->file(Store::settings), copy = folder->file(Store::previous);
    CHECK(file.filename() == L"settings.json" && copy.filename() == L"settings.v2.json");
    Settings one;
    one.suspended = true;
    Settings two = one;
    two.shortcuts = {"F9", "F10", "F11", "F12"};
    two.require_pause = true;
    two.idle_seconds = 60;
    two.power = Power::custom;
    for (const auto& [old, expected] : {std::pair{first_version, one}, std::pair{second_version, two}}) {
        write_bytes(file, old);
        fs::remove(copy);
        Preferences store(folder->profile);
        CHECK(store.writable() && store.current() == expected);
        CHECK(expected.review == Reviewing::direct && expected.preview && expected.microphone.empty() && expected.engine == EngineFolder{} && expected.reviewer == EngineFolder{});
        // Abrir e fechar o programa também não toca no arquivo.
        {
            Opened app;
            CHECK(until([] { return shows(L"Atalhos suspensos"); }) && app.close());
        }
        CHECK(read_bytes(file) == old && folder->names().size() == 1);
        auto next = expected;
        next.require_pause = !next.require_pause;
        CHECK(store.save(next) && read_bytes(copy) == old && read_bytes(file).starts_with(R"({"version":3,)"));
        CHECK(Preferences(folder->profile).current() == next);
        // Da segunda em diante, a cópia fica como está.
        next.idle_seconds = -1;
        CHECK(store.save(next) && read_bytes(copy) == old && Preferences(folder->profile).current() == next && folder->names().size() == 2);
    }
    // A cópia de uma mudança anterior dá lugar à nova.
    write_bytes(file, first_version);
    CHECK(Preferences(folder->profile).save(two) && read_bytes(copy) == first_version);
    // Outra coisa com o nome da cópia não é apagada, e sem cópia o original não muda.
    write_bytes(file, second_version);
    write_bytes(copy, "outra coisa");
    CHECK(!Preferences(folder->profile).save(one) && read_bytes(copy) == "outra coisa" && read_bytes(file) == second_version);
    fs::remove(copy);
    // Tudo o que a versão 3 guarda volta igual, com acento e barra.
    auto full = two;
    full.microphone = "{0.0.1.00000000}.{01234567-89ab-cdef-0123-456789abcdef}";
    full.review = Reviewing::model;
    full.preview = false;
    full.power = Power::economy;
    full.engine = {LR"(D:\Motores de fala\ação)", std::string(64, 'a')};
    full.reviewer = {L"E:/revisor", {}};
    CHECK(Preferences(folder->profile).save(full) && Preferences(folder->profile).current() == full);
    CHECK(read_bytes(file).find(R"("engine":"D:\\Motores de fala\\)") != std::string::npos && read_bytes(copy) == second_version);
    return true;
}

// O que não se entende fica como está, com os padrões seguros.
bool foreign() {
    const auto file = folder->file(Store::settings);
    const auto good = third();
    write_bytes(file, good);
    CHECK(Preferences(folder->profile).writable() && Preferences(folder->profile).current() == Settings{});
    const auto with = [](const char* name, const char* value) { return third({{name, value}}); };
    const std::vector<std::string> bad{"", "{}", good.substr(0, good.size() / 2), good.substr(0, good.size() - 2), good + "!", with("version", "4"), with("version", "2"), with("version", "\"3\""),
        std::string(good).insert(1, R"("extra":0,)"), std::string(good).insert(1, R"("version":3,)"), with("start", "\"Mouse4\""), with("start", "\"A\""), with("idleSeconds", "-2"), with("suspended", "0"),
        with("microphone", "1"), with("microphone", "\"\xC3\xA7\""), with("microphone", R"("a\\b")"), with("review", "\"Model\""), with("review", "model"), with("review", "true"), with("preview", "\"true\""), with("power", "\"turbo\""),
        with("engine", R"("C:\motor")"), with("engine", R"("C:\\motor\")"), with("engine", "\"\xC3\""), with("engine", "\"C:/a\tb\""), with("engine", "null"), with("engineSeal", "\"abc\""),
        third({{"engine", "\"C:/motor\""}, {"engineSeal", "\"" + std::string(64, 'A') + "\""}}), with("reviewerSeal", ("\"" + std::string(64, 'a') + "\"").c_str()),
        std::string(good).replace(good.find("\"preview\""), 9, "\"Preview\""), second_version.substr(0, second_version.size() - 3), std::string(second_version).insert(1, R"("review":"rules",)"),
        std::string(16 * 1024 + 1, ' ') + good};
    Settings next;
    next.suspended = true;
    for (const auto& text : bad) {
        write_bytes(file, text);
        Preferences guarded(folder->profile);
        if (guarded.writable()) std::fprintf(stderr, "aceito: %s\n", text.substr(0, 400).c_str());
        CHECK(!guarded.writable() && guarded.current() == Settings{} && !guarded.save(next) && read_bytes(file) == text && folder->names().size() == 1);
    }
    // Com o programa aberto, tudo funciona até fechar, e o arquivo continua igual.
    const auto future = third({{"version", "4"}, {"suspended", "true"}, {"review", "\"model\""}, {"engine", json(folder->root / L"motor")}});
    write_bytes(file, future);
    Opened app;
    CHECK(resting() && until([] { return announced() == 1; }) && balloon().title == L"Preferências não entendidas" && balloon().body.find(L"settings.json") != std::wstring::npos);
    auto shown = look_at_menu();
    CHECK(shown.has(L"Configuração não entendida") && shown.grayed(startup) && !shown.grayed(toggle) && !shown.grayed(pausing) && !shown.ticked(pausing) && shown.ticked(glimpse));
    CHECK(choose(L'p') && choose(L'm') && choose(L's') && until([] { return shows(L"Atalhos suspensos"); }));
    shown = look_at_menu();
    CHECK(shown.ticked(pausing) && !shown.ticked(glimpse) && !shown.has(L"Falha ao salvar"));
    CHECK(!device.attempts && !created() && app.close() && read_bytes(file) == future && folder->names().size() == 1);
    // Mudado por outro programa com o Enuncy aberto, também não é substituído.
    write_bytes(file, good);
    Opened again;
    write_bytes(file, future);
    CHECK(choose(L'p') && until([] { return look_at_menu().has(L"Falha ao salvar"); }) && read_bytes(file) == future);
    again.close();
    CHECK(read_bytes(file) == future);
    return true;
}

// Atalhos, pausa, tempo ocioso, suspensão e prévia continuam depois de fechar e abrir.
std::atomic<int> slow = 0;
void crawl(const char* step) { if (slow && step == "opened"sv) Sleep(slow); }
bool local() {
    const auto file = folder->file(Store::settings);
    write_bytes(file, third({{"start", "\"F9\""}, {"pause", "\"F10\""}, {"confirm", "\"F11\""}, {"cancel", "\"F12\""}, {"idleSeconds", "1"}, {"microphone", "\"microfone {1}\""}, {"power", "\"custom\""},
        {"review", "\"model\""}, {"engine", json(folder->root / L"motor")}, {"reviewer", json(folder->root / L"revisor")}}));
    write_bytes(folder->file(Store::look), R"({"version":1,"theme":"dark","compact":false,"width":660,"height":0,"review":true})");
    auto expected = Preferences(folder->profile).current();
    CHECK(expected.idle_seconds == 1 && expected.shortcuts[0] == "F9");
    passing = crawl;
    {
        Opened app;
        CHECK(resting() && holds(1, VK_F9) && microphones == std::vector<std::string>{"microfone {1}"});
        CHECK(until([] { return shows(L"| Turbo |"); }) && until([] { return !Preferences(folder->profile).current().reviewer.seal.empty(); }));
        // A janela diz os atalhos em uso.
        CHECK(dictate() && holds(2, VK_F10) && holds(3, VK_F11) && holds(4, VK_F12) && (scene().keys == std::array{L"F10"s, L"F11"s, L"F12"s}));
        press(pause);
        CHECK(paused() && created(review_exe) == 1);
        press(cancel);
        // O tempo ocioso guardado vale. O de sempre seria de cinco minutos.
        CHECK(resting() && until(exited, 8000));
        // Mudanças seguidas, com uma gravação ainda em curso, e o programa fechado logo depois.
        slow = 200;
        CHECK(choose(L'p') && choose(L'm') && choose(L's') && app.close());
        slow = 0;
    }
    expected.require_pause = expected.suspended = true;
    expected.preview = false;
    expected.engine.seal = Preferences(folder->profile).current().engine.seal;
    expected.reviewer.seal = Preferences(folder->profile).current().reviewer.seal;
    CHECK(Preferences(folder->profile).current() == expected && expected.engine.seal.size() == 64 && folder->names().size() == 2);
    {
        Opened app;
        CHECK(until([] { return shows(L"Atalhos suspensos"); }));
        auto shown = look_at_menu();
        CHECK(shown.ticked(pausing) && !shown.ticked(glimpse) && shown.has(L"Retomar atalhos") && !holds(1, VK_F9));
        press(start);
        CHECK(silent());
        CHECK(choose(L'r') && resting() && holds(1, VK_F9));
        // A pausa obrigatória vale: confirmar gravando não encerra. Sem prévia, nenhum texto aparece antes da pausa.
        CHECK(dictate());
        press(confirm);
        Sleep(200);
        CHECK(shows(L"| Gravando") && !shows(L"Prévia: ") && scene().provisional.empty());
        press(cancel);
        CHECK(resting());
        CHECK(choose(L'p') && choose(L'm') && app.close());
    }
    expected.require_pause = expected.suspended = false;
    expected.preview = true;
    CHECK(Preferences(folder->profile).current() == expected);
    Opened app;
    CHECK(resting() && look_at_menu().ticked(glimpse) && !look_at_menu().ticked(pausing) && app.close());
    return true;
}

// Um processo que morre em cada passo da gravação.
int steps_left = 0;
void die(const char*) { if (!steps_left--) TerminateProcess(GetCurrentProcess(), 77); }
int doomed(const wchar_t* directory, const wchar_t* key, int step) {
    Preferences store({directory, key});
    if (!store.writable()) return 2;
    auto next = store.current();
    next.require_pause = next.startup = true;
    next.engine.path = L"C:\\motor de ação";
    steps_left = step;
    passing = die;
    return store.save(next) ? 0 : 3;
}
bool crash() {
    const auto file = folder->file(Store::settings), copy = folder->file(Store::previous);
    wchar_t self[32768];
    GetModuleFileNameW(nullptr, self, 32768);
    for (const auto& old : {second_version, third({{"suspended", "true"}}), std::string{}}) {
        int step = 0;
        std::set<std::string> outcomes;
        for (bool finished = false; !finished; ++step) {
            CHECK(step < 20);
            for (const auto& name : folder->names()) fs::remove(folder->profile.directory / name);
            RegDeleteValueW(folder->key, L"Enuncy");
            if (!old.empty()) write_bytes(file, old);
            auto command = L"\""s + self + L"\" doomed \"" + folder->profile.directory.wstring() + L"\" \"" + folder->profile.run_key + L"\" " + std::to_wstring(step);
            STARTUPINFOW info{sizeof info};
            PROCESS_INFORMATION child{};
            CHECK(CreateProcessW(self, command.data(), nullptr, nullptr, FALSE, 0, nullptr, nullptr, &info, &child));
            WaitForSingleObject(child.hProcess, INFINITE);
            DWORD code = 0;
            GetExitCodeProcess(child.hProcess, &code);
            CloseHandle(child.hThread);
            CloseHandle(child.hProcess);
            CHECK(code == 0 || code == 77);
            finished = code == 0;
            // O arquivo antigo ou o novo, inteiro. A cópia também, e nada com um nome desconhecido.
            const auto now = read_bytes(file);
            Preferences after(folder->profile);
            CHECK(after.writable() && (now == old || (now.starts_with(R"({"version":3,)") && after.current().engine.path == L"C:\\motor de ação" && after.current().require_pause)));
            CHECK(fs::exists(file) == !(old.empty() && now.empty()) && (!fs::exists(copy) || read_bytes(copy) == old));
            // Trocado o formato, a cópia já existe.
            CHECK(old != second_version || now == old || fs::exists(copy));
            for (const auto& name : folder->names()) CHECK(recognize(name).has_value());
            outcomes.insert(now);
            // A próxima gravação funciona.
            auto next = after.current();
            next.require_pause = true;
            next.idle_seconds = 7;
            next.startup = true;
            CHECK(after.save(next) && Preferences(folder->profile).current() == next && folder->registered().starts_with(L"\""));
        }
        std::printf("%d passos\n", step);
        // Os dois lados da troca foram vistos.
        CHECK(outcomes.size() == 2 && step >= (old == second_version ? 7 : 5));
    }
    // A sobra de um processo que caiu com o mesmo número dá lugar à gravação nova.
    write_bytes(folder->profile.directory / (L"settings.json." + std::to_wstring(GetCurrentProcessId()) + L".tmp"), "metade");
    CHECK(Preferences(folder->profile).save({}) && Preferences(folder->profile).current() == Settings{});
    // Outro programa lendo o arquivo na hora da troca só atrasa a gravação. Se não solta, vale o arquivo antigo.
    for (const DWORD busy_ms : {200, 3000}) {
        static DWORD wait_ms;
        wait_ms = busy_ms;
        static std::jthread reader;
        passing = [](const char* step) {
            if (step != "registered"sv) return;
            const auto held = CreateFileW(folder->file(Store::settings).c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, 0, nullptr);
            reader = std::jthread([held] { Sleep(wait_ms); CloseHandle(held); });
        };
        const auto before = read_bytes(file);
        Preferences store(folder->profile);
        auto next = store.current();
        next.idle_seconds = static_cast<int>(busy_ms);
        const bool kept = store.save(next);
        passing = nullptr;
        reader.join();
        CHECK(kept == (busy_ms == 200) && (kept ? Preferences(folder->profile).current() == next : read_bytes(file) == before) && folder->names().size() == 1);
    }
    for (const auto* name : {L"settings.json", L"settings.v2.json", L"editor.json", L"profiles.json", L"commands.json", L"editor.json.12.tmp", L"settings.12.tmp"}) CHECK(recognize(name));
    for (const auto* name : {L"", L"settings", L"settings.json.bak", L"settings.json..tmp", L"settings.json.x.tmp", L"settings..tmp", L"meusettings.json", L"notas.txt"}) CHECK(!recognize(name));
    CHECK(local_files().size() == 5 && local_file({}, Store::look).empty());
    for (const auto& one : local_files()) CHECK(*one.purpose && local_file(folder->profile, one.id).filename() == one.name && recognize(one.name) == one.id);
    return true;
}

// Sem argumento, o modo local. Sem pasta aceita, um aviso e nenhum microfone.
bool open() {
    const auto file = folder->file(Store::settings);
    CHECK(read_request({}).kind == Kind::local);
    {
        Opened app(read_request({}));
        CHECK(app.shell().mode == Mode::local && app.shell().speech.model == L"Turbo" && app.shell().speech.helper.executable == speech_exe);
        CHECK(resting() && shows(L"Enuncy LOCAL | sem motor de fala | nada é enviado"));
        CHECK(until([] { return announced() == 1; }) && balloon().title == L"Motor de fala não escolhido" && balloon().body.find(L"O microfone não abre") != std::wstring::npos && balloon().tip == L"Enuncy | sem motor de fala");
        CHECK(look_at_menu().has(L"sem motor de fala") && silent() && !device.attempts);
        // Pedir o ditado explica e não abre nada, nem ao tentar de novo.
        for (const auto action : {start, pause}) {
            press(action);
            CHECK(until([] { return shows(L"Motor de fala ausente"); }) && until([] { return scene().card.has_value(); }));
            CHECK(scene().card->title == L"Motor de fala não escolhido" && silent() && !device.attempts && !created());
        }
        press(cancel);
        CHECK(resting() && until([] { return announced() == 1; }) && app.close());
        // Abrir e fechar não cria arquivo.
        CHECK(folder->names().empty());
    }
    write_bytes(file, third({{"engine", json(folder->root / L"motor")}}));
    {
        Opened app;
        CHECK(until([] { return shows(L"Enuncy LOCAL | Turbo | nada é enviado"); }) && resting() && silent() && !device.attempts && !created());
        CHECK(!announced() && speaks() && created(speech_exe) == created() && created() == 1);
        CHECK(app.close());
    }
    // A conferência aceita fica guardada, e a próxima abertura já começa pronta.
    CHECK(Preferences(folder->profile).current().engine.seal.size() == 64);
    const auto kept = read_bytes(file);
    {
        Opened app;
        CHECK(until([&] { return app.shell().engine->state() == FolderState::ready; }) && !app.shell().engine->percent() && resting() && until([] { return shows(L"| Turbo |"); }) && !announced());
        // Trocado com o programa aberto, o motor não abre, e o aviso diz por quê.
        const auto model = folder->root / L"motor" / L"modelo.bin";
        write_bytes(model, std::string(31, 'x') + "y");
        touch(model);
        const int attempts = device.attempts;
        press(start);
        CHECK(until([] { return shows(L"Motor de fala ausente") && scene().card; }) && until([] { return scene().card->title == L"Motor de fala recusado"; }));
        CHECK(silent() && device.attempts == attempts && created() == 1);
        press(cancel);
        CHECK(until([] { return shows(L"| motor de fala recusado |"); }) && app.close() && read_bytes(file) == kept);
    }
    {
        Opened app;
        CHECK(until([] { return announced() == 1; }) && balloon().title == L"Motor de fala recusado" && !created(L"enuncy_speech.exe"));
        press(start);
        CHECK(until([] { return shows(L"Motor de fala ausente"); }) && silent() && created() == 1 && app.close());
    }
    // Um caminho de rede ou relativo não é conferido.
    for (const auto* path : {"\"motor\"", "\"//servidor/motor\""}) {
        write_bytes(file, third({{"engine", path}}));
        Opened app;
        CHECK(resting() && until([] { return announced() == 1; }) && balloon().title == L"Pasta do motor recusada");
        press(start);
        CHECK(until([] { return shows(L"Motor de fala ausente"); }) && silent() && created() == 1 && app.close());
    }
    return true;
}

// Só os arquivos do conjunto, conferidos por hash, e de novo quando mudam.
bool folders() {
    const auto root = folder->root / L"motor";
    std::atomic<int> ended = 0;
    const auto check = [&](const std::string& seal = {}) {
        auto made = engine_check(root, seal);
        made->watch([&] { ++ended; });
        return made;
    };
    const auto settled = [](FolderCheck& one) {
        one.ready();
        return until([&] { return one.state() != FolderState::checking; }) ? one.state() : FolderState::checking;
    };
    auto good = check();
    CHECK(good->state() == FolderState::waiting && good->seal().empty() && !good->ready());
    CHECK(until([&] { return good->state() == FolderState::ready; }) && until([&] { return ended == 1; }) && good->ready() && good->percent() == 100 && good->seal().size() == 64);
    const auto seal = good->seal();
    // Uma conferência guardada vale sem ler tudo de novo. A de outra pasta não.
    auto kept = check(seal);
    CHECK(kept->ready() && !kept->percent() && ended == 1);
    const auto other = folder->speech(L"outro");
    CHECK(!engine_check(other, seal)->ready());
    // Cada arquivo do conjunto conta: trocado com o mesmo tamanho, com outro tamanho ou ausente.
    for (const auto* name : {L"modelo.bin", L"vad.bin", L"cuda/ggml-base.dll", L"cuda/ggml.dll", L"cuda/whisper.dll", L"cuda/ggml-cpu-haswell.dll", L"cuda/ggml-cuda.dll"}) {
        const auto file = root / name;
        const auto bytes = read_bytes(file);
        const auto date = fs::last_write_time(file);
        CHECK(kept->ready());
        auto wrong = bytes;
        wrong.back() ^= 1;
        write_bytes(file, wrong);
        fs::last_write_time(file, date + 5s);
        // Percebido na hora por quem já tinha aceitado, e recusado depois de ler.
        CHECK(!kept->ready() && settled(*kept) == FolderState::refused && kept->seal() == seal && settled(*check()) == FolderState::refused);
        // Reprovado, não lê tudo a cada tentativa.
        const int before = ended;
        CHECK(!kept->ready() && kept->state() == FolderState::refused && ended == before);
        write_bytes(file, bytes + "x");
        CHECK(!kept->ready() && kept->state() == FolderState::refused && settled(*check()) == FolderState::refused);
        fs::remove(file);
        CHECK(!kept->ready() && kept->state() == FolderState::refused);
        // De volta com outra data, só vale depois de conferir de novo.
        write_bytes(file, bytes);
        fs::last_write_time(file, date + 9s);
        CHECK(!kept->ready() && until([&] { return kept->ready(); }) && kept->seal() != seal);
        fs::last_write_time(file, date);
        CHECK(!kept->ready() && until([&] { return kept->ready(); }) && kept->seal() == seal);
    }
    CHECK(settled(*reviewer_check(folder->root / L"revisor", {})) == FolderState::ready && settled(*reviewer_check(root, {})) == FolderState::refused);
    // Nunca da rede, nem de um caminho que depende de onde o programa abriu.
    for (const auto* path : {L"motor", L".\\motor", L"\\motor", L"C:motor", L"\\\\servidor\\motor", L"//servidor/motor", L"\\\\?\\C:\\motor", L"\\\\.\\C:\\motor", L"\\\\localhost\\c$\\motor", L"1:\\motor"}) {
        const auto made = engine_check(path, seal);
        CHECK(!local_folder(path) && !made->ready() && made->state() == FolderState::foreign);
    }
    CHECK(engine_check({}, {})->state() == FolderState::none && !engine_check({}, {})->ready());
    CHECK(local_folder(root) && local_folder(root.generic_wstring()));
    // Uma leitura longa não segura quem pergunta, mostra o andamento e para a pedido.
    const auto large = folder->root / L"grande";
    fs::create_directories(large);
    constexpr std::uintmax_t bytes = 4ull << 30;
    const auto file = CreateFileW((large / L"g.bin").c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, 0, nullptr);
    DWORD ignored = 0;
    FILE_END_OF_FILE_INFO end{};
    end.EndOfFile.QuadPart = bytes;
    CHECK(DeviceIoControl(file, FSCTL_SET_SPARSE, nullptr, 0, nullptr, 0, &ignored, nullptr) && SetFileInformationByHandle(file, FileEndOfFileInfo, &end, sizeof end));
    CloseHandle(file);
    FolderCheck slow_one(large, {{L"g.bin", bytes, std::string(64, '0')}});
    const auto asked = GetTickCount64();
    CHECK(!slow_one.ready() && GetTickCount64() - asked < 1000 && slow_one.state() == FolderState::checking);
    CHECK(until([&] { return slow_one.percent() > 0; }, 30000) && !slow_one.ready() && slow_one.percent() < 100);
    // Preso enquanto é lido, ninguém troca o arquivo no meio.
    CHECK(slow_one.state() == FolderState::checking && !DeleteFileW((large / L"g.bin").c_str()));
    slow_one.cancel();
    CHECK(until([&] { return slow_one.state() == FolderState::cancelled; }, 3000) && slow_one.seal().empty());
    CHECK(!slow_one.ready() && slow_one.state() == FolderState::checking);
    return true;
}

// O modo de revisão muda com o programa aberto, e a estrela nunca liga o modelo sozinha.
bool review() {
    const auto file = folder->file(Store::settings), star = folder->file(Store::look);
    const std::wstring said = L"Marque na terça, não, na quinta. Houveram problemas , viu.", ruled = L"Marque na quinta. Houve problemas, viu.";
    SetEnvironmentVariableW(L"ENUNCY_FAKE", L"rules");
    const auto with = [](const char* mode) { return third({{"review", mode}, {"idleSeconds", "-1"}, {"engine", json(folder->root / L"motor")}, {"reviewer", json(folder->root / L"revisor")}}); };
    const auto ready = [] { return until([] { return shows(L"| Turbo |"); }) && resting(); };
    const auto text = [](const std::wstring& expected) { return until([&] { const auto now = scene(); return now.editable && now.text.starts_with(expected); }); };
    // Direto, e o revisor com pasta aceita não é chamado.
    write_bytes(file, with("\"direct\""));
    {
        Opened app;
        CHECK(ready() && dictate());
        press(pause);
        CHECK(paused() && text(said) && scene().marks.empty() && !scene().review && !created(review_exe));
        // A estrela, sem escolha, liga as regras locais.
        ask(Command::rules);
        CHECK(until([] { return scene().review; }) && until([&] { return Preferences(folder->profile).current().review == Reviewing::rules && LookFile(star).current().review; }));
        press(cancel);
        CHECK(resting() && dictate());
        press(pause);
        CHECK(paused() && text(ruled) && scene().marks.size() == 2 && !created(review_exe) && app.close());
    }
    // Quem já usava a estrela continua com as regras, nunca com o modelo. Abrir não grava nada além da conferência.
    write_bytes(file, with("\"direct\""));
    {
        Opened app;
        CHECK(ready() && dictate());
        press(pause);
        CHECK(paused() && text(ruled) && scene().review && !created(review_exe) && app.close());
        CHECK(Preferences(folder->profile).current().review == Reviewing::direct);
    }
    // Com o modelo escolhido, a estrela suspende e religa.
    write_bytes(file, with("\"model\""));
    write_bytes(star, R"({"version":1,"theme":"dark","compact":false,"width":660,"height":0})");
    SetEnvironmentVariableW(L"ENUNCY_LLAMA_ANSWER", ruled.c_str());
    Opened app;
    CHECK(ready() && dictate());
    press(pause);
    CHECK(paused() && text(said) && !created(review_exe));
    ask(Command::rules);
    CHECK(until([] { return scene().review; }) && until([] { return Preferences(folder->profile).current().reviewer.seal.size() == 64; }));
    press(cancel);
    CHECK(resting() && dictate());
    press(pause);
    CHECK(paused() && until([] { return created(review_exe) == 1; }) && text(ruled) && until([] { return scene().mood == Mood::paused; }) && !exited());
    CHECK(Preferences(folder->profile).current().review == Reviewing::model);
    press(cancel);
    CHECK(resting());
    // Desligar: o auxiliar parado sai logo, mesmo com o tempo ocioso em nunca. A escolha continua guardada.
    CHECK(dictate());
    ask(Command::rules);
    CHECK(until([] { return !scene().review; }));
    press(pause);
    CHECK(paused() && text(said) && scene().marks.empty() && until(exited) && created(review_exe) == 1);
    press(cancel);
    CHECK(resting() && Preferences(folder->profile).current().review == Reviewing::model);
    // Desligar no meio de uma revisão: ela para, o texto direto fica, e nada chega depois.
    SetEnvironmentVariableW(L"ENUNCY_LLAMA", L"slow_load");
    CHECK(dictate());
    ask(Command::rules);
    CHECK(until([] { return scene().review; }));
    press(pause);
    CHECK(until([] { return scene().mood == Mood::reviewing && created(review_exe) == 2; }) && !exited());
    const auto shown = scene().text;
    ask(Command::rules);
    CHECK(until([] { return !scene().review && scene().mood == Mood::paused; }, 3000) && scene().text == shown && paused() && until(exited));
    CHECK(silent() && scene().text == shown && scene().hint != L"A revisão falhou. Vale o texto direto");
    press(cancel);
    // Sem o arquivo do revisor, o texto direto continua, com o motivo.
    SetEnvironmentVariableW(L"ENUNCY_LLAMA", nullptr);
    const auto model = folder->root / L"revisor" / L"revisor.gguf";
    write_bytes(model, std::string(63, 'x') + "y");
    touch(model);
    CHECK(resting() && dictate());
    ask(Command::rules);
    CHECK(until([] { return scene().review; }));
    press(pause);
    CHECK(paused(L"| Pausa — revisor não encontrado |") && text(ruled) && created(review_exe) == 2 && app.close());
    return true;
}

// Um argumento vence a preferência só naquela execução.
bool arguments() {
    const auto kind = [](std::vector<std::wstring> all) { return read_request(all).kind; };
    CHECK(kind({}) == Kind::local && kind({L"--self-test"}) == Kind::self_test && kind({L"--shortcut-test"}) == Kind::shortcuts && kind({L"--capture-test"}) == Kind::capture);
    for (const auto& all : std::vector<std::vector<std::wstring>>{{L""}, {L"--local"}, {L"--local", L"pasta"}, {L"--local", L"C:pasta"}, {L"--local", L"\\pasta"}, {L"--local", L"C:\\a", L"sobra"}, {L"--local", L"C:\\a", L"--review"},
            {L"--local", L"C:\\a", L"--review", L"b"}, {L"--local", L"a", L"--review", L"C:\\b"}, {L"--review", L"C:\\b"}, {L"--self-test", L"C:\\a"}, {L"--capture-test", L"--local"}, {L"--Local", L"C:\\a"}, {L"--local", L"C:\\a", L"--review", L"C:\\b", L"c"}})
        CHECK(kind(all) == Kind::refused);
    const auto one = read_request(std::vector<std::wstring>{L"--local", L"C:\\a"}), two = read_request(std::vector<std::wstring>{L"--local", L"C:\\a", L"--review", L"C:\\b"});
    CHECK(one.kind == Kind::local && one.engine == L"C:\\a" && one.reviewer.empty() && two.kind == Kind::local && two.engine == L"C:\\a" && two.reviewer == L"C:\\b");
    // Os modos de teste não têm motor real, janela nem arquivo.
    for (const auto mode : {Kind::shortcuts, Kind::capture}) {
        const auto shell = make_shell({mode}, folder->profile, {}, machine);
        CHECK(shell.mode == Mode::test && shell.speech.model.empty() && !shell.engine && !shell.reviewer && shell.look.empty() && shell.profiles.empty() && (shell.source != nullptr) == (mode == Kind::capture));
    }
    // O programa de verdade, só onde ele sai sozinho antes de ler qualquer arquivo.
    for (const auto& [line, expected] : {std::pair{L"--self-test", 0u}, std::pair{L"--local pasta", 2u}, std::pair{L"--outro", 2u}}) {
        const auto program = Folder::beside(L"enuncy.exe");
        auto command = L"\"" + program.wstring() + L"\" " + line;
        STARTUPINFOW info{sizeof info};
        PROCESS_INFORMATION child{};
        CHECK(CreateProcessW(program.c_str(), command.data(), nullptr, nullptr, FALSE, 0, nullptr, nullptr, &info, &child));
        DWORD code = 99;
        if (WaitForSingleObject(child.hProcess, 10000) == WAIT_OBJECT_0) GetExitCodeProcess(child.hProcess, &code);
        else TerminateProcess(child.hProcess, 1);
        CloseHandle(child.hThread);
        CloseHandle(child.hProcess);
        CHECK(code == expected);
    }
    // As pastas guardadas não servem, e as pedidas servem. O revisor pedido trabalha mesmo com a estrela desligada.
    const auto file = folder->file(Store::settings);
    write_bytes(file, third({{"engine", "\"C:/guardada\""}, {"reviewer", "\"C:/guardado\""}}));
    const auto before = Preferences(folder->profile).current();
    SetEnvironmentVariableW(L"ENUNCY_FAKE", L"rules");
    {
        Opened app({Kind::local, folder->root / L"motor", folder->root / L"revisor"});
        CHECK(!app.shell().engine && !app.shell().reviewer && app.shell().insist && resting() && shows(L"| Turbo |") && !announced());
        CHECK(dictate());
        press(pause);
        CHECK(paused() && until([] { return created(review_exe) == 1; }) && !scene().review);
        press(cancel);
        // Uma preferência mudada nesta execução é gravada sem levar as pastas do argumento.
        CHECK(resting() && choose(L'm') && until([] { return !Preferences(folder->profile).current().preview; }) && app.close());
    }
    auto expected = before;
    expected.preview = false;
    expected.power = Power::custom;
    CHECK(Preferences(folder->profile).current() == expected);
    // Só o motor pedido: o revisor segue o modo guardado.
    {
        Opened app({Kind::local, folder->root / L"motor"});
        CHECK(!app.shell().engine && app.shell().reviewer && !app.shell().insist && resting() && dictate());
        press(pause);
        CHECK(paused() && created(review_exe) == 1 && app.close());
    }
    CHECK(Preferences(folder->profile).current() == expected);
    // Sem o argumento, volta a valer a pasta guardada.
    Opened app;
    CHECK(until([] { return announced() == 1; }) && balloon().title == L"Motor de fala recusado" && app.close());
    return true;
}

// Iniciar com Windows, no modo local.
bool starting() {
    wchar_t self[MAX_PATH]{};
    GetModuleFileNameW(nullptr, self, MAX_PATH);
    const auto command = L"\""s + self + L"\"";
    // Mesmo aberto por argumento, só o executável é registrado.
    for (const auto& request : {Request{Kind::local}, Request{Kind::local, folder->root / L"motor"}}) {
        {
            Opened app(request);
            CHECK(resting() && !look_at_menu().grayed(startup) && !look_at_menu().ticked(startup) && folder->registered().empty());
            CHECK(choose(L'i') && until([&] { return folder->registered() == command; }) && until([] { return look_at_menu().ticked(startup); }) && app.close());
        }
        CHECK(Preferences(folder->profile).current().startup);
        Opened app(request);
        CHECK(resting() && look_at_menu().ticked(startup));
        CHECK(choose(L'i') && until([] { return folder->registered().empty(); }) && app.close());
        CHECK(!Preferences(folder->profile).current().startup);
    }
    // Um registro que não é deste programa não é trocado, e o menu volta a dizer a verdade.
    const auto other = L"\"C:\\Outro\\enuncy.exe\" --x"s;
    RegSetValueExW(folder->key, L"Enuncy", 0, REG_SZ, reinterpret_cast<const BYTE*>(other.c_str()), static_cast<DWORD>((other.size() + 1) * sizeof(wchar_t)));
    {
        Opened app;
        CHECK(resting() && choose(L'i') && until([] { const auto now = look_at_menu(); return now.has(L"Falha ao salvar") && !now.ticked(startup); }));
        CHECK(folder->registered() == other);
        // As outras preferências continuam sendo gravadas.
        CHECK(choose(L'p') && until([] { return Preferences(folder->profile).current().require_pause; }) && !look_at_menu().has(L"Falha ao salvar") && app.close());
    }
    CHECK(folder->registered() == other && !Preferences(folder->profile).current().startup);
    // Um modo de teste não registra nada.
    Opened app({Kind::shortcuts});
    CHECK(look_at_menu().grayed(startup) && app.close());
    return true;
}
} // namespace

int wmain(int argc, wchar_t** argv) {
    if (argc == 5 && argv[1] == L"doomed"sv) return doomed(argv[2], argv[3], _wtoi(argv[4]));
    if (argc != 2) return 1;
    Folder made;
    folder = &made;
    const std::map<std::wstring_view, bool (*)()> all{{L"upgrade", upgrade}, {L"foreign", foreign}, {L"local", local}, {L"crash", crash}, {L"open", open},
        {L"folder", folders}, {L"review", review}, {L"arguments", arguments}, {L"startup", starting}};
    const auto found = all.find(argv[1]);
    const bool passed = found != all.end() && found->second();
    const bool clean = until(exited);
    if (!clean) std::fprintf(stderr, "saída com processo\n");
    for (const auto child : children) CloseHandle(child);
    children.clear();
    return !passed || !clean;
}
