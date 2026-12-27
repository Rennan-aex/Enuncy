// Prova técnica de F2 em uma área de trabalho própria, com termos fictícios. Nada aparece na tela em uso.
// "measure" mede tempos e custo, "pictures <pasta>" grava as imagens, e as partes "live" ficam em panel_live.cpp.
#include "panel_tests.hpp"
#include "desk.hpp"
#include "patient.hpp"

#include <psapi.h>
#include <tlhelp32.h>

using namespace panel;
using proof::pump;
#define CHECK(expr) do { if (!(expr)) { \
    std::printf("falha na linha %d: %s\n", __LINE__, #expr); return false; } } while (false)

namespace enuncy {
std::wstring fixture = L"engine";
void observe(HANDLE) {}
void before_payload() {}
}

namespace {
Palette night() {
    // Um tema de alto contraste comum: fundo preto, texto branco e destaque ciano.
    const auto back = RGB(0, 0, 0), ink = RGB(255, 255, 255), chosen = RGB(0x1a, 0xeb, 0xff), over = RGB(0, 0, 0);
    return {back, ink, ink, ink, back, ink, chosen, ink, chosen, over, back, chosen, over, back, ink, over, 1, true};
}
struct Rig {
    Kit kit;
    Panel panel{kit};
    bool ready = false;
    explicit Rig(Panel::Options options = quiet()) { ready = kit.create() && panel.open(options); pump(); }
    static Panel::Options quiet() { Panel::Options o; o.dpi = 96; o.motion = false; o.theme = Theme::light; return o; }
    // Uma tecla traduzida pelo Windows no mapa em uso.
    void key(WORD code, bool shift = false, bool control = false, bool alt = false) { proof::key(panel.window(), code, shift, control, alt); }
    void letters(std::wstring_view text) {
        for (const auto c : text) PostMessageW(panel.window(), WM_CHAR, c, 1);
        pump();
    }
    void click(int id, float dx = .5f) {
        const auto b = panel.view(id);
        const float s = panel.unit();
        const auto at = MAKELPARAM(std::lround((b.x + b.w * dx) * s), std::lround((b.y + b.h / 2) * s));
        SendMessageW(panel.window(), WM_LBUTTONDOWN, MK_LBUTTON, at);
        SendMessageW(panel.window(), WM_LBUTTONUP, 0, at);
        pump();
    }
};

// ---------- leitor de tela ----------

struct Part { std::wstring name, value, kind, help; int type = 0, place = 0, size = 0; RECT box{}; bool focus = false, hidden = false, reachable = false; };
template<class T> ComPtr<T> pattern(IUIAutomationElement* element, PATTERNID id) {
    ComPtr<T> found;
    if (element) element->GetCurrentPatternAs(id, IID_PPV_ARGS(&found));
    return found;
}
std::wstring owned(BSTR text) { std::wstring value(text ? text : L"", SysStringLen(text)); SysFreeString(text); return value; }
Part describe(IUIAutomationElement* at) {
    Part part;
    BSTR text = nullptr;
    BOOL on = FALSE;
    if (SUCCEEDED(at->get_CurrentName(&text))) part.name = owned(text);
    text = nullptr;
    if (SUCCEEDED(at->get_CurrentLocalizedControlType(&text))) part.kind = owned(text);
    text = nullptr;
    if (SUCCEEDED(at->get_CurrentHelpText(&text))) part.help = owned(text);
    at->get_CurrentControlType(&part.type);
    at->get_CurrentBoundingRectangle(&part.box);
    if (SUCCEEDED(at->get_CurrentHasKeyboardFocus(&on))) part.focus = on != FALSE;
    if (SUCCEEDED(at->get_CurrentIsOffscreen(&on))) part.hidden = on != FALSE;
    if (SUCCEEDED(at->get_CurrentIsKeyboardFocusable(&on))) part.reachable = on != FALSE;
    for (const auto& [id, to] : {std::pair{UIA_PositionInSetPropertyId, &part.place}, {UIA_SizeOfSetPropertyId, &part.size}}) {
        VARIANT value;
        VariantInit(&value);
        if (SUCCEEDED(at->GetCurrentPropertyValue(id, &value)) && value.vt == VT_I4) *to = value.lVal;
        VariantClear(&value);
    }
    if (const auto value = pattern<IUIAutomationValuePattern>(at, UIA_ValuePatternId)) {
        text = nullptr;
        if (SUCCEEDED(value->get_CurrentValue(&text))) part.value = owned(text);
    } else if (const auto range = pattern<IUIAutomationRangeValuePattern>(at, UIA_RangeValuePatternId)) {
        double number = 0;
        range->get_CurrentValue(&number);
        part.value = std::to_wstring(std::lround(number));
    } else if (const auto toggle = pattern<IUIAutomationTogglePattern>(at, UIA_TogglePatternId)) {
        ToggleState state{};
        toggle->get_CurrentToggleState(&state);
        part.value = state == ToggleState_On ? L"ligado" : L"desligado";
    }
    return part;
}
// O cliente de verdade, em outra thread, enquanto a janela atende às mensagens.
struct Client { ComPtr<IUIAutomation> automation; ComPtr<IUIAutomationElement> root; ComPtr<IUIAutomationTreeWalker> walker; };
template<class Work> bool ask(HWND window, Work work) {
    const auto desktop = GetThreadDesktop(GetCurrentThreadId());
    std::atomic<bool> done = false, good = false;
    std::thread thread([&] {
        SetThreadDesktop(desktop);
        CoInitializeEx(nullptr, COINIT_MULTITHREADED);
        {
            Client c;
            good = SUCCEEDED(CoCreateInstance(CLSID_CUIAutomation8, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&c.automation))) && SUCCEEDED(patient(c.automation.Get())) &&
                SUCCEEDED(c.automation->ElementFromHandle(window, &c.root)) && SUCCEEDED(c.automation->get_ControlViewWalker(&c.walker)) && work(c);
        }
        CoUninitialize();
        done = true;
    });
    while (!done) { pump(); MsgWaitForMultipleObjects(0, nullptr, FALSE, 5, QS_ALLINPUT); }
    thread.join();
    pump();
    return good;
}
std::vector<ComPtr<IUIAutomationElement>> children(const Client& c, IUIAutomationElement* of, std::size_t most = 100) {
    std::vector<ComPtr<IUIAutomationElement>> list;
    ComPtr<IUIAutomationElement> at;
    c.walker->GetFirstChildElement(of, &at);
    while (at && list.size() < most) {
        list.push_back(at);
        ComPtr<IUIAutomationElement> next;
        c.walker->GetNextSiblingElement(at.Get(), &next);
        at = next;
    }
    return list;
}
ComPtr<IUIAutomationElement> named(const Client& c, IUIAutomationElement* of, std::wstring_view name) {
    for (const auto& e : children(c, of)) if (describe(e.Get()).name == name) return e;
    return {};
}
RECT screen_box(const Panel& panel, int id) {
    const auto b = panel.view(id);
    const float s = panel.unit();
    POINT corner{};
    ClientToScreen(panel.window(), &corner);
    return {corner.x + std::lround(b.x * s), corner.y + std::lround(b.y * s), corner.x + std::lround((b.x + b.w) * s), corner.y + std::lround((b.y + b.h) * s)};
}
bool near_box(const RECT& a, const RECT& b, int slack = 1) {
    return std::abs(a.left - b.left) <= slack && std::abs(a.top - b.top) <= slack && std::abs(a.right - b.right) <= slack && std::abs(a.bottom - b.bottom) <= slack;
}

// Nome, tipo, valor e posição de cada controle, e as ações que um leitor de tela pede.
bool access_at(UINT dpi, SIZE size = {960, 680}) {
    auto options = Rig::quiet();
    options.dpi = dpi;
    options.size = size;
    Rig rig(options);
    CHECK(rig.ready);
    auto& panel = rig.panel;
    const auto window = panel.window();
    struct Wanted { int id; const wchar_t* name; int type; const wchar_t* value; };
    std::vector<Wanted> wanted{{tabs, L"Páginas", UIA_TabControlTypeId, L""}, {title, L"Dicionário", UIA_TextControlTypeId, L""},
        {search, L"Buscar no dicionário", UIA_EditControlTypeId, L""}, {order, L"Ordem", UIA_ComboBoxControlTypeId, L"Mais usados"},
        {add, L"Adicionar termo", UIA_ButtonControlTypeId, L""}, {word, L"Grafia certa", UIA_EditControlTypeId, L"Vila Aurora"},
        {scope, L"Vale em", UIA_ComboBoxControlTypeId, L"Todos os programas"}, {learn, L"Aprender com as correções", UIA_ButtonControlTypeId, L"desligado"},
        {opacity, L"Opacidade", UIA_SliderControlTypeId, L"93%"}, {shortcut, L"Iniciar um ditado", UIA_ButtonControlTypeId, L"Ctrl + Mouse 4"},
        {list, L"Termos", UIA_ListControlTypeId, L""}};
    // Em janela estreita, ou em tela pequena, as páginas viram uma lista de opções.
    if (!panel.view(tabs)) {
        wanted.erase(wanted.begin());
        wanted[0] = {pages, L"Página", UIA_ComboBoxControlTypeId, L"Dicionário"};
    }
    panel.focus(word);
    rig.letters(L"Vila Aurora");
    panel.focus(search);
    pump();
    std::vector<Part> parts;
    int bar = 0;
    CHECK(ask(window, [&](Client& c) {
        for (const auto& e : children(c, c.root.Get())) {
            auto part = describe(e.Get());
            // A barra de título é a do Windows, com os botões dele.
            if (part.type == UIA_TitleBarControlTypeId) bar = static_cast<int>(children(c, e.Get()).size());
            else parts.push_back(std::move(part));
        }
        return true;
    }));
    CHECK(parts.size() == wanted.size() && bar >= 3);
    for (std::size_t i = 0; i < parts.size(); ++i) {
        const auto& got = parts[i];
        const auto& want = wanted[i];
        auto box = screen_box(panel, want.id);
        // Nos campos, o Rich Edit informa a área do texto, dentro do contorno.
        if (want.type == UIA_EditControlTypeId) {
            const float s = panel.unit();
            box = {box.left + std::lround(12 * s), box.top + std::lround(8 * s), box.right - std::lround(12 * s), box.bottom - std::lround(4 * s)};
        }
        const bool same = got.name == want.name && got.type == want.type && got.value == want.value && near_box(got.box, box) && got.focus == (want.id == search);
        if (!same) std::printf("%ls (%ls): \"%ls\", %d,%d,%d,%d em vez de %d,%d,%d,%d, foco %d, tipo %d\n", got.name.c_str(), got.kind.c_str(), got.value.c_str(), got.box.left, got.box.top,
            got.box.right, got.box.bottom, box.left, box.top, box.right, box.bottom, got.focus, got.type);
        CHECK(same);
        CHECK(want.id == tabs || want.id == title || want.id == list || got.reachable);
    }
    const auto& toggle = parts[parts.size() - 4];
    CHECK(toggle.kind == L"chave" && toggle.help.starts_with(L"Desligado."));
    // O ponto do meio devolve o mesmo controle, inclusive uma linha da lista.
    CHECK(ask(window, [&](Client& c) {
        for (const auto& want : wanted) {
            if (want.id == tabs || want.id == title || want.id == list) continue;
            const auto box = screen_box(panel, want.id);
            ComPtr<IUIAutomationElement> hit;
            const POINT p{(box.left + box.right) / 2, (box.top + box.bottom) / 2};
            RECT client{};
            GetClientRect(window, &client);
            MapWindowPoints(window, nullptr, reinterpret_cast<POINT*>(&client), 2);
            if (!PtInRect(&client, p)) continue;
            if (FAILED(c.automation->ElementFromPoint(p, &hit)) || describe(hit.Get()).name != want.name) { std::printf("ponto de %ls\n", want.name); return false; }
        }
        return true;
    }));
    return true;
}
bool access() {
    CHECK(access_at(96) && access_at(144) && access_at(96, {683, 485}));
    Rig rig;
    CHECK(rig.ready);
    auto& panel = rig.panel;
    const auto window = panel.window();
    // Páginas e lista: lugar e total, do primeiro ao último, e volta pelo fim.
    CHECK(ask(window, [&](Client& c) {
        const auto pages_found = children(c, named(c, c.root.Get(), L"Páginas").Get());
        if (pages_found.size() != 12) return false;
        const auto seventh = describe(pages_found[6].Get());
        BOOL chosen = FALSE;
        pattern<IUIAutomationSelectionItemPattern>(pages_found[6].Get(), UIA_SelectionItemPatternId)->get_CurrentIsSelected(&chosen);
        if (seventh.name != L"Dicionário" || seventh.type != UIA_TabItemControlTypeId || seventh.place != 7 || seventh.size != 12 || !chosen) return false;
        const auto terms = named(c, c.root.Get(), L"Termos");
        const auto rows = children(c, terms.Get(), 60);
        for (std::size_t i = 0; i < rows.size(); ++i) {
            const auto part = describe(rows[i].Get());
            if (part.type != UIA_ListItemControlTypeId || part.place != static_cast<int>(i) + 1 || part.size != 5000 || !part.name.starts_with(panel.term(i).name) ||
                !near_box(part.box, screen_box(panel, row0 + static_cast<int>(i)))) { std::printf("linha %zu: %ls\n", i, part.name.c_str()); return false; }
        }
        ComPtr<IUIAutomationElement> last, before;
        c.walker->GetLastChildElement(terms.Get(), &last);
        c.walker->GetPreviousSiblingElement(last.Get(), &before);
        const auto end = describe(last.Get()), ninth = describe(before.Get());
        if (end.place != 5000 || !end.hidden || ninth.place != 4999) return false;
        // Trazer a última à vista e escolher.
        pattern<IUIAutomationScrollItemPattern>(last.Get(), UIA_ScrollItemPatternId)->ScrollIntoView();
        pattern<IUIAutomationSelectionItemPattern>(last.Get(), UIA_SelectionItemPatternId)->Select();
        return !describe(last.Get()).hidden;
    }));
    CHECK(panel.offset() > 200000);
    // Percorrer os 5.000 filhos de uma vez, com nome e lugar, como faz quem lista os itens.
    std::size_t counted = 0;
    CHECK(ask(window, [&](Client& c) {
        ComPtr<IUIAutomationCondition> all;
        ComPtr<IUIAutomationCacheRequest> kept;
        ComPtr<IUIAutomationElementArray> found;
        int size = 0;
        c.automation->CreateTrueCondition(&all);
        c.automation->CreateCacheRequest(&kept);
        kept->AddProperty(UIA_NamePropertyId);
        if (FAILED(named(c, c.root.Get(), L"Termos")->FindAllBuildCache(TreeScope_Children, all.Get(), kept.Get(), &found)) || !found) return false;
        found->get_Length(&size);
        counted = size;
        return true;
    }));
    CHECK(counted == 5000);
    panel.scroll(0);
    // Cada tipo muda pela automação.
    CHECK(ask(window, [&](Client& c) {
        const auto root = c.root.Get();
        if (FAILED(pattern<IUIAutomationTogglePattern>(named(c, root, L"Aprender com as correções").Get(), UIA_TogglePatternId)->Toggle())) return false;
        const auto range = pattern<IUIAutomationRangeValuePattern>(named(c, root, L"Opacidade").Get(), UIA_RangeValuePatternId);
        double low = 0, high = 0;
        range->get_CurrentMinimum(&low);
        range->get_CurrentMaximum(&high);
        if (low != 80 || high != 100 || FAILED(range->SetValue(85)) || SUCCEEDED(range->SetValue(20))) return false;
        // A lista aceita o nome de uma opção, e recusa o que não existe.
        const auto order_value = pattern<IUIAutomationValuePattern>(named(c, root, L"Ordem").Get(), UIA_ValuePatternId);
        const auto wanted = SysAllocString(L"De A a Z"), unknown = SysAllocString(L"Nenhuma");
        const bool set = SUCCEEDED(order_value->SetValue(wanted)) && FAILED(order_value->SetValue(unknown)) && describe(named(c, root, L"Ordem").Get()).value == L"De A a Z";
        SysFreeString(wanted);
        SysFreeString(unknown);
        if (!set) return false;
        const auto combo = named(c, root, L"Vale em");
        const auto fold = pattern<IUIAutomationExpandCollapsePattern>(combo.Get(), UIA_ExpandCollapsePatternId);
        ExpandCollapseState state{};
        if (FAILED(fold->Expand())) return false;
        for (int i = 0; i < 200 && state != ExpandCollapseState_Expanded; ++i) { Sleep(5); fold->get_CurrentExpandCollapseState(&state); }
        const auto options = children(c, combo.Get());
        if (options.size() != 4) return false;
        const auto third = describe(options[2].Get());
        if (third.name != L"Bloco de Teste" || third.place != 3 || third.size != 4 || third.type != UIA_ListItemControlTypeId || !describe(options[0].Get()).focus) return false;
        pattern<IUIAutomationSelectionItemPattern>(options[2].Get(), UIA_SelectionItemPatternId)->Select();
        for (int i = 0; i < 200 && describe(combo.Get()).value != L"Bloco de Teste"; ++i) Sleep(5);
        fold->get_CurrentExpandCollapseState(&state);
        if (state != ExpandCollapseState_Collapsed || !describe(combo.Get()).focus) return false;
        // Os campos aceitam foco e devolvem o texto letra por letra.
        const auto field = named(c, root, L"Buscar no dicionário");
        return SUCCEEDED(field->SetFocus()) && pattern<IUIAutomationTextPattern>(field.Get(), UIA_TextPatternId) != nullptr;
    }));
    CHECK(panel.learning() && panel.level() == 85 && panel.chosen(scope) == 2 && panel.at() == search && panel.typed(search).empty());
    // A busca muda a lista e o total que o leitor diz.
    rig.letters(L"cao");
    const auto found = panel.found();
    CHECK(found > 0 && found < 5000);
    CHECK(ask(window, [&](Client& c) {
        const auto rows = children(c, named(c, c.root.Get(), L"Termos").Get(), 3);
        return describe(named(c, c.root.Get(), L"Buscar no dicionário").Get()).value == L"cao" && !rows.empty() && describe(rows[0].Get()).size == static_cast<int>(found);
    }));
    // Captura: o motivo da recusa vira um texto da página.
    panel.focus(shortcut);
    rig.key(VK_RETURN);
    rig.key('K', false, true);
    CHECK(panel.capturing() && !panel.refusal().empty());
    CHECK(ask(window, [&](Client& c) { return named(c, c.root.Get(), L"Letra ou número precisa de dois modificadores, como Ctrl + Shift.") != nullptr; }));
    // Fechada com um leitor de tela ainda segurando os controles, nada cai.
    CHECK(ask(window, [&](Client& c) {
        const auto held = children(c, c.root.Get());
        PostMessageW(window, WM_CLOSE, 0, 0);
        for (int i = 0; i < 400 && IsWindow(window); ++i) Sleep(5);
        for (const auto& e : held) describe(e.Get());
        return !IsWindow(window);
    }));
    return true;
}

// ---------- teclado ----------

bool keys() {
    Rig rig;
    CHECK(rig.ready);
    auto& panel = rig.panel;
    // Tab passa uma vez por controle, e a lista inteira é uma parada só. Shift+Tab volta igual.
    const int path[]{search, order, add, word, scope, learn, opacity, shortcut, list, tabs};
    CHECK(panel.at() == search);
    for (std::size_t i = 1; i <= std::size(path); ++i) { rig.key(VK_TAB); CHECK(panel.at() == path[i % std::size(path)]); }
    for (std::size_t i = std::size(path); i-- > 0;) { rig.key(VK_TAB, true); CHECK(panel.at() == path[i]); }
    // Todo controle com foco fica inteiro à vista. Da lista, a linha.
    for (std::size_t i = 0; i < std::size(path); ++i) {
        const auto box = panel.view(panel.focused()), seen = panel.viewport();
        CHECK(panel.at() == tabs || (box.y >= seen.y && box.y + box.h <= seen.y + seen.h));
        rig.key(VK_TAB);
    }
    // Texto: acento do ABNT2 pelo Windows, seleção, desfazer e limpar com Esc.
    panel.focus(search);
    rig.letters(L"ção");
    CHECK(panel.typed(search) == L"ção" && panel.found() < 5000);
    rig.key('Z', false, true);
    CHECK(panel.typed(search) != L"ção");
    rig.key('A', false, true);
    rig.letters(L"tov");
    CHECK(panel.typed(search) == L"tov");
    rig.key(VK_ESCAPE);
    CHECK(panel.typed(search).empty() && panel.found() == 5000 && panel.window());
    rig.letters(L"zzzz");
    CHECK(!panel.found());
    rig.key(VK_ESCAPE);
    // Com o foco no campo, a roda leva a página ao fim da lista. A tecla seguinte escreve e traz o campo de volta.
    panel.scroll(1e9f);
    CHECK(panel.offset() > 200000);
    proof::rest(700);
    rig.letters(L"ta");
    CHECK(panel.typed(search) == L"ta" && panel.view(search).y >= panel.viewport().y);
    rig.key(VK_ESCAPE);
    panel.focus(word);
    rig.letters(L"ta");
    panel.scroll(1e9f);
    rig.key(VK_BACK);
    CHECK(panel.typed(word) == L"t" && panel.view(word).y >= panel.viewport().y);
    rig.key(VK_BACK);
    // Lista de opções: abrir, andar, desistir e escolher. O foco volta ao lugar nas quatro saídas.
    panel.focus(scope);
    rig.key(VK_RETURN);
    CHECK(panel.expanded() == scope && panel.focused() == option0);
    rig.key(VK_DOWN);
    CHECK(panel.focused() == option0 + 1);
    rig.key(VK_ESCAPE);
    CHECK(!panel.expanded() && panel.at() == scope && panel.focused() == scope && panel.chosen(scope) == 0);
    rig.key(VK_DOWN, false, false, true);
    rig.key(VK_END);
    rig.key(VK_RETURN);
    CHECK(!panel.expanded() && panel.focused() == scope && panel.chosen(scope) == 3);
    rig.key(VK_SPACE);
    rig.key(VK_HOME);
    rig.key(VK_TAB);
    CHECK(!panel.expanded() && panel.at() == learn && panel.chosen(scope) == 3);
    // Chave.
    rig.key(VK_SPACE);
    CHECK(panel.learning());
    rig.key(VK_RETURN);
    CHECK(!panel.learning() && panel.at() == learn);
    // Deslizante, com as pontas.
    rig.key(VK_TAB);
    rig.key(VK_RIGHT);
    CHECK(panel.level() == 94);
    rig.key(VK_NEXT);
    CHECK(panel.level() == 89);
    rig.key(VK_HOME);
    rig.key(VK_LEFT);
    CHECK(panel.level() == 80);
    rig.key(VK_END);
    CHECK(panel.level() == 100 && panel.at() == opacity);
    // Captura: aceita, recusa com o motivo, desiste com Esc e não prende o Tab.
    rig.key(VK_TAB);
    const auto grab = [&](WORD code, bool shift = false, bool control = false, bool alt = false) {
        if (!panel.capturing()) rig.key(VK_RETURN);
        rig.key(code, shift, control, alt);
    };
    grab(VK_F8);
    CHECK(panel.key() == L"F8" && !panel.capturing() && panel.at() == shortcut);
    for (const auto& [code, shift, control, alt] : {std::tuple{WORD('K'), false, false, false}, {WORD('C'), false, true, false}, {WORD('K'), false, true, true}, {WORD(VK_F4), false, false, true}, {WORD(VK_RETURN), false, false, false}}) {
        grab(code, shift, control, alt);
        CHECK(panel.capturing() && !panel.refusal().empty() && panel.key() == L"F8");
    }
    grab(VK_ESCAPE);
    CHECK(!panel.capturing() && panel.refusal().empty() && panel.window());
    grab('K', true, true);
    CHECK(panel.key() == L"Ctrl + Shift + K");
    grab(VK_F10);
    CHECK(panel.key() == L"F10");
    rig.key(VK_RETURN);
    SendMessageW(panel.window(), WM_XBUTTONDOWN, MAKEWPARAM(0, XBUTTON2), 0);
    CHECK(panel.key() == L"Mouse 5");
    rig.key(VK_RETURN);
    rig.key(VK_TAB);
    CHECK(!panel.capturing() && panel.at() == list);
    // Lista: linha, página, pontas e abrir.
    rig.key(VK_DOWN);
    CHECK(panel.focused() == row0 + 1);
    rig.key(VK_END);
    CHECK(panel.focused() == row0 + 4999 && panel.offset() > 200000);
    rig.key(VK_PRIOR);
    CHECK(panel.focused() < row0 + 4999 && panel.focused() > row0 + 4970);
    rig.key(VK_HOME);
    rig.key(VK_RETURN);
    CHECK(panel.at() == word && panel.typed(word) == panel.term(0).name);
    // Um termo novo entra e é achado sem acento.
    rig.key('A', false, true);
    rig.letters(L"Zumbília");
    rig.key(VK_RETURN);
    CHECK(panel.found() == 5001 && panel.typed(word).empty());
    rig.key('F', false, true);
    rig.letters(L"zumbilia");
    CHECK(panel.at() == search && panel.found() == 1 && panel.term(0).name == L"Zumbília");
    rig.key(VK_ESCAPE);
    // Páginas por setas, e a volta.
    panel.focus(tabs);
    rig.key(VK_DOWN);
    CHECK(panel.page() == 7 && panel.focused() == tab0 + 7);
    rig.key(VK_TAB);
    CHECK(panel.at() == tabs);
    rig.key(VK_UP);
    CHECK(panel.page() == 6);
    // O mouse faz o mesmo, e a lista aberta fecha com um clique fora.
    panel.scroll(0);
    rig.click(learn);
    CHECK(panel.learning() && panel.at() == learn);
    rig.click(opacity, 9 / 272.f);
    CHECK(panel.level() == 80);
    rig.click(scope);
    CHECK(panel.expanded() == scope);
    rig.click(option0 + 1);
    CHECK(!panel.expanded() && panel.chosen(scope) == 1 && panel.at() == scope);
    rig.click(order);
    rig.click(learn);
    CHECK(!panel.expanded());
    // Esc fecha.
    const auto window = panel.window();
    rig.key(VK_ESCAPE);
    CHECK(!panel.window() && !IsWindow(window));
    return true;
}

// ---------- escalas e temas ----------

bool crossing(const Box& a, const Box& b) { return a.x < b.x + b.w - .5f && b.x < a.x + a.w - .5f && a.y < b.y + b.h - .5f && b.y < a.y + a.h - .5f; }
// Nada cortado, nada por cima e nada fora da janela, em cada estado da página.
bool fits(Panel& panel, int& checks) {
    Image image;
    std::vector<Panel::Said> said;
    CHECK(panel.still(image, &said) && !said.empty());
    RECT client{};
    GetClientRect(panel.window(), &client);
    const float w = client.right / panel.unit(), h = client.bottom / panel.unit();
    const auto seen = panel.viewport();
    for (const auto& s : said) {
        ++checks;
        const bool good = s.box.x >= -.5f && s.box.x + s.box.w <= w + .5f && (s.shortened || s.width <= s.box.w + .5f) && s.height <= s.box.h + 1.5f && (s.flow || s.box.y + s.box.h <= h + .5f);
        if (!good) std::printf("%ls: pede %.1f x %.1f, tem %.1f x %.1f em %.1f,%.1f de %.0f x %.0f\n", s.text.c_str(), s.width, s.height, s.box.w, s.box.h, s.box.x, s.box.y, w, h);
        CHECK(good);
    }
    const auto& nodes = panel.nodes();
    for (std::size_t i = 0; i < nodes.size(); ++i) {
        const auto& a = nodes[i];
        ++checks;
        if (a.flow) CHECK(a.box.x >= seen.x && a.box.x + a.box.w <= seen.x + seen.w);
        for (std::size_t j = i + 1; j < nodes.size(); ++j) if (a.flow == nodes[j].flow) { ++checks; CHECK(!crossing(a.box, nodes[j].box)); }
    }
    return true;
}
bool scales() {
    int checks = 0, scenes = 0;
    for (const UINT dpi : {96u, 144u, 192u})
        for (const auto& [name, size, contrast] : {std::tuple{Theme::light, SIZE{960, 680}, false}, {Theme::dark, SIZE{700, 560}, false}, {Theme::light, SIZE{480, 640}, true}, {Theme::dark, SIZE{683, 364}, false}, {Theme::light, SIZE{910, 485}, false}}) {
            auto options = Rig::quiet();
            options.screen = false;
            options.dpi = dpi;
            options.theme = name;
            options.size = size;
            options.terms = 200;
            if (contrast) options.colors = night();
            Rig rig(options);
            CHECK(rig.ready);
            auto& panel = rig.panel;
            CHECK(panel.unit() == dpi / 96.f);
            CHECK(fits(panel, checks));
            // Recusa à vista, lista aberta, busca vazia e página de baixo.
            panel.focus(shortcut);
            rig.key(VK_RETURN);
            CHECK(fits(panel, checks));
            rig.key('K', false, true, true);
            CHECK(!panel.refusal().empty() && fits(panel, checks));
            rig.key(VK_ESCAPE);
            for (const int id : {int(order), int(scope), int(pages)}) {
                if (!panel.view(id)) continue;
                panel.focus(id);
                rig.key(VK_RETURN);
                CHECK(panel.expanded() == id && fits(panel, checks));
                RECT client{};
                GetClientRect(panel.window(), &client);
                rig.key(VK_END);
                const auto last = panel.view(panel.focused());
                CHECK(last.y >= 40 && last.y + last.h <= client.bottom / panel.unit() && last.x >= 0 && last.x + last.w <= client.right / panel.unit());
                rig.key(VK_ESCAPE);
                ++scenes;
            }
            panel.focus(list);
            rig.key(VK_END);
            CHECK(fits(panel, checks));
            // Com a lista de páginas, a última também fica inteira à vista.
            if (panel.view(tabs)) {
                panel.focus(tabs);
                rig.key(VK_END);
                RECT client{};
                GetClientRect(panel.window(), &client);
                const auto last = panel.view(tab0 + 11);
                CHECK(panel.page() == 11 && last.y >= 40 && last.y + last.h <= client.bottom / panel.unit() && fits(panel, checks));
                for (int i = 0; i < 5; ++i) rig.key(VK_UP);
            }
            panel.focus(search);
            rig.letters(L"zzzz");
            CHECK(!panel.found() && fits(panel, checks));
            scenes += 5;
        }
    std::printf("%d conferências em %d cenas\n", checks, scenes);
    return true;
}

// ---------- custo ----------

struct Cost { double memory = 0; int threads = 0, handles = 0, windows = 0; };
Cost cost() {
    Cost now;
    PROCESS_MEMORY_COUNTERS_EX memory{};
    HeapCompact(GetProcessHeap(), 0);
    if (GetProcessMemoryInfo(GetCurrentProcess(), reinterpret_cast<PROCESS_MEMORY_COUNTERS*>(&memory), sizeof(memory))) now.memory = memory.PrivateUsage / 1048576.;
    DWORD handles = 0;
    GetProcessHandleCount(GetCurrentProcess(), &handles);
    now.handles = static_cast<int>(handles);
    const auto snapshot = CreateToolhelp32Snapshot(TH32CS_SNAPTHREAD, 0);
    THREADENTRY32 entry{sizeof(entry)};
    for (BOOL more = Thread32First(snapshot, &entry); more; more = Thread32Next(snapshot, &entry)) now.threads += entry.th32OwnerProcessID == GetCurrentProcessId();
    CloseHandle(snapshot);
    EnumThreadWindows(GetCurrentThreadId(), [](HWND window, LPARAM count) -> BOOL {
        wchar_t name[64]{};
        GetClassNameW(window, name, 64);
        *reinterpret_cast<int*>(count) += std::wstring_view(name).starts_with(L"Enuncy.Paineis");
        return TRUE;
    }, reinterpret_cast<LPARAM>(&now.windows));
    return now;
}
// Um uso completo: buscar, andar, abrir uma lista, mudar e fechar.
bool use(Panel& panel) {
    auto options = Rig::quiet();
    options.motion = true;
    CHECK(panel.open(options));
    pump();
    const auto key = [&](WORD code) { proof::key(panel.window(), code, false, false, false); };
    for (const auto c : std::wstring_view(L"ta")) PostMessageW(panel.window(), WM_CHAR, c, 1);
    pump();
    key(VK_ESCAPE);
    for (int i = 0; i < 4; ++i) key(VK_TAB);
    key(VK_RETURN);
    key(VK_DOWN);
    key(VK_RETURN);
    key(VK_TAB);
    key(VK_SPACE);
    CHECK(panel.timers() > 0 && panel.learning() && panel.chosen(scope) == 1);
    panel.focus(list);
    key(VK_END);
    CHECK(!panel.failures);
    key(VK_ESCAPE);
    CHECK(!panel.window());
    return true;
}
bool closed() {
    auto options = Rig::quiet();
    options.motion = true;
    Rig rig(options);
    CHECK(rig.ready);
    // Aberta e parada depois de uma mudança animada, só o cursor do campo redesenha. Em um botão, nada.
    rig.panel.focus(learn);
    rig.key(VK_SPACE);
    CHECK(rig.panel.timers() == 1);
    proof::rest(1700);
    CHECK(!rig.panel.timers());
    const int still = rig.panel.frames;
    proof::rest(600);
    CHECK(rig.panel.frames == still);
    rig.key(VK_ESCAPE);
    CHECK(!rig.panel.window() && !rig.panel.timers());
    for (int i = 0; i < 3; ++i) {
        CHECK(use(rig.panel));
        const int before = rig.panel.frames;
        proof::rest(200);
        CHECK(!rig.panel.timers() && !cost().windows && rig.panel.frames == before);
    }
    return true;
}

// ---------- convivência com um ditado ----------

// Áudio falso no ritmo de verdade, um pacote de 10 ms por vez, enquanto a janela é aberta e usada na mesma thread do ditado.
struct Talk { std::uint64_t fed = 0, heard = 0; double latest = 0; int uses = 0; };
bool talk(Talk& result, int seconds) {
    desk::Desk bench(true);
    CHECK(bench.ready);
    bench.press(Action::start);
    CHECK(bench.wait([&] { return bench.device.opens == 1; }));
    const auto draft = bench.input.draft().serial;
    std::atomic<bool> stop = false;
    std::atomic<int> fed = 0;
    std::thread voice([&] {
        const auto start = proof::Clock::now();
        while (!stop) {
            const auto due = static_cast<int>(proof::ms(proof::Clock::now() - start) / 10);
            while (fed < due) { bench.device.feed(1, {.1f + .0005f * static_cast<float>(fed % 400)}); ++fed; }
            Sleep(2);
        }
    });
    struct Stop { std::atomic<bool>& flag; std::thread& thread; ~Stop() { flag = true; if (thread.joinable()) thread.join(); } } ending{stop, voice};
    Rig rig;
    CHECK(rig.ready);
    rig.panel.close();
    auto last = proof::Clock::now();
    const auto beat = [&] {
        // O host consulta a gravação a cada 20 ms. A janela dos painéis na frente não é um destino.
        bench.input.poll(bench.focus);
        bench.show();
        pump();
        const auto time = proof::Clock::now();
        result.latest = (std::max)(result.latest, proof::ms(time - last));
        last = time;
    };
    const auto end = GetTickCount64() + seconds * 1000;
    while (GetTickCount64() < end) {
        auto options = Rig::quiet();
        options.motion = true;
        CHECK(rig.panel.open(options));
        beat();
        const auto each = [&](WORD code) { rig.key(code); beat(); Sleep(5); };
        for (const auto c : std::wstring_view(L"cao")) { PostMessageW(rig.panel.window(), WM_CHAR, c, 1); beat(); }
        each(VK_ESCAPE);
        for (int i = 0; i < 4; ++i) each(VK_TAB);
        each(VK_RETURN); each(VK_DOWN); each(VK_RETURN); each(VK_TAB); each(VK_SPACE); each(VK_TAB); each(VK_LEFT); each(VK_TAB); each(VK_RETURN); each(VK_F9); each(VK_TAB);
        for (int i = 0; i < 20; ++i) each(i % 5 ? VK_DOWN : VK_NEXT);
        CHECK(rig.panel.key() == L"F9" && rig.panel.learning() && !rig.panel.failures);
        rig.panel.close();
        beat();
        ++result.uses;
        const auto& now = bench.input.draft();
        CHECK(now.phase == Phase::dictating && now.serial == draft && now.destination == bench.focus && bench.input.capture()->view().state == CaptureState::recording);
    }
    stop = true;
    voice.join();
    CHECK(bench.wait([&] { return bench.device.drained(); }));
    // O conversor guarda no máximo quatro pacotes até o fim da fala.
    CHECK(bench.wait([&] { return bench.input.capture()->view().samples + 640 >= std::uint64_t(fed) * 160; }, 5000));
    bench.press(Action::pause);
    CHECK(bench.wait([&] { return bench.stopped() && !bench.input.capture()->active(); }));
    result.fed = std::uint64_t(fed) * 160;
    result.heard = bench.input.capture()->view().samples;
    CHECK(bench.input.capture()->view().error == CaptureError::none && bench.input.draft().destination == bench.focus);
    CHECK(bench.device.opens == 1 && bench.device.closes == 1 && !bench.device.violations);
    CHECK(result.heard == result.fed);
    return true;
}
bool dictation() {
    Talk result;
    CHECK(talk(result, 3));
    std::printf("%llu de %llu amostras, %d usos\n", result.heard, result.fed, result.uses);
    return true;
}

// ---------- medidas, só na bancada ----------

bool measure(bool alone) {
    bool good = true;
    // No produto, a janela do ditado existe sempre e mantém os serviços de texto do Windows ligados. Sem nenhum campo vivo,
    // religá-los leva 2 s em uma área de trabalho sem o painel de entrada do Windows.
    EditorWindow editor;
    CHECK(alone || editor.create({}, {true, 96}));
    const auto show = [&](const char* name, std::vector<double> values, double p95, double most) {
        const auto size = values.size();
        const auto s = proof::summary(std::move(values));
        const bool passed = s.p95 <= p95 && s.worst <= most;
        std::printf("%-46s n %zu, mediana %.1f, p95 %.1f, máximo %.1f ms%s\n", name, size, s.median, s.p95, s.worst, passed ? "" : "  FORA DA META");
        good &= passed;
    };
    {
        // Cada abertura com fábricas e dispositivo novos, o pior caso.
        std::vector<double> fresh, shared;
        for (int i = 0; i < 20; ++i) {
            const auto start = proof::Clock::now();
            Kit kit;
            Panel panel(kit);
            CHECK(kit.create() && panel.open(Rig::quiet()) && panel.frames > 0);
            fresh.push_back(proof::ms(proof::Clock::now() - start));
            panel.close();
            pump();
        }
        Rig rig;
        CHECK(rig.ready);
        rig.panel.close();
        for (int i = 0; i < 20; ++i) {
            const auto start = proof::Clock::now();
            const int before = rig.panel.frames;
            CHECK(rig.panel.open(Rig::quiet()) && rig.panel.frames > before);
            shared.push_back(proof::ms(proof::Clock::now() - start));
            rig.panel.close();
            pump();
        }
        std::printf("primeira abertura do processo %.1f ms\n", fresh.front());
        show("abrir, com dispositivo novo", fresh, 500, 1e9);
        show("abrir, com o dispositivo já criado", shared, 500, 1e9);
    }
    Rig rig;
    CHECK(rig.ready);
    auto& panel = rig.panel;
    const auto time = [&](auto send) {
        const int before = panel.frames;
        const auto start = proof::Clock::now();
        send();
        while (panel.frames == before && proof::ms(proof::Clock::now() - start) < 1000) pump();
        return proof::ms(proof::Clock::now() - start);
    };
    const auto press = [&](WORD code) { return time([&] { PostMessageW(panel.window(), WM_KEYDOWN, code, 1 | static_cast<LPARAM>(MapVirtualKeyW(code, MAPVK_VK_TO_VSC)) << 16); }); };
    const auto letter = [&](wchar_t c) { return time([&] { PostMessageW(panel.window(), WM_CHAR, c, 1); }); };
    std::vector<double> looking, writing, walking, paging, sliding, all;
    for (int round = 0; round < 40; ++round) {
        panel.focus(search);
        pump();
        for (const auto c : std::wstring_view(L"brali")) looking.push_back(letter(c));
        // Apagar devolve a lista cheia, letra por letra.
        for (int i = 0; i < 5; ++i) looking.push_back(press(VK_BACK));
        CHECK(panel.found() == 5000);
    }
    panel.focus(word);
    pump();
    for (int i = 0; i < 200; ++i) writing.push_back(i % 40 < 20 ? letter(L"aeiou"[i % 5]) : press(VK_BACK));
    panel.focus(opacity);
    pump();
    for (int i = 0; i < 100; ++i) sliding.push_back(press(i % 20 < 10 ? VK_LEFT : VK_RIGHT));
    panel.focus(list);
    pump();
    for (int i = 0; i < 300; ++i) walking.push_back(press(VK_DOWN));
    for (int i = 0; i < 100; ++i) paging.push_back(press(VK_NEXT));
    show("buscar entre 5.000", looking, 16, 50);
    show("escrever no campo", writing, 16, 50);
    show("deslizante", sliding, 16, 50);
    show("andar na lista", walking, 16, 50);
    show("página na lista", paging, 16, 50);
    for (const auto* v : {&looking, &writing, &sliding, &walking, &paging}) all.insert(all.end(), v->begin(), v->end());
    show("tecla até o quadro, todas", all, 16, 50);
    panel.close();
    return good;
}
// A base é o processo com a janela do ditado do produto já usada e escondida, e um dispositivo que já desenhou outra janela.
bool measure_cost(bool shared) {
    EditorWindow editor;
    CHECK(editor.create({}, {true, 96}));
    Scene scene;
    scene.text = L"Texto fictício da janela do ditado.";
    CHECK(editor.show(scene));
    Kit product;
    CHECK(product.create());
    if (shared) {
        const auto window = CreateWindowExW(WS_EX_NOREDIRECTIONBITMAP, L"Static", L"", WS_POPUP, 0, 0, 600, 400, nullptr, nullptr, nullptr, nullptr);
        Surface surface(product);
        CHECK(window && surface.create(window));
        ShowWindow(window, SW_SHOWNOACTIVATE);
        for (int i = 0; i < 20; ++i) CHECK(surface.present(600, 400, [&](ID2D1DeviceContext* target) {
            target->Clear();
            Pen pen(product, target);
            pen.text(L"Texto fictício " + std::to_wstring(i), {20, 20, 500, 30}, {}, {0, 0, 0, 1});
        }));
        DestroyWindow(window);
    }
    proof::rest(1500);
    editor.hide();
    proof::rest(4000);
    const auto base = cost();
    std::printf("%s: base %.1f MiB, %d threads, %d identificadores\n", shared ? "dispositivo compartilhado" : "dispositivo próprio", base.memory, base.threads, base.handles);
    int uses = 0;
    for (const auto& [more, wait] : {std::pair{1, 3000}, {9, 3000}, {10, 3000}, {0, 30000}}) {
        for (int i = 0; i < more; ++i, ++uses) {
            Kit own;
            CHECK(shared || own.create());
            Panel panel(shared ? product : own);
            CHECK(use(panel) && !panel.timers());
        }
        proof::rest(1000);
        if (shared) Panel::spare(product);
        proof::rest(wait);
        const auto now = cost();
        std::printf("  %2d usos, %2d s depois: %+.1f MiB, threads %+d, identificadores %+d, janelas %d\n", uses, wait / 1000, now.memory - base.memory, now.threads - base.threads, now.handles - base.handles, now.windows);
    }
    return true;
}

// Sem compressão, para conferir a aparência na bancada.
bool pictures(const std::wstring& folder) {
    const auto save = [&](Panel& panel, const std::wstring& name) {
        Image image;
        CHECK(panel.still(image));
        FILE* file{};
        const auto path = folder + L"\\" + name + L"_" + std::to_wstring(image.width) + L"_" + std::to_wstring(image.height) + L"_.bgra";
        CHECK(!_wfopen_s(&file, path.c_str(), L"wb"));
        std::fwrite(image.data.data(), 1, image.data.size(), file);
        std::fclose(file);
        return true;
    };
    for (const auto& [name, theme, contrast, dpi, size] : {std::tuple{L"claro", Theme::light, false, 96u, SIZE{960, 680}}, {L"escuro", Theme::dark, false, 96u, SIZE{960, 680}},
             {L"contraste", Theme::dark, true, 96u, SIZE{960, 680}}, {L"claro150", Theme::light, false, 144u, SIZE{960, 680}}, {L"escuro200", Theme::dark, false, 192u, SIZE{960, 680}},
             {L"estreita", Theme::light, false, 96u, SIZE{480, 680}}, {L"contraste200", Theme::dark, true, 192u, SIZE{700, 560}}}) {
        auto options = Rig::quiet();
        options.screen = false;
        options.theme = theme;
        options.dpi = dpi;
        options.size = size;
        if (contrast) options.colors = night();
        Rig rig(options);
        CHECK(rig.ready && save(rig.panel, std::wstring(name) + L"-1"));
        rig.key(VK_TAB); rig.key(VK_TAB); rig.key(VK_TAB);
        rig.letters(L"Vila Aurora 🌅");
        rig.key(VK_TAB);
        rig.key(VK_RETURN);
        CHECK(save(rig.panel, std::wstring(name) + L"-2"));
        rig.key(VK_DOWN); rig.key(VK_RETURN); rig.key(VK_TAB); rig.key(VK_SPACE); rig.key(VK_TAB); rig.key(VK_TAB); rig.key(VK_RETURN); rig.key('K', false, true);
        CHECK(save(rig.panel, std::wstring(name) + L"-3"));
        rig.key(VK_ESCAPE); rig.key(VK_TAB); rig.key(VK_DOWN);
        CHECK(save(rig.panel, std::wstring(name) + L"-4"));
    }
    return true;
}
} // namespace

int wmain(int argc, wchar_t** argv) {
    // Uma queda não pode levar junto a mensagem da falha.
    setvbuf(stdout, nullptr, _IONBF, 0);
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    const std::wstring_view which = argc > 1 ? argv[1] : L"";
    if (which.starts_with(L"live")) return proof::live(std::wstring(which), argc > 2 ? argv[2] : L"");
    const auto name = L"Enuncy.F2." + std::to_wstring(GetCurrentProcessId());
    const auto desktop = CreateDesktopW(name.c_str(), nullptr, nullptr, 0, GENERIC_ALL, nullptr);
    if (!desktop || !SetThreadDesktop(desktop)) return 1;
    // Só depois da troca. A inicialização cria uma janela escondida e prenderia a thread à área em uso.
    CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    if (which == L"pictures" && argc > 2) return pictures(argv[2]) ? 0 : 1;
    const bool passed = which == L"access" ? access() : which == L"keys" ? keys() : which == L"scales" ? scales() : which == L"closed" ? closed() :
        which == L"dictation" ? dictation() : which == L"measure" ? measure(argc > 2) :
        which == L"cost" && measure_cost(argc > 2 && std::wstring_view(argv[2]) == L"shared");
    return passed ? 0 : 1;
}
