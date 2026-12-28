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
std::vector<int> cached_identity(IUIAutomationElement* element) {
    std::vector<int> result;
    VARIANT value;
    VariantInit(&value);
    if (SUCCEEDED(element->GetCachedPropertyValue(UIA_RuntimeIdPropertyId, &value)) && value.vt == (VT_ARRAY | VT_I4)) {
        long low = 0, high = -1;
        SafeArrayGetLBound(value.parray, 1, &low);
        SafeArrayGetUBound(value.parray, 1, &high);
        for (long i = low; i <= high; ++i) { int part = 0; SafeArrayGetElement(value.parray, &i, &part); result.push_back(part); }
    }
    VariantClear(&value);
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
std::wstring text_of(BSTR value) {
    std::wstring text(value ? value : L"", SysStringLen(value));
    SysFreeString(value);
    return text;
}
// Chrome e os programas feitos com ele, e Firefox.
bool web(IUIAutomationElement* element) {
    BSTR name = nullptr;
    if (FAILED(element->get_CurrentFrameworkId(&name))) return false;
    const auto kind = text_of(name);
    return kind == L"Chrome" || kind == L"Gecko";
}

// O Firefox que acabou de ligar a acessibilidade ainda não sabe onde está o cursor. Responde com a janela ou com a página inteira.
// Só acerta depois que o foco sai do campo e volta.
bool dozing(IUIAutomationElement* element) {
    BSTR name = nullptr;
    CONTROLTYPEID type{};
    return SUCCEEDED(element->get_CurrentControlType(&type)) && (type == UIA_WindowControlTypeId || type == UIA_DocumentControlTypeId) && SUCCEEDED(element->get_CurrentFrameworkId(&name)) && text_of(name) == L"Gecko";
}
std::wstring role_of(IUIAutomationElement* element) {
    BSTR role = nullptr;
    return SUCCEEDED(element->get_CurrentAriaRole(&role)) ? text_of(role) : std::wstring();
}
// Com uma sugestão marcada, até só pelo mouse, o navegador diz que o foco é a sugestão. As teclas continuam indo para o campo que abriu a lista.
// Só vale o campo mais próximo que diz controlar aquela lista, e só se for um. Em uma página grande, procurar em tudo levaria mais de um segundo,
// então a busca olha em volta da lista, até um número fixo de elementos.
ComPtr<IUIAutomationElement> holder(IUIAutomation* api, IUIAutomationElement* item) {
    if (!web(item) || role_of(item) != L"option") return {};
    ComPtr<IUIAutomationTreeWalker> walker;
    if (FAILED(api->get_ControlViewWalker(&walker))) return {};
    std::vector<int> list;
    ComPtr<IUIAutomationElement> at = item, found;
    for (int up = 0; up < 4 && list.empty(); ++up) {
        ComPtr<IUIAutomationElement> parent;
        if (FAILED(walker->GetParentElement(at.Get(), &parent)) || !parent) return {};
        if (role_of(parent.Get()) == L"listbox") list = identity(parent.Get());
        at = parent;
    }
    if (list.empty()) return {};
    const auto controls = [&](IUIAutomationElement* field) {
        CONTROLTYPEID type{};
        ComPtr<IUIAutomationElementArray> tied;
        int count = 0;
        if (FAILED(field->get_CurrentControlType(&type)) || (type != UIA_ComboBoxControlTypeId && type != UIA_EditControlTypeId) ||
            FAILED(field->get_CurrentControllerFor(&tied)) || !tied || FAILED(tied->get_Length(&count))) return false;
        for (int i = 0; i < count; ++i) {
            ComPtr<IUIAutomationElement> each;
            if (SUCCEEDED(tied->GetElement(i, &each)) && each && identity(each.Get()) == list) return true;
        }
        return false;
    };
    int left = 200, matches = 0;
    const auto search = [&](const auto& self, IUIAutomationElement* parent, const std::vector<int>& seen) -> void {
        ComPtr<IUIAutomationElement> child;
        walker->GetFirstChildElement(parent, &child);
        while (child && left-- > 0) {
            // O ramo de onde a busca veio já foi visto.
            if (seen.empty() || identity(child.Get()) != seen) {
                if (controls(child.Get())) { found = child; ++matches; }
                self(self, child.Get(), {});
            }
            ComPtr<IUIAutomationElement> next;
            walker->GetNextSiblingElement(child.Get(), &next);
            child = next;
        }
    };
    while (left > 0 && !matches) {
        ComPtr<IUIAutomationElement> parent;
        CONTROLTYPEID type{};
        if (FAILED(at->get_CurrentControlType(&type)) || type == UIA_DocumentControlTypeId ||
            FAILED(walker->GetParentElement(at.Get(), &parent)) || !parent) return {};
        search(search, parent.Get(), identity(at.Get()));
        at = parent;
    }
    // Sem terminar de olhar em volta, não dá para dizer que é um só.
    return matches == 1 && left > 0 ? found : nullptr;
}

// Papéis de uma lista que toma as teclas. Uma lista comum da página, como a de mensagens, tem outro papel.
bool picks(CONTROLTYPEID type, const std::wstring& role) {
    if (role.empty()) return type == UIA_MenuControlTypeId;
    return role == L"listbox" || role == L"option" || role == L"menu";
}
bool overlaps(const RECT& a, const RECT& b) { return a.left < b.right && b.left < a.right && a.top < b.bottom && b.top < a.bottom; }
bool visible(const RECT& r) { return r.right - r.left > 8 && r.bottom - r.top > 8; }

struct Popups { HWND window; DWORD process; RECT near_; bool found; };
// Listas em janela própria, como as do próprio navegador. A ordem vai da frente para trás.
BOOL CALLBACK popup(HWND window, LPARAM data) {
    auto& at = *reinterpret_cast<Popups*>(data);
    if (window == at.window) return FALSE;
    DWORD process = 0;
    GetWindowThreadProcessId(window, &process);
    if (process != at.process || !IsWindowVisible(window)) return TRUE;
    wchar_t type[64]{};
    GetClassNameW(window, type, ARRAYSIZE(type));
    // Uma dica não toma teclas. O indicador é do Windows.
    if (!_wcsicmp(type, L"tooltips_class32") || !_wcsnicmp(type, L"UAC", 3)) return TRUE;
    RECT box{};
    if (GetWindowRect(window, &box) && visible(box) && overlaps(box, at.near_)) at.found = true;
    return !at.found;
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
    if (auto field = holder(api, element.Get())) {
        seen.id = identity(field.Get());
        element = std::move(field);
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
    seen.dozing = !seen.editable && dozing(element.Get());
    seen.element = std::move(element);
    return seen;
}

std::optional<RECT> spot_of(IUIAutomation* api, HWND window) {
    DWORD process = 0;
    const auto thread = GetWindowThreadProcessId(window, &process);
    // Perguntar ao próprio Enuncy esperaria a thread que espera esta resposta.
    if (!thread || process == GetCurrentProcessId()) return {};
    GUITHREADINFO info{sizeof(info)};
    GetGUIThreadInfo(thread, &info);
    const auto seen = look(api, window, info.hwndFocus ? info.hwndFocus : window, {});
    RECT box{};
    if (seen.secret || !seen.editable || FAILED(seen.element->get_CurrentBoundingRectangle(&box)) || IsRectEmpty(&box)) return {};
    return box;
}

Site page_of(IUIAutomation* api, IUIAutomationElement* element) {
    // Fora de um navegador, o valor de um documento é o texto da pessoa. Ali nada é perguntado.
    if (!api || !element || !web(element)) return {};
    ComPtr<IUIAutomationTreeWalker> walker;
    ComPtr<IUIAutomationCacheRequest> only;
    if (FAILED(api->get_ControlViewWalker(&walker)) || FAILED(api->CreateCacheRequest(&only)) || FAILED(only->AddProperty(UIA_ControlTypePropertyId))) return {{}, true};
    std::vector<std::wstring> addresses;
    ComPtr<IUIAutomationElement> at;
    auto result = element->BuildUpdatedCache(only.Get(), &at);
    while (SUCCEEDED(result) && at) {
        CONTROLTYPEID type{};
        if (FAILED(result = at->get_CachedControlType(&type))) break;
        if (type == UIA_DocumentControlTypeId && web(at.Get())) {
            ComPtr<IUIAutomationValuePattern> address;
            BSTR value = nullptr;
            if (FAILED(result = at->GetCurrentPatternAs(UIA_ValuePatternId, IID_PPV_ARGS(&address)))) break;
            if (address && FAILED(result = address->get_CurrentValue(&value))) break;
            // Um documento sem endereço pode ser uma caixa de texto com formatação.
            if (auto text = text_of(value); !text.empty()) addresses.push_back(std::move(text));
        }
        ComPtr<IUIAutomationElement> up;
        result = walker->GetParentElementBuildCache(at.Get(), only.Get(), &up);
        at = up;
    }
    // Sem ver o caminho inteiro, um quadro de outro site poderia passar.
    if (FAILED(result) || addresses.empty()) return {{}, true};
    return site_of(addresses);
}

Listed listed(IUIAutomation* api, HWND window, const Seen& seen) {
    if (!api || !seen.element) return Listed::unknown;
    auto* field = seen.element.Get();
    // O que o próprio campo diz.
    ComPtr<IUIAutomationExpandCollapsePattern> fold;
    ExpandCollapseState state{};
    if (SUCCEEDED(field->GetCurrentPatternAs(UIA_ExpandCollapsePatternId, IID_PPV_ARGS(&fold))) && fold &&
        SUCCEEDED(fold->get_CurrentExpandCollapseState(&state)) && (state == ExpandCollapseState_Expanded || state == ExpandCollapseState_PartiallyExpanded)) return Listed::yes;
    if (BSTR text = nullptr; SUCCEEDED(field->get_CurrentAriaProperties(&text)) && text_of(text).find(L"expanded=true") != std::wstring::npos) return Listed::yes;
    ComPtr<IUIAutomationElementArray> tied;
    int count = 0;
    if (SUCCEEDED(field->get_CurrentControllerFor(&tied)) && tied) tied->get_Length(&count);
    for (int i = 0; i < count; ++i) {
        ComPtr<IUIAutomationElement> list;
        CONTROLTYPEID type{};
        BSTR role = nullptr;
        BOOL hidden = TRUE;
        RECT box{};
        if (SUCCEEDED(tied->GetElement(i, &list)) && list && SUCCEEDED(list->get_CurrentControlType(&type)) && SUCCEEDED(list->get_CurrentAriaRole(&role)) &&
            picks(type, text_of(role)) && SUCCEEDED(list->get_CurrentIsOffscreen(&hidden)) && !hidden && SUCCEEDED(list->get_CurrentBoundingRectangle(&box)) && visible(box)) return Listed::yes;
    }

    // O que está em volta dele na tela.
    RECT box{}, frame{};
    if (FAILED(field->get_CurrentBoundingRectangle(&box)) || !GetWindowRect(window, &frame)) return Listed::unknown;
    const auto scale = [dpi = static_cast<int>(GetDpiForWindow(window))](int size) { return MulDiv(size, dpi ? dpi : 96, 96); };
    // Um campo longo rola, e só a parte dentro da janela aparece.
    if (!IntersectRect(&box, &box, &frame)) return Listed::unknown;
    Popups popups{window, 0, box, false};
    // Uma barra de formatação pode ficar entre o texto e a lista.
    InflateRect(&popups.near_, scale(8), scale(96));
    GetWindowThreadProcessId(window, &popups.process);
    EnumWindows(popup, reinterpret_cast<LPARAM>(&popups));
    if (popups.found) return Listed::yes;
    if (!web(field)) return Listed::no;

    ComPtr<IUIAutomationCacheRequest> kinds;
    ComPtr<IUIAutomationTreeWalker> walker;
    if (FAILED(api->CreateCacheRequest(&kinds)) || FAILED(kinds->AddProperty(UIA_ControlTypePropertyId)) || FAILED(kinds->AddProperty(UIA_AriaRolePropertyId)) ||
        FAILED(kinds->AddProperty(UIA_RuntimeIdPropertyId)) || FAILED(api->get_ControlViewWalker(&walker))) return Listed::unknown;
    std::vector<LONG> rows;
    for (const int away : {14, 44, 88}) rows.insert(rows.end(), {box.top - scale(away), box.bottom + scale(away)});
    for (LONG y = box.top + scale(24); y < box.bottom && rows.size() < 12; y += scale(48)) rows.push_back(y);
    bool covered = false, failed = false;
    for (const auto y : rows) for (int column = 0; column < 5; ++column) {
        const POINT at{box.left + scale(24 + 160 * column), y};
        if (at.x >= box.right || !PtInRect(&frame, at)) continue;
        const auto top = GetAncestor(WindowFromPoint(at), GA_ROOT);
        if (top != window) {
            // Perguntar à própria janela do Enuncy dependeria da thread dela.
            covered = covered || top;
            continue;
        }
        ComPtr<IUIAutomationElement> hit;
        if (FAILED(api->ElementFromPointBuildCache(at, kinds.Get(), &hit)) || !hit) { failed = true; continue; }
        // Um item pode ter uma foto e um nome dentro dele.
        for (int up = 0; hit && up < 6; ++up) {
            CONTROLTYPEID type{};
            BSTR role = nullptr;
            hit->get_CachedControlType(&type);
            hit->get_CachedAriaRole(&role);
            if (picks(type, text_of(role))) return Listed::yes;
            if (type == UIA_DocumentControlTypeId || type == UIA_WindowControlTypeId || cached_identity(hit.Get()) == seen.id) break;
            ComPtr<IUIAutomationElement> parent;
            if (FAILED(walker->GetParentElementBuildCache(hit.Get(), kinds.Get(), &parent))) { failed = true; break; }
            hit = parent;
        }
    }
    if (failed) return Listed::unknown;
    if (!covered) return Listed::no;

    // A janela do Enuncy, ou outra, tapa parte da volta do campo. Resta procurar na página inteira.
    ComPtr<IUIAutomationElement> page;
    ComPtr<IUIAutomationCondition> either;
    if (FAILED(api->ElementFromHandle(window, &page)) || !page) return Listed::unknown;
    for (const auto* role : {L"listbox", L"menu"}) {
        ComPtr<IUIAutomationCondition> is, both;
        VARIANT value;
        value.vt = VT_BSTR;
        value.bstrVal = SysAllocString(role);
        const auto made = api->CreatePropertyCondition(UIA_AriaRolePropertyId, value, &is);
        SysFreeString(value.bstrVal);
        if (FAILED(made)) return Listed::unknown;
        if (!either) either = is;
        else if (SUCCEEDED(api->CreateOrCondition(either.Get(), is.Get(), &both))) either = both;
        else return Listed::unknown;
    }
    ComPtr<IUIAutomationElementArray> all;
    count = 0;
    if (FAILED(page->FindAll(TreeScope_Descendants, either.Get(), &all)) || !all || FAILED(all->get_Length(&count))) return Listed::unknown;
    for (int i = 0; i < count; ++i) {
        ComPtr<IUIAutomationElement> list;
        RECT where{};
        if (SUCCEEDED(all->GetElement(i, &list)) && list && SUCCEEDED(list->get_CurrentBoundingRectangle(&where)) && visible(where) && overlaps(where, popups.near_)) return Listed::yes;
    }
    return Listed::no;
}
} // namespace enuncy::field
