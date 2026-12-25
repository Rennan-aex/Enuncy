#include "field.hpp"

#include <algorithm>
#include <filesystem>
#include <string_view>

namespace enuncy::field {
namespace {
DWORD level(HANDLE process) {
    HANDLE token{};
    if (!OpenProcessToken(process, TOKEN_QUERY, &token)) return MAXDWORD;
    alignas(TOKEN_MANDATORY_LABEL) unsigned char data[128]{};
    DWORD size = 0, result = MAXDWORD;
    if (GetTokenInformation(token, TokenIntegrityLevel, data, sizeof(data), &size)) {
        const auto sid = reinterpret_cast<TOKEN_MANDATORY_LABEL*>(data)->Label.Sid;
        result = *GetSidSubAuthority(sid, *GetSidSubAuthorityCount(sid) - 1);
    }
    CloseHandle(token);
    return result;
}

std::wstring describe(const std::wstring& path) {
    DWORD unused = 0;
    std::vector<BYTE> data(GetFileVersionInfoSizeW(path.c_str(), &unused));
    struct Language { WORD language, page; }* languages = nullptr;
    UINT length = 0;
    if (!data.empty() && GetFileVersionInfoW(path.c_str(), 0, static_cast<DWORD>(data.size()), data.data()) &&
        VerQueryValueW(data.data(), L"\\VarFileInfo\\Translation", reinterpret_cast<void**>(&languages), &length) && length >= sizeof(Language)) {
        wchar_t key[64]{};
        swprintf_s(key, L"\\StringFileInfo\\%04x%04x\\FileDescription", languages->language, languages->page);
        wchar_t* name = nullptr;
        if (VerQueryValueW(data.data(), key, reinterpret_cast<void**>(&name), &length) && length > 1 && *name) return name;
    }
    return std::filesystem::path(path).stem().wstring();
}

// Um campo comum de uma linha que não rola: ao receber texto além da largura, o próprio Windows derruba o programa dono dele.
// Vale para a mensagem e para Ctrl+V. Medido em E5.
bool brittle(HWND focus) {
    wchar_t type[16]{};
    RealGetWindowClassW(focus, type, ARRAYSIZE(type));
    return _wcsicmp(type, L"Edit") == 0 && !(GetWindowLongW(focus, GWL_STYLE) & (ES_MULTILINE | ES_AUTOHSCROLL));
}
// Janelas de terminal conhecidas.
bool shell(HWND window) {
    wchar_t type[64]{};
    GetClassNameW(window, type, ARRAYSIZE(type));
    constexpr const wchar_t* shells[]{L"CASCADIA_HOSTING_WINDOW_CLASS", L"ConsoleWindowClass", L"PseudoConsoleWindow", L"mintty",
                                      L"org.wezfurlong.wezterm", L"VirtualConsoleClass", L"PuTTY"};
    return std::ranges::any_of(shells, [&](const wchar_t* known) { return !_wcsicmp(type, known); });
}
std::vector<int> identity(IUIAutomationElement* element) {
    SAFEARRAY* ids{};
    std::vector<int> result;
    if (FAILED(element->GetRuntimeId(&ids)) || !ids) return result;
    long low = 0, high = -1;
    SafeArrayGetLBound(ids, 1, &low);
    SafeArrayGetUBound(ids, 1, &high);
    for (long i = low; i <= high; ++i) { int value = 0; SafeArrayGetElement(ids, &i, &value); result.push_back(value); }
    SafeArrayDestroy(ids);
    return result;
}
// O foco do Windows pode já estar em outra janela.
bool belongs(IUIAutomation* api, ComPtr<IUIAutomationElement> element, HWND window) {
    ComPtr<IUIAutomationTreeWalker> walker;
    if (FAILED(api->get_RawViewWalker(&walker))) return false;
    while (element) {
        UIA_HWND handle{};
        if (SUCCEEDED(element->get_CurrentNativeWindowHandle(&handle)) && handle)
            return GetAncestor(static_cast<HWND>(handle), GA_ROOT) == window;
        ComPtr<IUIAutomationElement> up;
        if (FAILED(walker->GetParentElement(element.Get(), &up))) return false;
        element = up;
    }
    return false;
}
} // namespace

ComPtr<IUIAutomation> automation() {
    ComPtr<IUIAutomation> api;
    if (FAILED(CoCreateInstance(CLSID_CUIAutomation8, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&api)))) return {};
    if (ComPtr<IUIAutomation2> bounds; SUCCEEDED(api.As(&bounds))) {
        bounds->put_ConnectionTimeout(1000);
        bounds->put_TransactionTimeout(1000);
        bounds->put_AutoSetFocus(FALSE);
    }
    // A primeira consulta carrega DLLs. Melhor agora do que durante a abertura do microfone.
    ComPtr<IUIAutomationElement> root;
    int unused = 0;
    if (SUCCEEDED(api->GetRootElement(&root)) && root) root->get_CurrentProcessId(&unused);
    return api;
}

HWND focus_of(DWORD thread) {
    GUITHREADINFO info{sizeof(info)};
    return GetGUIThreadInfo(thread, &info) ? info.hwndFocus : nullptr;
}
bool responds(HWND window, DWORD limit) {
    DWORD_PTR unused = 0;
    return SendMessageTimeoutW(window, WM_NULL, 0, 0, SMTO_ABORTIFHUNG, limit, &unused) != 0;
}
std::wstring program_of(DWORD process) {
    const auto handle = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, process);
    if (!handle) return {};
    std::wstring path(32768, L'\0');
    auto size = static_cast<DWORD>(path.size());
    path.resize(QueryFullProcessImageNameW(handle, 0, path.data(), &size) ? size : 0);
    CloseHandle(handle);
    return std::filesystem::path(path).stem().wstring();
}

Barrier reach(Destination& at, std::map<std::wstring, std::wstring>* names) {
    DWORD process = 0;
    const auto thread = GetWindowThreadProcessId(at.window, &process);
    if (!thread) return Barrier::closed;
    if (process != at.process || thread != at.thread) return Barrier::changed;
    at.terminal = at.terminal || shell(at.window);
    const auto handle = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, process);
    // Sem permissão até para consultar, o mais seguro é tratar como protegido.
    if (!handle) return IsWindow(at.window) ? Barrier::elevated : Barrier::closed;
    FILETIME made{}, end{}, kernel{}, user{};
    Id started = 0;
    if (GetProcessTimes(handle, &made, &end, &kernel, &user)) started = ULARGE_INTEGER{{made.dwLowDateTime, made.dwHighDateTime}}.QuadPart;
    if (at.name.empty()) {
        std::wstring path(32768, L'\0');
        auto size = static_cast<DWORD>(path.size());
        if (QueryFullProcessImageNameW(handle, 0, path.data(), &size)) {
            path.resize(size);
            const auto known = names ? names->find(path) : std::map<std::wstring, std::wstring>::iterator{};
            at.name = names && known != names->end() ? known->second : describe(path);
            if (names) names->insert_or_assign(path, at.name);
            at.program = std::filesystem::path(path).stem().wstring();
        }
    }
    const bool above = level(handle) > level(GetCurrentProcess());
    CloseHandle(handle);
    if (at.started && at.started != started) return Barrier::changed;
    at.started = started;
    return above ? Barrier::elevated : Barrier::none;
}

Seen look(IUIAutomation* api, HWND window, HWND focus, const std::vector<int>& known) {
    Seen seen;
    wchar_t type[16]{};
    GetClassNameW(focus, type, ARRAYSIZE(type));
    if (_wcsicmp(type, L"Edit") == 0 && GetWindowLongW(focus, GWL_STYLE) & ES_PASSWORD) {
        seen.ok = seen.secret = true;
        return seen;
    }
    if (!api) return seen;
    ComPtr<IUIAutomationElement> element;
    if (FAILED(api->GetFocusedElement(&element)) || !element ||
        (((seen.id = identity(element.Get())) != known || seen.id.empty()) && !belongs(api, element, window))) {
        element.Reset();
        if (FAILED(api->ElementFromHandle(focus, &element)) || !element) return seen;
        seen.id = identity(element.Get());
    }
    BOOL flag = FALSE;
    // A senha vem primeiro. Nada mais é pedido a um campo assim.
    if (FAILED(element->get_CurrentIsPassword(&flag))) return seen;
    seen.ok = true;
    if ((seen.secret = flag != FALSE)) return seen;
    // O terminal pode ser a janela inteira ou só um painel dentro de outro programa.
    seen.terminal = shell(window);
    if (BSTR name = nullptr; !seen.terminal && SUCCEEDED(element->get_CurrentClassName(&name)) && name) {
        const std::wstring_view kind(name, SysStringLen(name));
        seen.terminal = kind.find(L"TermControl") != kind.npos || kind.find(L"xterm") != kind.npos;
        SysFreeString(name);
    }
    ComPtr<IUIAutomationTextPattern> text;
    ComPtr<IUIAutomationValuePattern> value;
    const bool has_text = SUCCEEDED(element->GetCurrentPatternAs(UIA_TextPatternId, IID_PPV_ARGS(&text))) && text;
    const bool has_value = SUCCEEDED(element->GetCurrentPatternAs(UIA_ValuePatternId, IID_PPV_ARGS(&value))) && value;
    const bool fixed = has_value && SUCCEEDED(value->get_CurrentIsReadOnly(&flag)) && flag;
    seen.editable = (has_text || has_value) && !fixed && !seen.id.empty() && !brittle(focus);
    seen.element = std::move(element);
    return seen;
}
} // namespace enuncy::field
