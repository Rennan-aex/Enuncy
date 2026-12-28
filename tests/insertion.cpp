// Inserção em janelas de outro processo, em área de trabalho e área de transferência separadas das da pessoa.
// O teclado é falso: a tecla de colar vira uma mensagem para a janela do teste. Textos fictícios.
#include "delivery.hpp"
#include "document.hpp"
#include "insertion.hpp"

#include <span>
#include <set>
#include <algorithm>
#include <atomic>
#include <cstdio>
#include <functional>
#include <shlobj.h>
#include <string_view>
#include <uiautomation.h>
#pragma warning(push)
#pragma warning(disable : 4459)
#include <wrl/implements.h>
#pragma warning(pop)

using namespace enuncy;
#include <thread>

#define CHECK(expr) do { if (!(expr)) { std::fprintf(stderr, "falha na linha %d: %s\n", __LINE__, #expr); return false; } } while (false)

namespace {
// Os dois primeiros atendem mensagens diretas. pasted e other só recebem texto por colagem, como um navegador.
// pasted diz o texto e as posições a quem pergunta, como um navegador. other só diz o texto.
constexpr int single = 101, multi = 102, secret = 103, fixed = 104, pasted = 105, other = 106, brittle = 107, mailed = 108;
constexpr UINT focus = WM_APP + 1, mode = WM_APP + 2, paste = WM_APP + 3, grab = WM_APP + 4, answers = WM_APP + 5, erase = WM_APP + 6;
// O Enter que envia, o endereço da página em volta dos campos, a lista de sugestões e mostrar a janela.
constexpr UINT enter = WM_APP + 7, address = WM_APP + 8, list = WM_APP + 9, reveal = WM_APP + 10, turn = WM_APP + 11, turned = WM_APP + 12;
constexpr const wchar_t* addresses[]{L"", L"https://exemplo.com/conversa", L"https://exemplo.com.outro.com/exemplo.com", L"about:srcdoc", L"https://exemplo.com/outra"};
int page = 0, listing = 0;
// Depois de tantas leituras do texto, o campo com foco vira outro, na mesma janela.
int readings = 0;
bool other_field = false;
enum Mode { normal, twice, swallow, cut, spaced, missing, nameless, later, unread, deaf, greedy };

// O campo como um navegador o mostra: uma quebra é só \n, e um emoji vale um passo, embora ocupe duas letras.
struct Range : Microsoft::WRL::RuntimeClass<Microsoft::WRL::RuntimeClassFlags<Microsoft::WRL::ClassicCom>, ITextRangeProvider> {
    HWND window;
    int begin, end;
    Range(HWND field, int from, int to) : window(field), begin(from), end(to) {}
    static std::wstring all(HWND window) {
        std::wstring text(GetWindowTextLengthW(window) + 1, L'\0');
        text.resize(GetWindowTextW(window, text.data(), static_cast<int>(text.size())));
        return text;
    }
    // Do campo para a posição mostrada, e de volta.
    static int shown(HWND window, int at) { const auto text = all(window).substr(0, at); return at - static_cast<int>(std::ranges::count(text, L'\r')); }
    static int kept(HWND window, int at) {
        const auto text = all(window);
        int i = 0;
        for (int seen = 0; i < static_cast<int>(text.size()) && (seen < at || (text[i] == L'\r' && seen < at)); ++i) if (text[i] != L'\r') ++seen;
        return i;
    }
    static std::wstring view(HWND window) { auto text = all(window); std::erase(text, L'\r'); return text; }
    int& point(TextPatternRangeEndpoint which) { return which == TextPatternRangeEndpoint_Start ? begin : end; }
    STDMETHODIMP Clone(ITextRangeProvider** out) override { *out = Microsoft::WRL::Make<Range>(window, begin, end).Detach(); return S_OK; }
    STDMETHODIMP Compare(ITextRangeProvider* with, BOOL* same) override { const auto* to = static_cast<Range*>(with); *same = begin == to->begin && end == to->end; return S_OK; }
    STDMETHODIMP CompareEndpoints(TextPatternRangeEndpoint a, ITextRangeProvider* with, TextPatternRangeEndpoint b, int* order) override { *order = point(a) - static_cast<Range*>(with)->point(b); return S_OK; }
    STDMETHODIMP GetText(int limit, BSTR* out) override {
        if (readings && !--readings) other_field = true;
        const auto text = view(window);
        const auto from = std::min<std::size_t>(begin, text.size());
        auto part = text.substr(from, std::max(0, end - static_cast<int>(from)));
        if (limit >= 0 && part.size() > static_cast<std::size_t>(limit)) part.resize(limit);
        *out = SysAllocStringLen(part.data(), static_cast<UINT>(part.size()));
        return S_OK;
    }
    STDMETHODIMP MoveEndpointByUnit(TextPatternRangeEndpoint which, TextUnit, int count, int* moved) override {
        const auto text = view(window);
        const int size = static_cast<int>(text.size());
        auto& at = point(which);
        *moved = 0;
        for (; count > 0 && at < size; --count, ++*moved) at += IS_HIGH_SURROGATE(text[at]) && at + 1 < size ? 2 : 1;
        for (; count < 0 && at > 0; ++count, --*moved) at -= at > 1 && IS_LOW_SURROGATE(text[at - 1]) ? 2 : 1;
        if (begin > end) (which == TextPatternRangeEndpoint_Start ? end : begin) = at;
        return S_OK;
    }
    STDMETHODIMP MoveEndpointByRange(TextPatternRangeEndpoint a, ITextRangeProvider* with, TextPatternRangeEndpoint b) override {
        const int at = point(a) = static_cast<Range*>(with)->point(b);
        if (begin > end) begin = end = at;
        return S_OK;
    }
    STDMETHODIMP Select() override { CallWindowProcW(edit_of(), window, EM_SETSEL, kept(window, begin), kept(window, end)); return S_OK; }
    STDMETHODIMP Move(TextUnit, int, int*) override { return E_NOTIMPL; }
    STDMETHODIMP ExpandToEnclosingUnit(TextUnit) override { return E_NOTIMPL; }
    STDMETHODIMP FindAttribute(TEXTATTRIBUTEID, VARIANT, BOOL, ITextRangeProvider**) override { return E_NOTIMPL; }
    STDMETHODIMP FindText(BSTR, BOOL, BOOL, ITextRangeProvider**) override { return E_NOTIMPL; }
    STDMETHODIMP GetAttributeValue(TEXTATTRIBUTEID, VARIANT*) override { return E_NOTIMPL; }
    STDMETHODIMP GetBoundingRectangles(SAFEARRAY**) override { return E_NOTIMPL; }
    STDMETHODIMP GetEnclosingElement(IRawElementProviderSimple**) override { return E_NOTIMPL; }
    STDMETHODIMP AddToSelection() override { return E_NOTIMPL; }
    STDMETHODIMP RemoveFromSelection() override { return E_NOTIMPL; }
    STDMETHODIMP ScrollIntoView(BOOL) override { return E_NOTIMPL; }
    STDMETHODIMP GetChildren(SAFEARRAY**) override { return E_NOTIMPL; }
    static WNDPROC edit_of();
};
struct Field : Microsoft::WRL::RuntimeClass<Microsoft::WRL::RuntimeClassFlags<Microsoft::WRL::ClassicCom>, IRawElementProviderSimple, ITextProvider, IValueProvider> {
    HWND window;
    explicit Field(HWND field) : window(field) {}
    STDMETHODIMP get_ProviderOptions(ProviderOptions* out) override { *out = static_cast<ProviderOptions>(ProviderOptions_ServerSideProvider | ProviderOptions_UseComThreading); return S_OK; }
    STDMETHODIMP GetPatternProvider(PATTERNID id, IUnknown** out) override {
        *out = id == UIA_TextPatternId ? static_cast<ITextProvider*>(this) : id == UIA_ValuePatternId ? static_cast<IUnknown*>(static_cast<IValueProvider*>(this)) : nullptr;
        if (*out) AddRef();
        return S_OK;
    }
    STDMETHODIMP GetPropertyValue(PROPERTYID id, VARIANT* out) override {
        out->vt = VT_EMPTY;
        const auto flag = [&](bool on) { out->vt = VT_BOOL; out->boolVal = on ? VARIANT_TRUE : VARIANT_FALSE; };
        if (id == UIA_ControlTypePropertyId) { out->vt = VT_I4; out->lVal = UIA_EditControlTypeId; }
        else if (id == UIA_IsPasswordPropertyId) flag(other_field);
        else if (id == UIA_IsKeyboardFocusablePropertyId || id == UIA_IsEnabledPropertyId) flag(true);
        else if (id == UIA_HasKeyboardFocusPropertyId) flag(GetFocus() == window);
        else if (id == UIA_FrameworkIdPropertyId && page) { out->vt = VT_BSTR; out->bstrVal = SysAllocString(L"Chrome"); }
        else if (id == UIA_AriaPropertiesPropertyId && listing == 1) { out->vt = VT_BSTR; out->bstrVal = SysAllocString(L"multiline=true;expanded=true"); }
        return S_OK;
    }
    STDMETHODIMP get_HostRawElementProvider(IRawElementProviderSimple** out) override { return UiaHostProviderFromHwnd(window, out); }
    STDMETHODIMP get_DocumentRange(ITextRangeProvider** out) override { *out = Microsoft::WRL::Make<Range>(window, 0, static_cast<int>(Range::view(window).size())).Detach(); return S_OK; }
    STDMETHODIMP GetSelection(SAFEARRAY** out) override {
        DWORD from = 0, to = 0;
        CallWindowProcW(Range::edit_of(), window, EM_GETSEL, reinterpret_cast<WPARAM>(&from), reinterpret_cast<LPARAM>(&to));
        const auto range = Microsoft::WRL::Make<Range>(window, Range::shown(window, from), Range::shown(window, to));
        *out = SafeArrayCreateVector(VT_UNKNOWN, 0, 1);
        LONG at = 0;
        return SafeArrayPutElement(*out, &at, static_cast<IUnknown*>(range.Get()));
    }
    STDMETHODIMP GetVisibleRanges(SAFEARRAY** out) override { return GetSelection(out); }
    STDMETHODIMP RangeFromChild(IRawElementProviderSimple*, ITextRangeProvider**) override { return E_NOTIMPL; }
    STDMETHODIMP RangeFromPoint(UiaPoint, ITextRangeProvider**) override { return E_NOTIMPL; }
    STDMETHODIMP get_SupportedTextSelection(SupportedTextSelection* out) override { *out = SupportedTextSelection_Single; return S_OK; }
    STDMETHODIMP SetValue(LPCWSTR) override { return E_NOTIMPL; }
    STDMETHODIMP get_Value(BSTR* out) override { *out = SysAllocString(Range::view(window).c_str()); return S_OK; }
    STDMETHODIMP get_IsReadOnly(BOOL* out) override { *out = FALSE; return S_OK; }
};

// A página em volta dos campos, como um navegador a mostra.
struct Page : Microsoft::WRL::RuntimeClass<Microsoft::WRL::RuntimeClassFlags<Microsoft::WRL::ClassicCom>, IRawElementProviderSimple, IValueProvider> {
    HWND window;
    explicit Page(HWND frame) : window(frame) {}
    STDMETHODIMP get_ProviderOptions(ProviderOptions* out) override { *out = static_cast<ProviderOptions>(ProviderOptions_ServerSideProvider | ProviderOptions_UseComThreading); return S_OK; }
    STDMETHODIMP GetPatternProvider(PATTERNID id, IUnknown** out) override {
        *out = id == UIA_ValuePatternId ? static_cast<IUnknown*>(static_cast<IValueProvider*>(this)) : nullptr;
        if (*out) AddRef();
        return S_OK;
    }
    STDMETHODIMP GetPropertyValue(PROPERTYID id, VARIANT* out) override {
        out->vt = VT_EMPTY;
        if (id == UIA_ControlTypePropertyId) { out->vt = VT_I4; out->lVal = UIA_DocumentControlTypeId; }
        if (id == UIA_FrameworkIdPropertyId) { out->vt = VT_BSTR; out->bstrVal = SysAllocString(L"Chrome"); }
        return S_OK;
    }
    STDMETHODIMP get_HostRawElementProvider(IRawElementProviderSimple** out) override { return UiaHostProviderFromHwnd(window, out); }
    STDMETHODIMP SetValue(LPCWSTR) override { return E_NOTIMPL; }
    STDMETHODIMP get_Value(BSTR* out) override { *out = SysAllocString(addresses[page]); return S_OK; }
    STDMETHODIMP get_IsReadOnly(BOOL* out) override { *out = TRUE; return S_OK; }
};

WNDPROC edit = nullptr;
WNDPROC Range::edit_of() { return edit; }
int how = normal;
std::wstring again;
LRESULT CALLBACK odd(HWND window, UINT message, WPARAM w, LPARAM l) {
    // Um campo que não atende a escrita direta. As formas erradas de colar imitam o que já se viu em programas.
    if (message == EM_REPLACESEL) return 0;
    if (message == paste) {
        if (how == missing) return 0;
        std::wstring text;
        if (!OpenClipboard(how == nameless || how == unread ? nullptr : window)) return 0;
        if (const auto data = GetClipboardData(CF_UNICODETEXT)) {
            if (const auto* from = static_cast<const wchar_t*>(GlobalLock(data))) text = from;
            GlobalUnlock(data);
        }
        CloseClipboard();
        if (how == swallow || how == unread) return 0;
        if (how == cut) text.resize(text.size() / 2);
        if (how == spaced) { std::erase(text, L'\r'); std::ranges::replace(text, L'\n', L' '); }
        // A segunda cópia só aparece depois que o texto já foi visto uma vez.
        if (how == later) { again = text; SetTimer(window, 1, 150, nullptr); }
        for (int i = 0; i < (how == twice ? 2 : 1); ++i) CallWindowProcW(edit, window, EM_REPLACESEL, TRUE, reinterpret_cast<LPARAM>(text.c_str()));
        return 0;
    }
    // Backspace, que apaga a seleção. Um campo pode ignorar a tecla ou apagar mais do que devia.
    if (message == erase) {
        if (how == greedy) CallWindowProcW(edit, window, EM_SETSEL, 0, -1);
        // Sem seleção, a tecla apaga a letra anterior, como em qualquer campo.
        DWORD from = 0, to = 0;
        CallWindowProcW(edit, window, EM_GETSEL, reinterpret_cast<WPARAM>(&from), reinterpret_cast<LPARAM>(&to));
        if (from == to && from) CallWindowProcW(edit, window, EM_SETSEL, from - 1, to);
        if (how != deaf) CallWindowProcW(edit, window, EM_REPLACESEL, TRUE, reinterpret_cast<LPARAM>(L""));
        return 0;
    }
    if (message == WM_GETOBJECT && static_cast<long>(l) == static_cast<long>(UiaRootObjectId) && GetDlgCtrlID(window) == pasted)
        return UiaReturnRawElementProvider(window, w, l, Microsoft::WRL::Make<Field>(window).Get());
    if (message == WM_TIMER && w == 1) {
        KillTimer(window, 1);
        CallWindowProcW(edit, window, EM_REPLACESEL, TRUE, reinterpret_cast<LPARAM>(again.c_str()));
        return 0;
    }
    return CallWindowProcW(edit, window, message, w, l);
}
LRESULT CALLBACK procedure(HWND window, UINT message, WPARAM w, LPARAM l) {
    const auto item = GetDlgItem(window, static_cast<int>(w));
    switch (message) {
    case focus: SetFocus(item); return GetFocus() == item;
    case grab: return w ? OpenClipboard(window) : CloseClipboard();
    case mode: how = static_cast<int>(w); return 1;
    // Quantas vezes perguntaram se esta janela responde. Só quem devolve a área pergunta a ela, e não ao campo.
    case answers: { static int count = 0; if (w) return ++count; return std::exchange(count, 0); }
    case WM_NULL: SendMessageW(window, answers, 1, 0); return 0;
    case paste: case erase: PostMessageW(GetFocus(), message, 0, 0); return 1;
    // Enter, com a tecla que veio junto. O campo é enviado inteiro e fica vazio. A lista do que saiu guarda cada envio.
    case enter: {
        const auto field = GetFocus(), log = GetDlgItem(window, mailed);
        const auto line = Range::all(log) + std::to_wstring(GetDlgCtrlID(field)) + L":" + std::to_wstring(w) + L":" + Range::view(field) + L";";
        CallWindowProcW(edit, log, WM_SETTEXT, 0, reinterpret_cast<LPARAM>(line.c_str()));
        SendMessageW(field, WM_SETTEXT, 0, reinterpret_cast<LPARAM>(L""));
        return 1;
    }
    case address: page = static_cast<int>(w); return 1;
    case reveal: ShowWindow(window, SW_SHOWNOACTIVATE); return 1;
    case turn: readings = static_cast<int>(w); other_field = false; return 1;
    case turned: return other_field;
    case list: listing = static_cast<int>(w); return 1;
    case WM_GETOBJECT:
        if (page && static_cast<long>(l) == static_cast<long>(UiaRootObjectId)) return UiaReturnRawElementProvider(window, w, l, Microsoft::WRL::Make<Page>(window).Get());
        break;
    case WM_DESTROY: PostQuitMessage(0); return 0;
    }
    return DefWindowProcW(window, message, w, l);
}
int fields() {
    CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    WNDCLASSW type{};
    GetClassInfoW(nullptr, L"EDIT", &type);
    edit = std::exchange(type.lpfnWndProc, odd);
    type.hInstance = GetModuleHandleW(nullptr);
    type.lpszClassName = L"Enuncy.Teste.Campo";
    RegisterClassW(&type);
    WNDCLASSW frame{};
    frame.lpfnWndProc = procedure;
    frame.hInstance = type.hInstance;
    frame.lpszClassName = L"Enuncy.Teste.Insercao";
    RegisterClassW(&frame);
    const auto window = CreateWindowExW(WS_EX_NOACTIVATE | WS_EX_TOOLWINDOW, frame.lpszClassName, L"", WS_POPUP, 0, 0, 440, 300, nullptr, nullptr, frame.hInstance, nullptr);
    const auto add = [&](const wchar_t* kind, int id, DWORD style, const wchar_t* text) {
        CreateWindowExW(0, kind, text, WS_CHILD | WS_VISIBLE | style, 10, (id - 100) * 40, 400, 30, window, reinterpret_cast<HMENU>(static_cast<INT_PTR>(id)), frame.hInstance, nullptr);
    };
    add(L"EDIT", single, ES_AUTOHSCROLL, L"");
    add(L"EDIT", multi, ES_MULTILINE | ES_AUTOVSCROLL, L"");
    add(L"EDIT", secret, ES_PASSWORD, L"");
    add(L"EDIT", fixed, ES_READONLY, L"");
    add(L"EDIT", brittle, 0, L"");
    add(type.lpszClassName, pasted, ES_MULTILINE | ES_AUTOVSCROLL, L"");
    add(type.lpszClassName, other, ES_MULTILINE | ES_AUTOVSCROLL, L"");
    CreateWindowExW(0, L"EDIT", L"", WS_CHILD | ES_MULTILINE, 0, 0, 1, 1, window, reinterpret_cast<HMENU>(static_cast<INT_PTR>(mailed)), frame.hInstance, nullptr);
    // A primeira linha da saída é o número da janela.
    std::printf("%llu\n", static_cast<unsigned long long>(reinterpret_cast<ULONG_PTR>(window)));
    std::fflush(stdout);
    MSG message;
    while (GetMessageW(&message, nullptr, 0, 0) > 0) { TranslateMessage(&message); DispatchMessageW(&message); }
    return 0;
}

struct Child {
    PROCESS_INFORMATION info{};
    HWND window{};
    Child() {
        wchar_t path[1024]{}, station[128]{}, desk[128]{};
        GetModuleFileNameW(nullptr, path, ARRAYSIZE(path));
        auto line = L"\"" + std::wstring(path) + L"\" fields";
        GetUserObjectInformationW(GetProcessWindowStation(), UOI_NAME, station, sizeof(station), nullptr);
        GetUserObjectInformationW(GetThreadDesktop(GetCurrentThreadId()), UOI_NAME, desk, sizeof(desk), nullptr);
        auto where = std::wstring(station) + L"\\" + desk;
        SECURITY_ATTRIBUTES shared{sizeof(shared), nullptr, TRUE};
        HANDLE read{}, write{};
        CreatePipe(&read, &write, &shared, 0);
        SetHandleInformation(read, HANDLE_FLAG_INHERIT, 0);
        STARTUPINFOW start{sizeof(start)};
        start.lpDesktop = where.data();
        start.dwFlags = STARTF_USESTDHANDLES;
        start.hStdOutput = start.hStdError = write;
        const bool ok = CreateProcessW(nullptr, line.data(), nullptr, nullptr, TRUE, 0, nullptr, nullptr, &start, &info);
        CloseHandle(write);
        char text[32]{};
        DWORD size = 0;
        if (ok && ReadFile(read, text, sizeof(text) - 1, &size, nullptr)) window = reinterpret_cast<HWND>(static_cast<ULONG_PTR>(std::strtoull(text, nullptr, 10)));
        CloseHandle(read);
    }
    ~Child() { end(); CloseHandle(info.hThread); CloseHandle(info.hProcess); }
    void end() { TerminateProcess(info.hProcess, 0); WaitForSingleObject(info.hProcess, 5000); }
    void freeze(bool on) const { if (on) SuspendThread(info.hThread); else ResumeThread(info.hThread); }
    bool ask(UINT message, WPARAM value = 0) const { return SendMessageW(window, message, value, 0) == 1; }
    HWND item(int id) const { return GetDlgItem(window, id); }
    void set(int id, const wchar_t* text) const { SendMessageW(item(id), WM_SETTEXT, 0, reinterpret_cast<LPARAM>(text)); }
    std::wstring text(int id) const {
        std::wstring value(4096, L'\0');
        value.resize(static_cast<std::size_t>(SendMessageW(item(id), WM_GETTEXT, value.size(), reinterpret_cast<LPARAM>(value.data()))));
        std::erase(value, L'\r');
        return value;
    }
};

// O que o teste controla no lugar do Windows.
std::atomic<HWND> facing = nullptr;
std::atomic<int> key_down = 0, sends = 0, raises = 0, enters = 0;
// Quantas teclas do envio o Windows aceita. Menos uma vale todas.
std::atomic<int> accepted = -1;
// As que desceram e ainda não subiram.
std::set<int> stuck_keys;
// Trava o destino junto com o Enter.
std::atomic<HANDLE> choked = nullptr;
std::atomic<bool> obeys = true;
// Trava o destino antes de a tecla chegar.
std::atomic<HANDLE> stalled = nullptr;
// Chamado a cada consulta da janela da frente, na thread que escreve.
std::function<void(int)> watching;
std::atomic<int> looks = 0;
HWND WINAPI front() {
    const auto now = facing.load();
    if (watching) watching(++looks);
    return watching ? facing.load() : now;
}
BOOL WINAPI raise(HWND window) { ++raises; if (obeys) facing = window; return obeys; }
std::atomic<int> tapped = 0;
SHORT WINAPI key(int code) {
    int once = code;
    if (code && tapped.compare_exchange_strong(once, 0)) return 1;
    return key_down && code == key_down ? static_cast<SHORT>(0x8000) : 0;
}
UINT WINAPI press(UINT count, LPINPUT keys, int) {
    ++sends;
    // Para desfazer, só Backspace.
    if (count == 2 && keys[0].ki.wVk == VK_BACK && keys[1].ki.wVk == VK_BACK && !keys[0].ki.dwFlags && keys[1].ki.dwFlags == KEYEVENTF_KEYUP) {
        PostMessageW(facing, erase, 0, 0);
        return count;
    }
    // O envio: Enter sozinho, ou com Ctrl, Alt e Shift em volta, nessa ordem. Uma tecla que ficou para trás pode ser solta sozinha.
    const auto is = [&](UINT i, int code, bool up) { return keys[i].type == INPUT_KEYBOARD && keys[i].ki.wVk == code && keys[i].ki.dwFlags == (up ? KEYEVENTF_KEYUP : 0u); };
    int with = 0;
    const bool sending = count % 2 == 0 && count >= 2 && count <= 8 && [&] {
        const UINT half = count / 2;
        int rank = -1;
        for (UINT i = 0; i + 1 < half; ++i) {
            const int code = keys[i].ki.wVk, at = code == VK_CONTROL ? 0 : code == VK_MENU ? 1 : code == VK_SHIFT ? 2 : -1;
            if (at <= rank || !is(i, code, false) || !is(count - 1 - i, code, true)) return false;
            rank = at;
            with = with * 100 + code;
        }
        return is(half - 1, VK_RETURN, false) && is(half, VK_RETURN, true);
    }();
    const auto passes = [&](UINT n) { for (UINT i = 0; i < n; ++i) if (keys[i].ki.dwFlags & KEYEVENTF_KEYUP) stuck_keys.erase(keys[i].ki.wVk); else stuck_keys.insert(keys[i].ki.wVk); };
    if (accepted > 0 && std::ranges::all_of(std::span(keys, count), [](const INPUT& one) { return one.ki.dwFlags == KEYEVENTF_KEYUP; })) {
        passes(count);
        return count;
    }
    if (sending) {
        ++enters;
        if (!accepted) return 0;
        passes(accepted < 0 ? count : accepted.load());
        const auto stopped = choked.exchange(nullptr);
        if (stopped) SuspendThread(stopped);
        // Vale o foco do instante da tecla, mesmo que ele mude logo depois.
        if (stopped) PostMessageW(facing, enter, with, 0);
        else SendMessageW(facing, enter, with, 0);
        return accepted < 0 ? count : accepted.load();
    }
    // Só Ctrl+V, e as duas teclas soltas no fim.
    const bool good = count == 4 && keys[0].ki.wVk == VK_CONTROL && keys[1].ki.wVk == 'V' && keys[2].ki.wVk == 'V' && keys[3].ki.wVk == VK_CONTROL &&
        !keys[0].ki.dwFlags && !keys[1].ki.dwFlags && keys[2].ki.dwFlags == KEYEVENTF_KEYUP && keys[3].ki.dwFlags == KEYEVENTF_KEYUP;
    if (!good) { std::fprintf(stderr, "teclas erradas\n"); TerminateProcess(GetCurrentProcess(), 1); }
    if (const auto thread = stalled.exchange(nullptr)) SuspendThread(thread);
    PostMessageW(facing, paste, 0, 0);
    return count;
}
const Hands hands{front, raise, key, press};
// Folga para um computador ocupado. Só os cenários de prazo encurtam.
constexpr InsertionLimits calm{3000, 3000, 3000, 5000, 5000, 3000, 5000, 100, 400};

struct Bench {
    Child child;
    Destinations places{front, {2000, 300, 10000, 0, 20}};
    Session session{false, false, true};
    Insertion target;
    Delivery delivery;
    Id serial = 0;
    double longest = 0;
    // A pessoa viu que ia enviar.
    Pledge pledge{.hold = Barrier::none};

    explicit Bench(InsertionLimits limits = calm, Id limit = 30000) : target(hands, limits, {}), delivery(session, target, limit) {
        target.where = [this](Id id) { return places.find(id); };
        target.editor = [] { return static_cast<HWND>(nullptr); };
        facing = child.window;
    }
    void step() {
        LARGE_INTEGER a, b, unit;
        QueryPerformanceFrequency(&unit);
        QueryPerformanceCounter(&a);
        MSG message;
        while (PeekMessageW(&message, nullptr, 0, 0, PM_REMOVE)) DispatchMessageW(&message);
        const auto now = GetTickCount64();
        // A conferência de sempre para durante a entrega.
        places.poll(delivery.step() ? 0 : serial, now);
        delivery.poll(now);
        target.tend(now);
        QueryPerformanceCounter(&b);
        longest = std::max(longest, 1000. * (b.QuadPart - a.QuadPart) / unit.QuadPart);
    }
    bool until(const std::function<bool()>& check, DWORD limit = 20000) {
        for (const auto end = GetTickCount64() + limit; !check(); Sleep(1)) { if (GetTickCount64() > end) return false; step(); }
        return true;
    }
    // Um ditado novo naquele campo, já reconhecido.
    bool aim(int id) {
        if (!child.ask(focus, id)) return false;
        const auto to = reinterpret_cast<Id>(child.window);
        session.create(to);
        session.focus_changed(to);
        serial = session.current().serial;
        places.follow(serial, child.window, true);
        return until([&] { return places.find(serial)->checked; });
    }
    void start(std::wstring_view text, Act act = Act::insert) {
        session.deliver(act, pledge);
        session.edit(narrow(text));
        session.confirm(GetTickCount64());
        delivery.poll(GetTickCount64());
    }
    bool ends() { return until([&] { return !delivery.step() && !session.order(); }); }
    bool insert(std::wstring_view text, Act act = Act::insert) { start(text, act); return ends(); }
    // Reabre o que acabou de ser inserido e tira de lá, como o botão faz.
    bool undoable() const { return delivery.undoable(serial); }
    bool undo() {
        if (!undoable() || !session.reopen() || !session.withdraw()) return false;
        delivery.poll(GetTickCount64());
        return ends();
    }
    bool result(Outcome outcome, Barrier barrier = Barrier::none) const {
        const auto& last = delivery.last();
        const bool ok = last && last->outcome == outcome && last->barrier == barrier && last->sent == Sent::no;
        if (!ok && last) std::fprintf(stderr, "resultado %d, motivo %d\n", static_cast<int>(last->outcome), static_cast<int>(last->barrier));
        return ok;
    }
    // Um envio, com o que chegou ao outro lado.
    bool mailed_as(std::wstring_view line, Sent sent, Barrier barrier = Barrier::none) {
        const auto& last = delivery.last();
        const auto got = child.text(mailed);
        const bool ok = last && last->outcome == Outcome::inserted && last->sent == sent && last->barrier == barrier && got == line;
        if (!ok && last) std::fprintf(stderr, "resultado %d, envio %d, motivo %d, chegou %ls\n", static_cast<int>(last->outcome), static_cast<int>(last->sent), static_cast<int>(last->barrier), got.c_str());
        return ok;
    }
    bool returned() { return until([&] { return !target.lending(); }); }
};

const std::wstring samples[]{L"Texto inventado", L"Ação, coração e três pães \xD83D\xDE00 fim", L"linha um\nlinha dois\n\nlinha quatro"};

bool copy_formats(const std::vector<std::pair<UINT, std::string>>& items) {
    static const auto owner = CreateWindowExW(0, L"STATIC", L"", 0, 0, 0, 0, 0, HWND_MESSAGE, nullptr, nullptr, nullptr);
    if (!OpenClipboard(owner)) return false;
    EmptyClipboard();
    for (const auto& [format, data] : items) {
        const auto memory = GlobalAlloc(GMEM_MOVEABLE, data.size());
        memcpy(GlobalLock(memory), data.data(), data.size());
        GlobalUnlock(memory);
        SetClipboardData(format, memory);
    }
    return CloseClipboard();
}
bool marked() {
    return IsClipboardFormatAvailable(RegisterClipboardFormatW(L"ExcludeClipboardContentFromMonitorProcessing")) &&
        IsClipboardFormatAvailable(RegisterClipboardFormatW(L"CanIncludeInClipboardHistory")) && IsClipboardFormatAvailable(RegisterClipboardFormatW(L"CanUploadToCloudClipboard"));
}
// Texto, texto formatado, imagem e arquivos, como cada programa os copia.
std::vector<std::vector<std::pair<UINT, std::string>>> contents() {
    const auto wide = [](std::wstring_view text) { return std::string(reinterpret_cast<const char*>(text.data()), text.size() * 2) + std::string(2, '\0'); };
    BITMAPINFOHEADER head{sizeof(head), 4, 4, 1, 32, BI_RGB};
    std::string picture(reinterpret_cast<const char*>(&head), sizeof(head));
    for (int i = 0; i < 64; ++i) picture += static_cast<char>(i * 3);
    DROPFILES drop{sizeof(drop), {}, FALSE, TRUE};
    auto files = std::string(reinterpret_cast<const char*>(&drop), sizeof(drop)) + wide(L"C:\\inventado\\um.txt") + std::string(2, '\0');
    return {{{CF_UNICODETEXT, wide(L"o que a pessoa copiou")}},
            {{CF_UNICODETEXT, wide(L"negrito")}, {RegisterClipboardFormatW(L"HTML Format"), std::string("Version:0.9 <b>negrito</b>") + '\0'}, {RegisterClipboardFormatW(L"Rich Text Format"), std::string("{\\rtf1 \\b negrito}") + '\0'}},
            {{CF_DIB, picture}}, {{CF_HDROP, files}, {RegisterClipboardFormatW(L"Preferred DropEffect"), std::string("\5\0\0\0", 4)}}, {}};
}

bool matches() {
    const std::wstring text = L"um dois\ntrês";
    const auto ok = [&](std::wstring_view before, std::wstring_view after, std::optional<std::wstring> chosen = L"") { return arrived(before, after, text, chosen); };
    CHECK(ok(L"", text) && ok(L"", L"um dois\r\ntrês\r\n") && ok(L"", L"um dois três") && ok(L"", L"um dois\n\ntrês") && ok(L"", L"um doistrês"));
    CHECK(ok(L"antes depois", L"antes um dois\ntrêsdepois") && ok(L"antes ", L"antes " + text) && ok(L" depois", text + L" depois"));
    // Sobre uma seleção, conhecida ou não.
    CHECK(ok(L"antes velho depois", L"antes " + text + L" depois", L"velho") && ok(L"antes velho depois", L"antes " + text + L" depois", std::nullopt));
    CHECK(!ok(L"antes velho depois", L"antes " + text + L" depois", L"") && !ok(L"antes velho depois", L"antes " + text, L"velho"));
    // Algo sumiu, mas o texto que está ali é o que já estava.
    CHECK(!ok(text + L" resto", text, std::nullopt) && !ok(text + L" resto", text, L" resto") && !ok(L"a" + text + L"b", L"a" + text, std::nullopt));
    CHECK(!ok(L"antes velho depois", L"antes " + text + text + L" depois", std::nullopt) && !ok(L"velho", text + text, std::nullopt));
    CHECK(!ok(L"antes velho depois", L"antes velho" + text + L" depois", L"velho") && !ok(L"antes velho depois", text + L" velho depois", L"velho"));
    // Um texto de ajuda some quando o campo recebe algo.
    CHECK(ok(L"Pesquisar", text, std::nullopt));
    // Repetido, ausente, cortado, trocado ou já presente antes.
    CHECK(!ok(L"", text + text) && !ok(L"", L"") && !ok(L"", L"um dois") && !ok(L"", L"um três\ndois") && !ok(text, text) && !ok(text, text + text + text));
    CHECK(ok(text, text + text) && !ok(text, text + L"!") && !ok(L"abc", L"") && !ok(L"", L"Um dois\ntrês") && !ok(L"", L"um  dois\ntrês"));
    CHECK(arrived(L"aaa", L"aaaa", L"a", L"") && !arrived(L"aaa", L"aaaaa", L"a", L"") && !arrived(L"aaa", L"aaa", L"a", L"a"));
    return true;
}

bool message() {
    Bench bench;
    CHECK(bench.child.window && copy_formats(contents()[0]));
    const auto sequence = GetClipboardSequenceNumber();
    // Vinte vezes seguidas no cursor, cada uma contada uma única vez.
    std::wstring all;
    CHECK(bench.aim(multi));
    for (int i = 0; i < 20; ++i) {
        const auto& text = samples[i % 3];
        CHECK(bench.aim(multi) && bench.insert(text) && bench.result(Outcome::inserted));
        all += text;
        CHECK(bench.child.text(multi) == all);
    }
    // No meio e sobre uma seleção, com o resto intacto.
    bench.child.set(multi, L"antes velho depois");
    SendMessageW(bench.child.item(multi), EM_SETSEL, 6, 11);
    CHECK(bench.aim(multi) && bench.insert(L"novo") && bench.result(Outcome::inserted) && bench.child.text(multi) == L"antes novo depois");
    SendMessageW(bench.child.item(multi), EM_SETSEL, 0, 0);
    CHECK(bench.aim(multi) && bench.insert(L"Oi, ") && bench.result(Outcome::inserted) && bench.child.text(multi) == L"Oi,antes novo depois");
    CHECK(bench.aim(single) && bench.insert(samples[1]) && bench.result(Outcome::inserted) && bench.child.text(single) == samples[1]);
    // Este caminho não usa teclas nem a área de transferência.
    CHECK(!sends && GetClipboardSequenceNumber() == sequence);
    std::printf("maior espera de quem chama: %.2f ms\n", bench.longest);
    return true;
}

bool paste_path() {
    Bench bench;
    int count = 0;
    std::wstring all;
    for (const auto& content : contents()) {
        CHECK(copy_formats(content));
        const auto before = keep_clipboard();
        CHECK(before.whole);
        for (int i = 0; i < 4; ++i) {
            const auto& text = samples[count % 3];
            CHECK(bench.aim(pasted) && bench.insert(text) && bench.result(Outcome::inserted) && sends == ++count);
            all += text;
            CHECK(bench.child.text(pasted) == all && bench.returned());
            const auto after = keep_clipboard();
            CHECK(same_content(before, after) && (content.empty() ? !CountClipboardFormats() : marked()));
        }
    }
    CHECK(count == 20);
    bench.child.set(pasted, L"antes velho depois");
    SendMessageW(bench.child.item(pasted), EM_SETSEL, 6, 11);
    CHECK(bench.aim(pasted) && bench.insert(L"novo") && bench.result(Outcome::inserted) && bench.child.text(pasted) == L"antes novo depois");
    // Uma barra de uma linha troca a quebra por espaço, e continua sendo o mesmo texto.
    bench.child.set(pasted, L"");
    CHECK(bench.child.ask(mode, spaced) && bench.aim(pasted) && bench.insert(L"um\ndois") && bench.result(Outcome::inserted) && bench.child.text(pasted) == L"um dois");
    std::printf("maior espera de quem chama: %.2f ms\n", bench.longest);
    return true;
}

// Repetido, perdido e cortado nunca viram sucesso, e nada é tentado de novo.
bool blind() {
    Bench bench({3000, 3000, 3000, 5000, 5000, 3000, 1000, 600, 400});
    CHECK(copy_formats(contents()[0]));
    const auto before = keep_clipboard();
    for (const auto wrong : {twice, swallow, cut, missing, later}) {
        sends = 0;
        bench.child.set(pasted, L"");
        CHECK(bench.child.ask(mode, wrong) && bench.aim(pasted) && bench.insert(samples[0]) && bench.result(Outcome::uncertain) && sends == 1);
        // Mesmo sem ninguém ler o texto, a área volta depois do prazo.
        CHECK(bench.returned() && same_content(before, keep_clipboard()));
        // O ditado continua guardado.
        CHECK(bench.session.closed() && bench.session.closed()->draft.editable == narrow(samples[0]));
    }
    // Um terminal não é lido. O texto entra, e o resultado diz que não foi conferido.
    sends = 0;
    bench.child.set(pasted, L"");
    CHECK(bench.child.ask(mode, normal) && bench.aim(pasted));
    const_cast<Destination*>(bench.places.find(bench.serial))->terminal = true;
    CHECK(bench.insert(samples[0]) && bench.result(Outcome::uncertain) && sends == 1 && bench.child.text(pasted) == samples[0] && bench.returned());
    // Com quebra de linha, nem isso.
    CHECK(bench.aim(pasted));
    const_cast<Destination*>(bench.places.find(bench.serial))->terminal = true;
    CHECK(bench.insert(samples[2]) && bench.result(Outcome::refused, Barrier::breaks) && sends == 1 && bench.child.text(pasted) == samples[0]);
    return same_content(before, keep_clipboard());
}

// A janela ou o campo muda em cada ponto possível entre a conferência e a escrita.
bool switched() {
    Child elsewhere;
    CHECK(elsewhere.window && elsewhere.ask(focus, pasted));
    for (const int place : {multi, pasted}) {
        int inserted = 0, refused = 0;
        for (int at = 1; at < 200; ++at) {
            Bench bench({200, 200, 3000, 200, 5000, 200, 200, 50, 200});
            sends = 0;
            CHECK(copy_formats(contents()[0]) && bench.aim(place));
            const auto before = keep_clipboard();
            looks = 0;
            // Alterna entre outra janela e outro campo da mesma janela.
            watching = [&](int now) { if (now == at) { if (at % 2) facing = elsewhere.window; else bench.child.ask(focus, other); } };
            const bool ended = bench.insert(samples[0]);
            const bool reached = looks >= at;
            watching = {};
            CHECK(ended && bench.returned());
            const auto outcome = bench.delivery.last()->outcome;
            // Sem ter escrito, nada mudou em nenhum campo. O que foi dito inserido está mesmo lá.
            if (outcome == Outcome::inserted) CHECK(bench.child.text(place) == samples[0]);
            if (outcome == Outcome::refused) CHECK(!sends && bench.child.text(place).empty() && bench.session.current().editable == narrow(samples[0]));
            CHECK(elsewhere.text(pasted).empty() && bench.child.text(other).empty());
            CHECK(same_content(before, keep_clipboard()));
            outcome == Outcome::inserted ? ++inserted : ++refused;
            if (!reached) break;
        }
        std::printf("campo %d: %d recusas e %d insercoes\n", place, refused, inserted);
        CHECK(refused > 3 && inserted);
    }
    return true;
}

bool held() {
    Bench bench({3000, 300, 3000, 5000, 5000, 3000, 5000, 100, 400});
    CHECK(copy_formats(contents()[0]));
    for (const int code : {VK_CONTROL, VK_SHIFT, VK_MENU, VK_LWIN, VK_RWIN}) {
        CHECK(bench.aim(pasted));
        key_down = code;
        const bool ended = bench.insert(samples[0]);
        key_down = 0;
        CHECK(ended && bench.result(Outcome::refused, Barrier::held) && !sends && bench.child.text(pasted).empty());
        bench.session.cancel();
    }
    // Solta a tempo, entra.
    CHECK(bench.aim(pasted));
    key_down = VK_CONTROL;
    bench.start(samples[0]);
    for (const auto end = GetTickCount64() + 60; GetTickCount64() < end; Sleep(1)) bench.step();
    CHECK(bench.delivery.step() == Step::check && !sends);
    key_down = 0;
    CHECK(bench.ends() && bench.result(Outcome::inserted) && bench.child.text(pasted) == samples[0]);
    // Apertada depois da conferência, impede a escrita.
    CHECK(bench.aim(pasted));
    sends = 0;
    watching = [&](int) { if (bench.delivery.step() == Step::write) key_down = VK_SHIFT; };
    const bool ended = bench.insert(samples[0]);
    watching = {};
    key_down = 0;
    CHECK(ended && bench.result(Outcome::refused, Barrier::held) && !sends && bench.returned());
    return true;
}

// Com o editor na frente, o foco volta antes. Se o Windows recusar, nada é escrito.
bool raised() {
    Child editor;
    Bench bench({300, 3000, 3000, 5000, 5000, 3000, 5000, 100, 400});
    CHECK(editor.window && copy_formats(contents()[0]));
    bench.target.editor = [&] { return editor.window; };
    for (const int place : {pasted, multi}) {
        CHECK(bench.aim(place));
        facing = editor.window;
        raises = 0;
        CHECK(bench.insert(samples[0]) && bench.result(Outcome::inserted) && raises == 1 && facing == bench.child.window && bench.child.text(place) == samples[0]);
        CHECK(bench.aim(place));
        facing = editor.window;
        obeys = false;
        sends = 0;
        const bool ended = bench.insert(samples[1]);
        obeys = true;
        facing = bench.child.window;
        CHECK(ended && bench.result(Outcome::refused, Barrier::behind) && !sends && bench.child.text(place) == samples[0]);
    }
    // Outra janela na frente é da pessoa. Ela não é trocada.
    CHECK(bench.aim(multi));
    Child third;
    facing = third.window;
    raises = 0;
    CHECK(bench.insert(samples[1]) && bench.result(Outcome::refused, Barrier::changed) && !raises && bench.child.text(multi) == samples[0]);
    return true;
}

bool refused() {
    Bench bench({3000, 3000, 200, 300, 5000, 3000, 5000, 100, 400});
    CHECK(copy_formats(contents()[0]));
    const auto sequence = GetClipboardSequenceNumber();
    CHECK(bench.aim(secret) && bench.insert(samples[0]) && bench.result(Outcome::refused, Barrier::secret) && bench.child.text(secret).empty());
    CHECK(bench.aim(fixed) && bench.insert(samples[0]) && bench.result(Outcome::refused, Barrier::unsupported) && bench.child.text(fixed).empty());
    // Texto além da largura derrubaria o programa dono do campo, por defeito do próprio Windows.
    CHECK(bench.aim(brittle));
    for (int i = 0; i < 3; ++i) CHECK(bench.insert(samples[0]) && bench.result(Outcome::refused, Barrier::unsupported) && bench.child.text(brittle).empty());
    // O foco passou para a senha depois da última conferência.
    for (const int place : {multi, pasted}) {
        CHECK(bench.aim(place) && bench.child.ask(focus, secret));
        CHECK(bench.insert(samples[0]) && bench.result(Outcome::refused, Barrier::secret) && bench.child.text(secret).empty() && bench.child.text(place).empty());
    }
    CHECK(bench.aim(multi) && bench.child.ask(focus, single) && bench.insert(samples[0]) && bench.result(Outcome::refused, Barrier::changed) && bench.child.text(single).empty());
    CHECK(bench.aim(multi));
    bench.child.freeze(true);
    const bool ended = bench.insert(samples[0]);
    bench.child.freeze(false);
    CHECK(ended && bench.result(Outcome::refused, Barrier::unresponsive) && bench.child.text(multi).empty());
    CHECK(bench.aim(multi));
    bench.child.end();
    CHECK(bench.insert(samples[0]) && bench.delivery.last()->outcome == Outcome::refused && !sends && GetClipboardSequenceNumber() == sequence);
    return true;
}

// Este processo desce de nível depois de conhecer o destino, que passa a ser o de um administrador.
bool elevated() {
    Bench bench;
    CHECK(bench.aim(multi));
    HANDLE token{};
    CHECK(OpenProcessToken(GetCurrentProcess(), TOKEN_ADJUST_DEFAULT | TOKEN_QUERY, &token));
    SID_IDENTIFIER_AUTHORITY authority = SECURITY_MANDATORY_LABEL_AUTHORITY;
    TOKEN_MANDATORY_LABEL label{};
    label.Label.Attributes = SE_GROUP_INTEGRITY;
    CHECK(AllocateAndInitializeSid(&authority, 1, SECURITY_MANDATORY_LOW_RID, 0, 0, 0, 0, 0, 0, 0, &label.Label.Sid));
    CHECK(SetTokenInformation(token, TokenIntegrityLevel, &label, sizeof(label) + GetLengthSid(label.Label.Sid)));
    FreeSid(label.Label.Sid);
    CloseHandle(token);
    CHECK(bench.insert(samples[0]) && bench.result(Outcome::refused, Barrier::elevated) && !sends);
    return true;
}

// O que não pode voltar igual impede o uso da área.
bool clipboard() {
    Bench bench;
    static const auto owner = CreateWindowExW(0, L"STATIC", L"", 0, 0, 0, 0, 0, HWND_MESSAGE, nullptr, nullptr, nullptr);
    for (const UINT format : {UINT{CF_PRIVATEFIRST}, UINT{CF_BITMAP}, UINT{CF_OWNERDISPLAY}}) {
        CHECK(OpenClipboard(owner) && EmptyClipboard());
        const auto data = format == CF_BITMAP ? static_cast<HANDLE>(CreateBitmap(2, 2, 1, 32, nullptr)) : format == CF_OWNERDISPLAY ? nullptr : GlobalAlloc(GMEM_MOVEABLE, 4);
        SetClipboardData(format, data);
        CloseClipboard();
        if (format == CF_BITMAP && keep_clipboard().whole) { std::puts("o Windows converte a imagem"); continue; }
        const auto sequence = GetClipboardSequenceNumber();
        CHECK(bench.aim(pasted) && bench.insert(samples[0]) && bench.result(Outcome::refused, Barrier::clipboard));
        CHECK(!sends && GetClipboardSequenceNumber() == sequence && bench.child.text(pasted).empty());
        // A escrita direta não depende dela.
        bench.child.set(multi, L"");
        CHECK(bench.aim(multi) && bench.insert(samples[0]) && bench.result(Outcome::inserted) && GetClipboardSequenceNumber() == sequence);
    }
    // Outro programa segura a área.
    CHECK(copy_formats(contents()[0]) && bench.aim(pasted));
    CHECK(bench.child.ask(grab, 1));
    const bool ended = bench.insert(samples[0]);
    CHECK(bench.child.ask(grab, 0) && ended && bench.result(Outcome::refused, Barrier::clipboard) && !sends && bench.child.text(pasted).empty());
    return true;
}

// O que a pessoa copia no meio da entrega prevalece.
bool copied() {
    Bench bench;
    const auto mine = contents()[1];
    // Entre guardar a área e oferecer o texto.
    CHECK(copy_formats(contents()[0]) && bench.aim(pasted));
    bench.start(samples[0]);
    while (bench.delivery.step() == Step::check) {
        // A resposta de check fica pronta antes de ser recolhida.
        Sleep(300);
        CHECK(copy_formats(mine));
        const auto now = keep_clipboard();
        CHECK(bench.ends());
        if (bench.delivery.last()->outcome == Outcome::refused) CHECK(bench.result(Outcome::refused, Barrier::clipboard) && !sends && bench.child.text(pasted).empty());
        CHECK(bench.returned() && same_content(now, keep_clipboard()));
    }
    // Logo depois de colar, com o texto ainda emprestado.
    CHECK(copy_formats(contents()[0]) && bench.child.ask(mode, swallow) && bench.aim(pasted));
    sends = 0;
    bench.start(samples[0]);
    CHECK(bench.until([&] { return sends == 1 && bench.delivery.step() == Step::verify; }));
    for (int i = 0; i < 50; ++i) { bench.step(); Sleep(2); }
    CHECK(bench.target.lending() && marked() && copy_formats(mine));
    const auto now = keep_clipboard();
    CHECK(bench.ends() && bench.result(Outcome::uncertain) && bench.returned() && same_content(now, keep_clipboard()));
    // Uma cópia entre a última conferência e a devolução.
    Board board;
    const auto old = keep_clipboard();
    CHECK(board.offer(L"emprestado", old.sequence) && marked() && copy_formats(contents()[0]));
    const auto latest = keep_clipboard();
    CHECK(board.give_back(old) && same_content(latest, keep_clipboard()));
    return true;
}

// O Windows Terminal lê a área sem dizer quem é.
bool unnamed() {
    Bench bench({3000, 3000, 3000, 5000, 5000, 3000, 300, 100, 60000, 700, 20000});
    CHECK(copy_formats(contents()[0]) && bench.child.ask(mode, nameless));
    const auto before = keep_clipboard();
    // Duas seguidas: a segunda espera a área voltar, em vez de ser recusada.
    for (int i = 1; i < 3; ++i) CHECK(bench.aim(pasted) && bench.insert(samples[0]) && bench.result(Outcome::inserted) && sends == i);
    CHECK(bench.returned() && same_content(before, keep_clipboard()));
    // Aqui a leitura do campo não confirma nada, então só resta o sinal sem nome.
    CHECK(bench.child.ask(mode, unread) && bench.aim(pasted) && bench.insert(samples[0]) && bench.result(Outcome::uncertain));
    CHECK(bench.aim(pasted) && bench.insert(samples[0]) && bench.result(Outcome::uncertain) && bench.returned() && same_content(before, keep_clipboard()));
    CHECK(bench.aim(pasted));
    SendMessageW(bench.child.window, answers, 0, 0);
    CHECK(bench.insert(samples[0]) && bench.result(Outcome::uncertain) && bench.returned() && same_content(before, keep_clipboard()));
    // Uma resposta só poderia ter passado na frente da tecla de colar.
    CHECK(SendMessageW(bench.child.window, answers, 0, 0) >= 2);
    // Outro programa leu sem se identificar, e o destino está travado com a tecla na fila.
    CHECK(bench.child.ask(mode, normal) && bench.child.ask(focus, other) && bench.aim(other));
    stalled = bench.child.info.hThread;
    CHECK(bench.insert(samples[1]) && bench.result(Outcome::uncertain) && bench.target.lending());
    std::atomic<int> got = 0;
    std::thread other_reader([&] {
        if (!OpenClipboard(nullptr)) { got = -1; return; }
        got = GetClipboardData(CF_UNICODETEXT) ? 1 : -1;
        CloseClipboard();
    });
    const bool read = bench.until([&] { return got != 0; });
    other_reader.join();
    CHECK(read && got == 1);
    for (const auto end = GetTickCount64() + 1800; GetTickCount64() < end; Sleep(2)) bench.step();
    CHECK(bench.target.lending());
    ResumeThread(bench.child.info.hThread);
    CHECK(bench.returned() && same_content(before, keep_clipboard()) && bench.child.text(other) == samples[1]);
    return true;
}

// O destino trava logo depois de receber a tecla. Ele ainda vai buscar o texto, e a área espera por ele.
bool frozen() {
    Bench bench({3000, 3000, 200, 5000, 300, 300, 300, 50, 20000}, 2000);
    CHECK(copy_formats(contents()[0]) && bench.aim(pasted));
    const auto before = keep_clipboard();
    static HANDLE thread;
    thread = bench.child.info.hThread;
    watching = [&](int) { if (sends && !key_down) { key_down = 1; SuspendThread(thread); } };
    bench.start(samples[0]);
    CHECK(bench.until([&] { if (sends && !key_down) { key_down = 1; SuspendThread(thread); } return !bench.delivery.step(); }));
    watching = {};
    CHECK(bench.delivery.last()->outcome == Outcome::uncertain);
    CHECK(bench.target.lending());
    key_down = 0;
    ResumeThread(thread);
    CHECK(bench.returned() && same_content(before, keep_clipboard()));
    // O que chegou foi o texto, nunca o que estava copiado.
    CHECK(bench.child.text(pasted) == samples[0]);
    std::printf("maior espera de quem chama: %.2f ms\n", bench.longest);
    return true;
}

// Cancelar antes de escrever garante que nada entra depois.
bool cancel() {
    int stopped = 0, written = 0;
    for (int wait = 0; wait < 48; wait += 6) for (const int place : {multi, pasted}) {
        Bench bench;
        sends = 0;
        CHECK(copy_formats(contents()[0]) && bench.aim(place));
        const auto before = keep_clipboard();
        bench.start(samples[0]);
        for (const auto end = GetTickCount64() + wait; GetTickCount64() < end; Sleep(1)) bench.step();
        const bool out = bench.delivery.step() && bench.delivery.cancel(GetTickCount64());
        if (out) CHECK(bench.result(Outcome::refused, Barrier::cancelled));
        CHECK(bench.ends() && bench.returned());
        for (int i = 0; i < 30; ++i) { bench.step(); Sleep(2); }
        CHECK(out ? !sends && bench.child.text(place).empty() : bench.child.text(place) == samples[0]);
        CHECK(same_content(before, keep_clipboard()));
        ++(out ? stopped : written);
    }
    std::printf("cancelados %d, escritos %d\n", stopped, written);
    return stopped > 0;
}

// A entrega é encerrada em cada consulta da janela da frente, inclusive a última antes de escrever. Nada pode entrar depois.
bool halted() {
    static std::atomic<int> stop_at, seen, reached, go;
    static DWORD caller;
    caller = GetCurrentThreadId();
    int caught = 0;
    for (const int place : {multi, pasted}) for (stop_at = 1; stop_at < 20; ++stop_at) {
        Bench bench;
        sends = 0;
        CHECK(copy_formats(contents()[0]) && bench.aim(place));
        const auto before = keep_clipboard();
        seen = reached = go = 0;
        watching = [](int) {
            if (GetCurrentThreadId() == caller || ++seen != stop_at) return;
            reached = 1;
            while (!go) Sleep(1);
        };
        bench.start(samples[0]);
        CHECK(bench.until([&] { return reached || !bench.delivery.step(); }));
        const bool out = reached != 0;
        if (out) bench.delivery.suspend(GetTickCount64());
        go = 1;
        CHECK(bench.ends() && bench.returned());
        for (int i = 0; i < 40; ++i) { bench.step(); Sleep(2); }
        watching = {};
        if (!out) { CHECK(bench.result(Outcome::inserted)); break; }
        CHECK(!sends && bench.child.text(place).empty() && same_content(before, keep_clipboard()));
        ++caught;
    }
    std::printf("encerrados: %d\n", caught);
    return caught >= 8;
}

bool copy() {
    Bench bench;
    CHECK(copy_formats(contents()[0]) && bench.aim(secret));
    // Copiar vale na mesma chamada, sem depender do destino, e fica para a pessoa colar.
    bench.start(samples[2], Act::copy);
    CHECK(bench.result(Outcome::copied) && marked() && !bench.target.lending());
    auto text = paste_text(nullptr);
    CHECK(text);
    std::erase(*text, L'\r');
    CHECK(*text == samples[2] && !sends && bench.child.text(secret).empty());
    // A inserção seguinte devolve o que foi copiado aqui.
    const auto before = keep_clipboard();
    CHECK(bench.aim(pasted) && bench.insert(samples[0]) && bench.result(Outcome::inserted) && bench.returned() && same_content(before, keep_clipboard()));
    return true;
}
// O texto sai, o resto do campo fica igual, e o ditado volta como rascunho.
bool undo() {
    Bench bench;
    CHECK(copy_formats(contents()[0]));
    for (const int place : {multi, pasted}) for (const std::wstring around : {L"", L"antes 😀|depois", L"um dois\ntrês|\nquatro"}) for (const auto& text : samples) {
        const auto cut = around.find(L'|');
        auto whole = around;
        if (cut != around.npos) whole.erase(cut, 1);
        std::wstring lines;
        for (const auto c : whole) { if (c == L'\n') lines += L'\r'; lines += c; }
        bench.child.set(place, lines.c_str());
        const auto at = cut == around.npos ? 0 : cut + std::count(whole.begin(), whole.begin() + cut, L'\n');
        SendMessageW(bench.child.item(place), EM_SETSEL, at, at);
        CHECK(bench.aim(place) && bench.insert(text) && bench.result(Outcome::inserted));
        const auto full = bench.child.text(place);
        CHECK(full != whole);
        // A pessoa pode mover o cursor e escrever depois do trecho.
        SendMessageW(bench.child.item(place), EM_SETSEL, 0, 1);
        CHECK(bench.returned());
        // Desfazer não passa pela área de transferência.
        const auto sequence = GetClipboardSequenceNumber();
        CHECK(bench.undo() && bench.result(Outcome::undone) && bench.child.text(place) == whole && GetClipboardSequenceNumber() == sequence);
        CHECK(bench.session.current().editable == narrow(text) && !bench.session.current().delivered && !bench.session.closed());
        // Uma vez só.
        CHECK(!bench.undoable() && !bench.session.withdraw());
        // E pode ser inserido de novo.
        CHECK(bench.insert(text) && bench.result(Outcome::inserted) && bench.child.text(place) != whole);
    }
    CHECK(bench.returned());
    // Só emojis, em que contar letras e contar passos dá diferente.
    for (const int place : {multi, pasted}) {
        bench.child.set(place, L"😀😀😀😀");
        SendMessageW(bench.child.item(place), EM_SETSEL, 4, 4);
        CHECK(bench.aim(place) && bench.insert(L"🎉🎉🎉") && bench.result(Outcome::inserted) && bench.undo() && bench.result(Outcome::undone) && bench.child.text(place) == L"😀😀😀😀");
    }
    // O que foi escrito depois do trecho continua lá.
    for (const int place : {multi, pasted}) {
        bench.child.set(place, L"");
        CHECK(bench.aim(place) && bench.insert(samples[1]) && bench.result(Outcome::inserted));
        const auto now = bench.child.text(place) + L" e mais";
        bench.child.set(place, now.c_str());
        CHECK(bench.undo() && bench.result(Outcome::undone) && bench.child.text(place) == L" e mais");
    }
    // Com outra janela na frente, a do destino volta, porque a pessoa pediu.
    Child other_window;
    CHECK(bench.aim(multi) && bench.insert(samples[0]) && bench.result(Outcome::inserted));
    facing = other_window.window;
    raises = 0;
    CHECK(bench.undo() && bench.result(Outcome::undone) && raises == 1 && facing == bench.child.window && other_window.text(multi).empty());
    CHECK(bench.returned());
    std::printf("maior espera de quem chama: %.2f ms\n", bench.longest);
    return true;
}

// Diferente, fora do lugar ou inalcançável: nada é apagado, e o motivo volta.
bool kept() {
    Bench bench({300, 300, 200, 400, 5000, 3000, 700, 100, 400});
    CHECK(copy_formats(contents()[0]));
    const auto put = [&](int place, const wchar_t* before = L"") {
        bench.child.set(place, before);
        SendMessageW(bench.child.item(place), EM_SETSEL, 1000, 1000);
        return bench.aim(place) && bench.insert(L"um texto") && bench.result(Outcome::inserted);
    };
    const auto refused = [&](int place, Barrier barrier, std::wstring_view left) {
        const int before = sends;
        const bool ok = bench.undo() && bench.result(Outcome::refused, barrier) && sends == before && bench.child.text(place) == left;
        return ok && bench.session.current().editable == "um texto" && bench.session.current().delivered;
    };
    for (const int place : {multi, pasted}) {
        // Mudou por dentro, andou, saiu ou ganhou uma quebra.
        for (const wchar_t* now : {L"um Texto", L"um  texto", L"xum texto", L"", L"um\r\n texto", L"um text", L"outra coisa qualquer"}) {
            CHECK(put(place));
            bench.child.set(place, now);
            auto left = std::wstring(now);
            std::erase(left, L'\r');
            CHECK(refused(place, Barrier::edited, left));
        }
        // Continua lá, igual, mas em outro lugar. E outra cópia igual não serve.
        CHECK(put(place, L"abc "));
        bench.child.set(place, L"ab um texto");
        CHECK(refused(place, Barrier::edited, L"ab um texto"));
        // Outro campo da mesma janela, mesmo com o mesmo texto.
        bench.child.set(other, L"um texto");
        CHECK(put(place) && bench.child.ask(focus, other) && refused(place, Barrier::changed, L"um texto") && bench.child.text(other) == L"um texto");
        CHECK(put(place) && bench.child.ask(focus, secret) && refused(place, Barrier::secret, L"um texto"));
        // Tecla presa.
        CHECK(put(place));
        key_down = VK_SHIFT;
        const bool held_back = refused(place, Barrier::held, L"um texto");
        key_down = 0;
        CHECK(held_back);
        // O Windows não traz a janela.
        CHECK(put(place));
        facing = nullptr;
        obeys = false;
        const bool behind = refused(place, Barrier::behind, L"um texto");
        obeys = true;
        facing = bench.child.window;
        CHECK(behind);
        // Travado.
        CHECK(put(place) && bench.undoable() && bench.session.reopen() && bench.session.withdraw());
        bench.child.freeze(true);
        const bool ended = bench.ends();
        bench.child.freeze(false);
        CHECK(ended && bench.result(Outcome::refused, Barrier::unresponsive) && bench.child.text(place) == L"um texto");
        // Sobre uma seleção, apagar não devolveria o que saiu. O desfazer nem é oferecido.
        for (const wchar_t* old : {L"antes velho", L"antes\r\n"}) {
            bench.child.set(place, old);
            SendMessageW(bench.child.item(place), EM_SETSEL, 5, 100);
            CHECK(bench.aim(place) && bench.insert(L"um texto") && bench.result(Outcome::inserted) && !bench.undoable());
        }
    }
    // A seleção da pessoa não muda quando o pedido para depois de marcar o trecho.
    CHECK(put(multi));
    SendMessageW(bench.child.item(multi), EM_SETSEL, 1, 3);
    static std::atomic<bool> pressed;
    pressed = false;
    watching = [&](int) {
        if (!pressed && LOWORD(SendMessageW(bench.child.item(multi), EM_GETSEL, 0, 0)) == 0) { pressed = true; key_down = VK_SHIFT; }
    };
    const bool stopped = refused(multi, Barrier::held, L"um texto");
    watching = {};
    key_down = 0;
    CHECK(stopped && pressed && SendMessageW(bench.child.item(multi), EM_GETSEL, 0, 0) == MAKELRESULT(1, 3));
    // A tecla não fez efeito, ou fez mais do que devia. Nunca vira desfeito.
    for (const auto wrong : {deaf, greedy}) {
        CHECK(bench.child.ask(mode, normal) && put(pasted, L"abc ") && bench.child.ask(mode, wrong));
        CHECK(bench.undo() && bench.result(Outcome::uncertain, Barrier::unresponsive) && bench.session.current().editable == "um texto");
        CHECK(bench.session.current().delivered && bench.session.current().delivered->outcome == Outcome::uncertain && !bench.session.withdraw());
    }
    CHECK(bench.child.ask(mode, normal));
    // Copiado, sem conferência ou esquecido não se desfaz.
    CHECK(bench.aim(multi));
    bench.start(L"um texto", Act::copy);
    CHECK(bench.result(Outcome::copied) && !bench.undoable());
    CHECK(put(multi) && bench.undoable());
    bench.delivery.forget();
    CHECK(!bench.undoable());
    // Fechado.
    CHECK(put(multi) && bench.undoable());
    bench.child.end();
    CHECK(bench.undo() && bench.delivery.last()->outcome == Outcome::refused && bench.session.current().editable == "um texto");
    return bench.returned();
}

// A janela ou o campo muda, ou o pedido é encerrado, em cada consulta da janela da frente. Só o trecho pode sair, e só dito como desfeito.
bool raced(int way) {
    static std::atomic<int> seen, reached, go;
    static DWORD caller;
    caller = GetCurrentThreadId();
    Child elsewhere;
    CHECK(elsewhere.window && elsewhere.ask(focus, pasted));
    elsewhere.set(pasted, L"um texto");
    int stayed = 0, gone = 0;
    for (const int place : {multi, pasted}) for (int at = 1; at < 30; ++at) {
        Bench bench({200, 200, 3000, 200, 5000, 3000, 300, 50, 200});
        bench.child.set(place, L"fica ");
        SendMessageW(bench.child.item(place), EM_SETSEL, 100, 100);
        bench.child.set(other, L"fica um texto");
        CHECK(copy_formats(contents()[0]) && bench.aim(place) && bench.insert(L"um texto") && bench.result(Outcome::inserted) && bench.returned());
        CHECK(bench.undoable() && bench.session.reopen() && bench.session.withdraw());
        seen = reached = go = 0;
        watching = [&](int) {
            if (GetCurrentThreadId() == caller || ++seen != at) return;
            reached = 1;
            if (way == 0) facing = elsewhere.window;
            else if (way == 1) bench.child.ask(focus, other);
            else while (!go) Sleep(1);
        };
        bench.delivery.poll(GetTickCount64());
        CHECK(bench.until([&] { return reached || !bench.delivery.step(); }));
        // Outra consulta pode chegar depois do fim. Ela não conta.
        const bool within = reached && (way != 2 || bench.delivery.step());
        if (way == 2 && within) bench.delivery.suspend(GetTickCount64());
        go = 1;
        CHECK(bench.ends());
        for (int i = 0; i < 20; ++i) { bench.step(); Sleep(2); }
        watching = {};
        const auto left = bench.child.text(place);
        const auto outcome = bench.delivery.last()->outcome;
        CHECK(left == L"fica " || left == L"fica um texto");
        if (outcome == Outcome::undone) CHECK(left == L"fica ");
        if (outcome == Outcome::refused || (way == 2 && within)) CHECK(left == L"fica um texto");
        CHECK(elsewhere.text(pasted) == L"um texto" && bench.child.text(other) == L"fica um texto" && bench.session.current().editable == "um texto");
        ++(left == L"fica " ? gone : stayed);
        if (!within) break;
    }
    std::printf("ficaram %d, sairam %d\n", stayed, gone);
    return stayed > 4 && gone;
}

// Cada texto conferido sai uma vez, com a tecla pedida, por mais que se confirme.
bool send() {
    Bench bench;
    CHECK(bench.child.ask(reveal) && copy_formats(contents()[0]));
    std::wstring all;
    int number = 0;
    // Na ordem de SendKey. Cada tecla vale dois dígitos: Ctrl 17, Alt 18 e Shift 16.
    constexpr int codes[]{0, 17, 18, 1718, 16, 1716, 1816, 171816};
    for (const int place : {single, multi, pasted}) for (unsigned at = 0; at < send_key_count; ++at) {
        const auto key = static_cast<SendKey>(at);
        const auto text = L"mensagem " + std::to_wstring(++number);
        bench.pledge.key = key;
        CHECK(bench.aim(place));
        bench.start(text, Act::send);
        for (int i = 0; i < 5; ++i) bench.session.confirm(GetTickCount64());
        all += std::to_wstring(place) + L":" + std::to_wstring(codes[at]) + L":" + text + L";";
        CHECK(bench.ends() && bench.returned() && bench.mailed_as(all, Sent::yes) && enters == number && bench.child.text(place).empty() && !bench.undoable());
    }
    // O que já estava no campo vai junto, como iria se a pessoa apertasse a tecla.
    bench.child.set(pasted, L"antes ");
    SendMessageW(bench.child.item(pasted), EM_SETSEL, 6, 6);
    bench.pledge.key = SendKey::enter;
    CHECK(bench.aim(pasted) && bench.insert(L"depois", Act::send) && bench.mailed_as(all += L"105:0:antes depois;", Sent::yes));
    // Repetido, trocado, sumido ou sem como ler, ele não é conferido e nada sai.
    Bench crooked({3000, 3000, 3000, 5000, 5000, 1000, 1000, 400, 400});
    for (const int way : {twice, swallow, cut, later}) {
        CHECK(crooked.child.ask(reveal) && crooked.child.ask(mode, way) && crooked.aim(pasted) && crooked.insert(L"torto", Act::send));
        CHECK(crooked.result(Outcome::uncertain) && crooked.returned() && crooked.child.text(mailed).empty() && enters == number + 1);
        crooked.child.set(pasted, L"");
    }
    return true;
}

// Sem uma das condições, o texto fica no campo e a tecla não sai.
bool send_kept() {
    Bench bench({3000, 300, 3000, 1000, 5000, 3000, 5000, 100, 400});
    CHECK(bench.child.ask(reveal) && copy_formats(contents()[0]));
    const auto stays = [&](Barrier barrier) {
        const bool ok = bench.ends() && bench.returned() && bench.mailed_as(L"", Sent::no, barrier) && !enters && bench.child.text(pasted) == L"um texto";
        key_down = 0;
        bench.child.set(pasted, L"");
        return ok;
    };
    // A ação não foi vista antes de confirmar.
    bench.pledge.hold = Barrier::unseen;
    CHECK(bench.aim(pasted));
    bench.start(L"um texto", Act::send);
    CHECK(stays(Barrier::unseen));
    bench.pledge.hold = Barrier::none;
    // Uma tecla presa, qualquer que seja, depois de o texto entrar.
    for (const int code : {VK_SHIFT, VK_CONTROL, VK_LWIN, static_cast<int>('A'), VK_SPACE, VK_RETURN, VK_F13}) {
        CHECK(bench.aim(pasted));
        bench.start(L"um texto", Act::send);
        CHECK(bench.until([&] { return bench.delivery.step() == Step::verify; }));
        key_down = code;
        CHECK(stays(Barrier::held));
    }
    // Uma tecla ou um clique rápido, já solto. A troca de aba que ele pediu pode ainda não ter acontecido.
    for (const int code : {VK_TAB, VK_LBUTTON, VK_RBUTTON}) {
        CHECK(bench.aim(pasted));
        bench.start(L"um texto", Act::send);
        CHECK(bench.until([&] { return bench.delivery.step() == Step::verify; }));
        tapped = code;
        CHECK(stays(Barrier::held));
    }
    // Uma letra digitada entre as duas leituras não foi conferida.
    {
        Bench slow({3000, 3000, 3000, 5000, 5000, 3000, 5000, 1500, 400});
        CHECK(slow.child.ask(reveal) && slow.aim(pasted));
        slow.start(L"um texto", Act::send);
        CHECK(slow.until([&] { return slow.child.text(pasted) == L"um texto"; }));
        for (const auto end = GetTickCount64() + 700; GetTickCount64() < end; Sleep(2)) slow.step();
        SendMessageW(slow.child.item(pasted), WM_CHAR, L'!', 0);
        CHECK(slow.ends() && slow.returned() && slow.mailed_as(L"", Sent::no, Barrier::edited) && !enters && slow.child.text(pasted) == L"um texto!");
        facing = bench.child.window;
    }
    // A pessoa cancelou entre conferir e enviar.
    CHECK(bench.aim(pasted));
    bench.start(L"um texto", Act::send);
    CHECK(bench.until([&] { return bench.delivery.step() == Step::verify; }) && bench.delivery.cancel(GetTickCount64()) && stays(Barrier::cancelled));
    // O botão do mouse que confirmou ainda pode estar apertado.
    CHECK(bench.aim(pasted));
    key_down = VK_XBUTTON2;
    CHECK(bench.insert(L"um texto", Act::send) && bench.mailed_as(L"105:0:um texto;", Sent::yes) && enters == 1);
    key_down = 0;
    return true;
}

// O site é o que a pessoa viu, pelo nome exato, ou nada sai.
bool send_site() {
    Bench bench;
    CHECK(bench.child.ask(reveal) && copy_formats(contents()[0]));
    std::wstring all;
    const auto start = [&](int now, const wchar_t* seen) {
        bench.child.ask(address, now);
        bench.child.set(pasted, L"");
        bench.pledge.site = seen;
        if (!bench.aim(pasted)) return false;
        bench.start(L"um texto", Act::send);
        return true;
    };
    CHECK(start(1, L"exemplo.com") && bench.places.find(bench.serial)->site == (Site{L"exemplo.com", false}));
    CHECK(bench.ends() && bench.mailed_as(all += L"105:0:um texto;", Sent::yes));
    for (const auto& [now, seen] : {std::pair{1, L"outro.com"}, {1, L""}, {1, L"exemplo.co"}, {2, L"exemplo.com"}, {3, L"exemplo.com"}, {3, L""}, {0, L"exemplo.com"}}) {
        CHECK(start(now, seen) && bench.ends() && bench.returned() && bench.mailed_as(all, Sent::no, Barrier::site) && bench.child.text(pasted) == L"um texto");
        if (now == 2) CHECK(bench.places.find(bench.serial)->site.name == L"exemplo.com.outro.com");
        if (now == 3) CHECK(bench.places.find(bench.serial)->site == (Site{{}, true}));
        if (!now) CHECK(bench.places.find(bench.serial)->site == Site{});
    }
    // Outra aba muda o nome da janela antes de o foco mudar. Fora de um site, o nome não diz nada.
    for (const int now : {1, 0}) {
        CHECK(start(now, now ? L"exemplo.com" : L"") && bench.until([&] { return bench.delivery.step() == Step::verify; }));
        SetWindowTextW(bench.child.window, now ? L"outra aba" : L"* texto alterado");
        if (!now) all += L"105:0:um texto;";
        CHECK(bench.ends() && bench.returned() && bench.mailed_as(all, now ? Sent::no : Sent::yes, now ? Barrier::changed : Barrier::none));
    }
    // A página troca de endereço com o texto já dentro do campo. No mesmo site, tudo bem.
    for (const int to : {2, 3, 4}) {
        CHECK(start(1, L"exemplo.com") && bench.until([&] { return bench.delivery.step() == Step::verify; }));
        bench.child.ask(address, to);
        if (to == 4) all += L"105:0:um texto;";
        CHECK(bench.ends() && bench.mailed_as(all, to == 4 ? Sent::yes : Sent::no, to == 4 ? Barrier::none : Barrier::site));
    }
    return true;
}

// Com uma lista de sugestões aberta, Enter escolheria um item dela.
bool send_list() {
    Bench bench;
    CHECK(bench.child.ask(reveal) && copy_formats(contents()[0]));
    std::wstring all;
    // Dita pelo próprio campo, dentro ou fora de uma página.
    for (const auto& [place, now, kind] : {std::tuple{pasted, 1, 1}, {pasted, 0, 1}}) {
        bench.child.ask(address, now);
        bench.child.set(place, L"");
        bench.pledge.site = now ? L"exemplo.com" : L"";
        CHECK(bench.aim(place));
        bench.start(L"um texto", Act::send);
        CHECK(bench.until([&] { return bench.delivery.step() == Step::verify; }) && bench.child.ask(list, kind));
        CHECK(bench.ends() && bench.returned() && bench.mailed_as(all, Sent::no, Barrier::list) && bench.child.text(place) == L"um texto");
        // Fechada, o envio volta a valer.
        bench.child.ask(list, 0);
        bench.child.set(place, L"");
        all += std::to_wstring(place) + L":0:um texto;";
        CHECK(bench.aim(place) && bench.insert(L"um texto", Act::send) && bench.returned() && bench.mailed_as(all, Sent::yes));
    }
    return true;
}

// O campo com foco muda logo depois de uma leitura do texto, que continua legível. A tecla só sai antes disso.
bool send_turned() {
    Bench bench;
    CHECK(bench.child.ask(reveal) && copy_formats(contents()[0]));
    int kept_back = 0;
    for (int at = 1; at < 30; ++at) {
        enters = 0;
        bench.child.ask(turn, 0);
        bench.child.set(pasted, L"");
        CHECK(bench.aim(pasted) && bench.child.ask(turn, at));
        CHECK(bench.insert(L"um texto", Act::send) && bench.returned());
        const bool changed = SendMessageW(bench.child.window, turned, 0, 0) == 1;
        CHECK(enters == !changed);
        if (!changed) return kept_back > 3;
        ++kept_back;
    }
    return false;
}

// O Windows recusa a tecla, aceita só uma parte, ou o destino trava com ela a caminho. Nunca há segunda tentativa.
bool send_lost() {
    for (const int way : {0, 1, 2}) {
        Bench bench({3000, 3000, 300, 5000, 300, 3000, 5000, 100, 400});
        enters = 0;
        accepted = way == 2 ? -1 : way;
        bench.pledge.key = SendKey::ctrl_enter;
        CHECK(bench.child.ask(reveal) && copy_formats(contents()[0]) && bench.aim(pasted));
        if (way == 2) choked = bench.child.info.hThread;
        CHECK(bench.insert(L"um texto", Act::send));
        const auto& last = *bench.delivery.last();
        CHECK(last.outcome == Outcome::inserted && enters == 1 && last.sent == (way ? Sent::unsure : Sent::no) && last.barrier == (way == 1 ? Barrier::changed : Barrier::unresponsive));
        if (way == 2) ResumeThread(bench.child.info.hThread);
        for (int i = 0; i < 60; ++i) { bench.step(); Sleep(5); }
        CHECK(enters == 1 && bench.child.text(mailed) == (way ? L"105:17:um texto;" : L"") && bench.child.text(pasted) == (way ? L"" : L"um texto"));
    }
    // Aceita só uma parte de Ctrl, Alt, Shift e Enter: nenhuma tecla fica presa, qualquer que seja a parte.
    for (int part = 1; part < 8; ++part) {
        Bench bench({3000, 3000, 3000, 5000, 5000, 3000, 5000, 100, 400});
        accepted = part;
        stuck_keys.clear();
        bench.pledge.key = SendKey::ctrl_alt_shift_enter;
        CHECK(bench.child.ask(reveal) && copy_formats(contents()[0]) && bench.aim(pasted) && bench.insert(L"um texto", Act::send));
        CHECK(bench.delivery.last()->sent == Sent::unsure && stuck_keys.empty());
    }
    accepted = -1;
    return true;
}

// A janela, o campo ou o texto muda em cada consulta da janela da frente. A tecla nunca vai para outro lugar.
bool send_raced(int way) {
    static std::atomic<int> looked, reached;
    static DWORD caller;
    caller = GetCurrentThreadId();
    Child elsewhere;
    CHECK(elsewhere.window && elsewhere.ask(focus, pasted));
    int kept_back = 0, sent = 0, late = 0;
    // Uma por uma na página, onde há mais o que conferir. No campo clássico, uma a cada três.
    for (const int place : {multi, pasted}) for (int at = 1; at < 40; at += place == multi ? 3 : 1) {
        Bench bench({200, 200, 3000, 200, 5000, 3000, 300, 50, 200});
        enters = 0;
        CHECK(bench.child.ask(reveal) && copy_formats(contents()[0]) && bench.aim(place));
        looked = reached = 0;
        watching = [&](int) {
            if (GetCurrentThreadId() == caller || ++looked != at) return;
            reached = 1;
            if (way == 0) facing = elsewhere.window;
            else if (way == 1) bench.child.ask(focus, other);
            else SendMessageW(bench.child.item(place), WM_CHAR, L'!', 0);
        };
        CHECK(bench.insert(L"um texto", Act::send));
        watching = {};
        for (int i = 0; i < 20; ++i) { bench.step(); Sleep(2); }
        const auto got = bench.child.text(mailed), prefix = std::to_wstring(place) + L":0:";
        const auto& last = *bench.delivery.last();
        CHECK(enters <= 1 && elsewhere.text(mailed).empty() && elsewhere.text(pasted).empty() && bench.child.text(other).empty());
        CHECK((last.sent != Sent::no) == !got.empty() && got.empty() == !enters);
        // Uma letra de antes da escrita vai junto. Depois da última leitura sobra um instante em que outra ainda pode entrar.
        if (!got.empty() && got != prefix + L"um texto;") {
            CHECK(way == 2 && (got == prefix + L"!um texto;" || got == prefix + L"um texto!;"));
            late += got.ends_with(L"!;");
        }
        if (last.sent == Sent::unsure) CHECK(way == 0 && last.barrier == Barrier::changed);
        ++(got.empty() ? kept_back : sent);
        if (!reached) { CHECK(last.sent == Sent::yes); break; }
    }
    std::printf("retidos %d, enviados %d, com letra no fim %d\n", kept_back, sent, late);
    return kept_back > 5 && sent && late <= 2;
}

// Insere na janela dada e fica à espera do fim, para ser encerrado no meio.
bool victim(HWND window) {
    Bench bench;
    facing = window;
    const auto to = reinterpret_cast<Id>(window);
    bench.session.create(to);
    bench.session.focus_changed(to);
    bench.places.follow(bench.serial = bench.session.current().serial, window, true);
    CHECK(bench.until([&] { return bench.places.find(bench.serial)->checked; }));
    bench.start(samples[0]);
    std::puts("começou");
    std::fflush(stdout);
    return bench.ends() && bench.returned();
}
// Encerrado à força em qualquer ponto da entrega, o programa aberto de novo não escreve nada.
bool killed() {
    int before = 0, after = 0;
    wchar_t path[1024]{};
    GetModuleFileNameW(nullptr, path, ARRAYSIZE(path));
    for (const int place : {multi, pasted}) for (int wait = 0; wait < 150; wait += 15) {
        Child target;
        CHECK(copy_formats(contents()[0]) && target.ask(focus, place));
        SECURITY_ATTRIBUTES shared{sizeof(shared), nullptr, TRUE};
        HANDLE read{}, write{};
        CreatePipe(&read, &write, &shared, 0);
        SetHandleInformation(read, HANDLE_FLAG_INHERIT, 0);
        auto line = L"\"" + std::wstring(path) + L"\" victim " + std::to_wstring(reinterpret_cast<ULONG_PTR>(target.window));
        STARTUPINFOW start{sizeof(start)};
        start.dwFlags = STARTF_USESTDHANDLES;
        start.hStdOutput = write;
        start.hStdError = GetStdHandle(STD_ERROR_HANDLE);
        PROCESS_INFORMATION info{};
        CHECK(CreateProcessW(nullptr, line.data(), nullptr, nullptr, TRUE, 0, nullptr, nullptr, &start, &info));
        CloseHandle(write);
        char text[32]{};
        DWORD size = 0;
        const bool began = ReadFile(read, text, sizeof(text) - 1, &size, nullptr) && size;
        Sleep(wait);
        TerminateProcess(info.hProcess, 9);
        WaitForSingleObject(info.hProcess, 5000);
        CloseHandle(info.hThread);
        CloseHandle(info.hProcess);
        CloseHandle(read);
        // O que já estava na fila do destino ainda chega.
        Sleep(60);
        const auto left = target.text(place);
        CHECK(began && (left.empty() || left == samples[0]));
        // Aberto de novo, com o mesmo campo em uso.
        Bench next;
        facing = target.window;
        for (int i = 0; i < 60; ++i) { next.step(); Sleep(2); }
        CHECK(!next.session.closed() && !next.session.order() && !next.delivery.last() && !next.undoable() && target.text(place) == left && !sends);
        ++(left.empty() ? before : after);
    }
    std::printf("encerrado antes de escrever %d, depois %d\n", before, after);
    return before && after;
}
} // namespace

int wmain(int argc, wchar_t** argv) {
    if (argc == 2 && std::wstring_view(argv[1]) == L"fields") return fields();
    if (argc == 2) {
        // Estação própria: nada aqui alcança a área de transferência da pessoa. Todas as threads precisam nascer nela.
        // O Windows dá a mesma estação a todos os testes desta conta, então eles vão um por vez.
        WaitForSingleObject(CreateMutexW(nullptr, FALSE, L"Local\\Enuncy.D5.Area"), INFINITE);
        const auto station = CreateWindowStationW(nullptr, 0, GENERIC_ALL, nullptr);
        if (!station || !SetProcessWindowStation(station)) return 3;
        const auto name = L"Enuncy.Insercao." + std::to_wstring(GetCurrentProcessId());
        const auto desktop = CreateDesktopW(name.c_str(), nullptr, nullptr, 0, GENERIC_ALL, nullptr);
        if (!desktop) return 3;
        wchar_t path[1024]{}, own[128]{};
        GetModuleFileNameW(nullptr, path, ARRAYSIZE(path));
        GetUserObjectInformationW(station, UOI_NAME, own, sizeof(own), nullptr);
        auto line = L"\"" + std::wstring(path) + L"\" run " + argv[1], where = std::wstring(own) + L"\\" + name;
        STARTUPINFOW start{sizeof(start)};
        start.lpDesktop = where.data();
        PROCESS_INFORMATION info{};
        // Se este processo for encerrado, o outro sai junto.
        const auto job = CreateJobObjectW(nullptr, nullptr);
        JOBOBJECT_EXTENDED_LIMIT_INFORMATION limits{};
        limits.BasicLimitInformation.LimitFlags = JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE;
        SetInformationJobObject(job, JobObjectExtendedLimitInformation, &limits, sizeof(limits));
        if (!CreateProcessW(nullptr, line.data(), nullptr, nullptr, TRUE, CREATE_SUSPENDED, nullptr, nullptr, &start, &info)) return 3;
        AssignProcessToJobObject(job, info.hProcess);
        ResumeThread(info.hThread);
        WaitForSingleObject(info.hProcess, INFINITE);
        DWORD code = 3;
        GetExitCodeProcess(info.hProcess, &code);
        return static_cast<int>(code);
    }
    if (argc != 3) return 2;
    // Só na estação do teste. Rodar isto direto usaria a área de transferência da pessoa.
    wchar_t own[128]{};
    GetUserObjectInformationW(GetProcessWindowStation(), UOI_NAME, own, sizeof(own), nullptr);
    if (!_wcsicmp(own, L"WinSta0")) return 4;
    if (std::wstring_view(argv[1]) == L"victim") {
        const bool ok = victim(reinterpret_cast<HWND>(static_cast<ULONG_PTR>(_wcstoui64(argv[2], nullptr, 10))));
        TerminateProcess(GetCurrentProcess(), ok ? 0 : 1);
    }
    const std::pair<std::wstring_view, bool (*)()> scenarios[] = {{L"matches", matches}, {L"message", message}, {L"paste", paste_path},
        {L"switched", switched}, {L"held", held}, {L"raised", raised}, {L"refused", refused}, {L"elevated", elevated}, {L"clipboard", clipboard},
        {L"copied", copied}, {L"unnamed", unnamed}, {L"blind", blind}, {L"frozen", frozen}, {L"cancel", cancel}, {L"halted", halted}, {L"copy", copy},
        {L"undo", undo}, {L"kept", kept}, {L"raced_window", [] { return raced(0); }}, {L"raced_field", [] { return raced(1); }}, {L"raced_end", [] { return raced(2); }}, {L"killed", killed},
        {L"send", send}, {L"send_kept", send_kept}, {L"send_site", send_site}, {L"send_list", send_list}, {L"send_lost", send_lost}, {L"send_turned", send_turned},
        {L"send_raced_window", [] { return send_raced(0); }}, {L"send_raced_field", [] { return send_raced(1); }}, {L"send_raced_text", [] { return send_raced(2); }}};
    for (const auto& [key, scenario] : scenarios) if (key == argv[2]) {
        const bool ok = scenario();
        std::fflush(stdout);
        // Uma consulta presa a um programa travado não pode segurar a saída.
        TerminateProcess(GetCurrentProcess(), ok ? 0 : 1);
    }
    return 2;
}
