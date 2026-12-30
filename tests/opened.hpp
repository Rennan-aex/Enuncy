#pragma once
// O programa inteiro aberto pelo teste, com a janela real, processos reais, as DLLs falsas e a fonte falsa.
// Cada execução usa uma pasta e uma chave do registro próprias, nunca as da pessoa. Inclua em um arquivo só.
#include "fake_source.hpp"
#include "launch.hpp"
#include "local.hpp"
#include "panes.hpp"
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
inline std::wstring fixture;
inline std::mutex watch;
inline std::vector<HANDLE> children;
inline std::vector<std::wstring> images;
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

namespace fs = std::filesystem;
using Kind = Request::Kind;
constexpr UINT toggle = 1, startup = 3;
constexpr auto pausing = L"Exigir pausa para confirmar", glimpse = L"Mostrar prévia", starting_up = L"Iniciar com o Windows", speaking = L"Transcrição e revisão", sounds = L"Áudio e atalhos", visuals = L"Aparência e sons", powers = L"Desempenho", voicing = L"Comandos de voz", lexicon = L"Dicionário", destinies = L"Destinos", past = L"Histórico", counted = L"Estatísticas", privately = L"Privacidade", carrying = L"Importar e exportar", unsaved = L"Não deu para guardar";
#ifdef REAL_ENGINES
constexpr auto speech_exe = L"enuncy_whisper.exe", review_exe = L"enuncy_llama.exe";
#else
constexpr auto speech_exe = L"speech_whisper.exe", review_exe = L"review_llama.exe";
#endif

inline std::mutex text_mutex;
inline std::wstring last;
inline std::wstring seen() {
    std::lock_guard lock(text_mutex);
    return last;
}
inline bool shows(std::wstring_view part) { return seen().find(part) != std::wstring::npos; }
template<class Check>
inline bool until(Check check, Id limit_ms = 10000) {
    const auto end = GetTickCount64() + limit_ms;
    while (!check()) {
        if (GetTickCount64() > end) return false;
        Sleep(2);
    }
    return true;
}
inline bool exited() {
    std::lock_guard lock(watch);
    return std::ranges::all_of(children, [](HANDLE child) { return WaitForSingleObject(child, 0) == WAIT_OBJECT_0; });
}
inline std::size_t created(const wchar_t* image = nullptr) {
    std::lock_guard lock(watch);
    return image ? std::ranges::count(images, std::wstring(image)) : images.size();
}

inline std::string read_bytes(const fs::path& file) {
    std::ifstream stream(file, std::ios::binary);
    return {std::istreambuf_iterator<char>(stream), {}};
}
// O programa pode estar lendo o arquivo neste instante, e o Windows recusa a escrita.
inline void write_bytes(const fs::path& file, std::string_view text) {
    if (!until([&] { std::ofstream out(file, std::ios::binary); return out && out << text && out.flush(); }, 5000)) std::fprintf(stderr, "não gravou %ls\n", file.filename().c_str());
}
inline std::string hash_of(const std::string& bytes) {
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
        // Um teste interrompido deixa a pasta, e o Windows repete o número do processo.
        std::error_code ignored;
        fs::remove_all(root, ignored);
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
inline Folder* folder = nullptr;

// Muda a data do arquivo, como uma troca feita depois.
inline void touch(const fs::path& file) { fs::last_write_time(file, fs::last_write_time(file) + 5s); }

// O que a pessoa escreveria à mão. Os valores trocados substituem os padrões.
inline std::string third(const std::map<std::string, std::string>& changed = {}) {
    std::vector<std::pair<std::string, std::string>> fields{{"version", "3"}, {"start", "\"Ctrl+Mouse4\""}, {"pause", "\"Mouse4\""}, {"confirm", "\"Mouse5\""}, {"cancel", "\"Esc\""},
        {"suspended", "false"}, {"requirePause", "false"}, {"idleSeconds", "300"}, {"startup", "false"}, {"microphone", "\"\""}, {"review", "\"direct\""}, {"preview", "true"},
        {"power", "\"balanced\""}, {"engine", "\"\""}, {"engineSeal", "\"\""}, {"reviewer", "\"\""}, {"reviewerSeal", "\"\""}};
    // Só aparecem no arquivo quando a pessoa muda o padrão.
    for (const auto* rare : {"preload", "starting", "keepReviewer", "history", "historyDays", "drafts", "recovery", "learning", "statistics", "statisticsDays", "statisticsNotes"}) if (changed.contains(rare)) fields.push_back({rare, ""});
    std::string text;
    for (auto& [name, value] : fields) text += (text.empty() ? "{\"" : ",\"") + name + "\":" + (changed.contains(name) ? changed.at(name) : value);
    return text + "}\n";
}
// Com barras normais, como o README sugere para quem escreve à mão.
inline std::string json(const fs::path& path) {
    const auto text = path.generic_u8string();
    return "\"" + std::string(text.begin(), text.end()) + "\"";
}

// Uma abertura do programa, do começo ao fim.
struct Tip { std::wstring tip, title, body; };
inline FakeDevice device;
inline std::atomic<HWND> tray = nullptr, editor = nullptr;
inline Scene staged;
inline std::vector<Tip> balloons;
inline std::wstring tooltip;
// Desenho do ícone à mostra, para comparar estados. Vazio sem ícone próprio.
inline std::vector<BYTE> badge_bits;
inline int badge_size = 0;
inline std::map<int, UINT> bound;
// Os mesmos registros com os modificadores, e as combinações que já são de outro programa.
using Combo = enuncy::Chord;
inline std::map<int, Combo> chords;
inline std::vector<Combo> busy;
inline std::vector<std::string> microphones;
inline Scene scene() {
    std::lock_guard lock(text_mutex);
    return staged;
}
inline Tip balloon() {
    std::lock_guard lock(text_mutex);
    return balloons.empty() ? Tip{} : balloons.back();
}
inline std::size_t announced() {
    std::lock_guard lock(text_mutex);
    return balloons.size();
}
inline bool holds(int id, UINT key) {
    std::lock_guard lock(text_mutex);
    return bound.contains(id) && bound[id] == key;
}
inline std::atomic<HWND> facing = reinterpret_cast<HWND>(42);
inline HWND WINAPI front() { return facing; }
inline UINT WINAPI register_message(LPCWSTR) { return WM_APP + 50; }
inline BOOL WINAPI notify(DWORD action, PNOTIFYICONDATAW icon) {
    std::lock_guard lock(text_mutex);
    if (action == NIM_ADD || action == NIM_MODIFY) {
        tooltip = icon->szTip;
        ICONINFO info{};
        BITMAP shape{};
        if (icon->uFlags & NIF_ICON && icon->hIcon && GetIconInfo(icon->hIcon, &info)) {
            if (info.hbmColor && GetObjectW(info.hbmColor, sizeof(shape), &shape)) {
                badge_size = shape.bmWidth;
                badge_bits.resize(static_cast<std::size_t>(shape.bmWidth) * shape.bmHeight * 4);
                BITMAPINFO layout{};
                layout.bmiHeader = {sizeof(layout.bmiHeader), shape.bmWidth, -shape.bmHeight, 1, 32, BI_RGB, 0, 0, 0, 0, 0};
                const auto dc = GetDC(nullptr);
                GetDIBits(dc, info.hbmColor, 0, shape.bmHeight, badge_bits.data(), &layout, DIB_RGB_COLORS);
                ReleaseDC(nullptr, dc);
            }
            DeleteObject(info.hbmColor);
            DeleteObject(info.hbmMask);
        }
        if (icon->uFlags & NIF_INFO) balloons.push_back({icon->szTip, icon->szInfoTitle, icon->szInfo});
    }
    if (action == NIM_SETVERSION) tray = icon->hWnd;
    return TRUE;
}
// A pessoa troca de janela enquanto o Enuncy redesenha o indicador. Vale uma vez.
inline std::atomic<HWND> turning = nullptr;
inline BOOL WINAPI indicate(HWND window, LPCWSTR text) {
    if (const auto next = turning.exchange(nullptr)) facing = next;
    if (window) editor = window;
    {
        std::lock_guard lock(text_mutex);
        last = text;
    }
    return SetWindowTextW(window, text);
}
inline BOOL WINAPI bind_key(HWND, int id, UINT mods, UINT key) {
    std::lock_guard lock(text_mutex);
    const Combo chord{mods & ~static_cast<UINT>(MOD_NOREPEAT), key};
    // O Windows também recusa a que o próprio programa já registrou.
    if (std::ranges::find(busy, chord) != busy.end() || std::ranges::any_of(chords, [&](const auto& one) { return one.second == chord; })) return FALSE;
    bound[id] = key;
    chords[id] = chord;
    return TRUE;
}
inline BOOL WINAPI release_key(HWND, int id) {
    std::lock_guard lock(text_mutex);
    bound.erase(id);
    chords.erase(id);
    return TRUE;
}
inline Memory roomy{8192, 8192};
// Curta só para o revisor, ou também para a fala.
inline std::atomic<bool> cramped = false, full = false;
inline Memory plenty() { return full ? Memory{8192, 512} : cramped ? Memory{8192, 3000} : roomy; }
inline std::wstring copied;
inline bool copy_aside(HWND, std::wstring_view text) { copied = text; return true; }
inline std::optional<std::wstring> paste_aside(HWND) { return copied; }
inline UINT WINAPI type_aside(UINT, LPINPUT, int) { return 0; }
// A tecla que a pessoa está segurando, e a tela ao alcance dela.
inline std::atomic<int> down_key = 0;
inline std::atomic<bool> unlocked = true;
inline SHORT WINAPI key_aside(int key) { return down_key && key == down_key ? SHORT(-32768) : SHORT(0); }
inline std::atomic<HWND> raised = nullptr;
inline BOOL WINAPI raise_aside(HWND window) { raised = window; facing = window; return FALSE; }
// A pasta que a pessoa escolheria na janela do Windows. Vazia, ela desistiu.
inline fs::path picked;
inline std::atomic<int> picks = 0, browsed = 0;

// Os microfones que o Windows mostraria. O escolhido só tem nome se já foi conectado alguma vez.
inline std::mutex plugs;
inline Microphones plugged;
inline std::atomic<int> looks = 0;
// Quais microfones foram abertos, na ordem.
inline std::vector<std::string> opened_as;
inline Microphones look(const std::string& chosen) {
    ++looks;
    std::lock_guard lock(plugs);
    auto now = plugged;
    if (chosen.empty()) now.chosen.clear();
    return now;
}
// A pasta motores ao lado do programa, e as pastas em que só um administrador escreveria.
inline fs::path beside_motors;
inline std::atomic<bool> sheltered = false;
inline Machine machine{[](const std::string& microphone) -> SourceFactory {
    microphones.push_back(microphone);
    return [microphone] {
        { std::lock_guard lock(plugs); opened_as.push_back(microphone); }
        return device.factory()();
    };
}, {}, look, speech_exe, review_exe};

// Última mudança na montagem antes de abrir.
inline std::function<void(Shell&)> adjust;

// Fora da tela em uso, o teste não pode ver o teclado de verdade: com Shift baixado, a seta que ele manda vira seleção,
// e com AltGr o Backspace não apaga nada. Cada tecla do teste chega como se nenhuma outra estivesse baixada.
inline void own_keyboard() {
    wchar_t desk[64]{};
    if (!GetUserObjectInformationW(GetThreadDesktop(GetCurrentThreadId()), UOI_NAME, desk, sizeof(desk), nullptr) || !_wcsicmp(desk, L"Default")) return;
    SetWindowsHookExW(WH_GETMESSAGE, [](int code, WPARAM w, LPARAM l) -> LRESULT {
        const auto message = reinterpret_cast<const MSG*>(l)->message;
        if (code == HC_ACTION && message >= WM_KEYFIRST && message <= WM_KEYLAST) { BYTE none[256]{}; SetKeyboardState(none); }
        return CallNextHookEx(nullptr, code, w, l);
    }, nullptr, GetCurrentThreadId());
}

class Opened {
public:
    explicit Opened(const Request& request = {Kind::local}) : preferences_(folder->profile) {
        tray = nullptr;
        machine.motors = beside_motors;
        machine.guarded = [](const fs::path& at, const std::vector<EngineFile>& files) { return sheltered || guarded_folder(at, files); };
        shell_ = make_shell(request, folder->profile, preferences_.current(), machine);
        shell_.instance = name_.c_str();
        shell_.register_message = register_message;
        shell_.notify = notify;
        shell_.foreground = front;
        shell_.indicate = indicate;
        shell_.bind = bind_key;
        shell_.release = release_key;
        shell_.mouse = false;
        shell_.reachable = [] { return unlocked.load(); };
        shell_.memory = plenty;
        shell_.aiming = {5000, 300, 20000, 0, 100};
        shell_.hands = {nullptr, raise_aside, key_aside, type_aside, copy_aside, paste_aside};
        shell_.pick = [](HWND) -> std::optional<fs::path> { ++picks; return picked.empty() ? std::nullopt : std::optional(picked); };
        shell_.browse = [](const fs::path&) { ++browsed; };
        shell_.staged = [](Scene& now) {
            std::lock_guard lock(text_mutex);
            staged = now;
        };
        {
            std::lock_guard lock(text_mutex);
            balloons.clear();
            bound.clear();
            chords.clear();
            last.clear();
            staged = {};
        }
        if (adjust) adjust(shell_);
        // Os modos de teste não recebem preferências, como em main.
        thread_ = std::thread([this, kept = request.kind == Kind::local ? &preferences_ : nullptr] { own_keyboard(); result_ = run_host(shell_, kept); ended_ = true; });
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

inline HWND menu() {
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
inline bool leave(HWND popup, WPARAM key) {
    PostMessageW(popup, WM_CHAR, key, 0);
    return until([&] { return !IsWindow(popup) || !IsWindowVisible(popup); });
}
// Escolhe um item pela letra sublinhada.
inline bool choose(WPARAM key) {
    const auto popup = menu();
    return popup && leave(popup, key);
}
// Os painéis, abertos pela bandeja, na página pedida.
inline bool panel(const wchar_t* page) {
    if (!panes::window() && !(choose(L'p') && until([] { return panes::window() != nullptr; }))) return false;
    return panes::press(page) && until([&] { return panes::on(page); });
}
// Muda uma chave e espera a página mostrar.
inline bool flip(const wchar_t* name) {
    const bool before = panes::on(name);
    return panes::press(name) && until([&] { return panes::on(name) != before; });
}
// O que o menu mostra: linhas e estados. Fecha sem escolher.
struct Shown {
    std::vector<std::wstring> lines;
    std::map<UINT, UINT> states;
    bool has(std::wstring_view part) const { return std::ranges::any_of(lines, [&](const auto& line) { return line.find(part) != line.npos; }); }
    bool ticked(UINT id) const { return states.contains(id) && states.at(id) & MF_CHECKED; }
    bool grayed(UINT id) const { return !states.contains(id) || states.at(id) & MF_GRAYED; }
};
inline Shown look_at_menu() {
    Shown shown;
    const auto popup = menu();
    if (!popup) return shown;
    const auto handle = reinterpret_cast<HMENU>(SendMessageW(popup, 0x01E1 /* MN_GETHMENU */, 0, 0));
    for (int i = 0; i < GetMenuItemCount(handle); ++i) {
        wchar_t text[256]{};
        GetMenuStringW(handle, i, text, 256, MF_BYPOSITION);
        shown.lines.emplace_back(text);
        std::erase(shown.lines.back(), L'&');
        if (const auto id = GetMenuItemID(handle, i); id && id != UINT(-1)) shown.states[id] = GetMenuState(handle, i, MF_BYPOSITION);
    }
    PostMessageW(popup, WM_KEYDOWN, VK_ESCAPE, 0);
    until([&] { return !IsWindow(popup) || !IsWindowVisible(popup); });
    return shown;
}

enum { start, pause, confirm, cancel };
inline void press(unsigned action) {
    // Em volta da situação à vista, que passa de 64 depois de muitos ditados na mesma abertura.
    const WPARAM now = scene().generation, first = now > 32 ? now - 32 : 0;
    // Do maior para o menor: a ação aceita avança a situação, e na ordem contrária o pedido seguinte também valeria.
    for (WPARAM generation = first + 64; generation-- > first;) PostMessageW(tray, WM_APP + 2, generation << 8 | action, reinterpret_cast<LPARAM>(facing.load()));
}
// O título muda antes da cena, na mesma volta da thread da janela. A resposta a uma mensagem vazia prova que a volta acabou.
inline bool caught_up() { DWORD_PTR result = 0; return SendMessageTimeoutW(tray, WM_NULL, 0, 0, SMTO_NORMAL, 10000, &result) != 0; }
inline bool resting() { return until([] { return shows(L"| Repouso |"); }) && caught_up(); }
inline bool dictate(unsigned action = start) {
    device.feed(40, {0.f});
    device.feed(20, {0.5f});
    device.feed(40, {0.f});
    const int opens = device.opens;
    press(action);
    return until([&] { return device.opens == opens + 1; }) && until([] { return device.drained() && shows(L"| Gravando | 00:00,9 |"); }) &&
        until([] { return scene().mood == Mood::recording; });
}
inline bool paused(const wchar_t* status = L"| Pausa |") { return until([&] { return device.closed() && shows(status); }) && caught_up(); }
// Ditado curto do começo ao fim, só para provar que o motor certo respondeu.
inline bool speaks() {
    if (!dictate()) return false;
    press(pause);
    if (!paused() || !shows(L"\n\nação 16000 ")) return false;
    press(cancel);
    return resting();
}
inline bool silent() {
    const int attempts = device.attempts;
    const auto processes = created();
    Sleep(150);
    return attempts == device.attempts && device.closed() && processes == created();
}
// O pedido da janela, só para a cena à vista.
inline void ask(Command command) { PostMessageW(tray, WM_APP + 3, static_cast<WPARAM>(command), scene().generation); }
// O que está em settings.json. No meio de uma gravação a leitura pode falhar, e aí viria o padrão, que nunca esteve lá.
inline Settings on_disk() {
    for (int tries = 0;; ++tries) {
        const Preferences now(folder->profile);
        if (now.writable() || tries == 50) return now.current();
        Sleep(5);
    }
}
inline bool stored(const Settings& expected) { return until([&] { return on_disk() == expected; }); }
