// Roteiro de D4 na tela em uso. Só roda com autorização e a pessoa avisada, porque abre janelas, move o mouse e digita.
// Não usa microfone nem área de transferência. Se outra janela ficar na frente, para sem digitar nela.
// Um painel próprio cobre o fundo, para que as imagens nunca mostrem o que está aberto no computador.
#include "editor_window.hpp"
#include "scenes.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <functional>
#include <thread>

using namespace enuncy;
#define CHECK(expr) do { if (!(expr)) { \
    std::printf("falha na linha %d: %s\n", __LINE__, #expr); return false; } } while (false)

namespace {
using Clock = std::chrono::steady_clock;
constexpr UINT run_message = WM_APP + 9;
constexpr COLORREF ground = RGB(0x8a, 0xa0, 0xb4);
// Mesma posição da janela nas imagens do protótipo.
constexpr int stage_x = 200, stage_y = 100, stage_w = 1000, stage_h = 800;
HWND hub{}, stage{}, field{};
EditorWindow* editor{};
std::wstring images;

double ms(Clock::duration time) { return std::chrono::duration<double, std::milli>(time).count(); }
void ui(const std::function<void()>& work) { SendMessageW(hub, run_message, 0, reinterpret_cast<LPARAM>(&work)); }
template<class Check>
bool until(Check check, int limit) {
    const auto end = Clock::now() + std::chrono::milliseconds(limit);
    while (!check()) {
        if (Clock::now() > end) return false;
        Sleep(2);
    }
    return true;
}
bool front(HWND window) { return GetForegroundWindow() == window; }
RECT frame(HWND window) { RECT r{}; GetWindowRect(window, &r); return r; }
void report(const char* name, std::vector<double> values) {
    std::sort(values.begin(), values.end());
    const auto at = [&](double part) { return values[static_cast<std::size_t>(part * (values.size() - 1) + .5)]; };
    std::printf("%s: mediana %.1f, p95 %.1f, máximo %.1f ms em %zu medidas\n", name, at(.5), at(.95), values.back(), values.size());
}
void key(WORD code, bool down) {
    INPUT input{};
    input.type = INPUT_KEYBOARD;
    input.ki.wVk = code;
    input.ki.wScan = static_cast<WORD>(MapVirtualKeyW(code, MAPVK_VK_TO_VSC));
    input.ki.dwFlags = down ? 0 : KEYEVENTF_KEYUP;
    SendInput(1, &input, sizeof(input));
}
bool letters(HWND expected, const char* text) {
    for (; *text; ++text) {
        if (!front(expected)) return false;
        const WORD code = static_cast<WORD>(*text == ' ' ? VK_SPACE : toupper(*text));
        key(code, true);
        key(code, false);
        Sleep(15);
    }
    return true;
}
void move(POINT p) {
    const int left = GetSystemMetrics(SM_XVIRTUALSCREEN), top = GetSystemMetrics(SM_YVIRTUALSCREEN);
    INPUT input{};
    input.type = INPUT_MOUSE;
    input.mi.dx = static_cast<LONG>(std::ceil((p.x - left) * 65536.0 / GetSystemMetrics(SM_CXVIRTUALSCREEN)));
    input.mi.dy = static_cast<LONG>(std::ceil((p.y - top) * 65536.0 / GetSystemMetrics(SM_CYVIRTUALSCREEN)));
    input.mi.dwFlags = MOUSEEVENTF_MOVE | MOUSEEVENTF_ABSOLUTE | MOUSEEVENTF_VIRTUALDESK;
    SendInput(1, &input, sizeof(input));
    Sleep(12);
}
void button(bool down) {
    INPUT input{};
    input.type = INPUT_MOUSE;
    input.mi.dwFlags = down ? MOUSEEVENTF_LEFTDOWN : MOUSEEVENTF_LEFTUP;
    SendInput(1, &input, sizeof(input));
    Sleep(25);
}
bool ours(POINT p) {
    const auto root = GetAncestor(WindowFromPoint(p), GA_ROOT);
    return root && (root == editor->window() || root == GetAncestor(field, GA_ROOT));
}
bool drag(POINT from, POINT to) {
    if (!ours(from)) return false;
    move(from);
    button(true);
    for (int i = 1; i <= 12; ++i) move({from.x + (to.x - from.x) * i / 12, from.y + (to.y - from.y) * i / 12});
    button(false);
    Sleep(150);
    return true;
}
std::wstring typed() {
    wchar_t text[512]{};
    SendMessageW(field, WM_GETTEXT, 512, reinterpret_cast<LPARAM>(text));
    return text;
}

// Cópia da tela no recorte das imagens do protótipo, todo coberto pelo painel.
void capture(const std::wstring& name) {
    constexpr int width = 800, height = 620;
    const auto screen = GetDC(nullptr);
    const auto memory = CreateCompatibleDC(screen);
    BITMAPINFO info{};
    info.bmiHeader = {sizeof(BITMAPINFOHEADER), width, -height, 1, 32, BI_RGB, 0, 0, 0, 0, 0};
    void* bits = nullptr;
    const auto bitmap = CreateDIBSection(screen, &info, DIB_RGB_COLORS, &bits, nullptr, 0);
    const auto old = SelectObject(memory, bitmap);
    BitBlt(memory, 0, 0, width, height, screen, stage_x + 100, stage_y + 40, SRCCOPY | CAPTUREBLT);
    GdiFlush();
    FILE* file{};
    if (!images.empty() && !_wfopen_s(&file, (images + L"\\" + name + L".tela").c_str(), L"wb")) {
        std::fwrite(bits, 4, width * height, file);
        std::fclose(file);
    }
    SelectObject(memory, old);
    DeleteObject(bitmap);
    DeleteDC(memory);
    ReleaseDC(nullptr, screen);
}
LRESULT CALLBACK route(HWND window, UINT message, WPARAM w, LPARAM l) {
    if (message == run_message) { (*reinterpret_cast<const std::function<void()>*>(l))(); return 0; }
    if (message == WM_MOUSEACTIVATE) return MA_NOACTIVATE;
    return DefWindowProcW(window, message, w, l);
}

// Tempo que a janela ocupa antes de a fonte poder abrir, a partir do repouso.
bool opening() {
    std::vector<double> held, seen;
    Scene rest;
    rest.rest = true;
    for (int i = 0; i < 40; ++i) {
        bool good = false;
        Clock::time_point start, back;
        const int frames = editor->frames;
        ui([&] {
            start = Clock::now();
            good = editor->show(opening_scene());
            back = Clock::now();
        });
        CHECK(good && until([&] { return editor->frames > frames; }, 1000));
        held.push_back(ms(back - start));
        seen.push_back(ms(editor->shown.load() - start));
        Sleep(120);
        ui([&] { editor->show(rest); });
        CHECK(!IsWindowVisible(editor->window()));
        Sleep(60);
    }
    report("espera antes de abrir a fonte", held);
    report("primeiro quadro entregue", seen);
    std::sort(held.begin(), held.end());
    // O estado anterior aparecia de 3 a 26 ms depois do comando.
    CHECK(held[held.size() / 2] < 26);
    return true;
}

// Cada estado na tela, sobre o painel, com outro programa recebendo a digitação.
bool states() {
    const auto outside = GetAncestor(field, GA_ROOT);
    CHECK(front(outside) && letters(outside, "antes "));
    for (const auto theme : {Theme::light, Theme::dark}) {
        ui([&] { editor->theme(theme); });
        for (const auto& s : scenes::all()) {
            if (s.compact) continue;
            bool good = false;
            ui([&] { good = editor->show(s.scene); });
            CHECK(good);
            Sleep(750);
            CHECK(front(outside) && !editor->activations);
            capture(std::wstring(s.name) + (theme == Theme::light ? L"-light" : L"-dark"));
        }
        Scene rest;
        rest.rest = true;
        ui([&] { editor->show(rest); });
    }
    CHECK(letters(outside, "depois") && until([] { return typed() == L"antes depois"; }, 2000));
    std::printf("estados: foco mantido, nenhuma ativação, campo externo intacto\n");
    return true;
}

bool pull() {
    const auto outside = GetAncestor(field, GA_ROOT), window = editor->window();
    const auto kept = editor->look();
    const auto pause = [] { for (auto& s : scenes::all()) if (std::wcscmp(s.name, L"pausa") == 0) return s.scene; return Scene{}; }();
    ui([&] { editor->theme(Theme::light); editor->show(pause); });
    Sleep(800);
    const auto before = frame(window);
    CHECK(drag({before.left + 300, before.top + 5}, {before.left + 360, before.top + 45}));
    const auto after = frame(window);
    CHECK(after.left - before.left == 60 && after.top - before.top == 40 && front(outside) && !editor->activations);
    CHECK(drag({after.right - 2, after.top + 150}, {after.right + 58, after.top + 150}));
    const auto wide = frame(window);
    CHECK(wide.right - after.right == 60 && wide.left == after.left && front(outside) && !editor->activations);
    std::printf("arrastar e redimensionar: sem tomar o foco\n");
    return true;
}

double latency(HWND window, const char* where) {
    std::vector<double> times, own;
    for (int i = 0; i < 150; ++i) {
        int before = 0;
        ui([&] { before = editor->text().changes; });
        const auto start = Clock::now();
        if (!front(window)) return HUGE_VAL;
        const WORD code = i % 6 == 5 ? VK_SPACE : static_cast<WORD>('A' + i % 26);
        key(code, true);
        key(code, false);
        if (!until([&] { return editor->painted > before; }, 1000)) return HUGE_VAL;
        times.push_back(ms(editor->shown.load() - start));
        own.push_back(ms(editor->shown.load() - editor->received.load()));
        Sleep(8);
    }
    report(where, times);
    report("  da chegada na janela até a entrega", own);
    std::sort(times.begin(), times.end());
    return times[times.size() / 2];
}
// A medida de D2 repetida na janela do produto, com o teclado ligado só para isto.
bool typing() {
    const auto window = editor->window();
    Scene scene;
    scene.mood = Mood::paused;
    scene.text = scenes::both;
    scene.dictation = scene.generation = 1;
    ui([&] { editor->show(scene); editor->text().text(scene.text); editor->show(scene); });
    Sleep(800);
    const auto r = frame(window);
    const POINT spot{r.left + 200, r.top + 80};
    CHECK(ours(spot));
    move(spot);
    button(true);
    button(false);
    CHECK(until([&] { return front(window); }, 1000));
    const double base = latency(window, "tecla até a entrega, texto curto");
    std::wstring value;
    constexpr const wchar_t* list[]{L"o", L"grupo", L"fictício", L"revisou", L"a", L"página", L"então", L"começou", L"projeto", L"às", L"três", L"horas"};
    unsigned seed = 20261223;
    for (int i = 0; i < 10000; ++i) {
        seed = seed * 1664525 + 1013904223;
        value += list[(seed >> 16) % std::size(list)];
        value += i % 80 == 79 ? L"\n" : i % 13 == 12 ? L". " : L" ";
    }
    scene.text = value;
    ++scene.generation;
    for (std::size_t at = 100; at + 20 < value.size(); at += value.size() / 300) scene.marks.push_back({{at, at + 12}, at % 2 == 0});
    ui([&] { editor->text().text(value); editor->show(scene); });
    for (const auto& [name, at] : {std::pair{"tecla até a entrega, 10 mil palavras, início", std::size_t{0}}, {"tecla até a entrega, 10 mil palavras, meio", value.size() / 2},
                                   {"tecla até a entrega, 10 mil palavras, fim", value.size()}}) {
        ui([&] { editor->text().send(EM_SETSEL, at, at); });
        Sleep(400);
        CHECK(latency(window, name) - base < 4);
    }
    return true;
}
} // namespace

int live(const std::wstring& part, const std::wstring& folder) {
    images = folder;
    setvbuf(stdout, nullptr, _IONBF, 0);
    SetConsoleOutputCP(CP_UTF8);
    CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    WNDCLASSW wc{};
    wc.lpfnWndProc = route;
    wc.hInstance = GetModuleHandleW(nullptr);
    wc.lpszClassName = L"Enuncy.CenaD4";
    wc.hbrBackground = CreateSolidBrush(ground);
    RegisterClassW(&wc);
    hub = CreateWindowExW(0, wc.lpszClassName, L"", 0, 0, 0, 0, 0, HWND_MESSAGE, nullptr, wc.hInstance, nullptr);
    stage = CreateWindowExW(WS_EX_TOPMOST | WS_EX_NOACTIVATE | WS_EX_TOOLWINDOW, wc.lpszClassName, L"Bancada D4", WS_POPUP,
                            stage_x, stage_y, stage_w, stage_h, nullptr, nullptr, wc.hInstance, nullptr);
    ShowWindow(stage, SW_SHOWNOACTIVATE);
    // O campo de outro programa é o mesmo da prova técnica.
    wchar_t self[MAX_PATH]{};
    GetModuleFileNameW(nullptr, self, MAX_PATH);
    std::wstring command = L"\"" + std::wstring(self, std::wcsrchr(self, L'\\') - self) + L"\\window_tests.exe\" field";
    STARTUPINFOW startup{sizeof(startup)};
    PROCESS_INFORMATION process{};
    if (!hub || !stage || !CreateProcessW(nullptr, command.data(), nullptr, nullptr, FALSE, CREATE_NO_WINDOW, nullptr, nullptr, &startup, &process)) return 1;
    if (!until([] { const auto window = FindWindowW(L"Enuncy.CampoD2", nullptr); field = window ? GetWindow(window, GW_CHILD) : nullptr; return field != nullptr; }, 5000)) return 1;
    const auto outside = GetAncestor(field, GA_ROOT);
    SetWindowPos(outside, HWND_TOPMOST, stage_x + stage_w - 40, stage_y, 0, 0, SWP_NOSIZE | SWP_NOACTIVATE);
    bool passed = false;
    POINT cursor{};
    GetCursorPos(&cursor);
    {
        EditorWindow window;
        editor = &window;
        Look look;
        look.theme = Theme::light;
        // Meio da janela no mesmo ponto das imagens do protótipo.
        look.anchor = std::array{stage_x + 100 + 400, stage_y + 40 + 20};
        if (window.create(look, {true, part == L"digitar", 0})) {
            std::thread driver([&] {
                const auto r = frame(field);
                const POINT p{(r.left + r.right) / 2, (r.top + r.bottom) / 2};
                if (ours(p)) { move(p); button(true); button(false); }
                if (until([&] { return front(outside); }, 1000))
                    passed = part == L"digitar" ? typing() : opening() && states() && pull();
                else std::printf("o campo não veio para a frente\n");
                PostMessageW(hub, WM_NULL, 0, 0);
                ui([] { PostQuitMessage(0); });
            });
            MSG message{};
            while (GetMessageW(&message, nullptr, 0, 0) > 0) { TranslateMessage(&message); DispatchMessageW(&message); }
            driver.join();
        }
    }
    SetCursorPos(cursor.x, cursor.y);
    PostMessageW(outside, WM_CLOSE, 0, 0);
    if (WaitForSingleObject(process.hProcess, 3000) == WAIT_TIMEOUT) TerminateProcess(process.hProcess, 1);
    CloseHandle(process.hThread);
    CloseHandle(process.hProcess);
    DestroyWindow(stage);
    std::printf("%s\n", passed ? "aprovado" : "reprovado");
    CoUninitialize();
    return passed ? 0 : 1;
}
