// Roteiro de F2 na tela em uso. Só roda com autorização e a pessoa avisada, porque abre janelas, move o mouse, digita, liga o
// Narrador em voz alta e troca a área de transferência. Se outra janela ficar na frente, para sem digitar nela.
#include "narrator.hpp"
#include "panel_tests.hpp"
#include "clipboard.hpp"
#include "editor_window.hpp"

#include <cmath>
#include <dwmapi.h>
#include <functional>
#include <shellapi.h>
#include <thread>
#include <tlhelp32.h>

using namespace panel;
#define CHECK(expr) do { if (!(expr)) { \
    std::printf("falha na linha %d: %s\n", __LINE__, #expr); return false; } } while (false)

namespace {
constexpr UINT run_message = WM_APP + 9;
HWND hub{};
Panel* at{};
std::wstring images;

// O roteiro roda em outra thread, e a janela só é tocada na dela.
void ui(const std::function<void()>& work) { SendMessageW(hub, run_message, 0, reinterpret_cast<LPARAM>(&work)); }
template<class Work> auto ask(Work work) { decltype(work()) value{}; ui([&] { value = work(); }); return value; }
template<class Test> bool until(Test test, int limit = 1500) {
    for (const auto end = GetTickCount64() + limit; !test(); Sleep(2)) if (GetTickCount64() > end) return false;
    return true;
}
bool front() { return GetForegroundWindow() == at->window(); }
void key(WORD code, bool down) {
    INPUT input{};
    input.type = INPUT_KEYBOARD;
    input.ki.wVk = code;
    input.ki.wScan = static_cast<WORD>(MapVirtualKeyW(code, MAPVK_VK_TO_VSC));
    // Sem esta marca, setas e Home são do teclado numérico, e o Narrador as toma para si.
    const bool extended = (code >= VK_PRIOR && code <= VK_DOWN) || code == VK_DELETE;
    input.ki.dwFlags = (down ? 0 : KEYEVENTF_KEYUP) | (extended ? KEYEVENTF_EXTENDEDKEY : 0);
    SendInput(1, &input, sizeof(input));
}
bool press(std::initializer_list<WORD> codes) {
    if (!front()) { std::printf("outra janela na frente, roteiro parado\n"); return false; }
    for (const auto code : codes) key(code, true);
    for (auto it = std::rbegin(codes); it != std::rend(codes); ++it) key(*it, false);
    return true;
}
void mouse(DWORD flags, POINT p = {}, DWORD data = 0) {
    INPUT input{};
    input.type = INPUT_MOUSE;
    if (flags & MOUSEEVENTF_MOVE) {
        input.mi.dx = static_cast<LONG>(std::ceil((p.x - GetSystemMetrics(SM_XVIRTUALSCREEN)) * 65536. / GetSystemMetrics(SM_CXVIRTUALSCREEN)));
        input.mi.dy = static_cast<LONG>(std::ceil((p.y - GetSystemMetrics(SM_YVIRTUALSCREEN)) * 65536. / GetSystemMetrics(SM_CYVIRTUALSCREEN)));
        flags |= MOUSEEVENTF_ABSOLUTE | MOUSEEVENTF_VIRTUALDESK;
    }
    input.mi.dwFlags = flags;
    input.mi.mouseData = data;
    SendInput(1, &input, sizeof(input));
    Sleep(20);
}
bool ours(POINT p) { return GetAncestor(WindowFromPoint(p), GA_ROOT) == at->window(); }
POINT spot(int id, float along = .5f) {
    return ask([&] {
        const auto b = at->view(id);
        const float s = at->unit();
        POINT p{std::lround((b.x + b.w * along) * s), std::lround((b.y + b.h / 2) * s)};
        ClientToScreen(at->window(), &p);
        return p;
    });
}
bool click(POINT p) {
    if (!ours(p)) { std::printf("o ponto não é da janela\n"); return false; }
    mouse(MOUSEEVENTF_MOVE, p);
    mouse(MOUSEEVENTF_LEFTDOWN);
    mouse(MOUSEEVENTF_LEFTUP);
    return true;
}
bool come() {
    if (until([] { return front(); }, 500)) return true;
    // Um programa iniciado em segundo plano pode não vir para a frente. Um clique na barra traz.
    RECT r{};
    GetWindowRect(at->window(), &r);
    return click({r.left + 200, r.top + 16}) && until([] { return front(); });
}
Panel::Options options(bool motion) { Panel::Options o; o.motion = motion; return o; }

// Só o interior da janela, para a imagem não mostrar o que está aberto no computador.
void capture(const wchar_t* name) {
    RECT client{};
    GetClientRect(at->window(), &client);
    POINT corner{12, 12};
    ClientToScreen(at->window(), &corner);
    const int width = client.right - 24, height = client.bottom - 24;
    const auto screen = GetDC(nullptr), memory = CreateCompatibleDC(screen);
    BITMAPINFO info{};
    info.bmiHeader = {sizeof(BITMAPINFOHEADER), width, -height, 1, 32, BI_RGB, 0, 0, 0, 0, 0};
    void* bits = nullptr;
    const auto bitmap = CreateDIBSection(screen, &info, DIB_RGB_COLORS, &bits, nullptr, 0);
    const auto old = SelectObject(memory, bitmap);
    BitBlt(memory, 0, 0, width, height, screen, corner.x, corner.y, SRCCOPY | CAPTUREBLT);
    GdiFlush();
    FILE* file{};
    const auto path = images + L"\\" + name + L"_" + std::to_wstring(width) + L"_" + std::to_wstring(height) + L"_.bgra";
    if (!images.empty() && !_wfopen_s(&file, path.c_str(), L"wb")) { std::fwrite(bits, 4, width * height, file); std::fclose(file); }
    SelectObject(memory, old);
    DeleteObject(bitmap);
    DeleteDC(memory);
    ReleaseDC(nullptr, screen);
}
bool show(const char* name, std::vector<double> values, double p95, double most) {
    const auto size = values.size();
    const auto s = proof::summary(std::move(values));
    const bool good = s.p95 <= p95 && s.worst <= most;
    std::printf("%-34s n %zu, mediana %.1f, p95 %.1f, máximo %.1f ms%s\n", name, size, s.median, s.p95, s.worst, good ? "" : "  FORA DA META");
    return good;
}

bool opening(const char* name, int times) {
    std::vector<double> spent;
    for (int i = 0; i < times; ++i) {
        bool good = false;
        ui([&] {
            const auto start = proof::Clock::now();
            const int before = at->frames;
            good = at->open(options(true)) && at->frames > before;
            // O quadro está na tela depois da próxima composição.
            DwmFlush();
            spent.push_back(proof::ms(proof::Clock::now() - start));
        });
        CHECK(good);
        Sleep(60);
        ui([] { at->close(); });
        Sleep(60);
    }
    return show(name, spent, 500, 1e9);
}
bool latency() {
    ui([] { at->open(options(false)); });
    CHECK(come());
    Sleep(300);
    std::vector<double> all;
    const auto time = [&](WORD code) {
        const int before = at->frames;
        const auto start = proof::Clock::now();
        if (!press({code})) return false;
        // Sleep dorme até 15,6 ms e esconderia o tempo de verdade.
        while (at->frames == before) { if (proof::ms(proof::Clock::now() - start) > 1000) return false; SwitchToThread(); }
        all.push_back(proof::ms(proof::Clock::now() - start));
        Sleep(25);
        return true;
    };
    for (int round = 0; round < 8; ++round) {
        for (const WORD c : {'B', 'R', 'A', 'L', 'I'}) CHECK(time(c));
        for (int i = 0; i < 5; ++i) CHECK(time(VK_BACK));
    }
    ui([] { at->focus(opacity); });
    for (int i = 0; i < 20; ++i) CHECK(time(i < 10 ? VK_LEFT : VK_RIGHT));
    ui([] { at->focus(list); });
    for (int i = 0; i < 60; ++i) CHECK(time(i % 4 == 3 ? VK_NEXT : VK_DOWN));
    ui([] { at->close(); });
    return show("tecla real até o quadro", all, 16, 50);
}
// O mesmo caminho da área própria, agora com teclado e mouse de verdade.
bool hands() {
    ui([] { at->open(options(true)); });
    CHECK(come());
    const auto stays = [](int id) { return until([&] { return ask([&] { return at->at() == id; }); }); };
    const auto tap = [](std::initializer_list<WORD> codes) { const bool good = press(codes); Sleep(60); return good; };
    ui([] { at->focus(search); });
    for (const int id : {int(order), int(add), int(word), int(scope), int(learn), int(opacity), int(shortcut), int(list), int(tabs), int(search)}) CHECK(tap({VK_TAB}) && stays(id));
    for (const int id : {int(tabs), int(list), int(shortcut), int(opacity), int(learn), int(scope)}) CHECK(tap({VK_SHIFT, VK_TAB}) && stays(id));
    CHECK(tap({VK_RETURN}) && until([] { return ask([] { return at->expanded() == scope; }); }));
    Sleep(300);
    capture(L"tela-lista");
    CHECK(tap({VK_DOWN}) && tap({VK_RETURN}) && stays(scope) && ask([] { return !at->expanded() && at->chosen(scope) == 1; }));
    CHECK(tap({VK_TAB}) && tap({VK_SPACE}) && until([] { return ask([] { return at->learning(); }); }));
    CHECK(tap({VK_TAB}) && tap({VK_RIGHT}) && until([] { return ask([] { return at->level() == 94; }); }));
    CHECK(tap({VK_TAB}) && tap({VK_RETURN}) && until([] { return ask([] { return at->capturing(); }); }));
    CHECK(tap({VK_CONTROL, VK_SHIFT, 'K'}) && until([] { return ask([] { return at->key() == L"Ctrl + Shift + K" && !at->capturing(); }); }));
    CHECK(tap({VK_TAB}) && tap({VK_END}) && until([] { return ask([] { return at->focused() == row0 + 4999; }); }));
    std::printf("teclado real: percorreu, mudou e saiu dos seis tipos\n");
    // Mouse.
    ui([] { at->scroll(0); });
    Sleep(300);
    CHECK(click(spot(learn)) && until([] { return ask([] { return !at->learning(); }); }));
    CHECK(click(spot(scope)) && until([] { return ask([] { return at->expanded() == scope; }); }));
    Sleep(250);
    CHECK(click(spot(option0 + 2)) && until([] { return ask([] { return !at->expanded() && at->chosen(scope) == 2; }); }));
    const auto from = spot(opacity, .3f), to = spot(opacity, 9 / 272.f);
    CHECK(ours(from));
    mouse(MOUSEEVENTF_MOVE, from);
    mouse(MOUSEEVENTF_LEFTDOWN);
    for (int i = 1; i <= 10; ++i) mouse(MOUSEEVENTF_MOVE, {from.x + (to.x - from.x) * i / 10, from.y});
    mouse(MOUSEEVENTF_LEFTUP);
    CHECK(until([] { return ask([] { return at->level() == 80; }); }));
    CHECK(click(spot(word)) && stays(word));
    for (const WORD c : {'L', 'U', 'M', 'E'}) CHECK(tap({c}));
    CHECK(until([] { return ask([] { return at->typed(word) == L"lume" || at->typed(word) == L"LUME"; }); }));
    capture(L"tela-usada");
    const float before = ask([] { return at->offset(); });
    for (int i = 0; i < 5; ++i) mouse(MOUSEEVENTF_WHEEL, {}, static_cast<DWORD>(-WHEEL_DELTA));
    CHECK(until([&] { return ask([] { return at->offset(); }) > before; }));
    std::printf("mouse real: chave, lista de opções, arrasto do deslizante, campo e roda\n");
    ui([] { at->focus(add); });
    CHECK(tap({VK_ESCAPE}) && until([] { return !at->window(); }));
    return ask([] { return at->failures == 0; });
}

DWORD running(const wchar_t* name) {
    PROCESSENTRY32W entry{sizeof(entry)};
    const auto all = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    DWORD found = 0;
    for (auto more = Process32FirstW(all, &entry); more && !found; more = Process32NextW(all, &entry)) if (!_wcsicmp(entry.szExeFile, name)) found = entry.th32ProcessID;
    CloseHandle(all);
    return found;
}
void finish(const wchar_t* name) {
    if (!_wcsicmp(name, L"Narrator.exe")) return leave_narrator();
    const auto id = running(name);
    const auto process = id ? OpenProcess(PROCESS_TERMINATE | SYNCHRONIZE, FALSE, id) : nullptr;
    if (!process) return;
    TerminateProcess(process, 0);
    WaitForSingleObject(process, 5000);
    CloseHandle(process);
}
std::string narrow(const std::wstring& text) {
    std::string out(text.size() * 3 + 1, 0);
    out.resize(WideCharToMultiByte(CP_UTF8, 0, text.data(), static_cast<int>(text.size()), out.data(), static_cast<int>(out.size()), nullptr, nullptr));
    return out;
}
// Narrador+Ctrl+X copia a última frase que ele falou. É a medida do que foi lido de verdade.
bool reading(bool brief) {
    // Só abre se a pessoa não estiver usando o Narrador. Assim o roteiro só fecha o que ele abriu.
    CHECK(!running(L"Narrator.exe"));
    ShellExecuteW(nullptr, L"open", L"narrator.exe", nullptr, nullptr, SW_SHOWMINNOACTIVE);
    CHECK(until([] { return running(L"Narrator.exe") != 0; }, 10000));
    struct Close { ~Close() { finish(L"Narrator.exe"); } } close;
    if (until([] { return running(L"NarratorQuickStart.exe") != 0; }, 12000)) { Sleep(1500); finish(L"NarratorQuickStart.exe"); }
    Sleep(1500);
    ui([] { at->open(options(true)); });
    CHECK(come());
    Sleep(3000);
    int wrong = 0;
    const auto step = [&](const char* name, std::initializer_list<std::initializer_list<WORD>> codes, std::initializer_list<const wchar_t*> wanted, int wait = 3500) {
        for (const auto& c : codes) { if (!press(c)) return false; Sleep(150); }
        Sleep(wait);
        if (!press({VK_INSERT, VK_CONTROL, 'X'})) return false;
        Sleep(600);
        const auto said = ask([] { return paste_text(at->window()).value_or(L""); });
        bool good = true;
        for (const auto* w : wanted) good &= said.find(w) != said.npos;
        wrong += !good;
        std::printf("%-22s \"%s\"%s\n", name, narrow(said).c_str(), good ? "" : "  FALTOU");
        // O próprio aviso de cópia é falado.
        Sleep(1800);
        return true;
    };
    ui([] { at->focus(tabs); });
    Sleep(500);
    if (brief) {
        ui([] { at->focus(learn); });
        Sleep(2500);
        CHECK(step("deslizante", {{VK_TAB}}, {L"Opacidade", L"93%"}, 4500));
        CHECK(step("deslizante movido", {{VK_RIGHT}}, {L"94%"}));
        ui([] { at->focus(word); });
        Sleep(2500);
        CHECK(step("lista de opções", {{VK_TAB}}, {L"Vale em", L"Todos os programas"}, 4500));
        ui([] { at->close(); });
        return !wrong;
    }
    CHECK(step("campo de busca", {{VK_TAB}}, {L"Buscar no dicionário"}));
    CHECK(step("lista de opções", {{VK_TAB}, {VK_TAB}, {VK_TAB}, {VK_TAB}}, {L"Vale em", L"Todos os programas"}));
    CHECK(step("opção", {{VK_RETURN}, {VK_DOWN}}, {L"Editor de Código"}));
    CHECK(step("chave", {{VK_RETURN}, {VK_TAB}}, {L"Aprender com as correções"}, 4500));
    CHECK(step("chave ligada", {{VK_SPACE}}, {}));
    CHECK(step("deslizante", {{VK_TAB}}, {L"Opacidade", L"93%"}, 4500));
    CHECK(step("deslizante movido", {{VK_RIGHT}}, {L"94%"}));
    CHECK(step("captura de tecla", {{VK_TAB}}, {L"Iniciar um ditado"}, 4500));
    CHECK(step("lista", {{VK_TAB}}, {}, 4500));
    const auto second = ask([] { return at->term(1).name; });
    CHECK(step("linha da lista", {{VK_DOWN}}, {second.c_str()}, 4500));
    // Recusa da captura, sem prender o teclado.
    CHECK(step("recusa", {{VK_SHIFT, VK_TAB}, {VK_RETURN}, {VK_CONTROL, VK_MENU, 'K'}}, {}, 5500));
    CHECK(press({VK_ESCAPE}));
    std::printf("Narrador: %d frases sem o esperado\n", wrong);
    ui([] { at->close(); });
    return !wrong;
}
} // namespace

int proof::live(const std::wstring& part, const std::wstring& folder) {
    images = folder;
    setvbuf(stdout, nullptr, _IONBF, 0);
    SetConsoleOutputCP(CP_UTF8);
    CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    WNDCLASSW type{};
    type.lpfnWndProc = [](HWND window, UINT message, WPARAM w, LPARAM l) -> LRESULT {
        if (message == run_message) { (*reinterpret_cast<const std::function<void()>*>(l))(); return 0; }
        return DefWindowProcW(window, message, w, l);
    };
    type.hInstance = GetModuleHandleW(nullptr);
    type.lpszClassName = L"Enuncy.RoteiroF2";
    RegisterClassW(&type);
    hub = CreateWindowExW(0, type.lpszClassName, L"", 0, 0, 0, 0, 0, HWND_MESSAGE, nullptr, type.hInstance, nullptr);
    POINT cursor{};
    GetCursorPos(&cursor);
    // O que a pessoa copiou volta no fim. Se algo não puder voltar igual, o Narrador fica de fora.
    const auto kept = keep_clipboard();
    if (!kept.whole && part != L"live-uso") { std::printf("a área de transferência tem algo que não volta igual\n"); return 1; }
    bool passed = true;
    {
        Kit kit;
        Panel panel(kit);
        at = &panel;
        std::unique_ptr<EditorWindow> editor;
        if (!hub || !kit.create()) return 1;
        std::thread driver([&] {
            if (part != L"live-narrador" && part != L"live-valor") {
                // Primeiro sem nenhum outro campo de texto vivo, depois como no produto, com a janela do ditado escondida.
                passed = opening("abrir, sem a janela do ditado", 5);
                ui([&] { editor = std::make_unique<EditorWindow>(); passed = editor->create({}, {}) && passed; });
                passed = opening("abrir, como no produto", 20) && passed;
                passed = latency() && passed;
                passed = hands() && passed;
            }
            if (part != L"live-uso") passed = reading(part == L"live-valor") && passed;
            ui([] { at->close(); PostQuitMessage(0); });
        });
        for (MSG message{}; GetMessageW(&message, nullptr, 0, 0) > 0;) { TranslateMessage(&message); DispatchMessageW(&message); }
        driver.join();
    }
    if (part != L"live-uso") {
        Board board;
        bool back = false;
        for (int i = 0; i < 20 && !back; ++i, Sleep(50)) back = board.offer(L" ", GetClipboardSequenceNumber()) && board.owns() && board.give_back(kept);
        std::printf("área de transferência %s\n", back ? "devolvida" : "NÃO devolvida");
    }
    SetCursorPos(cursor.x, cursor.y);
    DestroyWindow(hub);
    std::printf("%s\n", passed ? "aprovado" : "reprovado");
    return passed ? 0 : 1;
}
