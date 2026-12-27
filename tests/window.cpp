// Prova técnica de D2 em uma área de trabalho própria, sem tomar a tela em uso. O roteiro na tela fica em window_live.cpp.
// Um segundo argumento opcional indica a pasta das imagens, todas com texto fictício.
#include "window.hpp"
#include "patient.hpp"

#include <algorithm>
#include <clocale>
#include <cmath>
#include <cstdio>
#include <thread>

using namespace proof;
#define CHECK(expr) do { if (!(expr)) { \
    std::printf("falha na linha %d: %s\n", __LINE__, #expr); return false; } } while (false)

namespace {
std::wstring folder;

void picture(Editor& editor, const wchar_t* name) {
    if (!folder.empty()) editor.save(folder + L"\\" + name + L".png");
}

// Teclas pelo mapa ABNT, com a composição de acentos do próprio Windows.
void press(Editor& editor, WORD key, bool shift = false, bool control = false) {
    BYTE state[256]{};
    state[VK_SHIFT] = shift ? 0x80 : 0;
    state[VK_CONTROL] = control ? 0x80 : 0;
    SetKeyboardState(state);
    const auto scan = MapVirtualKeyW(key, MAPVK_VK_TO_VSC);
    PostMessageW(editor.window(), WM_KEYDOWN, key, 1 | scan << 16);
    pump();
    PostMessageW(editor.window(), WM_KEYUP, key, 1 | scan << 16 | 0xC0000000);
    pump();
    ZeroMemory(state, sizeof(state));
    SetKeyboardState(state);
}
void letters(Editor& editor, const std::wstring& value) {
    for (const auto c : value) PostMessageW(editor.window(), WM_CHAR, c, 1);
    pump();
}

struct Pixels : Image {
    explicit Pixels(Editor& editor) { editor.picture(*this); }
    bool near_color(UINT x, UINT y, COLORREF c, int slack) const {
        const auto* p = &data[(y * width + x) * 4];
        return std::abs(p[2] - GetRValue(c)) <= slack && std::abs(p[1] - GetGValue(c)) <= slack && std::abs(p[0] - GetBValue(c)) <= slack;
    }
    // Linhas e colunas com a cor, dentro do texto.
    struct Found { int count = 0, rows = 0, columns = 0; };
    Found find(COLORREF c, int slack, RECT r) const {
        Found found;
        std::vector<bool> columns(width);
        for (UINT y = r.top; y < static_cast<UINT>(r.bottom) && y < height; ++y) {
            bool row = false;
            for (UINT x = r.left; x < static_cast<UINT>(r.right) && x < width; ++x)
                if (near_color(x, y, c, slack)) { ++found.count; row = true; columns[x] = true; }
            found.rows += row;
        }
        found.columns = static_cast<int>(std::count(columns.begin(), columns.end(), true));
        return found;
    }
    // Pixels com cor viva, para o emoji.
    int vivid(RECT r) const {
        int count = 0;
        for (UINT y = r.top; y < static_cast<UINT>(r.bottom) && y < height; ++y)
            for (UINT x = r.left; x < static_cast<UINT>(r.right) && x < width; ++x) {
                const auto* p = &data[(y * width + x) * 4];
                count += std::max({p[0], p[1], p[2]}) - std::min({p[0], p[1], p[2]}) > 30;
            }
        return count;
    }
};

bool open(Editor& editor, const std::wstring& value) {
    CHECK(editor.create(60, 60, 660, 340, false));
    editor.text(value);
    ShowWindow(editor.window(), SW_SHOWNOACTIVATE);
    pump();
    return true;
}
void focus(Editor& editor) {
    SetFocus(editor.window());
    pump();
}

bool show() {
    Editor editor{{}};
    CHECK(open(editor, short_text));
    CHECK(IsWindowVisible(editor.window()));
    CHECK(editor.activations == 0 && editor.focuses == 0);
    const auto style = GetWindowLongPtrW(editor.window(), GWL_EXSTYLE);
    CHECK((style & (WS_EX_NOACTIVATE | WS_EX_TOPMOST | WS_EX_TOOLWINDOW)) == (WS_EX_NOACTIVATE | WS_EX_TOPMOST | WS_EX_TOOLWINDOW));
    // Arrastar pelo topo, redimensionar pelas bordas e editar no texto.
    RECT frame{};
    GetWindowRect(editor.window(), &frame);
    const auto hit = [&](int x, int y) { return SendMessageW(editor.window(), WM_NCHITTEST, 0, MAKELPARAM(frame.left + x, frame.top + y)); };
    CHECK(hit(300, 25) == HTCAPTION && hit(2, 150) == HTLEFT && hit(657, 337) == HTBOTTOMRIGHT && hit(300, 150) == HTCLIENT);
    for (const auto code : {HTCAPTION, HTLEFT, HTCLIENT})
        CHECK(SendMessageW(editor.window(), WM_MOUSEACTIVATE, 0, MAKELPARAM(code, WM_LBUTTONDOWN)) == MA_NOACTIVATE);
    SetWindowPos(editor.window(), nullptr, 80, 90, 500, 300, SWP_NOZORDER | SWP_NOACTIVATE);
    pump();
    CHECK(editor.activations == 0 && editor.focuses == 0);
    CHECK(editor.text() == short_text);
    picture(editor, L"claro");
    return true;
}

bool typing() {
    const auto map = LoadKeyboardLayoutW(L"00010416", KLF_ACTIVATE | KLF_NOTELLSHELL);
    CHECK(map);
    ActivateKeyboardLayout(map, 0);
    Editor editor{{}};
    CHECK(open(editor, L""));
    focus(editor);
    CHECK(editor.focuses >= 1);
    struct Key { WORD dead; bool shift; WORD letter; wchar_t expected; };
    // Agudo, grave, til e circunflexo do teclado ABNT2.
    const Key keys[]{{VK_OEM_4, false, 'A', L'á'}, {VK_OEM_4, true, 'A', L'à'}, {VK_OEM_7, false, 'A', L'ã'}, {VK_OEM_7, true, 'E', L'ê'},
                     {VK_OEM_4, false, 'I', L'í'}, {VK_OEM_7, false, 'O', L'õ'}, {VK_OEM_7, true, 'O', L'ô'}, {VK_OEM_4, false, 'U', L'ú'}};
    std::wstring expected;
    for (const auto& key : keys) {
        press(editor, key.dead, key.shift);
        CHECK(editor.text() == expected);
        press(editor, key.letter);
        expected += key.expected;
        CHECK(editor.text() == expected);
    }
    press(editor, VK_OEM_1);
    expected += L'ç';
    CHECK(editor.text() == expected);
    // Acento seguido de espaço vira o próprio sinal.
    press(editor, VK_OEM_7);
    press(editor, VK_SPACE);
    expected += L'~';
    CHECK(editor.text() == expected);
    std::printf("acentos: %zu combinações iguais ao esperado\n", expected.size());

    // Emoji simples, com tom de pele e família ligada por caracteres invisíveis.
    const std::wstring emoji[]{L"\U0001F600", L"\U0001F44D\U0001F3FD", L"\U0001F468\u200D\U0001F469\u200D\U0001F467"};
    for (const auto& value : emoji) {
        editor.text(L"ab");
        editor.select(1, 1);
        letters(editor, value);
        CHECK(editor.text() == L"a" + value + L"b");
        editor.select(1, 1);
        int steps = 0;
        while (editor.selection().cpMin < static_cast<LONG>(1 + value.size()) && steps < 9) { press(editor, VK_RIGHT); ++steps; }
        // Longe do cursor vermelho, que também é colorido.
        editor.select(0, 0);
        const Pixels image(editor);
        const auto area = editor.area();
        const int vivid = image.vivid({area.left + 6, area.top, area.left + 80, area.top + 32});
        editor.select(static_cast<LONG>(1 + value.size()), static_cast<LONG>(1 + value.size()));
        press(editor, VK_BACK);
        const auto left = editor.text();
        std::printf("emoji de %zu unidades: %d passos do cursor, %d pixels coloridos, sobra após apagar %zu\n",
                    value.size(), steps, vivid, left.size() - 2);
        // Nunca parar entre as metades de um par substituto.
        for (std::size_t i = 0; i < left.size(); ++i) {
            if (IS_HIGH_SURROGATE(left[i])) { CHECK(i + 1 < left.size() && IS_LOW_SURROGATE(left[i + 1])); ++i; }
            else CHECK(!IS_LOW_SURROGATE(left[i]));
        }
        CHECK(vivid > 40);
    }
    editor.text(L"Emoji \U0001F600 \U0001F44D\U0001F3FD \U0001F468\u200D\U0001F469\u200D\U0001F467 e acentos: coração, avó, pão.");
    picture(editor, L"emoji");
    return true;
}

bool undo() {
    Editor editor{{}};
    CHECK(open(editor, short_text));
    focus(editor);
    const std::wstring original = short_text;
    // Seleção por teclado e pelo mouse.
    editor.select(0, 0);
    for (int i = 0; i < 6; ++i) press(editor, VK_RIGHT, true);
    CHECK(editor.selection().cpMin == 0 && editor.selection().cpMax == 6);
    press(editor, VK_END, true, true);
    CHECK(editor.selection().cpMax >= static_cast<LONG>(original.size()));
    const auto a = editor.place(2), b = editor.place(12);
    const auto at = [](POINT p) { return MAKELPARAM(p.x + 1, p.y + 12); };
    for (const auto& [point, expected] : {std::pair{a, 2L}, {b, 12L}}) {
        SendMessageW(editor.window(), WM_LBUTTONDOWN, MK_LBUTTON, at(point));
        SendMessageW(editor.window(), WM_LBUTTONUP, 0, at(point));
        pump();
        CHECK(editor.selection().cpMin == expected && editor.selection().cpMax == expected);
    }
    SendMessageW(editor.window(), WM_LBUTTONDOWN, MK_LBUTTON, at(a));
    SendMessageW(editor.window(), WM_MOUSEMOVE, MK_LBUTTON, at(b));
    SendMessageW(editor.window(), WM_LBUTTONUP, 0, at(b));
    pump();
    std::printf("arrasto no texto: %ld a %ld\n", editor.selection().cpMin, editor.selection().cpMax);
    // Dois cliques selecionam a palavra.
    SendMessageW(editor.window(), WM_LBUTTONDBLCLK, MK_LBUTTON, at(b));
    SendMessageW(editor.window(), WM_LBUTTONUP, 0, at(b));
    pump();
    const auto picked = editor.selection();
    std::printf("palavra pelo mouse: %ld a %ld\n", picked.cpMin, picked.cpMax);
    CHECK(picked.cpMin == 10 && picked.cpMax >= 18);
    picture(editor, L"selecao");

    // Quatro edições separadas, desfeitas e refeitas até o fim.
    std::vector<std::wstring> steps{editor.text()};
    editor.mark(20, 30, Mark::rewrite);
    editor.mark(40, 50, Mark::attention);
    for (const auto* word : {L"um", L"dois", L"três", L"quatro"}) {
        editor.select(-1, -1);
        editor.select(static_cast<LONG>(editor.text().size()), static_cast<LONG>(editor.text().size()));
        editor.send(EM_STOPGROUPTYPING);
        letters(editor, word);
        steps.push_back(editor.text());
        // Destacar e repintar entre as edições não pode entrar no histórico.
        editor.mark(0, 5, Mark::rewrite);
        editor.palette(steps.size() % 2 ? light() : dark());
        CHECK(!Pixels(editor).data.empty());
    }
    int back = 0;
    while (editor.send(EM_CANUNDO) && back < 99) { editor.send(EM_UNDO); ++back; }
    CHECK(editor.text() == original);
    int again = 0;
    while (editor.send(EM_CANREDO) && again < 99) { editor.send(EM_REDO); ++again; }
    CHECK(editor.text() == steps.back());
    std::printf("histórico: %d desfazer e %d refazer para 4 edições\n", back, again);
    CHECK(back == 4 && again == 4);
    // Os atalhos do Windows chegam ao mesmo histórico.
    press(editor, 'Z', false, true);
    CHECK(editor.text() == steps[3]);
    press(editor, 'Y', false, true);
    CHECK(editor.text() == steps[4]);

    // Atalhos de formatação do controle ficam sem efeito.
    editor.select(0, 8);
    const auto plain = Pixels(editor).data;
    press(editor, 'B', false, true);
    press(editor, 'I', false, true);
    press(editor, '2', false, true);
    CHECK(Pixels(editor).data == plain && editor.text() == steps[4]);

    // Texto que chega em outro ponto não move o cursor da pessoa.
    editor.select(10, 10);
    ComPtr<ITextRange> late;
    CHECK(SUCCEEDED(editor.document()->Range(30, 30, &late)));
    const BSTR extra = SysAllocString(L" [chegou depois] ");
    late->SetText(extra);
    SysFreeString(extra);
    CHECK(editor.selection().cpMin == 10 && editor.selection().cpMax == 10);
    CHECK(editor.text().find(L"[chegou depois]") != std::wstring::npos);
    return true;
}

bool marks() {
    for (const bool night : {false, true}) {
        const auto palette = night ? dark() : light();
        Options options;
        options.palette = palette;
        Editor editor{options};
        CHECK(open(editor, short_text));
        const auto all = editor.area();
        const Pixels before(editor);
        CHECK(!before.find(palette.blue, 12, all).count && !before.find(palette.orange, 12, all).count);
        // Palavras com descendentes, em que uma falha do traço apareceria.
        const std::wstring value = short_text;
        const auto blue = static_cast<LONG>(value.find(L"projetada pelo grupo")), orange = static_cast<LONG>(value.find(L"quinze peças"));
        CHECK(blue > 0 && orange > 0);
        editor.mark(blue, blue + 20, Mark::rewrite);
        editor.mark(orange, orange + 12, Mark::attention);
        const Pixels after(editor);
        const auto straight = after.find(palette.blue, 12, all), wavy = after.find(palette.orange, 60, all);
        std::printf("%s, desenho próprio: azul %d linhas x %d colunas, laranja %d linhas x %d colunas\n", night ? "escuro" : "claro",
                    straight.rows, straight.columns, wavy.rows, wavy.columns);
        CHECK(straight.rows == 2 && straight.columns > 150);
        CHECK(wavy.rows >= 3 && wavy.rows <= 7 && wavy.columns > 60);
        CHECK(!editor.send(EM_CANUNDO));
        picture(editor, night ? L"sublinhado-escuro" : L"sublinhado-claro");

        // O destaque acompanha uma edição feita antes dele.
        focus(editor);
        editor.select(0, 0);
        letters(editor, L"Antes. ");
        const Pixels moved(editor);
        CHECK(moved.find(palette.blue, 12, all).rows >= 2 && moved.find(palette.blue, 12, all).columns > 100);

        Editor rich{options};
        CHECK(open(rich, short_text));
        CHECK(rich.native_underline(blue, blue + 20, Mark::rewrite) && rich.native_underline(orange, orange + 12, Mark::attention));
        const Pixels native(rich);
        const auto line = native.find(palette.blue, 12, all), wave = native.find(palette.orange, 60, all);
        std::printf("%s, do Rich Edit: azul %d linhas x %d colunas, laranja %d linhas x %d colunas, entra no histórico: %s\n",
                    night ? "escuro" : "claro", line.rows, line.columns, wave.rows, wave.columns, rich.send(EM_CANUNDO) ? "sim" : "não");
        picture(rich, night ? L"nativo-escuro" : L"nativo-claro");
    }
    return true;
}

bool large() {
    Editor editor{{}};
    CHECK(open(editor, L""));
    focus(editor);
    const auto value = long_text(10000);
    const auto start = Clock::now();
    editor.text(value);
    CHECK(!Pixels(editor).data.empty());
    std::printf("carga de 10.000 palavras, %zu caracteres: %.1f ms\n", value.size(), ms(Clock::now() - start));
    for (LONG at = 100; at + 20 < static_cast<LONG>(value.size()); at += static_cast<LONG>(value.size() / 300))
        editor.mark(at, at + 12, at % 2 ? Mark::rewrite : Mark::attention);
    std::size_t length = editor.text().size();
    for (const auto& [name, at] : {std::pair{"início", LONG{0}}, {"meio", static_cast<LONG>(length / 2)}, {"fim", static_cast<LONG>(length)}}) {
        editor.select(at, at);
        CHECK(!Pixels(editor).data.empty());
        std::vector<double> edit, whole;
        for (int i = 0; i < 200; ++i) {
            const auto before = Clock::now();
            SendMessageW(editor.window(), WM_CHAR, i % 6 == 5 ? L' ' : L'a' + i % 26, 1);
            edit.push_back(ms(Clock::now() - before));
            if (i % 10 == 0) {
                // Desenho por software. A tela real é medida no roteiro com autorização.
                CHECK(!Pixels(editor).data.empty());
                whole.push_back(ms(Clock::now() - before));
            }
        }
        const auto [median, high, worst] = summary(edit);
        const auto drawn = summary(whole);
        std::printf("tecla no %s: mediana %.2f, p95 %.2f, máximo %.2f ms; com desenho por software, p95 %.1f ms\n",
                    name, median, high, worst, drawn.p95);
        CHECK(editor.text().size() == (length += 200));
        // Folga larga para o CI. A meta de 16 ms vale para a medição na tela.
        CHECK(high < 50);
    }
    const auto before = Clock::now();
    editor.send(EM_UNDO);
    std::printf("desfazer no texto longo: %.1f ms\n", ms(Clock::now() - before));
    picture(editor, L"longo");
    return true;
}

bool scales() {
    struct Shot { UINT dpi; LONG lines; double caret; POINT place; };
    std::vector<Shot> shots;
    for (const UINT dpi : {96u, 144u, 192u}) {
        Editor editor{{}};
        CHECK(open(editor, short_text));
        const RECT target{40, 40, 40 + MulDiv(660, dpi, 96), 40 + MulDiv(340, dpi, 96)};
        SendMessageW(editor.window(), WM_DPICHANGED, MAKEWPARAM(dpi, dpi), reinterpret_cast<LPARAM>(&target));
        pump();
        focus(editor);
        editor.select(60, 60);
        editor.mark(20, 40, Mark::rewrite);
        editor.mark(60, 80, Mark::attention);
        CHECK(!Pixels(editor).data.empty());
        const auto caret = editor.caret();
        shots.push_back({dpi, static_cast<LONG>(editor.send(EM_GETLINECOUNT)), static_cast<double>(caret.bottom - caret.top), editor.place(60)});
        const auto& shot = shots.back();
        std::printf("%u%%: %ld linhas, cursor de %.0f px, posição 60 em %ld,%ld\n", dpi * 100 / 96, shot.lines, shot.caret, shot.place.x, shot.place.y);
        const auto name = L"escala-" + std::to_wstring(dpi * 100 / 96);
        picture(editor, name.c_str());
        const double ratio = dpi / 96.0;
        CHECK(shot.lines == shots[0].lines);
        CHECK(std::abs(shot.caret / shots[0].caret - ratio) < .08);
        CHECK(std::abs(shot.place.x - shots[0].place.x * ratio) <= 4 * ratio && std::abs(shot.place.y - shots[0].place.y * ratio) <= 4 * ratio);
    }
    return true;
}

bool contrast() {
    Editor editor{{}};
    CHECK(open(editor, short_text));
    editor.mark(20, 40, Mark::rewrite);
    editor.mark(60, 80, Mark::attention);
    focus(editor);
    editor.select(0, 9);
    // Cores do tema Aquático do Windows 11, aplicadas só a esta janela.
    const Palette aquatic{RGB(0x20, 0x20, 0x20), RGB(255, 255, 255), RGB(255, 255, 255), RGB(0x75, 0xe9, 0xfc), RGB(255, 255, 255),
                          RGB(0x8e, 0xe3, 0xf0), RGB(0x26, 0x3b, 0x50), RGB(255, 255, 255), 1, true};
    editor.palette(aquatic);
    CHECK(!editor.translucent);
    // Mudar a seleção devolve a cor comum ao trecho anterior.
    editor.select(0, 2);
    editor.select(10, 18);
    pump();
    picture(editor, L"contraste");
    const Pixels image(editor);
    const auto all = editor.area();
    CHECK(image.near_color(300, 200, aquatic.back, 0) || image.find(aquatic.back, 0, all).count > 1000);
    CHECK(image.find(aquatic.ink, 10, all).count > 200);
    CHECK(image.find(aquatic.selection, 4, all).count > 200);
    CHECK(image.find(aquatic.selected, 40, all).count > 60);
    CHECK(image.find(aquatic.blue, 12, all).columns > 40);
    CHECK(!image.find(light().ink, 0, all).count);
    CHECK(editor.text() == short_text && !editor.send(EM_CANUNDO));
    // Sem transparência a janela é opaca. Com ela, conserva a proporção aprovada.
    Options options;
    options.acrylic = false;
    Editor solid{options};
    CHECK(open(solid, short_text));
    CHECK(!solid.translucent);
    const Pixels opaque(solid);
    CHECK(opaque.data[(200 * opaque.width + 3) * 4 + 3] == 255);
    std::printf("alto contraste aplicado e fundo sólido opaco\n");
    return true;
}

// Um cliente de acessibilidade em outra thread, como faz um leitor de tela.
struct Heard : IUIAutomationEventHandler {
    LONG selections = 0, changes = 0;
    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID id, void** out) override {
        *out = id == __uuidof(IUnknown) || id == __uuidof(IUIAutomationEventHandler) ? this : nullptr;
        return *out ? S_OK : E_NOINTERFACE;
    }
    ULONG STDMETHODCALLTYPE AddRef() override { return 2; }
    ULONG STDMETHODCALLTYPE Release() override { return 1; }
    HRESULT STDMETHODCALLTYPE HandleAutomationEvent(IUIAutomationElement*, EVENTID event) override {
        InterlockedIncrement(event == UIA_Text_TextSelectionChangedEventId ? &selections : &changes);
        return S_OK;
    }
};

bool access() {
    Editor editor{{}};
    CHECK(open(editor, short_text));
    focus(editor);
    const auto desktop = GetThreadDesktop(GetCurrentThreadId());
    std::wstring read, selected, word, role;
    Heard heard;
    bool text_pattern = false, bounds = false;
    std::atomic<int> stage = 0;
    std::thread client([&] {
        SetThreadDesktop(desktop);
        CoInitializeEx(nullptr, COINIT_MULTITHREADED);
        {
            ComPtr<IUIAutomation> automation;
            ComPtr<IUIAutomationElement> root, field;
            ComPtr<IUIAutomationCondition> condition;
            VARIANT yes{};
            yes.vt = VT_BOOL;
            yes.boolVal = VARIANT_TRUE;
            ComPtr<IUIAutomationTextPattern> pattern;
            if (SUCCEEDED(CoCreateInstance(CLSID_CUIAutomation8, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&automation))) && SUCCEEDED(patient(automation.Get())) &&
                SUCCEEDED(automation->ElementFromHandle(editor.window(), &root)) &&
                SUCCEEDED(automation->CreatePropertyCondition(UIA_IsTextPatternAvailablePropertyId, yes, &condition)) &&
                SUCCEEDED(root->FindFirst(TreeScope_Subtree, condition.Get(), &field)) && field &&
                SUCCEEDED(field->GetCurrentPatternAs(UIA_TextPatternId, IID_PPV_ARGS(&pattern))) && pattern) {
                text_pattern = true;
                BSTR value = nullptr;
                if (SUCCEEDED(field->get_CurrentLocalizedControlType(&value)) && value) role = value;
                SysFreeString(value);
                RECT rect{};
                bounds = SUCCEEDED(field->get_CurrentBoundingRectangle(&rect)) && rect.right > rect.left;
                automation->AddAutomationEventHandler(UIA_Text_TextSelectionChangedEventId, root.Get(), TreeScope_Subtree, nullptr, &heard);
                automation->AddAutomationEventHandler(UIA_Text_TextChangedEventId, root.Get(), TreeScope_Subtree, nullptr, &heard);
                const auto grab = [](IUIAutomationTextRange* range, std::wstring& out) {
                    BSTR raw = nullptr;
                    if (SUCCEEDED(range->GetText(-1, &raw)) && raw) out.assign(raw, SysStringLen(raw));
                    SysFreeString(raw);
                };
                ComPtr<IUIAutomationTextRange> document;
                if (SUCCEEDED(pattern->get_DocumentRange(&document)) && document) grab(document.Get(), read);
                stage = 1;
                while (stage != 2) Sleep(5);
                ComPtr<IUIAutomationTextRangeArray> ranges;
                ComPtr<IUIAutomationTextRange> range;
                if (SUCCEEDED(pattern->GetSelection(&ranges)) && ranges && SUCCEEDED(ranges->GetElement(0, &range)) && range) {
                    grab(range.Get(), selected);
                    range->ExpandToEnclosingUnit(TextUnit_Word);
                    grab(range.Get(), word);
                }
                Sleep(300);
                automation->RemoveAllEventHandlers();
            }
        }
        CoUninitialize();
        stage = 3;
    });
    while (stage != 1 && stage != 3) { pump(); Sleep(1); }
    if (stage == 1) {
        editor.select(2, 12);
        pump();
        editor.select(10, 17);
        letters(editor, L"");
        stage = 2;
    }
    while (stage != 3) { pump(); Sleep(1); }
    client.join();
    std::printf("acessibilidade: padrão de texto %s, tipo %ls, área na tela %s, texto %zu de %zu, seleção \"%ls\", eventos de seleção %ld\n",
                text_pattern ? "sim" : "não", role.c_str(), bounds ? "sim" : "não", read.size(), wcslen(short_text), selected.c_str(), heard.selections);
    CHECK(text_pattern && bounds);
    CHECK(read.starts_with(short_text));
    CHECK(selected == std::wstring(short_text).substr(10, 7));
    CHECK(heard.selections > 0);
    return true;
}
} // namespace

int wmain(int argc, wchar_t** argv) {
    if (argc < 2) return 1;
    const std::wstring scenario = argv[1];
    if (argc > 2) folder = argv[2];
    std::setlocale(LC_ALL, ".UTF8");
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    if (scenario == L"field" || scenario.starts_with(L"live-")) return live(scenario, folder);
    // Janelas e teclas ficam em uma área de trabalho só deste processo.
    const auto name = L"Enuncy.Prova." + std::to_wstring(GetCurrentProcessId());
    const auto desktop = CreateDesktopW(name.c_str(), nullptr, nullptr, 0, GENERIC_ALL, nullptr);
    if (!desktop || !SetThreadDesktop(desktop)) return 1;
    CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    bool passed = false;
    if (scenario == L"show") passed = show();
    if (scenario == L"typing") passed = typing();
    if (scenario == L"undo") passed = undo();
    if (scenario == L"marks") passed = marks();
    if (scenario == L"large") passed = large();
    if (scenario == L"scales") passed = scales();
    if (scenario == L"contrast") passed = contrast();
    if (scenario == L"access") passed = access();
    CoUninitialize();
    return passed ? 0 : 1;
}
