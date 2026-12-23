// Roteiro de D2 na tela em uso. Só roda com autorização, com a pessoa avisada, porque move o mouse, digita e usa a
// área de transferência. As partes live-narrador, live-contraste e live-escala também mudam o Windows e desfazem no fim.
// Se outra janela ficar na frente, o roteiro para sem digitar nela.
#include "window.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <functional>
#include <thread>
#include <tlhelp32.h>

#define CHECK(expr) do { if (!(expr)) { \
    std::printf("falha na linha %d: %s\n", __LINE__, #expr); return false; } } while (false)

namespace proof {
namespace {
constexpr UINT run_message = WM_APP + 9;
HWND hub{}, field{}, scene{};
Editor* editor{};
std::wstring images;

// O roteiro roda em outra thread. A janela só é tocada na thread dela.
void ui(const std::function<void()>& work) { SendMessageW(hub, run_message, 0, reinterpret_cast<LPARAM>(&work)); }
template<class T> T ask(const std::function<T()>& work) { T value{}; ui([&] { value = work(); }); return value; }
std::wstring content() { return ask<std::wstring>([] { return editor->text(); }); }
// As teclas entram na fila depois das perguntas do roteiro. Esperar o resultado.
bool settled(const std::wstring& expected) {
    const auto end = Clock::now() + std::chrono::seconds(2);
    while (content() != expected) { if (Clock::now() > end) return false; Sleep(5); }
    return true;
}
CHARRANGE chosen() { return ask<CHARRANGE>([] { return editor->selection(); }); }

void decorate() {
    const std::wstring value = short_text;
    editor->text(value);
    const auto blue = static_cast<LONG>(value.find(L"projetada pelo grupo")), orange = static_cast<LONG>(value.find(L"quinze peças"));
    editor->mark(blue, blue + 20, Mark::rewrite);
    editor->mark(orange, orange + 12, Mark::attention);
}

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

void key(WORD code, bool down) {
    INPUT input{};
    input.type = INPUT_KEYBOARD;
    input.ki.wVk = code;
    input.ki.wScan = static_cast<WORD>(MapVirtualKeyW(code, MAPVK_VK_TO_VSC));
    input.ki.dwFlags = (down ? 0 : KEYEVENTF_KEYUP) | (code >= VK_PRIOR && code <= VK_DELETE ? KEYEVENTF_EXTENDEDKEY : 0);
    SendInput(1, &input, sizeof(input));
}
// Falso se a janela esperada não estiver na frente. Nada é digitado em outro programa.
bool press(HWND expected, std::initializer_list<WORD> keys) {
    if (!front(expected)) return false;
    for (const auto code : keys) key(code, true);
    for (auto it = std::rbegin(keys); it != std::rend(keys); ++it) key(*it, false);
    Sleep(15);
    return true;
}
bool letters(HWND expected, const char* text) {
    for (; *text; ++text) if (!press(expected, {static_cast<WORD>(*text == ' ' ? VK_SPACE : toupper(*text))})) return false;
    return true;
}
void move(POINT p) {
    const int left = GetSystemMetrics(SM_XVIRTUALSCREEN), top = GetSystemMetrics(SM_YVIRTUALSCREEN);
    const int width = GetSystemMetrics(SM_CXVIRTUALSCREEN), height = GetSystemMetrics(SM_CYVIRTUALSCREEN);
    INPUT input{};
    input.type = INPUT_MOUSE;
    input.mi.dx = static_cast<LONG>(std::ceil((p.x - left) * 65536.0 / width));
    input.mi.dy = static_cast<LONG>(std::ceil((p.y - top) * 65536.0 / height));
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
// O ponto precisa pertencer a uma janela da prova.
bool ours(POINT p) {
    const auto root = GetAncestor(WindowFromPoint(p), GA_ROOT);
    return root && (root == editor->window() || root == GetAncestor(field, GA_ROOT));
}
bool click(POINT p) {
    if (!ours(p)) return false;
    move(p);
    button(true);
    button(false);
    Sleep(80);
    return true;
}
bool drag(POINT from, POINT to) {
    if (!ours(from)) return false;
    move(from);
    button(true);
    for (int i = 1; i <= 12; ++i) move({from.x + (to.x - from.x) * i / 12, from.y + (to.y - from.y) * i / 12});
    button(false);
    Sleep(120);
    return true;
}
RECT frame(HWND window) { RECT r{}; GetWindowRect(window, &r); return r; }
std::wstring typed() {
    wchar_t text[512]{};
    SendMessageW(field, WM_GETTEXT, 512, reinterpret_cast<LPARAM>(text));
    return text;
}

// Cópia da tela, limitada à janela da prova.
Image capture(const wchar_t* name) {
    const auto r = frame(editor->window());
    Image image;
    image.width = r.right - r.left;
    image.height = r.bottom - r.top;
    image.data.resize(image.width * image.height * 4);
    const auto screen = GetDC(nullptr);
    const auto memory = CreateCompatibleDC(screen);
    BITMAPINFO info{};
    info.bmiHeader = {sizeof(BITMAPINFOHEADER), static_cast<LONG>(image.width), -static_cast<LONG>(image.height), 1, 32, BI_RGB, 0, 0, 0, 0, 0};
    void* bits = nullptr;
    const auto bitmap = CreateDIBSection(screen, &info, DIB_RGB_COLORS, &bits, nullptr, 0);
    const auto old = SelectObject(memory, bitmap);
    BitBlt(memory, 0, 0, image.width, image.height, screen, r.left, r.top, SRCCOPY | CAPTUREBLT);
    GdiFlush();
    memcpy(image.data.data(), bits, image.data.size());
    SelectObject(memory, old);
    DeleteObject(bitmap);
    DeleteDC(memory);
    ReleaseDC(nullptr, screen);
    for (std::size_t i = 3; i < image.data.size(); i += 4) image.data[i] = 255;
    if (name && !images.empty()) write_png(image, images + L"\\" + name + L".png");
    return image;
}

// Listras atrás da janela: metade escura, metade clara. Mostram se o fundo passa e se passa desfocado.
LRESULT CALLBACK scenery(HWND window, UINT message, WPARAM w, LPARAM l) {
    if (message == run_message) { (*reinterpret_cast<const std::function<void()>*>(l))(); return 0; }
    if (message == WM_MOUSEACTIVATE) return MA_NOACTIVATE;
    if (message == WM_PAINT && window == scene) {
        PAINTSTRUCT paint{};
        const auto dc = BeginPaint(window, &paint);
        RECT r{};
        GetClientRect(window, &r);
        for (LONG x = 0; x < r.right; x += 8) {
            const RECT stripe{x, 0, x + 8, r.bottom};
            const bool light = x >= r.right / 2, odd = x / 8 % 2;
            const auto brush = CreateSolidBrush(light ? (odd ? RGB(255, 255, 255) : RGB(150, 150, 150)) : (odd ? RGB(105, 105, 105) : RGB(0, 0, 0)));
            FillRect(dc, &stripe, brush);
            DeleteObject(brush);
        }
        EndPaint(window, &paint);
        return 0;
    }
    return DefWindowProcW(window, message, w, l);
}

struct Glass { double difference, ripple; };
// Diferença entre os lados e ondulação das listras, na faixa vazia de baixo.
Glass glass(const Image& image) {
    const auto level = [&](UINT x) {
        const auto* p = &image.data[((image.height - 20) * image.width + x) * 4];
        return .114 * p[0] + .587 * p[1] + .299 * p[2];
    };
    const auto side = [&](UINT from, UINT to, double& low, double& high) {
        double sum = 0;
        low = 255; high = 0;
        for (UINT x = from; x < to; ++x) { sum += level(x); low = std::min(low, level(x)); high = std::max(high, level(x)); }
        return sum / (to - from);
    };
    double a, b, c, d;
    const double left = side(40, 180, a, b), right = side(image.width - 180, image.width - 40, c, d);
    // A ondulação é medida em trechos curtos, para não contar a passagem gradual entre os lados.
    double ripple = 0;
    for (UINT x = 40; x + 16 < 180; x += 16) { side(x, x + 16, a, b); ripple = std::max(ripple, b - a); }
    return {right - left, ripple};
}

// Mediana da tecla até a entrega, ou infinito se a janela perder a frente.
double latency(const char* where) {
    std::vector<double> times, own;
    int frames = editor->frames;
    ui([] { editor->draw_time = editor->present_time = {}; });
    for (int i = 0; i < 200; ++i) {
        const int before = editor->changes;
        const auto start = Clock::now();
        if (!front(editor->window())) return HUGE_VAL;
        const WORD code = i % 6 == 5 ? VK_SPACE : static_cast<WORD>('A' + i % 26);
        key(code, true);
        key(code, false);
        if (!until([&] { return editor->painted > before; }, 1000)) return HUGE_VAL;
        times.push_back(ms(editor->shown.load() - start));
        own.push_back(ms(editor->shown.load() - editor->received.load()));
        Sleep(8);
    }
    const auto [median, high, worst] = summary(times);
    std::printf("tecla até a entrega do quadro, %s: mediana %.1f, p95 %.1f, máximo %.1f ms\n", where, median, high, worst);
    const auto inside = summary(own);
    std::printf("  da chegada na janela até a entrega: mediana %.1f, p95 %.1f, máximo %.1f ms\n", inside.median, inside.p95, inside.worst);
    frames = editor->frames - frames;
    ui([&] { std::printf("  %.1f quadros por tecla, desenho médio %.1f ms, entrega média %.1f ms\n", frames / 200.0,
                         ms(editor->draw_time) / frames, ms(editor->present_time) / frames); });
    return median;
}

bool screen_part() {
    const auto window = editor->window();
    const auto outside = GetAncestor(field, GA_ROOT);
    const auto center = [](HWND target) { const auto r = frame(target); return POINT{(r.left + r.right) / 2, (r.top + r.bottom) / 2}; };
    // A janela aparece enquanto outro programa recebe a digitação.
    CHECK(click(center(field)) && front(outside));
    CHECK(letters(outside, "antes "));
    ui([] { ShowWindow(editor->window(), SW_SHOWNOACTIVATE); });
    CHECK(letters(outside, "depois "));
    CHECK(front(outside) && IsWindowVisible(window) && editor->activations == 0);
    CHECK(until([] { return typed() == L"antes depois "; }, 2000));
    std::printf("aparecer: foco mantido, campo externo intacto\n");

    auto before = frame(window);
    CHECK(drag({before.left + 300, before.top + 26}, {before.left + 380, before.top + 66}));
    auto after = frame(window);
    std::printf("arrastar: %ld,%ld de 80,40; foco %s; ativações %d\n", after.left - before.left, after.top - before.top,
                front(outside) ? "mantido" : "tomado", editor->activations.load());
    CHECK(after.left - before.left == 80 && after.top - before.top == 40);
    CHECK(front(outside) && editor->activations == 0 && editor->focuses == 0);
    before = after;
    CHECK(drag({before.right - 3, before.bottom - 3}, {before.right + 77, before.bottom + 57}));
    after = frame(window);
    std::printf("redimensionar: %ld,%ld de 80,60; foco %s; ativações %d\n", after.right - before.right, after.bottom - before.bottom,
                front(outside) ? "mantido" : "tomado", editor->activations.load());
    CHECK(after.right - before.right == 80 && after.bottom - before.bottom == 60);
    CHECK(front(outside) && editor->activations == 0);
    CHECK(letters(outside, "fim") && until([] { return typed() == L"antes depois fim"; }, 2000));

    // Só o clique no texto ativa.
    const auto spot = [&](LONG position) {
        auto p = ask<POINT>([&] { return editor->place(position); });
        ClientToScreen(window, &p);
        return POINT{p.x + 1, p.y + 14};
    };
    CHECK(click(spot(5)) && front(window) && editor->activations == 1);
    CHECK(chosen().cpMin == 5);
    std::printf("clique no texto: janela ativada, cursor em %ld\n", chosen().cpMin);

    // Teclado real, com o mapa ABNT2.
    ui([] { ActivateKeyboardLayout(LoadKeyboardLayoutW(L"00010416", KLF_ACTIVATE | KLF_NOTELLSHELL), 0); editor->text(L""); });
    CHECK(press(window, {VK_OEM_7}) && press(window, {'A'}) && press(window, {VK_OEM_4}) && press(window, {'E'}));
    CHECK(press(window, {VK_SHIFT, VK_OEM_7}) && press(window, {'O'}) && press(window, {VK_SHIFT, VK_OEM_4}) && press(window, {'A'}));
    CHECK(press(window, {VK_OEM_1}));
    std::printf("teclas mortas reais: %s\n", settled(L"ãéôàç") ? "iguais ao esperado" : "diferentes");
    CHECK(content() == L"ãéôàç");

    // Painel de emoji do Windows.
    CHECK(press(window, {VK_LWIN, VK_OEM_PERIOD}));
    Sleep(1500);
    key(VK_RETURN, true);
    key(VK_RETURN, false);
    Sleep(700);
    key(VK_ESCAPE, true);
    key(VK_ESCAPE, false);
    Sleep(400);
    const auto with_emoji = content();
    bool surrogate = false;
    for (const auto c : with_emoji) surrogate |= IS_HIGH_SURROGATE(c);
    std::printf("painel de emoji: %zu unidades novas, emoji %s, foco %s\n", with_emoji.size() - 5, surrogate ? "sim" : "não",
                front(window) ? "no editor" : "fora");

    // Seleção pelo mouse, copiar e colar.
    ui([] { editor->text(short_text); });
    if (!front(window)) CHECK(click(spot(5)));
    CHECK(drag(spot(2), spot(18)));
    const auto range = chosen();
    std::printf("arrasto sobre o texto: %ld a %ld\n", range.cpMin, range.cpMax);
    CHECK(range.cpMin == 2 && range.cpMax == 18);
    CHECK(press(window, {VK_CONTROL, 'C'}));
    Sleep(200);
    bool same = false, marked = false;
    ui([&] {
        if (!OpenClipboard(editor->window())) return;
        const auto data = GetClipboardData(CF_UNICODETEXT);
        const auto* text = data ? static_cast<const wchar_t*>(GlobalLock(data)) : nullptr;
        same = text && std::wstring(text) == std::wstring(short_text).substr(2, 16);
        if (text) GlobalUnlock(data);
        marked = IsClipboardFormatAvailable(RegisterClipboardFormatW(L"ExcludeClipboardContentFromMonitorProcessing")) &&
            IsClipboardFormatAvailable(RegisterClipboardFormatW(L"CanIncludeInClipboardHistory")) &&
            IsClipboardFormatAvailable(RegisterClipboardFormatW(L"CanUploadToCloudClipboard"));
        CloseClipboard();
    });
    CHECK(same && marked);
    CHECK(press(window, {VK_CONTROL, VK_END}) && press(window, {VK_CONTROL, 'V'}));
    CHECK(settled(short_text + std::wstring(short_text).substr(2, 16)));
    CHECK(press(window, {VK_CONTROL, 'Z'}) && settled(short_text));
    // Texto com formatação de outro programa entra sem ela.
    ui([] {
        if (!OpenClipboard(editor->window())) return;
        EmptyClipboard();
        const DWORD no = 0;
        put_clipboard(RegisterClipboardFormatW(L"ExcludeClipboardContentFromMonitorProcessing"), &no, sizeof(no));
        constexpr char rich[] = "{\\rtf1\\ansi{\\fonttbl{\\f0 Courier New;}}\\f0\\fs96\\b grande}";
        put_clipboard(RegisterClipboardFormatW(L"Rich Text Format"), rich, sizeof(rich));
        put_clipboard(CF_UNICODETEXT, L"grande", 14);
        CloseClipboard();
    });
    CHECK(press(window, {VK_CONTROL, 'V'}) && settled(short_text + std::wstring(L"grande")));
    const bool plain = ask<bool>([] {
        ComPtr<ITextRange> range_;
        ComPtr<ITextFont> font;
        float size = 0;
        long bold = 0;
        const auto end = static_cast<long>(editor->text().size());
        return SUCCEEDED(editor->document()->Range(end - 6, end, &range_)) && SUCCEEDED(range_->GetFont(&font)) &&
            SUCCEEDED(font->GetSize(&size)) && SUCCEEDED(font->GetBold(&bold)) && size == 15 && bold == tomFalse;
    });
    CHECK(plain);
    ui([] { if (OpenClipboard(editor->window())) { EmptyClipboard(); CloseClipboard(); } });
    std::printf("copiar e colar: igual, fora do histórico, sem formatação, área de transferência esvaziada\n");

    // Dez mil palavras com teclado real e desenho pela placa. Os picos aparecem
    // também no texto curto e não dependem do tamanho. Por isso o critério é a diferença entre os dois.
    ui([] { editor->text(short_text); });
    CHECK(front(window));
    const double base = latency("texto curto");
    ui([] {
        const auto value = long_text(10000);
        editor->text(value);
        for (LONG at = 100; at + 20 < static_cast<LONG>(value.size()); at += static_cast<LONG>(value.size() / 300))
            editor->mark(at, at + 12, at % 2 ? Mark::rewrite : Mark::attention);
    });
    const auto length = static_cast<LONG>(content().size());
    for (const auto& [name, at] : {std::pair{"início", LONG{0}}, {"meio", length / 2}, {"fim", length}}) {
        ui([&] { editor->select(at, at); });
        Sleep(200);
        CHECK(latency(name) - base < 4);
    }
    CHECK(content().size() == static_cast<std::size_t>(length) + 600);

    // O laço de arrasto do Windows, só para comparação.
    CHECK(click(center(field)) && front(outside));
    ui([] { editor->options().native_drag = true; });
    const int activations = editor->activations;
    before = frame(window);
    CHECK(drag({before.left + 300, before.top + 26}, {before.left + 220, before.top + 26}));
    std::printf("arrastar pelo laço do Windows: janela da frente %s; ativações internas %d\n", front(outside) ? "mantida" : "trocada",
                editor->activations - activations);
    return true;
}

bool glass_part() {
    const auto window = editor->window();
    const auto outside = GetAncestor(field, GA_ROOT);
    const auto r = frame(scene);
    ui([&] {
        decorate();
        SetWindowPos(editor->window(), HWND_TOPMOST, (r.left + r.right) / 2 - 330, r.top + 60, 660, 340, SWP_NOACTIVATE);
        ShowWindow(editor->window(), SW_SHOWNOACTIVATE);
    });
    const auto p = frame(field);
    CHECK(click({(p.left + p.right) / 2, (p.top + p.bottom) / 2}) && front(outside) && !front(window));
    double shares[2]{};
    for (const bool night : {false, true}) {
        const auto tone = night ? L"escuro" : L"claro";
        auto palette = night ? dark() : light();
        for (const int kind : {0, 1, 2, 3}) {
            // 0: aprovado. 1: só o desfoque, sem a cor por cima. 2: sem manter ativo. 3: sólido.
            const wchar_t* names[]{L"fundo", L"desfoque", L"inativo", L"solido"};
            auto value = palette;
            if (kind == 1 || kind == 2) value.opacity = 0;
            ui([&] {
                editor->options().acrylic = kind != 3;
                editor->options().keep_active = kind != 2;
                editor->palette(value);
                SendMessageW(editor->window(), WM_NCACTIVATE, FALSE, 0);
            });
            Sleep(700);
            const auto image = capture((std::wstring(names[kind]) + L"-" + tone).c_str());
            const auto [difference, ripple] = glass(image);
            std::printf("%ls %ls, janela inativa: diferença entre os lados %.1f, listras %.1f\n", names[kind], tone, difference, ripple);
            if (kind == 0) shares[night] = difference;
            if (kind == 1) CHECK(difference > 20 && ripple < 40);
            if (kind == 3) CHECK(std::abs(difference) < 1 && ripple < 1);
        }
    }
    ui([] { editor->options().acrylic = editor->options().keep_active = true; editor->palette(light()); });
    CHECK(shares[0] > 1 && shares[1] > 1);
    return true;
}

std::wstring clipboard() {
    std::wstring value;
    ui([&] {
        if (!OpenClipboard(editor->window())) return;
        const auto data = GetClipboardData(CF_UNICODETEXT);
        if (const auto* text = data ? static_cast<const wchar_t*>(GlobalLock(data)) : nullptr) { value = text; GlobalUnlock(data); }
        EmptyClipboard();
        CloseClipboard();
    });
    return value;
}
DWORD running(const wchar_t* name) {
    const auto list = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    PROCESSENTRY32W entry{sizeof(entry)};
    DWORD found = 0;
    for (auto more = Process32FirstW(list, &entry); more && !found; more = Process32NextW(list, &entry))
        if (!_wcsicmp(entry.szExeFile, name)) found = entry.th32ProcessID;
    CloseHandle(list);
    return found;
}

// O que um leitor de tela encontra em outro processo. Impresso para diagnóstico.
void describe() {
    CoInitializeEx(nullptr, COINIT_MULTITHREADED);
    {
        ComPtr<IUIAutomation> automation;
        ComPtr<IUIAutomationElement> focused;
        CoCreateInstance(CLSID_CUIAutomation8, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&automation));
        if (automation && SUCCEEDED(automation->GetFocusedElement(&focused)) && focused) {
            BSTR name = nullptr, kind = nullptr;
            CONTROLTYPEID type = 0;
            BOOL focus = FALSE, focusable = FALSE, content_ = FALSE, control = FALSE, enabled = FALSE, off = FALSE;
            focused->get_CurrentName(&name);
            focused->get_CurrentClassName(&kind);
            focused->get_CurrentControlType(&type);
            focused->get_CurrentHasKeyboardFocus(&focus);
            focused->get_CurrentIsKeyboardFocusable(&focusable);
            focused->get_CurrentIsContentElement(&content_);
            focused->get_CurrentIsControlElement(&control);
            focused->get_CurrentIsEnabled(&enabled);
            focused->get_CurrentIsOffscreen(&off);
            ComPtr<IUIAutomationTextPattern> text;
            ComPtr<IUIAutomationTextPattern2> newer;
            ComPtr<IUIAutomationValuePattern> value;
            focused->GetCurrentPatternAs(UIA_TextPatternId, IID_PPV_ARGS(&text));
            focused->GetCurrentPatternAs(UIA_TextPattern2Id, IID_PPV_ARGS(&newer));
            focused->GetCurrentPatternAs(UIA_ValuePatternId, IID_PPV_ARGS(&value));
            std::printf("elemento com foco: \"%ls\", classe %ls, tipo %d, foco %d, focável %d, conteúdo %d, controle %d, ativo %d, fora da tela %d, texto %d, texto2 %d, valor %d\n",
                name ? name : L"", kind ? kind : L"", type, focus, focusable, content_, control, enabled, off, !!text, !!newer, !!value);
            SysFreeString(name);
            SysFreeString(kind);
        } else std::printf("nenhum elemento com foco\n");
    }
    CoUninitialize();
}

// O Narrador copia a última frase falada com Narrador+Ctrl+X. É a medida do que ele leu de verdade.
// Setas enviadas por programa não provocam leitura nem em um campo comum. Por isso o roteiro pede cada leitura.
bool narrator_part() {
    const auto window = editor->window();
    CHECK(!running(L"Narrator.exe"));
    ui([] { editor->text(short_text); ShowWindow(editor->window(), SW_SHOWNOACTIVATE); });
    const auto enter = [&] {
        auto p = ask<POINT>([] { return editor->place(0); });
        ClientToScreen(window, &p);
        return click({p.x + 1, p.y + 14}) && front(window);
    };
    CHECK(enter());
    describe();
    ShellExecuteW(nullptr, L"open", L"narrator.exe", nullptr, nullptr, SW_SHOWMINNOACTIVE);
    CHECK(until([] { return running(L"Narrator.exe") != 0; }, 10000));
    // A tela de novidades do Narrador pode tomar a frente ao abrir.
    Sleep(9000);
    const auto said = [&](const char* step) {
        std::wstring value;
        if (press(window, {VK_INSERT, VK_CONTROL, 'X'})) { Sleep(900); value = clipboard(); }
        std::printf("Narrador, %s: \"%ls\"\n", step, value.c_str());
        // O próprio aviso de cópia é falado. Esperar que termine antes do próximo passo.
        Sleep(5000);
        return value;
    };
    std::wstring focus, line, word, selected;
    if (enter()) { Sleep(4000); focus = said("ao clicar no texto"); }
    if (press(window, {VK_CONTROL, VK_RIGHT}) && press(window, {VK_INSERT, 'I'})) { Sleep(6000); line = said("ler a linha"); }
    if (press(window, {VK_INSERT, 'K'})) { Sleep(2500); word = said("ler a palavra"); }
    if (press(window, {VK_SHIFT, VK_CONTROL, VK_RIGHT}) && press(window, {VK_INSERT, VK_SHIFT, VK_DOWN})) { Sleep(3000); selected = said("ler a seleção"); }
    if (const auto id = running(L"Narrator.exe")) if (const auto process = OpenProcess(PROCESS_TERMINATE | SYNCHRONIZE, FALSE, id)) {
        TerminateProcess(process, 0);
        WaitForSingleObject(process, 5000);
        CloseHandle(process);
    }
    CHECK(focus.find(L"Enuncy") != focus.npos);
    // A linha é falada frase por frase, e a cópia traz a última. A palavra é só registrada, porque a posição lida
    // atrasa com teclas enviadas por programa, também em um campo comum.
    CHECK(line.find(L"Conferir a página") != line.npos);
    CHECK(selected.find(L"reunião") != selected.npos);
    return true;
}

bool contrast_part() {
    HIGHCONTRASTW old{sizeof(old), 0, nullptr};
    CHECK(SystemParametersInfoW(SPI_GETHIGHCONTRAST, sizeof(old), &old, 0));
    CHECK(!(old.dwFlags & HCF_HIGHCONTRASTON));
    std::wstring scheme = old.lpszDefaultScheme ? old.lpszDefaultScheme : L"";
    ui([] {
        decorate();
        editor->select(10, 18);
        ShowWindow(editor->window(), SW_SHOWNOACTIVATE);
    });
    HIGHCONTRASTW next{sizeof(next), old.dwFlags | HCF_HIGHCONTRASTON, scheme.data()};
    SystemParametersInfoW(SPI_SETHIGHCONTRAST, sizeof(next), &next, SPIF_SENDCHANGE);
    const bool noticed = until([] { return editor->contrasts > 0; }, 10000);
    Sleep(2500);
    const auto image = capture(L"contraste-real");
    const auto applied = ask<Palette>([] { return editor->options().palette; });
    const auto real = GetSysColor(COLOR_WINDOW);
    next.dwFlags = old.dwFlags;
    SystemParametersInfoW(SPI_SETHIGHCONTRAST, sizeof(next), &next, SPIF_SENDCHANGE);
    const bool back = until([] { return ask<bool>([] { return !editor->options().palette.contrast; }); }, 15000);
    const auto* p = &image.data[((image.height - 20) * image.width + 60) * 4];
    std::printf("alto contraste do Windows: percebido %s, fundo %02x%02x%02x, tema %02x%02x%02x, desfeito %s\n", noticed ? "sim" : "não",
                p[2], p[1], p[0], GetRValue(real), GetGValue(real), GetBValue(real), back ? "sim" : "não");
    CHECK(noticed && applied.contrast && back && RGB(p[2], p[1], p[0]) == real);
    return true;
}

// O Windows não documenta como mudar a escala por código. Estes pedidos são os da tela Configurações.
struct ScaleGet { DISPLAYCONFIG_DEVICE_INFO_HEADER header; INT32 least, current, most; };
struct ScaleSet { DISPLAYCONFIG_DEVICE_INFO_HEADER header; INT32 relative; };
bool scale_part() {
    MONITORINFOEXW second{};
    second.cbSize = sizeof(second);
    HMONITOR monitor{};
    EnumDisplayMonitors(nullptr, nullptr, [](HMONITOR item, HDC, LPRECT, LPARAM out) -> BOOL {
        MONITORINFO info{sizeof(info)};
        GetMonitorInfoW(item, &info);
        if (!(info.dwFlags & MONITORINFOF_PRIMARY)) *reinterpret_cast<HMONITOR*>(out) = item;
        return TRUE;
    }, reinterpret_cast<LPARAM>(&monitor));
    CHECK(monitor && GetMonitorInfoW(monitor, &second));
    UINT32 paths = 0, modes = 0;
    CHECK(!GetDisplayConfigBufferSizes(QDC_ONLY_ACTIVE_PATHS, &paths, &modes));
    std::vector<DISPLAYCONFIG_PATH_INFO> path(paths);
    std::vector<DISPLAYCONFIG_MODE_INFO> mode(modes);
    CHECK(!QueryDisplayConfig(QDC_ONLY_ACTIVE_PATHS, &paths, path.data(), &modes, mode.data(), nullptr));
    ScaleGet now{};
    bool found = false;
    for (UINT32 i = 0; i < paths && !found; ++i) {
        DISPLAYCONFIG_SOURCE_DEVICE_NAME name{};
        name.header = {DISPLAYCONFIG_DEVICE_INFO_GET_SOURCE_NAME, sizeof(name), path[i].sourceInfo.adapterId, path[i].sourceInfo.id};
        if (DisplayConfigGetDeviceInfo(&name.header) || wcscmp(name.viewGdiDeviceName, second.szDevice)) continue;
        now.header = {static_cast<DISPLAYCONFIG_DEVICE_INFO_TYPE>(-3), sizeof(now), path[i].sourceInfo.adapterId, path[i].sourceInfo.id};
        found = !DisplayConfigGetDeviceInfo(&now.header);
    }
    CHECK(found);
    constexpr int steps[]{100, 125, 150, 175, 200, 225, 250, 300, 350, 400, 450, 500};
    const int recommended = -now.least;
    const auto change = [&](INT32 relative) {
        ScaleSet request{now.header, relative};
        request.header.type = static_cast<DISPLAYCONFIG_DEVICE_INFO_TYPE>(-4);
        request.header.size = sizeof(request);
        const auto code = DisplayConfigSetDeviceInfo(&request.header);
        if (code) std::printf("o Windows recusou a escala: erro %ld\n", code);
        return code == ERROR_SUCCESS;
    };
    std::printf("segundo monitor: de %d%% a %d%%, agora em %d%%\n", steps[0], steps[recommended + now.most], steps[recommended + now.current]);
    ui([&] {
        decorate();
        SetWindowPos(editor->window(), HWND_TOPMOST, second.rcMonitor.left + 100, second.rcMonitor.top + 100, 660, 340, SWP_NOACTIVATE);
        ShowWindow(editor->window(), SW_SHOWNOACTIVATE);
    });
    Sleep(500);
    const auto lines = ask<LRESULT>([] { return editor->send(EM_GETLINECOUNT); });
    bool passed = true;
    const int largest = std::min(200, steps[recommended + now.most]);
    if (largest < 200) std::printf("200%% não é oferecido neste monitor, usando %d%%\n", largest);
    for (const int wanted : {150, largest}) {
        const auto index = static_cast<int>(std::find(std::begin(steps), std::end(steps), wanted) - std::begin(steps));
        const bool offered = index - recommended <= now.most;
        const bool changed = offered && change(index - recommended) &&
            until([&] { return ask<UINT>([] { return editor->dpi(); }) == static_cast<UINT>(wanted * 96 / 100); }, 8000);
        Sleep(1200);
        const auto r = frame(editor->window());
        const auto count = ask<LRESULT>([] { return editor->send(EM_GETLINECOUNT); });
        capture((L"escala-real-" + std::to_wstring(wanted)).c_str());
        std::printf("escala real %d%%: %s, janela %ld x %ld, %lld linhas de %lld, avisos do Windows %d\n", wanted, changed ? "aplicada" : offered ? "falhou" : "indisponível",
                    r.right - r.left, r.bottom - r.top, count, lines, editor->scales.load());
        passed &= changed && count == lines && std::abs(r.right - r.left - 660 * wanted / 100) <= 2;
    }
    const bool restored = change(now.current) && until([&] { return ask<UINT>([] { return editor->dpi(); }) ==
        static_cast<UINT>(steps[recommended + now.current] * 96 / 100); }, 8000);
    std::printf("escala original: %s\n", restored ? "restaurada" : "NÃO restaurada");
    CHECK(passed && restored);
    return true;
}

// Um programa separado com um campo comum, para representar o aplicativo em uso.
int outside() {
    WNDCLASSW wc{};
    wc.lpfnWndProc = [](HWND window, UINT message, WPARAM w, LPARAM l) -> LRESULT {
        if (message == WM_SETFOCUS) { SetFocus(GetWindow(window, GW_CHILD)); return 0; }
        if (message == WM_DESTROY) { PostQuitMessage(0); return 0; }
        return DefWindowProcW(window, message, w, l);
    };
    wc.hInstance = GetModuleHandleW(nullptr);
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    wc.hbrBackground = reinterpret_cast<HBRUSH>(COLOR_WINDOW + 1);
    wc.lpszClassName = L"Enuncy.CampoD2";
    RegisterClassW(&wc);
    const auto window = CreateWindowExW(WS_EX_TOPMOST, wc.lpszClassName, L"Campo de teste da D2", WS_OVERLAPPEDWINDOW,
                                        300, 760, 700, 160, nullptr, nullptr, wc.hInstance, nullptr);
    CreateWindowExW(0, L"EDIT", L"", WS_CHILD | WS_VISIBLE | WS_BORDER, 20, 30, 640, 34, window, nullptr, wc.hInstance, nullptr);
    ShowWindow(window, SW_SHOWNOACTIVATE);
    MSG message{};
    while (GetMessageW(&message, nullptr, 0, 0) > 0) { TranslateMessage(&message); DispatchMessageW(&message); }
    return 0;
}
} // namespace

int live(const std::wstring& scenario, const std::wstring& folder) {
    if (scenario == L"field") return outside();
    setvbuf(stdout, nullptr, _IONBF, 0);
    SetConsoleOutputCP(CP_UTF8);
    images = folder;
    CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    WNDCLASSW wc{};
    wc.lpfnWndProc = scenery;
    wc.hInstance = GetModuleHandleW(nullptr);
    wc.lpszClassName = L"Enuncy.CenaD2";
    RegisterClassW(&wc);
    hub = CreateWindowExW(0, wc.lpszClassName, L"", 0, 0, 0, 0, 0, HWND_MESSAGE, nullptr, wc.hInstance, nullptr);
    scene = CreateWindowExW(WS_EX_TOPMOST | WS_EX_NOACTIVATE | WS_EX_TOOLWINDOW, wc.lpszClassName, L"Cena da D2", WS_POPUP,
                            200, 120, 1100, 600, nullptr, nullptr, wc.hInstance, nullptr);
    ShowWindow(scene, SW_SHOWNOACTIVATE);
    wchar_t self[MAX_PATH]{};
    GetModuleFileNameW(nullptr, self, MAX_PATH);
    std::wstring command = L"\"" + std::wstring(self) + L"\" field";
    STARTUPINFOW startup{sizeof(startup)};
    PROCESS_INFORMATION process{};
    if (!hub || !scene || !CreateProcessW(nullptr, command.data(), nullptr, nullptr, FALSE, 0, nullptr, nullptr, &startup, &process)) return 1;
    if (!until([] { const auto window = FindWindowW(L"Enuncy.CampoD2", nullptr); field = window ? GetWindow(window, GW_CHILD) : nullptr; return field != nullptr; }, 5000)) return 1;
    bool passed = false;
    POINT cursor{};
    GetCursorPos(&cursor);
    {
        Editor window{{}};
        editor = &window;
        if (window.create(420, 180, 660, 340, true)) {
            window.text(short_text);
            std::thread driver([&] {
                if (scenario == L"live-janela") passed = screen_part();
                if (scenario == L"live-fundo") passed = glass_part();
                if (scenario == L"live-narrador") passed = narrator_part();
                if (scenario == L"live-contraste") passed = contrast_part();
                if (scenario == L"live-escala") passed = scale_part();
                PostMessageW(hub, WM_NULL, 0, 0);
                ui([] { PostQuitMessage(0); });
            });
            MSG message{};
            while (GetMessageW(&message, nullptr, 0, 0) > 0) { TranslateMessage(&message); DispatchMessageW(&message); }
            driver.join();
        }
    }
    SetCursorPos(cursor.x, cursor.y);
    PostMessageW(GetAncestor(field, GA_ROOT), WM_CLOSE, 0, 0);
    if (WaitForSingleObject(process.hProcess, 3000) == WAIT_TIMEOUT) TerminateProcess(process.hProcess, 1);
    CloseHandle(process.hThread);
    CloseHandle(process.hProcess);
    DestroyWindow(scene);
    std::printf("%s\n", passed ? "aprovado" : "reprovado");
    CoUninitialize();
    return passed ? 0 : 1;
}
} // namespace proof
