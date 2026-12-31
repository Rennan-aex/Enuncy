// Roteiro de D4 a D7, de D10 e de E10 na tela em uso. Só roda com autorização e a pessoa avisada, porque abre janelas, move o mouse e digita.
// Não usa microfone. A parte "editar" apaga o que a pessoa tinha copiado. Se outra janela ficar na frente, para sem digitar nela.
// Um painel próprio cobre o fundo, para que as imagens nunca mostrem o que está aberto no computador.
#include "narrator.hpp"
#include "clipboard.hpp"
#include "desk.hpp"
#include "scale.hpp"
#include "scenes.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <functional>
#include <intrin.h>
#include <shellapi.h>
#include <thread>
#include <tlhelp32.h>

using namespace enuncy;
#define CHECK(expr) do { if (!(expr)) { \
    std::printf("falha na linha %d: %s\n", __LINE__, #expr); return false; } } while (false)

namespace enuncy {
std::wstring fixture;
void observe(HANDLE) {}
void before_payload() {}
}

namespace {
using Clock = std::chrono::steady_clock;
constexpr UINT run_message = WM_APP + 9;
constexpr COLORREF ground = RGB(0x8a, 0xa0, 0xb4);
// Mesma posição da janela nas imagens do protótipo.
constexpr int stage_x = 200, stage_y = 100, stage_w = 1000, stage_h = 800;
HWND hub{}, stage{}, field{};
desk::Desk* bench{};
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
    // Sem esta marca, setas e Home são do teclado numérico, e o Narrador as toma para si.
    const bool extended = (code >= VK_PRIOR && code <= VK_DOWN) || code == VK_DELETE;
    input.ki.dwFlags = (down ? 0 : KEYEVENTF_KEYUP) | (extended ? KEYEVENTF_EXTENDEDKEY : 0);
    SendInput(1, &input, sizeof(input));
}
void chord(WORD held, WORD code) {
    key(held, true);
    key(code, true);
    key(code, false);
    key(held, false);
    Sleep(60);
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
void capture(const std::wstring& name, POINT corner = {stage_x + 100, stage_y + 40}, int width = 800, int height = 620) {
    const auto screen = GetDC(nullptr);
    const auto memory = CreateCompatibleDC(screen);
    BITMAPINFO info{};
    info.bmiHeader = {sizeof(BITMAPINFOHEADER), width, -height, 1, 32, BI_RGB, 0, 0, 0, 0, 0};
    void* bits = nullptr;
    const auto bitmap = CreateDIBSection(screen, &info, DIB_RGB_COLORS, &bits, nullptr, 0);
    const auto old = SelectObject(memory, bitmap);
    BitBlt(memory, 0, 0, width, height, screen, corner.x, corner.y, SRCCOPY | CAPTUREBLT);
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

// Tempo em que esta thread trabalhou de verdade, em ms. Não conta o que ela esperou pelo Windows.
double busy() {
    static const double rate = [] {
        const auto start = Clock::now();
        const auto first = __rdtsc();
        Sleep(50);
        return static_cast<double>(__rdtsc() - first) / ms(Clock::now() - start);
    }();
    ULONG64 cycles = 0;
    QueryThreadCycleTime(GetCurrentThread(), &cycles);
    return cycles / rate;
}
// O próprio PC: 300 mensagens simples em uma janela vazia, sem nada do editor. Os picos daqui não são dele.
void control() {
    std::vector<double> times;
    for (int i = 0; i < 60; ++i) {
        Sleep(70 + i * 7 % 17 * 70 / 32);
        ui([&] {
            const auto start = Clock::now();
            MSG message{};
            for (int k = 0; k < 300; ++k) {
                PostMessageW(hub, WM_NULL, 0, 0);
                PeekMessageW(&message, hub, WM_NULL, WM_NULL, PM_REMOVE);
            }
            times.push_back(ms(Clock::now() - start));
        });
    }
    report("controle, 300 mensagens sem o editor", times);
}
// Uma tecla por vez, até o quadro com ela ser entregue. A pausa entre as teclas é o ritmo.
double latency(HWND window, const std::string& where, int count, int rest) {
    std::vector<double> times, own, work;
    for (int i = 0; i < count; ++i) {
        int before = 0;
        double spent = 0;
        ui([&] { before = editor->text().changes; spent = busy(); });
        const auto start = Clock::now();
        if (!front(window)) return HUGE_VAL;
        const WORD code = i % 6 == 5 ? VK_SPACE : static_cast<WORD>('A' + i % 26);
        key(code, true);
        key(code, false);
        if (!until([&] { return editor->painted > before; }, 1000)) return HUGE_VAL;
        times.push_back(ms(editor->shown.load() - start));
        own.push_back(ms(editor->shown.load() - editor->received.load()));
        ui([&] { work.push_back(busy() - spent); });
        // O ritmo varia, para não acompanhar a atualização da tela.
        Sleep(rest + i * 7 % 17 * rest / 32);
    }
    report(where.c_str(), times);
    report("  da chegada na janela até a entrega", own);
    report("  trabalho da janela, sem as esperas", work);
    std::sort(times.begin(), times.end());
    return times[times.size() / 2];
}
bool enter_text() {
    const auto r = frame(editor->window());
    const POINT spot{r.left + 200, r.top + 80};
    if (!ours(spot)) return false;
    move(spot);
    button(true);
    button(false);
    return until([&] { return front(editor->window()); }, 1000);
}
// A medida de D2 repetida na janela do produto, agora com o rascunho por trás de cada tecla.
bool typing() {
    const auto window = editor->window();
    bool good = false;
    ui([&] { good = bench->begin(scenes::both); });
    CHECK(good && enter_text());
    control();
    const auto both = [&](const char* where) {
        const std::string name = where;
        const double fast = latency(window, name + ", rajada", 150, 8);
        return std::pair(fast, latency(window, name + ", ritmo de pessoa", 60, 70));
    };
    const auto base = both("texto curto");
    CHECK(base.first < 100 && base.second < 100);
    std::wstring value;
    constexpr const wchar_t* list[]{L"o", L"grupo", L"fictício", L"revisou", L"a", L"página", L"então", L"começou", L"projeto", L"às", L"três", L"horas"};
    unsigned seed = 20261223;
    for (int i = 0; i < 10000; ++i) {
        seed = seed * 1664525 + 1013904223;
        value += list[(seed >> 16) % std::size(list)];
        value += i % 80 == 79 ? L"\n" : i % 13 == 12 ? L". " : L" ";
    }
    ui([&] {
        bench->staged = [](Scene& scene) {
            for (std::size_t at = 100; at + 20 < scene.text.size(); at += scene.text.size() / 300) scene.marks.push_back({{at, at + 12}, at % 2 == 0});
        };
        bench->input.replace({0, bench->kept().size()}, value, false);
        bench->show();
    });
    for (const auto& [name, at] : {std::pair{"10 mil palavras, início", std::size_t{0}}, {"10 mil palavras, meio", value.size() / 2}, {"10 mil palavras, fim", value.size()}}) {
        ui([&] { bench->select(static_cast<LONG>(at), static_cast<LONG>(at)); });
        Sleep(400);
        const auto [fast, calm] = both(name);
        CHECK(fast - base.first < 4 && calm - base.second < 4);
    }
    ui([&] { good = bench->shown() == bench->kept(); bench->staged = {}; bench->press(Action::cancel); });
    CHECK(good);
    return true;
}

// O aceite de D5 com teclado e mouse de verdade, outro programa como destino e a área de transferência em uso.
bool editing() {
    const auto outside = GetAncestor(field, GA_ROOT), window = editor->window();
    bool good = false;
    const auto draft = [&] { std::wstring text; ui([&] { text = bench->kept() == bench->shown() ? bench->kept() : L"divergiu"; }); return text; };
    CHECK(front(outside) && letters(outside, "antes "));
    ui([&] { good = bench->begin(L"Marquei a visita para quarta."); });
    CHECK(good && front(outside) && !editor->activations);
    CHECK(enter_text());
    chord(VK_CONTROL, VK_END);
    CHECK(letters(window, " leve a planta") && until([&] { return draft() == L"Marquei a visita para quarta. leve a planta"; }, 1000));
    capture(L"d5-texto-light");
    chord(VK_CONTROL, 'Z');
    CHECK(draft() == L"Marquei a visita para quarta. leve a ");
    chord(VK_CONTROL, 'Y');
    CHECK(draft() == L"Marquei a visita para quarta. leve a planta" && typed() == L"antes ");
    std::printf("edição: teclas só no editor, desfazer e refazer por palavra\n");

    const auto before = GetClipboardSequenceNumber();
    chord(VK_CONTROL, 'A');
    CHECK(GetClipboardSequenceNumber() == before && front(window));
    chord(VK_CONTROL, 'C');
    CHECK(GetClipboardSequenceNumber() != before);
    Sleep(350);
    capture(L"d5-copiado-light");
    std::optional<std::wstring> pasted;
    ui([&] { pasted = paste_text(window); });
    CHECK(pasted == L"Marquei a visita para quarta. leve a planta");
    for (const auto* mark : {L"ExcludeClipboardContentFromMonitorProcessing", L"CanIncludeInClipboardHistory", L"CanUploadToCloudClipboard"})
        CHECK(IsClipboardFormatAvailable(RegisterClipboardFormatW(mark)));
    std::printf("cópia: só a pedido, com as três marcas\n");
    Sleep(1300);
    for (const auto theme : {Theme::light, Theme::dark}) {
        ui([&] { editor->theme(theme); });
        key(VK_TAB, true);
        key(VK_TAB, false);
        Sleep(400);
        CHECK(front(window));
        capture(theme == Theme::light ? L"d5-foco-light" : L"d5-foco-dark");
    }
    ui([&] { editor->theme(Theme::light); });
    // Confirmar devolve as teclas ao programa de antes, e a cópia é colada nele.
    chord(VK_CONTROL, VK_RETURN);
    CHECK(until([&] { return front(outside); }, 1000) && bench->input.confirmations() == 1);
    chord(VK_CONTROL, 'V');
    CHECK(letters(outside, " depois") && until([] { return typed() == L"antes Marquei a visita para quarta. leve a planta depois"; }, 1500));
    std::printf("confirmar: foco devolvido ao programa de antes, que recebeu a cópia e as teclas\n");

    // O programa de antes fecha durante a edição. A janela some sem trazer outra para a frente.
    ui([&] { good = bench->begin(L"Outro texto."); });
    CHECK(good && enter_text());
    PostMessageW(outside, WM_CLOSE, 0, 0);
    CHECK(until([&] { return !IsWindow(outside); }, 2000) && front(window));
    ui([&] { bench->press(Action::cancel); });
    CHECK(!IsWindowVisible(window));
    std::printf("programa fechado: cancelar não devolve o foco a ninguém\n");
    ui([&] { if (OpenClipboard(window)) { EmptyClipboard(); CloseClipboard(); } });
    return true;
}

// O aceite de D6 com o mouse de verdade: trocar, confirmar, cancelar e reabrir sem tirar o foco do outro programa.
bool drafting() {
    const auto outside = GetAncestor(field, GA_ROOT), window = editor->window();
    const auto click = [&](POINT p) {
        const auto root = GetAncestor(WindowFromPoint(p), GA_ROOT);
        if (!root || (root != window && root != editor->farewell())) return false;
        move(p);
        button(true);
        button(false);
        Sleep(550);
        return front(outside) && !editor->activations;
    };
    // Botões do topo, a partir da borda direita.
    const auto tool = [&](int right) { const auto r = frame(window); return click({r.right - right, r.top + 26}); };
    const auto row = [&](Command command, std::size_t index) {
        POINT p{};
        ui([&] { p = editor->middle(command, index); });
        const auto r = frame(window);
        return p.x > 0 && click({r.left + p.x, r.top + p.y});
    };
    const auto draft = [&] { std::wstring text; ui([&] { text = bench->kept() == bench->shown() ? bench->kept() : L"divergiu"; }); return text; };
    const auto count = [&] { std::size_t n = 0; ui([&] { n = bench->input.drafts().size(); }); return n; };
    const auto reopen = [&] {
        const auto r = frame(editor->farewell());
        return click({r.right - 14 - 40, (r.top + r.bottom) / 2});
    };
    bool good = false;
    CHECK(front(outside) && letters(outside, "antes "));
    ui([&] { editor->theme(Theme::light); good = bench->begin(scenes::both); });
    CHECK(good && front(outside));
    for (const auto* text : {L"Lista para a feira: tomate, manjericão, limão e pão de fermentação natural", L"Ideia para o título da apresentação: menos cliques, mais conversa"}) {
        CHECK(tool(108));
        ui([&] { bench->input.replace({0, 0}, text, false); bench->show(); });
        CHECK(draft() == text);
    }
    CHECK(count() == 3 && tool(70));
    capture(L"d6-rascunhos-light");
    CHECK(row(Command::open, 0) && draft() == scenes::both && tool(70));
    ui([&] { editor->theme(Theme::dark); });
    Sleep(300);
    capture(L"d6-rascunhos-dark");
    CHECK(row(Command::drop, 2) && count() == 2 && draft() == scenes::both);
    CHECK(letters(outside, "durante ") && draft() == scenes::both);
    std::printf("rascunhos: criar, abrir e descartar com o mouse, sem tomar o foco\n");

    // Com o mouse em cima, a janela espera para sair.
    const auto r = frame(window);
    move({r.left - 40, r.top + 40});
    ui([&] { editor->theme(Theme::light); editor->dismiss(); for (int i = 0; i < 10; ++i) bench->press(Action::confirm); });
    Sleep(900);
    capture(L"d6-confirmado-light");
    CHECK(until([&] { return !IsWindowVisible(window); }, 4000) && editor->farewell() && front(outside));
    CHECK(bench->input.confirmations() == 1 && reopen() && IsWindowVisible(window) && draft() == scenes::both);
    ui([&] { bench->press(Action::cancel); });
    Sleep(700);
    capture(L"d6-cancelado-light");
    CHECK(!IsWindowVisible(window) && editor->farewell() && reopen() && draft() == scenes::both && count() == 2);
    CHECK(letters(outside, "depois") && until([] { return typed() == L"antes durante depois"; }, 1500));
    std::printf("reabrir: depois de confirmar e de cancelar, com o foco e as teclas no outro programa\n");
    ui([&] { bench->input.disable(); bench->show(); });
    return true;
}
// Regras e destaques: consultar e restaurar com o mouse sem tirar o foco do outro programa, e depois pelo teclado.
bool correcting() {
    const auto window = editor->window();
    const auto outside = GetAncestor(field, GA_ROOT);
    const std::wstring direct = L"Marque na terça, não, na quinta. Houveram problemas , viu.", ruled = L"Marque na quinta. Houve problemas, viu.";
    const auto at = [&](POINT p) { const auto r = frame(window); return POINT{r.left + p.x, r.top + p.y}; };
    const auto draft = [&] { std::wstring text; ui([&] { text = bench->kept() == bench->shown() ? bench->kept() : L"divergiu"; }); return text; };
    const auto marks = [&] { std::size_t n = 0; ui([&] { n = bench->input.draft().document.highlights().size(); }); return n; };
    const auto open = [&](POINT* button = nullptr) { HWND shown{}; ui([&] { shown = editor->consultation(button); }); return shown; };
    const auto say = [&](Action action) {
        bool good = false;
        ui([&] {
            good = bench->speak(action);
            bench->press(Action::pause);
            good = good && bench->wait([&] { return !bench->input.busy() && bench->stopped(); });
        });
        Sleep(700);
        return good;
    };
    // Aponta para o trecho e devolve o centro do botão do balão, na tela.
    const auto point = [&](std::size_t mark) {
        POINT p{};
        ui([&] { p = editor->middle(mark); });
        const auto r = frame(window);
        move({r.left + 6, r.bottom - 6});
        move(at(p));
        Sleep(350);
        POINT button{};
        const auto bubble = open(&button);
        if (bubble) ClientToScreen(bubble, &button);
        return bubble ? button : POINT{-1, -1};
    };
    CHECK(front(outside) && letters(outside, "antes "));
    ui([&] { editor->theme(Theme::light); });
    CHECK(say(Action::start) && draft() == ruled && marks() == 2 && front(outside));
    const auto button_at = point(0);
    CHECK(button_at.x > 0 && draft() == ruled && front(outside));
    capture(L"d7-consulta-light");
    // Esperar em cima não muda nada, e as teclas continuam no outro programa.
    CHECK(letters(outside, "durante ") && draft() == ruled && marks() == 2);
    // Do trecho até o botão, o balão continua aberto.
    POINT from{};
    ui([&] { from = editor->middle(std::size_t{0}); });
    from = at(from);
    for (int i = 1; i <= 12; ++i) move({from.x + (button_at.x - from.x) * i / 12, from.y + (button_at.y - from.y) * i / 12});
    CHECK(open() && GetAncestor(WindowFromPoint(button_at), GA_ROOT) == open());
    button(true);
    button(false);
    Sleep(400);
    CHECK(draft() == L"Marque na terça, não, na quinta. Houve problemas, viu." && marks() == 1 && front(outside) && !editor->activations);
    ui([&] { bench->input.undo(); bench->show(); });
    CHECK(draft() == ruled && marks() == 2);
    // Fora do trecho e do balão, a consulta sai sozinha.
    ui([&] { editor->theme(Theme::dark); });
    CHECK(point(1).x > 0);
    capture(L"d7-consulta-dark");
    const auto r = frame(window);
    move({r.left + 6, r.bottom - 6});
    CHECK(until([&] { return !open(); }, 1500) && draft() == ruled && front(outside));
    std::printf("mouse: consultar, esperar, restaurar e sair, sem tomar o foco\n");

    // Pelo teclado, depois de entrar no texto.
    ui([&] { editor->enter(); });
    CHECK(until([&] { return front(window); }, 1000));
    // As setas separadas do teclado numérico levam a marca de tecla estendida.
    const auto arrow = [&](WORD code) {
        for (const DWORD up : {DWORD{0}, DWORD{KEYEVENTF_KEYUP}}) {
            INPUT input{};
            input.type = INPUT_KEYBOARD;
            input.ki.wVk = code;
            input.ki.wScan = static_cast<WORD>(MapVirtualKeyW(code, MAPVK_VK_TO_VSC));
            input.ki.dwFlags = KEYEVENTF_EXTENDEDKEY | up;
            SendInput(1, &input, sizeof(input));
        }
        Sleep(80);
    };
    const auto tap = [&](WORD code) { if (!front(window)) return false; key(code, true); key(code, false); Sleep(120); return true; };
    key(VK_MENU, true);
    arrow(VK_DOWN);
    arrow(VK_DOWN);
    key(VK_MENU, false);
    Sleep(150);
    CHECK(front(window) && open() && draft() == ruled);
    capture(L"d7-teclado-dark");
    CHECK(tap(VK_RETURN) && draft() == L"Marque na quinta. Houveram problemas, viu." && marks() == 1);
    chord(VK_CONTROL, 'Z');
    CHECK(draft() == ruled && marks() == 2);
    chord(VK_CONTROL, 'Z');
    CHECK(draft() == direct && marks() == 0);
    chord(VK_CONTROL, 'Y');
    CHECK(draft() == ruled && marks() == 2);
    key(VK_MENU, true);
    arrow(VK_UP);
    key(VK_MENU, false);
    CHECK(open() && tap(VK_ESCAPE) && !open() && draft() == ruled);
    std::printf("teclado: Alt com setas, Enter, Ctrl+Z, Ctrl+Y e Esc\n");

    // Desligada, a fala seguinte entra como foi dita.
    ui([&] { bench->input.use_rules(false); editor->review(false); bench->show(); });
    CHECK(say(Action::pause) && draft() == ruled + L" " + direct && marks() == 2);
    CHECK(!bench->input.confirmations());
    std::printf("desligada: texto idêntico ao direto\n");
    ui([&] { bench->input.disable(); bench->show(); });
    return true;
}
scenes::Sample sample(const wchar_t* name) {
    for (auto& s : scenes::all()) if (!std::wcscmp(s.name, name)) return s;
    return {};
}
// Cor de um ponto da janela, na tela.
COLORREF spot(int x, int y) {
    const auto r = frame(editor->window());
    const auto screen = GetDC(nullptr);
    const auto color = GetPixel(screen, r.left + x, r.top + y);
    ReleaseDC(nullptr, screen);
    return color;
}

// O alto contraste do Windows, ligado com a janela aberta e desfeito no fim, também em caso de falha.
bool contrasting() {
    const auto outside = GetAncestor(field, GA_ROOT), window = editor->window();
    HIGHCONTRASTW old{sizeof(old), 0, nullptr};
    CHECK(SystemParametersInfoW(SPI_GETHIGHCONTRAST, sizeof(old), &old, 0) && !(old.dwFlags & HCF_HIGHCONTRASTON));
    std::wstring scheme = old.lpszDefaultScheme ? old.lpszDefaultScheme : L"";
    const auto set = [&](DWORD flags) {
        HIGHCONTRASTW next{sizeof(next), flags, scheme.data()};
        return SystemParametersInfoW(SPI_SETHIGHCONTRAST, sizeof(next), &next, SPIF_SENDCHANGE) != FALSE;
    };
    ui([&] { editor->theme(Theme::light); editor->show(sample(L"corr").scene); });
    Sleep(900);
    const auto before = spot(300, 6);
    const auto size = frame(window);
    const bool asked = set(old.dwFlags | HCF_HIGHCONTRASTON);
    const bool noticed = asked && until([&] { return spot(300, 6) == GetSysColor(COLOR_WINDOW) && spot(300, 6) != before; }, 10000);
    Sleep(2500);
    const auto back = GetSysColor(COLOR_WINDOW), ink = GetSysColor(COLOR_WINDOWTEXT);
    for (const auto* name : {L"corr", L"pausa", L"rec", L"trecho", L"rasc", L"mini"}) {
        const auto s = sample(name);
        if (s.compact) continue;
        ui([&] { editor->show(s.scene); });
        Sleep(900);
        capture(std::wstring(L"d10-contraste-") + name);
    }
    const bool solid = spot(300, 6) == back;
    const bool returned = set(old.dwFlags) && until([&] { return spot(300, 6) == before; }, 15000);
    const auto after = frame(window);
    std::printf("alto contraste: percebido %s, fundo sólido na cor do Windows %s, texto do tema %06lx sobre %06lx, desfeito %s\n",
        noticed ? "sim" : "não", solid ? "sim" : "não", ink, back, returned ? "sim" : "não");
    ui([&] { editor->show(sample(L"corr").scene); });
    Sleep(900);
    CHECK(noticed && solid && returned && size.right - size.left == after.right - after.left);
    // O Windows pode trazer outra janela para a frente ao trocar de tema. O editor não pode ser ela.
    CHECK(!editor->activations && !front(window));
    std::printf("foco no outro programa: %s\n", front(outside) ? "mantido" : "mudou para outra janela, que não é o editor");
    return true;
}

// O que o Narrador fala no texto. Narrador+Ctrl+X copia a última frase dita. Fala em voz alta e troca a área de transferência.
DWORD running(const wchar_t* name) {
    PROCESSENTRY32W entry{sizeof(entry)};
    const auto list = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    DWORD found = 0;
    for (auto more = Process32FirstW(list, &entry); more && !found; more = Process32NextW(list, &entry))
        if (!_wcsicmp(entry.szExeFile, name)) found = entry.th32ProcessID;
    CloseHandle(list);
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
// Só abre se a pessoa não estiver usando o Narrador. Assim o roteiro só fecha o que ele abriu.
bool open_narrator() {
    CHECK(!running(L"Narrator.exe"));
    ShellExecuteW(nullptr, L"open", L"narrator.exe", nullptr, nullptr, SW_SHOWMINNOACTIVE);
    CHECK(until([] { return running(L"Narrator.exe") != 0; }, 10000));
    // A tela de boas-vindas do Narrador toma a frente alguns segundos depois de abrir.
    if (until([] { return running(L"NarratorQuickStart.exe") != 0; }, 15000)) { Sleep(1500); finish(L"NarratorQuickStart.exe"); }
    Sleep(1500);
    return true;
}
// O botão que troca entre a grande e a pequena.
void toggle() {
    ui([] {
        const auto at = editor->middle(Command::none);
        const auto where = MAKELPARAM(at.x, at.y);
        SendMessageW(editor->window(), WM_LBUTTONDOWN, MK_LBUTTON, where);
        SendMessageW(editor->window(), WM_LBUTTONUP, 0, where);
    });
}
// Cada aviso só é dito uma vez por ditado e por fala, então cada cena leva um número novo.
void present(const wchar_t* name) {
    static Id serial = 0;
    auto scene = sample(name).scene;
    scene.echo = ++serial;
    if (scene.mood != Mood::idle || !scene.note) { ui([&] { editor->show(scene); }); return; }
    // Como no produto: a entrega termina, a janela sai e o resultado fica no aviso.
    auto going = sample(L"put").scene;
    going.act = scene.note->glyph == Glyph::copy ? Act::copy : scene.note->glyph == Glyph::plane ? Act::send : Act::insert;
    Scene over;
    over.rest = true;
    over.closed = serial;
    over.note = scene.note;
    ui([&] { editor->show(going); editor->show(over); });
}
// H4. O Narrador com outro programa na frente, nos dois monitores. A última frase dele é copiada para conferir o que foi dito.
bool aside() {
    CHECK(open_narrator());
    const auto outside = GetAncestor(field, GA_ROOT), window = editor->window();
    int wrong = 0, entries = 0;
    std::wstring past;
    const auto forward = [&] {
        if (front(outside)) return true;
        const auto r = frame(field);
        const POINT p{(r.left + r.right) / 2, (r.top + r.bottom) / 2};
        if (!ours(p)) return false;
        move(p); button(true); button(false);
        return until([&] { return front(outside); }, 1000);
    };
    const auto last = [&] {
        std::wstring value;
        if (!front(outside) && !front(window)) return value;
        ui([&] { copy_text(window, L" "); });
        key(VK_INSERT, true); key(VK_CONTROL, true); key('X', true); key('X', false); key(VK_CONTROL, false); key(VK_INSERT, false);
        Sleep(700);
        ui([&] { value = paste_text(window).value_or(L""); });
        Sleep(2200);
        return value;
    };
    const auto step = [&](const char* title, const std::function<void()>& work, const wchar_t* wanted, int wait = 5500, bool ours = false) {
        std::printf("%s, instante %llu\n", title, GetTickCount64());
        work();
        Sleep(wait);
        const bool kept = front(ours ? window : outside) && editor->activations == entries;
        const auto heard = last();
        // Calado, a última frase continua a de antes.
        const bool good = kept && (!wanted || (*wanted ? heard.find(wanted) != heard.npos : heard == past));
        past = heard;
        wrong += !good;
        std::printf("  foco %s, ouvido \"%s\"%s\n", kept ? "mantido" : "PERDIDO", narrow(heard).c_str(), good ? "" : "  ERRADO");
    };
    const auto scene = [](const wchar_t* name) { return [name] { present(L"pausa"); Sleep(300); present(name); }; };
    CHECK(forward());
    Sleep(5000);
    step("inserido", scene(L"ins"), L"Inserido no Bloco de Notas");
    step("não conferido", scene(L"n-nc"), L"Não conferido no Bloco de Notas", 6500);
    step("administrador", scene(L"e-admin"), L"Programa aberto como administrador", 7500);
    step("gravando", [] { present(L"a-rec"); ui([] { editor->tell(L"Pause antes de trocar de rascunho"); }); }, L"", 2500);
    const auto before = typed();
    step("digitando", [&] { present(L"pausa"); present(L"ins"); wrong += !letters(outside, "casa azul perto da praia"); }, nullptr, 6500);
    if (typed() != before + L"casa azul perto da praia") { ++wrong; std::printf("  a digitação mudou: %s\n", narrow(typed()).c_str()); }
    present(L"pausa");
    toggle();
    CHECK(until([] { return editor->look().compact; }, 1000));
    step("pequena, não conferido", scene(L"n-nc"), L"Não conferido. Olhe lá");
    present(L"pausa");
    toggle();
    CHECK(until([] { return !editor->look().compact; }, 1000));
    Scene rest;
    rest.rest = true;
    ui([&] { editor->show(rest); });
    // Na frente, o aviso é o de sempre, sem a palavra Alerta. Se a entrega devolve o foco, o resultado chega depois dele.
    // O texto é curto, para a leitura ao entrar acabar antes do aviso.
    ui([] {
        auto brief = sample(L"pausa").scene;
        brief.text = L"Uma frase.";
        brief.spoken.clear();
        brief.selection = {};
        editor->show(brief);
        editor->enter();
    });
    CHECK(until([&] { return front(window); }, 1000));
    entries = editor->activations;
    Sleep(7000);
    step("na frente, copiado", [] { ui([] { editor->tell(L"Copiado"); }); }, L"Copiado", 3000, true);
    if (past.find(L"Alerta") != past.npos) { ++wrong; std::printf("  saiu como alerta\n"); }
    step("da frente para o outro programa", [] { present(L"n-nc"); }, L"Não conferido no Bloco de Notas", 7500);
    SecondScreen second;
    if (second.find()) {
        const auto area = second.area();
        SetWindowPos(stage, HWND_TOPMOST, area.left, area.top, std::min<LONG>(1200, area.right - area.left), std::min<LONG>(900, area.bottom - area.top), SWP_NOACTIVATE);
        SetWindowPos(outside, HWND_TOPMOST, area.left + 700, area.top + 60, 0, 0, SWP_NOSIZE | SWP_NOACTIVATE);
        CHECK(forward());
        Sleep(3000);
        // A janela abre no monitor do programa em uso.
        ui([] { Look look = editor->look(); look.placing = Placing::pointer; editor->restyle(look); });
        const auto r = frame(field);
        move({(r.left + r.right) / 2, (r.top + r.bottom) / 2});
        step("segundo monitor, inserido", scene(L"ins"), L"Inserido no Bloco de Notas");
        step("segundo monitor, microfone", scene(L"mic"), L"Microfone não encontrado", 7000);
        std::printf("janela no segundo monitor: %s\n", MonitorFromWindow(window, MONITOR_DEFAULTTONEAREST) == MonitorFromWindow(outside, MONITOR_DEFAULTTONEAREST) ? "sim" : "não");
    } else std::printf("sem segundo monitor\n");
    finish(L"Narrator.exe");
    ui([&] { copy_text(window, L" "); });
    std::printf("%d passos errados\n", wrong);
    return !wrong;
}
// Os estados de E4 a E9 com o Narrador ligado. A bancada imprime o instante de cada um, para ligar à gravação da voz dele.
bool speaking() {
    CHECK(open_narrator());
    const auto window = editor->window();
    const auto show = present;
    const auto step = [](const char* name) { std::printf("%s, instante %llu\n", name, GetTickCount64()); Sleep(4500); };
    show(L"s-pausa");
    ui([] { editor->enter(); });
    bool ok = until([&] { return front(window); }, 1000);
    Sleep(6000);
    const auto press = [&](WORD held, WORD code, const char* name) {
        if (!front(window)) { std::printf("%s: outra janela na frente\n", name); ok = false; return; }
        if (held) chord(held, code);
        else { key(code, true); key(code, false); }
        step(name);
    };
    press(VK_MENU, 'D', "Alt+D");
    for (int i = 0; i < 3; ++i) press(0, VK_DOWN, "seta para baixo");
    press(0, VK_ESCAPE, "Esc");
    const auto tell = [&](std::initializer_list<std::pair<const wchar_t*, const char*>> list) {
        for (const auto& [name, title] : list) {
            // Uma pausa simples entre dois avisos, para o seguinte ser sempre uma mudança.
            show(L"pausa");
            Sleep(2000);
            show(name);
            step(title);
        }
    };
    tell({{L"ins", "inserido"}, {L"s-env", "enviado"}, {L"s-sem", "não enviado"}, {L"s-inc", "envio sem confirmação"}, {L"n-nc", "não conferido"},
          {L"a-copiado", "copiado"}, {L"e-admin", "administrador"}, {L"e-mudou", "destino mudou"}, {L"e-desfazer", "não desfeito"}, {L"cmd", "comando de voz"}});
    // Só o indicador: o resultado toma o lugar do fio.
    show(L"pausa");
    toggle();
    CHECK(until([] { return editor->look().compact; }, 1000));
    tell({{L"ins", "indicador, inserido"}, {L"s-env", "indicador, enviado"}, {L"n-nc", "indicador, não conferido"}});
    toggle();
    finish(L"Narrator.exe");
    CHECK(ok);
    return true;
}
bool narrating() {
    const auto window = editor->window();
    bool good = false;
    ui([&] { good = bench->begin(L"Marquei a visita para quarta.\nLeve a planta da casa."); });
    CHECK(good && open_narrator());
    const auto said = [&](HWND expected, const char* step) {
        std::wstring value;
        if (!front(expected)) { std::printf("%s: outra janela na frente\n", step); return value; }
        key(VK_INSERT, true); key(VK_CONTROL, true); key('X', true); key('X', false); key(VK_CONTROL, false); key(VK_INSERT, false);
        Sleep(700);
        ui([&] { value = paste_text(window).value_or(L""); });
        std::printf("Narrador, %s: \"%s\"\n", step, narrow(value).c_str());
        Sleep(3500);
        return value;
    };
    const auto walk = [&](HWND expected, const char* where) {
        std::printf("%s\n", where);
        // Com a voz inteira, copiar a frase a interromperia. Por isso a cópia vem depois.
        std::printf("ao entrar, instante %llu\n", GetTickCount64());
        Sleep(12000);
        const auto ask = [&](WORD held, WORD code, const char* step) {
            if (!front(expected)) { std::printf("%s: outra janela na frente\n", step); return; }
            if (held) key(held, true);
            Sleep(60);
            key(code, true); Sleep(60); key(code, false);
            if (held) key(held, false);
            // O instante deixa ligar cada passo a uma gravação da voz do Narrador, se houver.
            std::printf("%s, instante %llu\n", step, GetTickCount64());
            Sleep(3000);
        };
        ask(VK_CONTROL, VK_HOME, "Ctrl+Home");
        ask(0, VK_RIGHT, "seta para a direita");
        ask(0, VK_DOWN, "seta para baixo");
        ask(VK_CONTROL, VK_RIGHT, "palavra à direita");
        ask(0, VK_UP, "seta para cima");
        return said(expected, "última frase");
    };
    std::wstring ours_, theirs;
    // O mesmo caminho em um campo comum de outro programa, para separar o que é do Enuncy do que é do Narrador.
    // Como Ctrl+F2: a janela vem para a frente sem clique.
    ui([] { editor->enter(); });
    if (until([&] { return front(window); }, 1000)) { ours_ = walk(window, "texto do Enuncy"); }
    // O campo comum é um Rich Edit com janela própria, como o do Bloco de Notas.
    HWND common = nullptr;
    ui([&] {
        LoadLibraryExW(L"msftedit.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
        common = CreateWindowExW(WS_EX_TOPMOST, L"RICHEDIT50W", L"Primeira linha do campo.\r\nSegunda linha do campo.", WS_OVERLAPPEDWINDOW | WS_VISIBLE | ES_MULTILINE,
                                 stage_x + 60, stage_y + 520, 500, 200, nullptr, nullptr, nullptr, nullptr);
    });
    const auto r = frame(common);
    move({r.left + 40, r.top + 60}); button(true); button(false);
    if (until([&] { return front(common); }, 1000)) { theirs = walk(common, "campo comum"); }
    ui([&] { DestroyWindow(common); });
    finish(L"Narrator.exe");
    ui([&] { copy_text(window, L" "); });
    CHECK(ours_.find(L"quarta") != ours_.npos || ours_.find(L"planta") != ours_.npos);
    return true;
}

// Escala real do segundo monitor, trocada com a janela aberta nele.
bool scaling() {
    SecondScreen second;
    CHECK(second.find());
    const auto window = editor->window();
    const auto area = second.area();
    std::printf("segundo monitor: até %d%%, agora em %d%%\n", second.largest(), second.current());
    // O painel cobre o segundo monitor inteiro, para as imagens não mostrarem outra coisa.
    SetWindowPos(stage, HWND_TOPMOST, area.left, area.top, area.right - area.left, area.bottom - area.top, SWP_NOACTIVATE);
    Look look = editor->look();
    ui([&] { editor->show(sample(L"corr").scene); });
    Sleep(900);
    // A pessoa arrastaria até lá. Aqui o arrasto vai pelo mouse, como o dela.
    const auto from = frame(window);
    CHECK(drag({from.left + 300, from.top + 5}, {(area.left + area.right) / 2 - 30, area.top + 60}));
    Sleep(900);
    bool passed = MonitorFromWindow(window, MONITOR_DEFAULTTONEAREST) == MonitorFromPoint({area.left + 5, area.top + 5}, MONITOR_DEFAULTTONEAREST);
    CHECK(passed);
    const auto lines = [&] { LRESULT n = 0; ui([&] { n = editor->text().send(EM_GETLINECOUNT); }); return n; };
    const int original = second.current();
    const auto base = frame(window);
    const auto rows = lines();
    const auto fits = [&](int percent) {
        const auto r = frame(window);
        MONITORINFO info{sizeof(info), {}, {}, 0};
        GetMonitorInfoW(MonitorFromWindow(window, MONITOR_DEFAULTTONEAREST), &info);
        const auto wide = (base.right - base.left) * percent / original;
        const bool inside = r.left >= info.rcWork.left && r.top >= info.rcWork.top && r.right <= info.rcWork.right && r.bottom <= info.rcWork.bottom;
        std::printf("escala real %d%%: janela %ld x %ld, %s, %lld linhas de %lld\n", percent, r.right - r.left, r.bottom - r.top,
            inside ? "inteira na tela" : "FORA da tela", lines(), rows);
        return inside && std::abs(r.right - r.left - wide) <= 2 && lines() == rows;
    };
    for (const int wanted : {100, 125, 150, std::min(200, second.largest())}) {
        if (wanted > second.largest()) continue;
        const bool changed = second.change(wanted) &&
            until([&] { return std::abs(frame(window).right - frame(window).left - (base.right - base.left) * wanted / original) <= 2; }, 8000);
        Sleep(1200);
        const auto r = frame(window);
        capture(L"d10-escala-" + std::to_wstring(wanted), {r.left - 20, r.top - 20}, r.right - r.left + 40, r.bottom - r.top + 40);
        std::printf("imagem %d x %d\n", static_cast<int>(r.right - r.left + 40), static_cast<int>(r.bottom - r.top + 40));
        passed = changed && fits(wanted) && passed;
    }
    const bool restored = second.change(original) && until([&] { const auto r = frame(window); return r.right - r.left == base.right - base.left; }, 8000);
    std::printf("escala original: %s\n", restored ? "restaurada" : "NÃO restaurada");
    CHECK(passed && restored && !editor->activations);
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
    stage = CreateWindowExW(WS_EX_TOPMOST | WS_EX_NOACTIVATE | WS_EX_TOOLWINDOW, wc.lpszClassName, L"Bancada do editor", WS_POPUP,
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
        Look look;
        look.theme = Theme::light;
        // Meio da janela no mesmo ponto das imagens do protótipo.
        look.anchor = std::array{stage_x + 100 + 400, stage_y + 40 + 20};
        if (part == L"regras") {
            fixture = L"engine";
            SetEnvironmentVariableW(L"ENUNCY_ENGINE", L"rules");
        }
        desk::Desk whole(part == L"regras", EditorWindow::Options{}, look, part == L"rascunhos" || part == L"regras");
        if (part == L"regras") whole.input.use_rules(true);
        bench = &whole;
        editor = &whole.editor;
        if (whole.ready) {
            std::thread driver([&] {
                const auto r = frame(field);
                const POINT p{(r.left + r.right) / 2, (r.top + r.bottom) / 2};
                if (ours(p)) { move(p); button(true); button(false); }
                if (until([&] { return front(outside); }, 1000))
                    passed = part == L"digitar" ? typing() : part == L"editar" ? editing() : part == L"rascunhos" ? drafting() : part == L"regras" ? correcting() :
                        part == L"contraste" ? contrasting() : part == L"escala" ? scaling() : part == L"narrador" ? narrating() : part == L"destinos" ? speaking() : part == L"atras" ? aside() : opening() && states() && pull();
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
