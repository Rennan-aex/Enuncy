#include "panel.hpp"

#include <dxgi1_3.h>
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cwctype>
#include <dwmapi.h>
#include <shellscalingapi.h>
#include <windowsx.h>

namespace panel {
namespace {
constexpr wchar_t window_class[] = L"Enuncy.Paineis.Prova";
constexpr UINT_PTR frame_timer = 0xF201;
constexpr UINT synced = WM_APP + 1, invoked = WM_APP + 2, asked = WM_APP + 3;
constexpr float bar = 40, body_top = 112, row_height = 47, item = 36;
constexpr Type nav_type{Face::text, 15}, nav_strong{Face::strong, 15}, title_type{Face::strong, 24}, label_type{Face::text, 15, 21},
    help_type{Face::text, 13, 19}, control_type{Face::text, 14}, button_type{Face::strong, 14}, count_type{Face::text, 13};
constexpr const wchar_t* page_names[]{L"Geral", L"Transcrição e revisão", L"Áudio e atalhos", L"Aparência e sons", L"Desempenho", L"Comandos de voz",
    L"Dicionário", L"Destinos", L"Histórico", L"Estatísticas", L"Privacidade", L"Importar e exportar"};
constexpr int page_count = 12, dictionary = 6;
// Os quatro grupos da lista ficam separados por 12.
constexpr float tab_top(int index) { return bar + 8 + 38.f * index + 12.f * ((index > 4) + (index > 7) + (index > 9)); }

double curve(double x) {
    // A mola do protótipo, cubic-bezier(.2, 1, .3, 1), por bisseção.
    if (x <= 0) return 0;
    if (x >= 1) return 1;
    const auto along = [](double t, double a, double b) { return 3 * (1 - t) * (1 - t) * t * a + 3 * (1 - t) * t * t * b + t * t * t; };
    double low = 0, high = 1;
    for (int i = 0; i < 24; ++i) {
        const double middle = (low + high) / 2;
        (along(middle, .2, .3) < x ? low : high) = middle;
    }
    return along(low, 1, 1);
}
std::wstring thousands(std::size_t value) {
    auto text = std::to_wstring(value);
    for (int at = static_cast<int>(text.size()) - 3; at > 0; at -= 3) text.insert(at, L".");
    return text;
}
std::wstring uses(int count) { return count == 1 ? L"1 uso" : std::to_wstring(count) + L" usos"; }
Box inset(const Box& b, float by) { return {b.x + by, b.y + by, b.w - 2 * by, b.h - 2 * by}; }
bool down(int key) { return GetKeyState(key) < 0; }
} // namespace

Kind kind(int id) {
    if (id >= row0) return Kind::row;
    if (id >= option0) return Kind::option;
    if (id >= tab0) return Kind::tab;
    switch (id) {
    case tabs: return Kind::tabs;
    case title: return Kind::heading;
    case search: case word: return Kind::text;
    case pages: case order: case scope: return Kind::choice;
    case add: return Kind::button;
    case learn: return Kind::toggle;
    case opacity: return Kind::slider;
    case shortcut: return Kind::keys;
    case reason: case empty: return Kind::note;
    case list: return Kind::list;
    default: return Kind::none;
    }
}

std::wstring fold(std::wstring_view text) {
    std::wstring value;
    if (text.empty()) return value;
    const int size = NormalizeString(NormalizationD, text.data(), static_cast<int>(text.size()), nullptr, 0);
    std::wstring wide(std::max(0, size), L'\0');
    const int made = NormalizeString(NormalizationD, text.data(), static_cast<int>(text.size()), wide.data(), size);
    wide.resize(std::max(0, made));
    for (const auto c : wide) if (c < 0x300 || c > 0x36f) value += static_cast<wchar_t>(std::towlower(c));
    return value;
}

std::vector<Term> invent(std::size_t count) {
    constexpr const wchar_t* first[]{L"Bra", L"Té", L"Mou", L"Cla", L"Ji", L"Xan", L"Per", L"Go", L"Lú", L"Fri", L"Sal", L"Dor", L"Nê", L"Ur", L"Qui", L"Zo"};
    constexpr const wchar_t* middle[]{L"li", L"ran", L"dé", L"vo", L"ta", L"mun", L"ce", L"pri", L"lho", L"ba", L"xi", L"gue"};
    constexpr const wchar_t* last[]{L"na", L"to", L"ção", L"rim", L"va", L"nel", L"dá", L"so", L"que", L"mia"};
    std::vector<Term> terms;
    std::set<std::wstring> seen;
    unsigned seed = 20261226;
    const auto pick = [&](unsigned size) {
        seed = seed * 1664525 + 1013904223;
        return (seed >> 16) % size;
    };
    while (terms.size() < count) {
        Term term;
        term.name = first[pick(16)];
        const auto parts = 1 + pick(2);
        for (unsigned i = 0; i < parts; ++i) term.name += middle[pick(12)];
        term.name += last[pick(10)];
        if (pick(4) == 0) term.name += std::wstring(L" ") + first[pick(16)] + last[pick(10)];
        if (!seen.insert(term.name).second) continue;
        const auto variants = pick(3);
        for (unsigned i = 0; i < variants; ++i) {
            auto variant = term.name;
            variant[variant.size() - 1 - i] = L"aeiou"[pick(5)];
            term.variants += (i ? L", " : L"") + variant;
        }
        term.uses = static_cast<int>((count - terms.size()) / 40 + pick(3));
        term.key = fold(term.name + L"\n" + term.variants);
        terms.push_back(std::move(term));
    }
    return terms;
}

bool Line::start(HWND window, IDWriteFactory* writing, UINT message, const wchar_t* name, int limit, std::set<UINT>* timers) {
    limit_ = static_cast<DWORD>(limit);
    timers_ = timers;
    block_.cbSize = sizeof(block_);
    block_.dwMask = PFM_LINESPACING | PFM_SPACEAFTER;
    if (!create(window, writing, message)) return false;
    send(EM_SETPARAFORMAT, 0, reinterpret_cast<LPARAM>(&block_));
    send(EM_SETUNDOLIMIT, 100);
    send(EM_EXLIMITTEXT, 0, limit);
    send(EM_SETUIANAME, 0, reinterpret_cast<LPARAM>(name));
    return true;
}
void Line::paint(const TextColors& value) {
    letters_.cbSize = sizeof(letters_);
    letters_.dwMask = CFM_FACE | CFM_SIZE | CFM_COLOR | CFM_CHARSET;
    letters_.yHeight = 210;
    letters_.crTextColor = value.ink;
    letters_.bCharSet = DEFAULT_CHARSET;
    wcscpy_s(letters_.szFaceName, L"Segoe UI Variable Text");
    colors(value);
    send(EM_SETCHARFORMAT, SCF_ALL, reinterpret_cast<LPARAM>(&letters_));
}
HRESULT Line::TxGetPropertyBits(DWORD mask, DWORD* bits) {
    *bits = mask & (TXTBIT_D2DDWRITE | TXTBIT_DISABLEDRAG);
    return S_OK;
}

void Line::TxSetFocus() {
    HWND window{};
    TxGetWindow(&window);
    TextBox::TxSetFocus();
    PostMessageW(window, asked, 0, reinterpret_cast<LPARAM>(this));
}
HRESULT Line::TxGetViewInset(LPRECT rect) {
    // Em centésimos de milímetro, na escala da janela.
    const auto himetric = [&](float at_100) { return static_cast<LONG>(std::lround(at_100 * 2540 / 96)); };
    *rect = {himetric(12), himetric(8), himetric(12), himetric(4)};
    return S_OK;
}

// ---------- leitor de tela ----------

class Element;
class Root : public IRawElementProviderSimple, public IRawElementProviderFragment, public IRawElementProviderFragmentRoot {
public:
    explicit Root(Panel* owner) : owner_(owner), window_(owner->window_) {}
    Panel* owner() const { return owner_; }
    void detach() { owner_ = nullptr; }
    HRESULT give(int id, IRawElementProviderFragment** value);
    HRESULT beside(int id, int by, IRawElementProviderFragment** value);
    HRESULT simple(int id, IRawElementProviderSimple** value) {
        ComPtr<IRawElementProviderFragment> made;
        *value = nullptr;
        const auto result = give(id, &made);
        return made ? made->QueryInterface(IID_PPV_ARGS(value)) : result;
    }
    void raise(int id, EVENTID event) {
        ComPtr<IRawElementProviderSimple> element;
        if (UiaClientsAreListening() && SUCCEEDED(simple(id, &element)) && element) UiaRaiseAutomationEvent(element.Get(), event);
    }
    void changed(int id, PROPERTYID property, VARIANT before, VARIANT after) {
        ComPtr<IRawElementProviderSimple> element;
        if (UiaClientsAreListening() && SUCCEEDED(simple(id, &element)) && element) UiaRaiseAutomationPropertyChangedEvent(element.Get(), property, before, after);
        VariantClear(&before);
        VariantClear(&after);
    }
    void tell(const std::wstring& text) {
        if (!UiaClientsAreListening()) return;
        const auto said = SysAllocString(text.c_str()), activity = SysAllocString(L"Enuncy.Paineis");
        UiaRaiseNotificationEvent(this, NotificationKind_Other, NotificationProcessing_MostRecent, said, activity);
        SysFreeString(said);
        SysFreeString(activity);
    }
    void renewed() {
        ComPtr<IRawElementProviderSimple> element;
        int id = list;
        if (UiaClientsAreListening() && SUCCEEDED(simple(list, &element)) && element)
            UiaRaiseStructureChangedEvent(element.Get(), StructureChangeType_ChildrenInvalidated, &id, 1);
    }

    ULONG STDMETHODCALLTYPE AddRef() override { return InterlockedIncrement(&count_); }
    ULONG STDMETHODCALLTYPE Release() override {
        const auto left = InterlockedDecrement(&count_);
        if (!left) delete this;
        return left;
    }
    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID id, void** out) override {
        *out = nullptr;
        if (id == __uuidof(IUnknown) || id == __uuidof(IRawElementProviderSimple)) *out = static_cast<IRawElementProviderSimple*>(this);
        else if (id == __uuidof(IRawElementProviderFragment)) *out = static_cast<IRawElementProviderFragment*>(this);
        else if (id == __uuidof(IRawElementProviderFragmentRoot)) *out = static_cast<IRawElementProviderFragmentRoot*>(this);
        else return E_NOINTERFACE;
        AddRef();
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE get_ProviderOptions(ProviderOptions* value) override {
        *value = static_cast<ProviderOptions>(ProviderOptions_ServerSideProvider | ProviderOptions_UseComThreading);
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE GetPatternProvider(PATTERNID, IUnknown** value) override { *value = nullptr; return S_OK; }
    HRESULT STDMETHODCALLTYPE GetPropertyValue(PROPERTYID id, VARIANT* value) override {
        VariantInit(value);
        if (id == UIA_NamePropertyId) { value->vt = VT_BSTR; value->bstrVal = SysAllocString(L"Painéis do Enuncy"); }
        if (id == UIA_ControlTypePropertyId) { value->vt = VT_I4; value->lVal = UIA_WindowControlTypeId; }
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE get_HostRawElementProvider(IRawElementProviderSimple** value) override { return UiaHostProviderFromHwnd(window_, value); }
    HRESULT STDMETHODCALLTYPE Navigate(NavigateDirection direction, IRawElementProviderFragment** value) override {
        *value = nullptr;
        if (!owner_) return UIA_E_ELEMENTNOTAVAILABLE;
        const auto ids = owner_->order_of_reading();
        if (ids.empty()) return S_OK;
        if (direction == NavigateDirection_FirstChild) return give(ids.front(), value);
        if (direction == NavigateDirection_LastChild) return give(ids.back(), value);
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE GetRuntimeId(SAFEARRAY** value) override { *value = nullptr; return S_OK; }
    HRESULT STDMETHODCALLTYPE get_BoundingRectangle(UiaRect* value) override { *value = {}; return S_OK; }
    HRESULT STDMETHODCALLTYPE GetEmbeddedFragmentRoots(SAFEARRAY** value) override { *value = nullptr; return S_OK; }
    HRESULT STDMETHODCALLTYPE SetFocus() override { return S_OK; }
    HRESULT STDMETHODCALLTYPE get_FragmentRoot(IRawElementProviderFragmentRoot** value) override { *value = this; AddRef(); return S_OK; }
    HRESULT STDMETHODCALLTYPE ElementProviderFromPoint(double x, double y, IRawElementProviderFragment** value) override {
        *value = nullptr;
        if (!owner_) return UIA_E_ELEMENTNOTAVAILABLE;
        POINT p{static_cast<LONG>(x), static_cast<LONG>(y)};
        ScreenToClient(window_, &p);
        if (const int id = owner_->hit(p.x / owner_->unit(), p.y / owner_->unit())) return give(id, value);
        *value = this;
        AddRef();
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE GetFocus(IRawElementProviderFragment** value) override {
        *value = nullptr;
        if (!owner_ || ::GetFocus() != window_) return S_OK;
        return give(owner_->focused(), value);
    }

private:
    virtual ~Root() = default;
    LONG count_ = 1;
    Panel* owner_;
    HWND window_;
};

// Liga o provedor de cada campo do Rich Edit ao lugar dele na página.
class Site : public IRawElementProviderWindowlessSite {
public:
    Site(Root* root, int id) : root_(root), id_(id) { root_->AddRef(); }
    ULONG STDMETHODCALLTYPE AddRef() override { return InterlockedIncrement(&count_); }
    ULONG STDMETHODCALLTYPE Release() override {
        const auto left = InterlockedDecrement(&count_);
        if (!left) delete this;
        return left;
    }
    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID id, void** out) override {
        *out = id == __uuidof(IUnknown) || id == __uuidof(IRawElementProviderWindowlessSite) ? static_cast<IRawElementProviderWindowlessSite*>(this) : nullptr;
        if (!*out) return root_->QueryInterface(id, out);
        AddRef();
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE GetAdjacentFragment(NavigateDirection direction, IRawElementProviderFragment** value) override {
        *value = nullptr;
        if (direction == NavigateDirection_Parent) { *value = root_; root_->AddRef(); }
        if (direction == NavigateDirection_NextSibling) return root_->beside(id_, 1, value);
        if (direction == NavigateDirection_PreviousSibling) return root_->beside(id_, -1, value);
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE GetRuntimeIdPrefix(SAFEARRAY** value) override {
        const int parts[]{UiaAppendRuntimeId, id_};
        *value = SafeArrayCreateVector(VT_I4, 0, 2);
        for (LONG i = 0; *value && i < 2; ++i) SafeArrayPutElement(*value, &i, const_cast<int*>(&parts[i]));
        return *value ? S_OK : E_OUTOFMEMORY;
    }

private:
    virtual ~Site() { root_->Release(); }
    LONG count_ = 1;
    Root* root_;
    int id_;
};

class Element : public IRawElementProviderSimple, public IRawElementProviderFragment, public IInvokeProvider, public IToggleProvider,
                public IRangeValueProvider, public IValueProvider, public IExpandCollapseProvider, public ISelectionProvider,
                public ISelectionItemProvider, public IScrollItemProvider, public IScrollProvider {
public:
    Element(Root* root, int id) : root_(root), id_(id) { root_->AddRef(); }
    ULONG STDMETHODCALLTYPE AddRef() override { return InterlockedIncrement(&count_); }
    ULONG STDMETHODCALLTYPE Release() override {
        const auto left = InterlockedDecrement(&count_);
        if (!left) delete this;
        return left;
    }
    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID id, void** out) override {
        *out = nullptr;
        if (id == __uuidof(IUnknown) || id == __uuidof(IRawElementProviderSimple)) *out = static_cast<IRawElementProviderSimple*>(this);
        else if (id == __uuidof(IRawElementProviderFragment)) *out = static_cast<IRawElementProviderFragment*>(this);
        else if (id == __uuidof(IInvokeProvider)) *out = static_cast<IInvokeProvider*>(this);
        else if (id == __uuidof(IToggleProvider)) *out = static_cast<IToggleProvider*>(this);
        else if (id == __uuidof(IRangeValueProvider)) *out = static_cast<IRangeValueProvider*>(this);
        else if (id == __uuidof(IValueProvider)) *out = static_cast<IValueProvider*>(this);
        else if (id == __uuidof(IExpandCollapseProvider)) *out = static_cast<IExpandCollapseProvider*>(this);
        else if (id == __uuidof(ISelectionProvider)) *out = static_cast<ISelectionProvider*>(this);
        else if (id == __uuidof(ISelectionItemProvider)) *out = static_cast<ISelectionItemProvider*>(this);
        else if (id == __uuidof(IScrollItemProvider)) *out = static_cast<IScrollItemProvider*>(this);
        else if (id == __uuidof(IScrollProvider)) *out = static_cast<IScrollProvider*>(this);
        else return E_NOINTERFACE;
        AddRef();
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE get_ProviderOptions(ProviderOptions* value) override {
        *value = static_cast<ProviderOptions>(ProviderOptions_ServerSideProvider | ProviderOptions_UseComThreading);
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE GetPatternProvider(PATTERNID pattern, IUnknown** value) override {
        *value = nullptr;
        const auto k = kind(id_);
        const auto is = [&](std::initializer_list<Kind> kinds) { return std::find(kinds.begin(), kinds.end(), k) != kinds.end(); };
        if (pattern == UIA_InvokePatternId && is({Kind::button, Kind::keys, Kind::row})) *value = static_cast<IInvokeProvider*>(this);
        if (pattern == UIA_TogglePatternId && k == Kind::toggle) *value = static_cast<IToggleProvider*>(this);
        if (pattern == UIA_RangeValuePatternId && k == Kind::slider) *value = static_cast<IRangeValueProvider*>(this);
        // Sem o valor escrito, o Narrador diz a posição entre 80 e 100: 65% para 93%.
        if (pattern == UIA_ValuePatternId && is({Kind::choice, Kind::keys, Kind::slider})) *value = static_cast<IValueProvider*>(this);
        if (pattern == UIA_ExpandCollapsePatternId && k == Kind::choice) *value = static_cast<IExpandCollapseProvider*>(this);
        if (pattern == UIA_SelectionPatternId && is({Kind::tabs, Kind::choice, Kind::list})) *value = static_cast<ISelectionProvider*>(this);
        if (pattern == UIA_SelectionItemPatternId && is({Kind::tab, Kind::option, Kind::row})) *value = static_cast<ISelectionItemProvider*>(this);
        if (pattern == UIA_ScrollItemPatternId && is({Kind::row, Kind::option})) *value = static_cast<IScrollItemProvider*>(this);
        if (pattern == UIA_ScrollPatternId && k == Kind::list) *value = static_cast<IScrollProvider*>(this);
        if (*value) AddRef();
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE GetPropertyValue(PROPERTYID id, VARIANT* value) override;
    HRESULT STDMETHODCALLTYPE get_HostRawElementProvider(IRawElementProviderSimple** value) override { *value = nullptr; return S_OK; }
    HRESULT STDMETHODCALLTYPE Navigate(NavigateDirection direction, IRawElementProviderFragment** value) override;
    HRESULT STDMETHODCALLTYPE GetRuntimeId(SAFEARRAY** value) override {
        const int parts[]{UiaAppendRuntimeId, id_};
        *value = SafeArrayCreateVector(VT_I4, 0, 2);
        for (LONG i = 0; *value && i < 2; ++i) SafeArrayPutElement(*value, &i, const_cast<int*>(&parts[i]));
        return *value ? S_OK : E_OUTOFMEMORY;
    }
    HRESULT STDMETHODCALLTYPE get_BoundingRectangle(UiaRect* value) override;
    HRESULT STDMETHODCALLTYPE GetEmbeddedFragmentRoots(SAFEARRAY** value) override { *value = nullptr; return S_OK; }
    HRESULT STDMETHODCALLTYPE SetFocus() override;
    HRESULT STDMETHODCALLTYPE get_FragmentRoot(IRawElementProviderFragmentRoot** value) override { *value = root_; root_->AddRef(); return S_OK; }

    // O leitor de tela não espera o resultado.
    HRESULT STDMETHODCALLTYPE Invoke() override { return post(); }
    HRESULT STDMETHODCALLTYPE Toggle() override { return post(); }
    HRESULT STDMETHODCALLTYPE get_ToggleState(ToggleState* value) override {
        const auto* owner = root_->owner();
        *value = owner && owner->learn_ ? ToggleState_On : ToggleState_Off;
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE SetValue(double value) override {
        auto* owner = root_->owner();
        if (!owner) return UIA_E_ELEMENTNOTAVAILABLE;
        if (!(value >= 80 && value <= 100)) return E_INVALIDARG;
        owner->level(static_cast<int>(std::lround(value)));
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE get_Value(double* value) override { const auto* owner = root_->owner(); *value = owner ? owner->level_ : 0; return S_OK; }
    HRESULT STDMETHODCALLTYPE get_IsReadOnly(BOOL* value) override { *value = kind(id_) == Kind::keys; return S_OK; }
    HRESULT STDMETHODCALLTYPE get_Maximum(double* value) override { *value = 100; return S_OK; }
    HRESULT STDMETHODCALLTYPE get_Minimum(double* value) override { *value = 80; return S_OK; }
    HRESULT STDMETHODCALLTYPE get_LargeChange(double* value) override { *value = 5; return S_OK; }
    HRESULT STDMETHODCALLTYPE get_SmallChange(double* value) override { *value = 1; return S_OK; }
    // A tecla nova só é capturada. A lista aceita o nome de uma opção.
    HRESULT STDMETHODCALLTYPE SetValue(LPCWSTR value) override {
        auto* owner = root_->owner();
        if (!owner) return UIA_E_ELEMENTNOTAVAILABLE;
        if (!value) return E_INVALIDARG;
        if (kind(id_) == Kind::keys) return UIA_E_INVALIDOPERATION;
        if (kind(id_) == Kind::slider) return SetValue(std::wcstod(value, nullptr));
        const auto options = owner->options(id_);
        const auto found = std::ranges::find(options, std::wstring_view(value));
        if (found == options.end()) return E_INVALIDARG;
        owner->open_ = id_;
        owner->choose(static_cast<int>(found - options.begin()));
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE get_Value(BSTR* value) override {
        const auto* owner = root_->owner();
        *value = nullptr;
        if (!owner) return UIA_E_ELEMENTNOTAVAILABLE;
        *value = SysAllocString(id_ == opacity ? (std::to_wstring(owner->level_) + L"%").c_str() : id_ == shortcut ? owner->key_.c_str() : owner->options(id_)[owner->chosen(id_)].c_str());
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE Expand() override { return unfold(true); }
    HRESULT STDMETHODCALLTYPE Collapse() override { return unfold(false); }
    HRESULT STDMETHODCALLTYPE get_ExpandCollapseState(ExpandCollapseState* value) override {
        const auto* owner = root_->owner();
        *value = owner && owner->open_ == id_ ? ExpandCollapseState_Expanded : ExpandCollapseState_Collapsed;
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE GetSelection(SAFEARRAY** value) override {
        *value = nullptr;
        auto* owner = root_->owner();
        if (!owner) return UIA_E_ELEMENTNOTAVAILABLE;
        const int id = kind(id_) == Kind::tabs ? tab0 + owner->page_ : kind(id_) == Kind::list ? (owner->shown_.empty() ? nothing : row0 + owner->shown_[owner->row_]) :
            owner->open_ == id_ ? option0 + owner->chosen(id_) : nothing;
        ComPtr<IRawElementProviderSimple> chosen;
        if (id) root_->simple(id, &chosen);
        *value = SafeArrayCreateVector(VT_UNKNOWN, 0, chosen ? 1 : 0);
        LONG first = 0;
        if (*value && chosen) SafeArrayPutElement(*value, &first, chosen.Get());
        return *value ? S_OK : E_OUTOFMEMORY;
    }
    HRESULT STDMETHODCALLTYPE get_CanSelectMultiple(BOOL* value) override { *value = FALSE; return S_OK; }
    HRESULT STDMETHODCALLTYPE get_IsSelectionRequired(BOOL* value) override { *value = kind(id_) != Kind::list; return S_OK; }
    HRESULT STDMETHODCALLTYPE Select() override;
    HRESULT STDMETHODCALLTYPE AddToSelection() override { return UIA_E_INVALIDOPERATION; }
    HRESULT STDMETHODCALLTYPE RemoveFromSelection() override { return UIA_E_INVALIDOPERATION; }
    HRESULT STDMETHODCALLTYPE get_IsSelected(BOOL* value) override {
        const auto* owner = root_->owner();
        *value = owner && (kind(id_) == Kind::tab ? id_ - tab0 == owner->page_ : kind(id_) == Kind::option ? id_ - option0 == owner->chosen(owner->open_) :
            !owner->shown_.empty() && id_ == row0 + owner->shown_[owner->row_]);
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE get_SelectionContainer(IRawElementProviderSimple** value) override { return root_->simple(parent(), value); }
    HRESULT STDMETHODCALLTYPE ScrollIntoView() override;
    // A lista rola junto com a página.
    HRESULT STDMETHODCALLTYPE Scroll(ScrollAmount, ScrollAmount vertical) override {
        auto* owner = root_->owner();
        if (!owner) return UIA_E_ELEMENTNOTAVAILABLE;
        const float page = owner->viewport().h, by = vertical == ScrollAmount_LargeIncrement ? page : vertical == ScrollAmount_LargeDecrement ? -page :
            vertical == ScrollAmount_SmallIncrement ? row_height : vertical == ScrollAmount_SmallDecrement ? -row_height : 0;
        owner->scroll(owner->offset_ + by);
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE SetScrollPercent(double, double vertical) override {
        auto* owner = root_->owner();
        if (!owner) return UIA_E_ELEMENTNOTAVAILABLE;
        if (vertical >= 0) owner->scroll(static_cast<float>(vertical / 100) * (owner->length_ - owner->viewport().h));
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE get_HorizontalScrollPercent(double* value) override { *value = UIA_ScrollPatternNoScroll; return S_OK; }
    HRESULT STDMETHODCALLTYPE get_VerticalScrollPercent(double* value) override {
        const auto* owner = root_->owner();
        const float room = owner ? owner->length_ - owner->viewport().h : 0;
        *value = room > 0 ? 100. * owner->offset_ / room : UIA_ScrollPatternNoScroll;
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE get_HorizontalViewSize(double* value) override { *value = 100; return S_OK; }
    HRESULT STDMETHODCALLTYPE get_VerticalViewSize(double* value) override {
        const auto* owner = root_->owner();
        *value = owner && owner->length_ > 0 ? std::min(100., 100. * owner->viewport().h / owner->length_) : 100;
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE get_HorizontallyScrollable(BOOL* value) override { *value = FALSE; return S_OK; }
    HRESULT STDMETHODCALLTYPE get_VerticallyScrollable(BOOL* value) override {
        const auto* owner = root_->owner();
        *value = owner && owner->length_ > owner->viewport().h;
        return S_OK;
    }

private:
    virtual ~Element() { root_->Release(); }
    int parent() const {
        const auto k = kind(id_);
        return k == Kind::tab ? tabs : k == Kind::row ? list : k == Kind::option && root_->owner() ? root_->owner()->open_ : nothing;
    }
    bool alive() const;
    HRESULT post() {
        if (!alive()) return UIA_E_ELEMENTNOTAVAILABLE;
        PostMessageW(root_->owner()->window(), invoked, id_, 0);
        return S_OK;
    }
    HRESULT unfold(bool open) {
        if (!alive()) return UIA_E_ELEMENTNOTAVAILABLE;
        return (root_->owner()->open_ == id_) == open ? S_OK : post();
    }
    LONG count_ = 1;
    Root* root_;
    int id_;
};

HRESULT Root::give(int id, IRawElementProviderFragment** value) {
    *value = nullptr;
    if (!owner_) return UIA_E_ELEMENTNOTAVAILABLE;
    if (!id) return S_OK;
    if (auto* line = owner_->line(id)) {
        ComPtr<Site> site;
        site.Attach(new Site(this, id));
        auto* made = line->provider(site.Get());
        return made ? made->QueryInterface(IID_PPV_ARGS(value)) : E_FAIL;
    }
    *value = new Element(this, id);
    return S_OK;
}
HRESULT Root::beside(int id, int by, IRawElementProviderFragment** value) {
    *value = nullptr;
    if (!owner_) return UIA_E_ELEMENTNOTAVAILABLE;
    const auto ids = owner_->order_of_reading();
    const auto at = std::find(ids.begin(), ids.end(), id) - ids.begin() + by;
    return at >= 0 && at < static_cast<std::ptrdiff_t>(ids.size()) ? give(ids[at], value) : S_OK;
}
bool Element::alive() const {
    const auto* owner = root_->owner();
    if (!owner) return false;
    if (id_ >= row0) return static_cast<std::size_t>(id_ - row0) < owner->where_.size() && owner->where_[id_ - row0] >= 0;
    if (id_ >= option0) return owner->open_ && id_ - option0 < static_cast<int>(owner->options(owner->open_).size());
    if (id_ >= tab0) return !owner->narrow_;
    return owner->node(id_) != nullptr;
}
HRESULT Element::GetPropertyValue(PROPERTYID id, VARIANT* value) {
    VariantInit(value);
    if (!alive()) return UIA_E_ELEMENTNOTAVAILABLE;
    const auto* owner = root_->owner();
    const auto k = kind(id_);
    const auto flag = [&](bool on) { value->vt = VT_BOOL; value->boolVal = on ? VARIANT_TRUE : VARIANT_FALSE; };
    const auto number = [&](int n) { value->vt = VT_I4; value->lVal = n; };
    const auto text = [&](const std::wstring& t) { value->vt = VT_BSTR; value->bstrVal = SysAllocString(t.c_str()); };
    switch (id) {
    case UIA_NamePropertyId: text(owner->name(id_)); break;
    case UIA_ControlTypePropertyId:
        number(k == Kind::tabs ? UIA_TabControlTypeId : k == Kind::tab ? UIA_TabItemControlTypeId : k == Kind::choice ? UIA_ComboBoxControlTypeId :
            k == Kind::option || k == Kind::row ? UIA_ListItemControlTypeId : k == Kind::slider ? UIA_SliderControlTypeId : k == Kind::list ? UIA_ListControlTypeId :
            k == Kind::heading || k == Kind::note ? UIA_TextControlTypeId : UIA_ButtonControlTypeId);
        break;
    // Como o Windows chama a chave de ligar e desligar.
    case UIA_LocalizedControlTypePropertyId: if (k == Kind::toggle) text(L"chave"); break;
    case UIA_HelpTextPropertyId: if (const auto* n = owner->node(id_); n && !n->help.empty()) text(n->help); break;
    case UIA_HeadingLevelPropertyId: if (k == Kind::heading) number(HeadingLevel1); break;
    case UIA_IsEnabledPropertyId: flag(true); break;
    case UIA_IsKeyboardFocusablePropertyId: flag(k != Kind::heading && k != Kind::note && k != Kind::tabs && (k != Kind::list || owner->shown_.empty())); break;
    case UIA_HasKeyboardFocusPropertyId: flag(owner->focused() == id_ && ::GetFocus() == owner->window_); break;
    case UIA_OrientationPropertyId: if (k == Kind::slider) number(OrientationType_Horizontal); break;
    case UIA_LiveSettingPropertyId: if (k == Kind::note) number(Polite); break;
    case UIA_IsOffscreenPropertyId: {
        if (k == Kind::option || k == Kind::tabs) break;
        if (k == Kind::tab) { const auto box = owner->view(id_); flag(box.y + box.h <= bar || box.y >= owner->height_); break; }
        const auto box = owner->view(id_), seen = owner->viewport();
        if (k == Kind::row || owner->node(id_)->flow) flag(box.y + box.h <= seen.y || box.y >= seen.y + seen.h);
        break;
    }
    case UIA_PositionInSetPropertyId:
        if (k == Kind::row) number(owner->where_[id_ - row0] + 1);
        if (k == Kind::option) number(id_ - option0 + 1);
        if (k == Kind::tab) number(id_ - tab0 + 1);
        break;
    case UIA_SizeOfSetPropertyId:
        if (k == Kind::row) number(static_cast<int>(owner->shown_.size()));
        if (k == Kind::option) number(static_cast<int>(owner->options(owner->open_).size()));
        if (k == Kind::tab) number(page_count);
        break;
    default: break;
    }
    return S_OK;
}
HRESULT Element::Navigate(NavigateDirection direction, IRawElementProviderFragment** value) {
    *value = nullptr;
    if (!alive()) return UIA_E_ELEMENTNOTAVAILABLE;
    const auto* owner = root_->owner();
    const auto k = kind(id_);
    if (direction == NavigateDirection_Parent) {
        if (parent()) return root_->give(parent(), value);
        *value = root_;
        root_->AddRef();
        return S_OK;
    }
    if (direction == NavigateDirection_FirstChild || direction == NavigateDirection_LastChild) {
        const bool last = direction == NavigateDirection_LastChild;
        if (k == Kind::tabs) return root_->give(tab0 + (last ? page_count - 1 : 0), value);
        if (k == Kind::choice && owner->open_ == id_) return root_->give(option0 + (last ? static_cast<int>(owner->options(id_).size()) - 1 : 0), value);
        if (k == Kind::list && !owner->shown_.empty()) return root_->give(row0 + (last ? owner->shown_.back() : owner->shown_.front()), value);
        return S_OK;
    }
    const int by = direction == NavigateDirection_NextSibling ? 1 : -1;
    if (k == Kind::row) {
        const auto next = owner->where_[id_ - row0] + by;
        return next >= 0 && next < static_cast<int>(owner->shown_.size()) ? root_->give(row0 + owner->shown_[next], value) : S_OK;
    }
    if (k == Kind::tab || k == Kind::option) {
        const int first = k == Kind::tab ? tab0 : option0, size = k == Kind::tab ? page_count : static_cast<int>(owner->options(owner->open_).size());
        const int next = id_ - first + by;
        return next >= 0 && next < size ? root_->give(first + next, value) : S_OK;
    }
    return root_->beside(id_, by, value);
}
HRESULT Element::get_BoundingRectangle(UiaRect* value) {
    *value = {};
    if (!alive()) return UIA_E_ELEMENTNOTAVAILABLE;
    const auto* owner = root_->owner();
    const auto box = owner->view(id_);
    const float s = owner->unit();
    POINT corner{};
    ClientToScreen(owner->window_, &corner);
    *value = {corner.x + box.x * s, corner.y + box.y * s, box.w * s, box.h * s};
    return S_OK;
}
HRESULT Element::SetFocus() {
    if (!alive()) return UIA_E_ELEMENTNOTAVAILABLE;
    auto* owner = root_->owner();
    if (kind(id_) == Kind::row) { owner->focus(list); owner->row(owner->where_[id_ - row0]); }
    else if (kind(id_) == Kind::option) owner->hover_option(id_ - option0);
    else if (kind(id_) == Kind::tab) { owner->go(id_ - tab0); owner->focus(tabs); }
    else owner->focus(id_);
    return S_OK;
}
HRESULT Element::Select() {
    if (!alive()) return UIA_E_ELEMENTNOTAVAILABLE;
    auto* owner = root_->owner();
    if (kind(id_) == Kind::row) owner->row(owner->where_[id_ - row0]);
    else if (kind(id_) == Kind::option) return post();
    else owner->go(id_ - tab0);
    return S_OK;
}
HRESULT Element::ScrollIntoView() {
    if (!alive()) return UIA_E_ELEMENTNOTAVAILABLE;
    auto* owner = root_->owner();
    if (kind(id_) == Kind::row) owner->reveal(owner->view(id_));
    return S_OK;
}
namespace {
VARIANT said(int value) { VARIANT v; VariantInit(&v); v.vt = VT_I4; v.lVal = value; return v; }
VARIANT said(double value) { VARIANT v; VariantInit(&v); v.vt = VT_R8; v.dblVal = value; return v; }
VARIANT said(const std::wstring& value) { VARIANT v; VariantInit(&v); v.vt = VT_BSTR; v.bstrVal = SysAllocString(value.c_str()); return v; }
} // namespace

// ---------- janela ----------

bool Panel::open(const Options& options) {
    if (window_) { SetForegroundWindow(window_); return true; }
    options_ = options;
    WNDCLASSW type{};
    type.lpfnWndProc = route;
    type.hInstance = GetModuleHandleW(nullptr);
    type.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    type.lpszClassName = window_class;
    RegisterClassW(&type);
    MONITORINFO info{sizeof(info), {}, {}, 0};
    POINT mouse{};
    GetCursorPos(&mouse);
    const auto monitor = MonitorFromPoint(mouse, MONITOR_DEFAULTTOPRIMARY);
    GetMonitorInfoW(monitor, &info);
    UINT across = 96;
    dpi_ = options.dpi;
    if (!dpi_) { GetDpiForMonitor(monitor, MDT_EFFECTIVE_DPI, &dpi_, &across); if (!dpi_) dpi_ = 96; }
    const auto& work = info.rcWork;
    // Só nas imagens a janela pode passar da tela. Assim as medidas não dependem do computador.
    const int most_w = options.screen ? work.right - work.left : 8000, most_h = options.screen ? work.bottom - work.top : 8000;
    const int w = std::min<int>(MulDiv(options.size.cx, dpi_, 96), most_w), h = std::min<int>(MulDiv(options.size.cy, dpi_, 96), most_h);
    // Com barra de título de verdade, o Narrador fala nas setas. A parte dela é desenhada aqui.
    constexpr DWORD style = WS_CAPTION | WS_SYSMENU | WS_THICKFRAME | WS_MINIMIZEBOX | WS_MAXIMIZEBOX;
    if (!CreateWindowExW(options.screen ? WS_EX_NOREDIRECTIONBITMAP : 0, window_class, L"Painéis do Enuncy", style, work.left + std::max(0, int(work.right - work.left - w) / 2),
            work.top + std::max(0, int(work.bottom - work.top - h) / 2), w, h, nullptr, nullptr, type.hInstance, this)) return false;
    const MARGINS frame{0, 0, 1, 0};
    DwmExtendFrameIntoClientArea(window_, &frame);
    terms_ = invent(options.terms);
    sorted_.resize(terms_.size());
    for (std::size_t i = 0; i < sorted_.size(); ++i) sorted_[i] = static_cast<int>(i);
    std::ranges::sort(sorted_, [&](int a, int b) { return terms_[a].key < terms_[b].key; });
    root_ = new Root(this);
    search_ = std::make_unique<Line>();
    word_ = std::make_unique<Line>();
    if (!search_->start(window_, kit_.writing(), synced, L"Buscar no dicionário", 64, &timers_) ||
        !word_->start(window_, kit_.writing(), synced, L"Grafia certa", 64, &timers_)) { close(); return false; }
    search_->scale(dpi_);
    word_->scale(dpi_);
    page_ = dictionary;
    at_ = search;
    filter(false);
    recolor();
    arrange();
    if (options.screen && !surface_.create(window_)) { close(); return false; }
    if (options.screen) {
        ShowWindow(window_, SW_SHOWNORMAL);
        SetForegroundWindow(window_);
        SetFocus(window_);
        UpdateWindow(window_);
    }
    return true;
}

void Panel::close() {
    if (!window_) return;
    if (GetCapture() == window_) ReleaseCapture();
    if (moving_) KillTimer(window_, frame_timer);
    moving_ = false;
    for (auto* line : {search_.get(), word_.get()}) if (line) line->focus(false);
    if (root_) {
        root_->detach();
        UiaReturnRawElementProvider(window_, 0, 0, nullptr);
        UiaDisconnectProvider(root_);
    }
    const auto window = window_;
    DestroyWindow(window);
    search_.reset();
    word_.reset();
    surface_.drop();
    if (root_) std::exchange(root_, nullptr)->Release();
    timers_.clear();
    // Fechada, a janela devolve também os termos.
    std::vector<Term>().swap(terms_);
    for (auto* v : {&sorted_, &shown_, &where_}) std::vector<int>().swap(*v);
    std::vector<Node>().swap(nodes_);
    offset_ = slide_ = drift_ = mark_from_ = 0;
    open_ = over_ = pressed_ = nothing;
    caption_ = row_ = order_ = scope_ = 0;
    level_ = 93;
    learn_ = capturing_ = keyed_ = false;
    key_ = L"Ctrl + Mouse 4";
    refusal_.clear();
    note_.clear();
    grab_.reset();
    saved_ = switched_ = paged_ = unfolded_ = -1e9;
}

void Panel::spare(Kit& kit) {
    if (auto* screen = kit.screen()) screen->ClearResources(0);
    ComPtr<IDXGIDevice3> device;
    if (kit.dxgi() && SUCCEEDED(kit.dxgi()->QueryInterface(IID_PPV_ARGS(&device)))) device->Trim();
    HEAP_OPTIMIZE_RESOURCES_INFORMATION all{HEAP_OPTIMIZE_RESOURCES_CURRENT_VERSION, 0};
    HeapSetInformation(nullptr, HeapOptimizeResources, &all, sizeof(all));
}

double Panel::now() const { return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count(); }
float Panel::progress(double start, double length) const {
    return options_.motion ? static_cast<float>(std::clamp((now() - start) / length, 0., 1.)) : 1;
}
void Panel::animate() {
    if (!window_) return;
    const double time = now();
    const bool wanted = options_.motion && options_.screen && (time - saved_ < 1.6 || time - switched_ < .3 || time - paged_ < .45 || time - unfolded_ < .22);
    if (wanted && !moving_) SetTimer(window_, frame_timer, 15, nullptr);
    if (!wanted && moving_) KillTimer(window_, frame_timer);
    moving_ = wanted;
    InvalidateRect(window_, nullptr, FALSE);
}

void Panel::recolor() {
    palette_ = options_.colors ? *options_.colors : choose_palette(options_.theme);
    const bool dark = GetRValue(palette_.back) < 128;
    edge_ = palette_.contrast ? palette_.ink : dark ? RGB(0x76, 0x7c, 0x85) : RGB(0x86, 0x8d, 0x97);
    side_ = palette_.contrast ? palette_.back : dark ? RGB(0x1a, 0x1c, 0x1f) : RGB(0xf5, 0xf6, 0xf8);
    const TextColors colors{palette_.back, palette_.ink, palette_.dim, palette_.selection, palette_.selected, palette_.live};
    search_->paint(colors);
    word_->paint(colors);
    const BOOL on = dark;
    DwmSetWindowAttribute(window_, DWMWA_USE_IMMERSIVE_DARK_MODE, &on, sizeof(on));
    InvalidateRect(window_, nullptr, FALSE);
}

std::vector<std::wstring> Panel::options(int id) const {
    if (id == order) return {L"Mais usados", L"De A a Z"};
    if (id == scope) return {L"Todos os programas", L"Editor de Código", L"Bloco de Teste", L"Agenda Fictícia"};
    if (id == pages) return {std::begin(page_names), std::end(page_names)};
    return {};
}
const Panel::Node* Panel::node(int id) const {
    const auto found = std::ranges::find(nodes_, id, &Node::id);
    return found == nodes_.end() ? nullptr : &*found;
}
std::wstring Panel::name(int id) const {
    if (id >= row0) {
        const auto& term = terms_[id - row0];
        return term.name + L", " + (term.variants.empty() ? L"sem variantes" : term.variants) + L", " + uses(term.uses);
    }
    if (id >= option0) return options(open_)[id - option0];
    if (id >= tab0) return page_names[id - tab0];
    const auto* n = node(id);
    return n ? n->name : L"";
}

// Tudo em pixels a 100%. O que rola guarda a posição dentro da página.
void Panel::arrange() {
    if (!root_) return;
    RECT client{};
    GetClientRect(window_, &client);
    const float s = unit();
    width_ = client.right / s;
    height_ = client.bottom / s;
    narrow_ = width_ < 720;
    stacked_ = width_ <= 560;
    nodes_.clear();
    const float left = (narrow_ ? 0 : 236.f) + (narrow_ ? 20 : 32), wide = width_ - left - (narrow_ ? 20 : 32);
    if (narrow_) {
        const float w = std::min(wide, kit_.width(page_names[page_], control_type) + 44);
        nodes_.push_back({pages, {left, 58, w, item}, false, L"Página", L""});
        if (at_ == tabs) at_ = pages;
    } else {
        nodes_.push_back({tabs, {0, bar, 236, height_ - bar}, false, L"Páginas", L""});
        nodes_.push_back({title, {left, 64, wide - 90, 32}, false, page_names[page_], L""});
        if (at_ == pages) at_ = tabs;
    }
    float y = 20;
    if (page_ == dictionary) {
        const float order_w = kit_.width(options(order)[order_], control_type) + 44, add_w = kit_.width(L"Adicionar termo", button_type) + 55;
        const bool two = wide < 200 + 16 + order_w + add_w;
        const float search_w = wide - order_w - 8 - (two ? 0 : add_w + 8);
        nodes_.push_back({search, {left, y, search_w, item}, true, L"Buscar no dicionário", L""});
        nodes_.push_back({order, {left + search_w + 8, y, order_w, item}, true, L"Ordem", L""});
        if (two) y += item + 8;
        nodes_.push_back({add, {two ? left : left + wide - add_w, y, add_w, item}, true, L"Adicionar termo", L""});
        y += item + 8;
        const float most = 58 * kit_.width(L"0", help_type);
        const auto line = [&](int id, const wchar_t* label, const std::wstring& help, float w, float h) {
            const float room = stacked_ ? wide : wide - w - 24;
            float text = 21;
            if (!help.empty()) text += 1 + kit_.height(help, help_type, std::min(room, most));
            const bool refused = id == shortcut && !refusal_.empty();
            const float said = refused ? 6 + kit_.height(refusal_, help_type, std::min(room, most) - 24) : 0;
            const float inner = stacked_ ? text + said + 8 + item : std::max(text + said, item);
            const float top = y + 13 + (stacked_ ? text + said + 8 : (inner - item) / 2);
            nodes_.push_back({id, {stacked_ ? left : left + wide - w, top + (item - h) / 2, w, h}, true, label, help});
            if (refused) nodes_.push_back({reason, {left, y + 13 + (stacked_ ? 0 : (inner - text - said) / 2) + text + 6, std::min(room, most), said - 6}, true, refusal_, L""});
            y += 26 + inner;
        };
        line(word, L"Grafia certa", L"Acento e maiúscula saem como você escrever.", 230, item);
        line(scope, L"Vale em", L"", std::min(wide, kit_.width(options(scope)[scope_], control_type) + 44), item);
        line(learn, L"Aprender com as correções", learn_ ? L"Ligado. Nomes corrigidos entram sozinhos, com aviso e desfazer." : L"Desligado. Só entra aqui o que você adicionar.", 44, 24);
        line(opacity, L"Opacidade", L"De 80% a 100%. O alto contraste do Windows vence esta escolha.", 272, 28);
        const float keys_w = std::max(148.f, kit_.width(capturing_ ? L"Aperte a nova tecla" : key_, button_type) + 28);
        line(shortcut, L"Iniciar um ditado", L"Fora de um ditado, só esta tecla é tratada.", keys_w, item);
        y += 8;
        const float tall = shown_.empty() ? 96 : row_height * shown_.size();
        if (shown_.empty()) nodes_.push_back({empty, {left, y, wide, tall}, true, L"Nada com “" + search_->text() + L"”. A busca olha a grafia certa e as variantes.", L""});
        else nodes_.push_back({list, {left - 10, y, wide + 20, tall}, true, L"Termos", L""});
        y += tall + 28;
    } else {
        nodes_.push_back({empty, {left, y, wide, 42}, true, L"Esta página não faz parte da prova.", L""});
        y += 70;
        if (at_ != tabs && at_ != pages) at_ = narrow_ ? pages : tabs;
    }
    length_ = y;
    offset_ = std::clamp(offset_, 0.f, std::max(0.f, length_ - viewport().h));
    if (!narrow_) drift(drift_);
    place_boxes();
    InvalidateRect(window_, nullptr, FALSE);
}
void Panel::place_boxes() {
    const float s = unit();
    for (const int id : {search, word}) {
        if (!node(id)) continue;
        auto box = view(id);
        // Com a lista rolada até o fim, o campo ficaria 230 mil pixels acima, e o Rich Edit com foco derruba o processo.
        box.y = std::clamp(box.y, -2 * box.h, height_ + box.h);
        // O controle ocupa o contorno inteiro, para o clique e o leitor de tela. O recuo deixa a linha no meio.
        line(id)->area({std::lround(box.x * s), std::lround(box.y * s), std::lround((box.x + box.w) * s), std::lround((box.y + box.h) * s)});
    }
}
Box Panel::viewport() const { const float left = narrow_ ? 0 : 236.f; return {left, body_top, width_ - left, std::max(0.f, height_ - body_top)}; }
Box Panel::view(int id) const {
    if (id >= row0) {
        const auto* n = node(list);
        if (!n) return {};
        return {n->box.x, body_top + n->box.y - offset_ + row_height * where_[id - row0], n->box.w, row_height - 1};
    }
    if (id >= option0) return option_box(id - option0);
    if (id >= tab0) return {8, tab_top(id - tab0) - drift_, 220, 38};
    const auto* n = node(id);
    if (!n) return {};
    auto box = n->box;
    if (n->flow) box.y += body_top - offset_;
    return box;
}
Box Panel::option_box(int index) const {
    const auto from = view(open_);
    const auto texts = options(open_);
    float w = from.w;
    for (const auto& t : texts) w = std::max(w, const_cast<Kit&>(kit_).width(t, control_type) + 56);
    const float below = height_ - from.y - from.h - 12, above = from.y - bar - 8;
    const float whole = std::min(300.f, item * texts.size() + 10);
    const bool under = below >= whole || below >= above;
    const float h = std::min(whole, under ? below : above);
    const Box all{std::clamp(from.x, 8.f, std::max(8.f, width_ - w - 8)), under ? from.y + from.h + 4 : from.y - h - 4, w, h};
    if (index < 0) return all;
    return {all.x + 5, all.y + 5 + item * index - slide_, all.w - 10, item};
}

int Panel::hit(float x, float y) const {
    if (open_) {
        const auto all = option_box(-1);
        if (all.contains(x, y)) {
            for (int i = 0; i < static_cast<int>(options(open_).size()); ++i) if (option_box(i).contains(x, y)) return option0 + i;
            return nothing;
        }
    }
    if (!narrow_ && x < 236) {
        for (int i = 0; i < page_count; ++i) if (y > bar && view(tab0 + i).contains(x, y)) return tab0 + i;
        return y > bar ? tabs : nothing;
    }
    const auto seen = viewport();
    for (const auto& n : nodes_) {
        if (n.id == tabs || (n.flow && !seen.contains(x, y)) || !view(n.id).contains(x, y)) continue;
        if (n.id != list) return n.id;
        const auto place = static_cast<std::size_t>((y - view(list).y) / row_height);
        return place < shown_.size() ? row0 + shown_[place] : list;
    }
    return nothing;
}
std::vector<int> Panel::order_of_reading() const {
    std::vector<int> ids;
    for (const auto& n : nodes_) ids.push_back(n.id);
    return ids;
}
std::vector<int> Panel::stops() const {
    std::vector<int> ids;
    for (const auto& n : nodes_) if (const auto k = kind(n.id); k != Kind::heading && k != Kind::note) ids.push_back(n.id);
    return ids;
}
int Panel::focused() const {
    if (open_) return option0 + pick_;
    if (at_ == tabs) return tab0 + page_;
    return at_ == list && !shown_.empty() ? row0 + shown_[row_] : at_;
}

// ---------- ações ----------

void Panel::moved(int id) { if (root_) root_->raise(id, UIA_AutomationFocusChangedEventId); }
void Panel::focus(int id, bool keyed) {
    if (!node(id)) return;
    if (capturing_ && id != shortcut) capture(false);
    if (open_ && id != open_) { open_ = nothing; }
    const auto before = at_;
    at_ = id;
    keyed_ = keyed;
    if (GetFocus() != window_ && IsWindowVisible(window_)) SetFocus(window_);
    else for (const int other : {search, word}) {
        auto* box = line(other);
        if ((before == other) == (at_ == other)) continue;
        box->send(at_ == other ? WM_SETFOCUS : WM_KILLFOCUS);
        box->focus(at_ == other);
    }
    if (at_ == list) { if (keyed) reveal(view(focused())); }
    else if (const auto* n = node(id); n->flow) reveal(view(id));
    moved(focused());
    InvalidateRect(window_, nullptr, FALSE);
}
void Panel::step(bool back) {
    const auto ids = stops();
    const int size = static_cast<int>(ids.size());
    const int now_at = static_cast<int>(std::ranges::find(ids, at_) - ids.begin());
    const int next = ids[(now_at + (back ? size - 1 : 1)) % size];
    if (auto* box = line(next)) box->send(EM_SETSEL, 0, -1);
    focus(next);
}
void Panel::reveal(const Box& box) {
    const auto seen = viewport();
    if (box.y - 12 < seen.y) scroll(offset_ + box.y - 12 - seen.y);
    else if (box.y + box.h + 12 > seen.y + seen.h) scroll(offset_ + std::min(box.y - 12 - seen.y, box.y + box.h + 12 - seen.y - seen.h));
}
void Panel::scroll(float y) {
    const float next = std::clamp(y, 0.f, std::max(0.f, length_ - viewport().h));
    if (next == offset_) return;
    offset_ = next;
    place_boxes();
    InvalidateRect(window_, nullptr, FALSE);
}
void Panel::go(int page) {
    if (page == page_ || page < 0 || page >= page_count) return;
    mark_from_ = tab_top(page_) + 19;
    page_ = page;
    offset_ = 0;
    refusal_.clear();
    paged_ = now();
    arrange();
    drift(drift_);
    root_->raise(tab0 + page_, UIA_SelectionItem_ElementSelectedEventId);
    if (at_ == tabs) moved(focused());
    animate();
}
// Em janela baixa, a lista de páginas rola e a página atual fica à vista.
void Panel::drift(float y) {
    const float room = height_ - bar, top = tab_top(page_) - bar - 8, whole = tab_top(page_count - 1) + 38 + 12 - bar;
    if (y > top) y = top;
    if (y < top + 54 - room) y = top + 54 - room;
    drift_ = std::clamp(y, 0.f, std::max(0.f, whole - room));
}
void Panel::unfold(int id) {
    open_ = id;
    pick_ = chosen(id);
    slide_ = 0;
    unfolded_ = now();
    hover_option(pick_);
    root_->changed(id, UIA_ExpandCollapseExpandCollapseStatePropertyId, said(ExpandCollapseState_Collapsed), said(ExpandCollapseState_Expanded));
    animate();
}
void Panel::fold_menu() {
    const int id = std::exchange(open_, nothing);
    if (!id) return;
    root_->changed(id, UIA_ExpandCollapseExpandCollapseStatePropertyId, said(ExpandCollapseState_Expanded), said(ExpandCollapseState_Collapsed));
    moved(focused());
    InvalidateRect(window_, nullptr, FALSE);
}
void Panel::hover_option(int index) {
    pick_ = std::clamp(index, 0, static_cast<int>(options(open_).size()) - 1);
    const float inner = option_box(-1).h - 10;
    slide_ = std::clamp(slide_, std::max(0.f, item * (pick_ + 1) - inner), item * pick_);
    moved(focused());
    InvalidateRect(window_, nullptr, FALSE);
}
void Panel::choose(int index) {
    const int id = open_;
    const auto before = options(id)[chosen(id)];
    const bool other = index != chosen(id);
    fold_menu();
    if (!other) return;
    if (id == pages) { go(index); return; }
    (id == order ? order_ : scope_) = index;
    if (id == order) filter(false);
    root_->changed(id, UIA_ValueValuePropertyId, said(before), said(options(id)[index]));
    arrange();
    saved();
}
void Panel::saved() {
    saved_ = now();
    animate();
}
void Panel::toggle() {
    learn_ = !learn_;
    switched_ = now();
    root_->changed(learn, UIA_ToggleToggleStatePropertyId, said(learn_ ? ToggleState_Off : ToggleState_On), said(learn_ ? ToggleState_On : ToggleState_Off));
    arrange();
    saved();
}
void Panel::level(int value) {
    value = std::clamp(value, 80, 100);
    if (value == level_) return;
    const int before = std::exchange(level_, value);
    root_->changed(opacity, UIA_RangeValueValuePropertyId, said(double(before)), said(double(value)));
    root_->changed(opacity, UIA_ValueValuePropertyId, said(std::to_wstring(before) + L"%"), said(std::to_wstring(value) + L"%"));
    saved();
}
void Panel::capture(bool on) {
    if (capturing_ == on) return;
    capturing_ = on;
    refusal_.clear();
    arrange();
    if (on) root_->tell(L"Aperte a nova tecla. Esc desiste.");
}
// As mesmas recusas do protótipo. Nada fora desta janela é observado.
void Panel::capture(WPARAM key, bool mouse) {
    if (!mouse && (key == VK_CONTROL || key == VK_SHIFT || key == VK_MENU || key == VK_LWIN || key == VK_RWIN)) return;
    const bool ctrl = down(VK_CONTROL), shift = down(VK_SHIFT), alt = down(VK_MENU);
    if (!mouse && key == VK_ESCAPE && !ctrl && !shift && !alt) { capture(false); return; }
    if (!mouse && key == VK_TAB && !ctrl && !alt) { capture(false); step(shift); return; }
    std::wstring name = mouse ? (key == XBUTTON1 ? L"Mouse 4" : L"Mouse 5") : L"", why;
    const bool function = !mouse && key >= VK_F1 && key <= VK_F24, letter = !mouse && ((key >= 'A' && key <= 'Z') || (key >= '0' && key <= '9'));
    if (function) name = L"F" + std::to_wstring(key - VK_F1 + 1);
    if (letter) name = static_cast<wchar_t>(key);
    if (!mouse && ctrl && alt) why = L"Ctrl + Alt é o AltGr do teclado brasileiro. Escolha outra.";
    else if (!mouse && alt && key == VK_F4) why = L"Alt + F4 fecha programas. Escolha outra.";
    else if (down(VK_LWIN) || down(VK_RWIN)) why = L"As combinações com a tecla Windows são do sistema.";
    else if (letter && ctrl + shift + alt < 2) why = L"Letra ou número precisa de dois modificadores, como Ctrl + Shift.";
    else if (name.empty()) why = L"Esta tecla não serve. Use F1 a F24, um botão lateral do mouse ou uma letra com dois modificadores.";
    if (!why.empty()) {
        refusal_ = why;
        arrange();
        root_->tell(why);
        return;
    }
    const auto before = key_;
    key_ = std::wstring(ctrl ? L"Ctrl + " : L"") + (alt ? L"Alt + " : L"") + (shift ? L"Shift + " : L"") + name;
    capturing_ = false;
    refusal_.clear();
    arrange();
    root_->changed(shortcut, UIA_ValueValuePropertyId, said(before), said(key_));
    root_->tell(key_ + L" guardado");
    saved();
}
void Panel::row(std::ptrdiff_t place) {
    if (shown_.empty()) return;
    row_ = static_cast<int>(std::clamp<std::ptrdiff_t>(place, 0, static_cast<std::ptrdiff_t>(shown_.size()) - 1));
    reveal(view(row0 + shown_[row_]));
    root_->raise(row0 + shown_[row_], UIA_SelectionItem_ElementSelectedEventId);
    if (at_ == list) moved(focused());
    InvalidateRect(window_, nullptr, FALSE);
}
void Panel::filter(bool tell) {
    const auto wanted = search_ ? fold(search_->text()) : std::wstring();
    shown_.clear();
    where_.assign(terms_.size(), -1);
    const auto take = [&](int index) {
        if (!wanted.empty() && terms_[index].key.find(wanted) == std::wstring::npos) return;
        where_[index] = static_cast<int>(shown_.size());
        shown_.push_back(index);
    };
    // Os termos já estão do mais usado ao menos usado.
    if (order_) for (const int index : sorted_) take(index);
    else for (int i = 0; i < static_cast<int>(terms_.size()); ++i) take(i);
    row_ = 0;
    if (at_ == list && shown_.empty()) at_ = search;
    if (!root_ || !tell) return;
    root_->renewed();
    root_->tell(shown_.empty() ? L"Nenhum termo" : shown_.size() == 1 ? L"1 termo" : thousands(shown_.size()) + L" termos");
}
void Panel::insert() {
    const auto& text = word_->text();
    if (text.empty() || std::ranges::any_of(terms_, [&](const Term& t) { return t.name == text; })) {
        root_->tell(text.empty() ? L"Escreva a grafia certa" : L"Este termo já está no dicionário");
        focus(word);
        return;
    }
    Term term{text, L"", fold(text), 0};
    const auto at = std::ranges::lower_bound(sorted_, term.key, {}, [&](int i) -> const std::wstring& { return terms_[i].key; });
    sorted_.insert(at, static_cast<int>(terms_.size()));
    terms_.push_back(std::move(term));
    word_->text(L"");
    root_->tell(terms_.back().name + L" adicionado");
    filter(false);
    root_->renewed();
    arrange();
    saved();
}
void Panel::act(int id) {
    switch (kind(id)) {
    case Kind::tab: go(id - tab0); break;
    case Kind::choice: if (open_ == id) fold_menu(); else { focus(id, keyed_); unfold(id); } break;
    case Kind::option: if (open_) choose(id - option0); break;
    case Kind::button: insert(); break;
    case Kind::toggle: toggle(); break;
    case Kind::keys: focus(id, keyed_); capture(!capturing_); break;
    case Kind::row:
        // Abrir um termo leva a grafia dele ao campo.
        word_->text(terms_[id - row0].name);
        focus(word);
        break;
    default: break;
    }
}
void Panel::settle() {
    if (search_->take()) {
        filter(true);
        arrange();
    }
    word_->take();
    InvalidateRect(window_, nullptr, FALSE);
}

// Verdadeiro se a tecla era da janela, e o campo não deve recebê-la.
bool Panel::command(WPARAM key) {
    const bool shift = down(VK_SHIFT), ctrl = down(VK_CONTROL), alt = down(VK_MENU);
    if (capturing_) { capture(key, false); return true; }
    const bool forward = key == VK_DOWN || key == VK_RIGHT, back = key == VK_UP || key == VK_LEFT;
    if (key != VK_SHIFT && key != VK_CONTROL && key != VK_MENU) keyed_ = true;
    if (open_) {
        if (key == VK_TAB) { fold_menu(); step(shift); }
        else if (key == VK_ESCAPE || (alt && key == VK_UP)) fold_menu();
        else if (key == VK_RETURN || key == VK_SPACE) choose(pick_);
        else if (key == VK_HOME || key == VK_END) hover_option(key == VK_HOME ? 0 : 1000);
        else if (forward || back) hover_option(pick_ + (forward ? 1 : -1));
        return true;
    }
    if (key == VK_TAB && !ctrl && !alt) { step(shift); return true; }
    if (key == 'F' && ctrl && !alt && node(search)) { focus(search); search_->send(EM_SETSEL, 0, -1); return true; }
    if (key == VK_ESCAPE) {
        if (at_ == search && !search_->text().empty()) { search_->text(L""); filter(true); arrange(); }
        else PostMessageW(window_, WM_CLOSE, 0, 0);
        return true;
    }
    const bool press = key == VK_RETURN || key == VK_SPACE;
    switch (kind(at_)) {
    case Kind::text:
        if (key == VK_RETURN) { if (at_ == word) insert(); return true; }
        // O Rich Edit aceitaria formatação e colaria com ela.
        if (key == 'V' && ctrl && !alt) { line(at_)->send(EM_PASTESPECIAL, CF_UNICODETEXT); settle(); return true; }
        return ctrl && !alt && ((key >= 'A' && key <= 'Z' && key != 'A' && key != 'C' && key != 'X' && key != 'Y' && key != 'Z') || (key >= '0' && key <= '9') || key >= VK_OEM_1);
    case Kind::tabs:
        if (forward || back) go((page_ + (forward ? 1 : page_count - 1)) % page_count);
        else if (key == VK_HOME || key == VK_END) go(key == VK_HOME ? 0 : page_count - 1);
        else return false;
        return true;
    case Kind::choice: if (press || key == VK_DOWN || key == VK_UP || key == VK_F4) { unfold(at_); return true; } return false;
    case Kind::toggle: case Kind::button: case Kind::keys: if (press) { act(at_); return true; } return false;
    case Kind::slider: {
        const int by = key == VK_RIGHT || key == VK_UP ? 1 : key == VK_LEFT || key == VK_DOWN ? -1 : key == VK_PRIOR ? 5 : key == VK_NEXT ? -5 : key == VK_HOME ? -100 : key == VK_END ? 100 : 0;
        if (by) level(level_ + by);
        return by != 0;
    }
    case Kind::list: {
        const int page = std::max(1, static_cast<int>(viewport().h / row_height) - 1);
        if (press) act(focused());
        else if (key == VK_DOWN || key == VK_UP) row(row_ + (key == VK_DOWN ? 1 : -1));
        else if (key == VK_NEXT || key == VK_PRIOR) row(row_ + (key == VK_NEXT ? page : -page));
        else if (key == VK_HOME || key == VK_END) row(key == VK_HOME ? 0 : static_cast<std::ptrdiff_t>(shown_.size()));
        else return false;
        return true;
    }
    default: return false;
    }
}
void Panel::drag(float x, float y) {
    if (pressed_ == opacity) {
        const auto box = view(opacity);
        level(80 + static_cast<int>(std::lround(std::clamp((x - box.x - 9) / 202, 0.f, 1.f) * 20)));
    } else if (grab_) {
        const float seen = viewport().h, thumb = std::max(32.f, seen * seen / length_);
        scroll((y - *grab_ - body_top) / std::max(1.f, seen - thumb) * (length_ - seen));
    }
}

LRESULT CALLBACK Panel::route(HWND window, UINT message, WPARAM w, LPARAM l) {
    if (message == WM_NCCREATE) SetWindowLongPtrW(window, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(reinterpret_cast<CREATESTRUCTW*>(l)->lpCreateParams));
    auto* self = reinterpret_cast<Panel*>(GetWindowLongPtrW(window, GWLP_USERDATA));
    if (!self) return DefWindowProcW(window, message, w, l);
    if (message == WM_NCDESTROY) {
        SetWindowLongPtrW(window, GWLP_USERDATA, 0);
        self->window_ = nullptr;
        return DefWindowProcW(window, message, w, l);
    }
    self->window_ = window;
    return self->handle(message, w, l);
}
LRESULT Panel::handle(UINT message, WPARAM w, LPARAM l) {
    const auto standard = [&] { return DefWindowProcW(window_, message, w, l); };
    if (message == WM_NCCALCSIZE) {
        if (!w) return standard();
        if (IsZoomed(window_)) {
            MONITORINFO info{sizeof(info), {}, {}, 0};
            GetMonitorInfoW(MonitorFromWindow(window_, MONITOR_DEFAULTTONEAREST), &info);
            reinterpret_cast<NCCALCSIZE_PARAMS*>(l)->rgrc[0] = info.rcWork;
        }
        return 0;
    }
    if (message == WM_GETMINMAXINFO) {
        auto* limits = reinterpret_cast<MINMAXINFO*>(l);
        limits->ptMinTrackSize = {MulDiv(480, dpi_, 96), MulDiv(360, dpi_, 96)};
        if (!options_.screen) limits->ptMaxTrackSize = {8000, 8000};
        return 0;
    }
    if (!root_) return standard();
    const float s = unit();
    const auto place = [&](bool screen) {
        POINT p{GET_X_LPARAM(l), GET_Y_LPARAM(l)};
        if (screen) ScreenToClient(window_, &p);
        return p;
    };
    const auto text = [&]() -> LRESULT {
        auto* box = line(at_);
        LRESULT result = 0;
        if (!box) return standard();
        const bool used = box->route(message, w, l, result);
        settle();
        return used ? result : standard();
    };
    switch (message) {
    case WM_NCHITTEST: {
        const auto p = place(true);
        const float x = p.x / s, y = p.y / s, grip = 6;
        if (!IsZoomed(window_)) {
            const bool a = x < grip, b = x >= width_ - grip, c = y < grip, d = y >= height_ - grip;
            if (c) return a ? HTTOPLEFT : b ? HTTOPRIGHT : HTTOP;
            if (d) return a ? HTBOTTOMLEFT : b ? HTBOTTOMRIGHT : HTBOTTOM;
            if (a || b) return a ? HTLEFT : HTRIGHT;
        }
        if (y >= bar) return HTCLIENT;
        return x >= width_ - 46 ? HTCLOSE : x >= width_ - 92 ? HTMAXBUTTON : x >= width_ - 138 ? HTMINBUTTON : HTCAPTION;
    }
    case WM_NCMOUSEMOVE: case WM_NCMOUSELEAVE: {
        const int next = message == WM_NCMOUSEMOVE && (w == HTCLOSE || w == HTMAXBUTTON || w == HTMINBUTTON) ? static_cast<int>(w) : 0;
        if (next != caption_) {
            caption_ = next;
            TRACKMOUSEEVENT track{sizeof(track), TME_LEAVE | TME_NONCLIENT, window_, 0};
            TrackMouseEvent(&track);
            InvalidateRect(window_, nullptr, FALSE);
        }
        return standard();
    }
    case WM_NCLBUTTONDOWN:
        // O Windows desenharia os botões antigos.
        if (w == HTCLOSE || w == HTMAXBUTTON || w == HTMINBUTTON) return 0;
        return standard();
    case WM_NCLBUTTONUP:
        if (w == HTCLOSE) PostMessageW(window_, WM_CLOSE, 0, 0);
        else if (w == HTMINBUTTON) ShowWindow(window_, SW_MINIMIZE);
        else if (w == HTMAXBUTTON) ShowWindow(window_, IsZoomed(window_) ? SW_RESTORE : SW_MAXIMIZE);
        else return standard();
        return 0;
    case WM_NCACTIVATE: return DefWindowProcW(window_, message, w, -1);
    case WM_SIZE:
        if (w != SIZE_MINIMIZED) { fold_menu(); arrange(); }
        return 0;
    case WM_DPICHANGED: {
        if (options_.dpi) return 0;
        dpi_ = HIWORD(w);
        search_->scale(dpi_);
        word_->scale(dpi_);
        const auto& r = *reinterpret_cast<RECT*>(l);
        SetWindowPos(window_, nullptr, r.left, r.top, r.right - r.left, r.bottom - r.top, SWP_NOZORDER | SWP_NOACTIVATE);
        arrange();
        return 0;
    }
    case WM_SYSCOLORCHANGE: case WM_SETTINGCHANGE: case WM_THEMECHANGED: recolor(); return standard();
    case WM_GETOBJECT:
        if (static_cast<long>(l) == UiaRootObjectId) return UiaReturnRawElementProvider(window_, w, l, root_);
        return standard();
    case WM_SETFOCUS: case WM_KILLFOCUS: {
        const bool on = message == WM_SETFOCUS;
        if (!on) { fold_menu(); capture(false); }
        if (auto* box = line(at_)) { box->send(message, w, l); box->focus(on); }
        if (on) moved(focused());
        InvalidateRect(window_, nullptr, FALSE);
        return 0;
    }
    case WM_ERASEBKGND: return 1;
    case WM_PAINT: {
        PAINTSTRUCT area{};
        BeginPaint(window_, &area);
        EndPaint(window_, &area);
        if (options_.screen && !present()) ++failures;
        return 0;
    }
    case WM_CLOSE: close(); return 0;
    case synced: settle(); return 0;
    case asked: for (const int id : {int(search), int(word)}) if (reinterpret_cast<LPARAM>(line(id)) == l && at_ != id) focus(id); return 0;
    case invoked: act(static_cast<int>(w)); return 0;
    case WM_TIMER:
        if (w == frame_timer) { animate(); return 0; }
        return text();
    case WM_MOUSEWHEEL:
        if (open_) {
            const float inner = option_box(-1).h - 10;
            slide_ = std::clamp(slide_ - GET_WHEEL_DELTA_WPARAM(w) / 120.f * item, 0.f, std::max(0.f, item * options(open_).size() - inner));
            InvalidateRect(window_, nullptr, FALSE);
        } else if (const auto p = place(true); !narrow_ && p.x / s < 236) {
            const float room = height_ - bar, whole = tab_top(page_count - 1) + 50 - bar;
            drift_ = std::clamp(drift_ - GET_WHEEL_DELTA_WPARAM(w) / 120.f * 100, 0.f, std::max(0.f, whole - room));
            InvalidateRect(window_, nullptr, FALSE);
        } else scroll(offset_ - GET_WHEEL_DELTA_WPARAM(w) / 120.f * 100);
        return 0;
    case WM_LBUTTONDOWN: case WM_LBUTTONDBLCLK: {
        const auto p = place(false);
        const float x = p.x / s, y = p.y / s;
        const int id = hit(x, y);
        keyed_ = false;
        if (GetFocus() != window_) SetFocus(window_);
        if (open_ && kind(id) != Kind::option) { const int was = open_; fold_menu(); if (id == was) return 0; }
        const auto seen = viewport();
        if (length_ > seen.h && x >= width_ - 12 && seen.contains(x, y)) {
            const float thumb = std::max(32.f, seen.h * seen.h / length_), top = body_top + offset_ / (length_ - seen.h) * (seen.h - thumb);
            grab_ = y >= top && y < top + thumb ? y - top : thumb / 2;
            SetCapture(window_);
            drag(x, y);
            return 0;
        }
        pressed_ = id;
        if (line(id)) { focus(id, false); return text(); }
        SetCapture(window_);
        if (kind(id) == Kind::row) { focus(list, false); row(where_[id - row0]); }
        else if (kind(id) == Kind::tab) focus(tabs, false);
        else if (node(id) && kind(id) != Kind::heading && kind(id) != Kind::note && kind(id) != Kind::tabs) focus(id, false);
        drag(x, y);
        InvalidateRect(window_, nullptr, FALSE);
        return 0;
    }
    case WM_MOUSEMOVE: {
        const auto p = place(false);
        if (grab_ || pressed_ == opacity) { drag(p.x / s, p.y / s); return 0; }
        if (line(pressed_)) return text();
        const int id = hit(p.x / s, p.y / s);
        if (id != over_) {
            over_ = id;
            if (kind(id) == Kind::option && pick_ != id - option0) hover_option(id - option0);
            TRACKMOUSEEVENT track{sizeof(track), TME_LEAVE, window_, 0};
            TrackMouseEvent(&track);
            InvalidateRect(window_, nullptr, FALSE);
        }
        return 0;
    }
    case WM_LBUTTONUP: {
        const auto p = place(false);
        const int id = hit(p.x / s, p.y / s), was = std::exchange(pressed_, nothing);
        grab_.reset();
        if (line(was)) return text();
        ReleaseCapture();
        // Um clique na linha só escolhe. O segundo abre, como Enter.
        if (id && id == was && kind(id) != Kind::row) act(id);
        InvalidateRect(window_, nullptr, FALSE);
        return 0;
    }
    case WM_CAPTURECHANGED: pressed_ = nothing; grab_.reset(); return 0;
    case WM_MOUSELEAVE: over_ = nothing; InvalidateRect(window_, nullptr, FALSE); return 0;
    case WM_XBUTTONDOWN:
        if (capturing_) { capture(HIWORD(w), true); return TRUE; }
        return standard();
    case WM_SETCURSOR:
        if (LOWORD(l) != HTCLIENT) return standard();
        SetCursor(LoadCursorW(nullptr, line(over_) ? IDC_IBEAM : IDC_ARROW));
        return TRUE;
    case WM_KEYDOWN: case WM_SYSKEYDOWN:
        // Fora da captura, Alt+F4 e o menu da janela continuam do Windows.
        if ((message == WM_KEYDOWN || capturing_ || (kind(open_ ? open_ : at_) == Kind::choice && (w == VK_DOWN || w == VK_UP))) && command(w)) {
            // A letra desta tecla já foi traduzida e não pode chegar ao texto.
            if (window_) for (MSG extra{}; PeekMessageW(&extra, window_, message == WM_KEYDOWN ? WM_CHAR : WM_SYSCHAR, message == WM_KEYDOWN ? WM_DEADCHAR : WM_SYSDEADCHAR, PM_REMOVE);) {}
            return 0;
        }
        return message == WM_KEYDOWN ? text() : standard();
    case WM_CHAR:
        if (w < 32 && w != 1 && w != 8) return 0;
        // Escrever traz o campo de volta à vista.
        if (line(at_) && !open_) reveal(view(at_));
        return text();
    case WM_KEYUP: case WM_DEADCHAR: case WM_UNICHAR: case WM_IME_STARTCOMPOSITION: case WM_IME_COMPOSITION: case WM_IME_ENDCOMPOSITION:
    case WM_IME_NOTIFY: case WM_IME_CHAR: case WM_IME_REQUEST: case WM_IME_SETCONTEXT: case WM_IME_SELECT: return text();
    default: return standard();
    }
}

// ---------- desenho ----------

bool Panel::present() {
    RECT client{};
    GetClientRect(window_, &client);
    if (!client.right || !client.bottom) return true;
    const auto draw = [&] { return surface_.present(client.right, client.bottom, [&](ID2D1DeviceContext* target) { paint(target); }); };
    if (!draw() && !(surface_.create(window_) && draw())) return false;
    ++frames;
    return true;
}
bool Panel::still(Image& image, std::vector<Said>* said) {
    RECT client{};
    GetClientRect(window_, &client);
    said_ = said;
    const bool made = surface_.picture(client.right, client.bottom, image, [&](ID2D1DeviceContext* target) { paint(target); });
    said_ = nullptr;
    return made;
}
void Panel::write(Pen& pen, const std::wstring& text, const Box& box, Type type, COLORREF color, unsigned style, float opacity) {
    const auto made = kit_.layout(text, type, std::max(1.f, box.w), (style & wrapped) != 0);
    if (!made) return;
    if (said_) said_->push_back({text, box, kit_.width(text, type), (style & wrapped) ? kit_.height(text, type, box.w) : type.size * 1.2f, (style & (shortened | wrapped)) != 0, (style & flowing) != 0});
    if (style & shortened) {
        ComPtr<IDWriteInlineObject> dots;
        kit_.writing()->CreateEllipsisTrimmingSign(made.Get(), &dots);
        const DWRITE_TRIMMING trimming{DWRITE_TRIMMING_GRANULARITY_CHARACTER, 0, 0};
        made->SetTrimming(&trimming, dots.Get());
    }
    made->SetMaxHeight(std::max(1.f, box.h));
    if (!(style & wrapped)) made->SetParagraphAlignment(DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
    if (style & (right | centered)) made->SetTextAlignment(style & right ? DWRITE_TEXT_ALIGNMENT_TRAILING : DWRITE_TEXT_ALIGNMENT_CENTER);
    pen.target()->DrawTextLayout({box.x, box.y}, made.Get(), pen.brush(tint(color, opacity)).Get(), D2D1_DRAW_TEXT_OPTIONS_NONE);
}
void Panel::ring(Pen& pen, const Box& box, float radius, float gap) {
    const auto r = inset(box, -gap);
    pen.target()->DrawRoundedRectangle({r.rect(), radius + gap, radius + gap}, pen.brush(tint(palette_.blue)).Get(), 2);
}
namespace {
void outline(Pen& pen, const Box& box, float radius, COLORREF color, float width = 1) {
    const auto r = inset(box, width / 2);
    pen.target()->DrawRoundedRectangle({r.rect(), radius, radius}, pen.brush(tint(color)).Get(), width);
}
} // namespace
void Panel::paint_button(Pen& pen, const Box& box, const std::wstring& text, bool primary, Glyph glyph) {
    pen.fill(box, tint(primary ? palette_.inverse : palette_.button), 9);
    if (palette_.contrast) outline(pen, box, 9, edge_);
    const auto ink = primary ? palette_.inverted : palette_.ink;
    const float left = glyph == Glyph::none ? 14.f : 39.f;
    if (glyph != Glyph::none) pen.icon(glyph, box.x + 14, box.y + (box.h - 17) / 2, 17, tint(ink));
    write(pen, text, {box.x + left, box.y, box.w - left - 14 + 1, box.h}, button_type, ink, flowing);
}
void Panel::paint_choice(Pen& pen, int id) {
    const auto box = view(id);
    if (over_ == id) pen.fill(box, tint(palette_.button), 9);
    outline(pen, box, 9, edge_);
    write(pen, options(id)[chosen(id)], {box.x + 12, box.y, box.w - 43, box.h}, control_type, palette_.ink, id == pages ? plain : flowing);
    const float turn = open_ == id ? 180 * static_cast<float>(curve(progress(unfolded_, .22))) : 0;
    D2D1_MATRIX_3X2_F before{};
    pen.target()->GetTransform(&before);
    const float x = box.x + box.w - 24, y = box.y + box.h / 2 - 8;
    pen.target()->SetTransform(D2D1::Matrix3x2F::Rotation(turn, {x + 8, y + 8}) * *D2D1::Matrix3x2F::ReinterpretBaseType(&before));
    pen.icon(Glyph::down, x, y, 16, tint(palette_.dim));
    pen.target()->SetTransform(before);
}
void Panel::paint_text(ID2D1DeviceContext* target, Line& line, const Box& box, const wchar_t* hint, Pen& pen) {
    outline(pen, box, 9, edge_);
    if (line.text().empty() && *hint) write(pen, hint, {box.x + 12, box.y, box.w - 24, box.h}, control_type, palette_.dim, flowing);
    const float s = unit();
    D2D1_MATRIX_3X2_F before{};
    target->GetTransform(&before);
    target->SetTransform(D2D1::Matrix3x2F::Identity());
    const auto& area = line.area();
    const D2D1_RECT_F room{area.left + 10 * s, area.top + 2 * s, area.right - 10 * s, area.bottom - 2 * s};
    // O emoji colorido limpa o lugar dele. Em uma camada própria, limpar deixa ver o fundo da página.
    target->PushLayer(D2D1::LayerParameters(room), nullptr);
    line.look();
    line.draw(target);
    target->PopLayer();
    target->SetTransform(before);
}
void Panel::paint(ID2D1DeviceContext* target) {
    const float s = unit();
    target->SetDpi(96, 96);
    target->SetTextAntialiasMode(D2D1_TEXT_ANTIALIAS_MODE_GRAYSCALE);
    target->SetTransform(D2D1::Matrix3x2F::Scale(s, s));
    target->Clear(tint(palette_.back));
    Pen pen(kit_, target);
    pen.fill({0, 0, width_, bar}, tint(side_));
    write(pen, L"Enuncy", {16, 0, 200, bar}, {Face::strong, 13}, palette_.ink);
    const auto ink = tint(palette_.ink);
    for (const int code : {HTMINBUTTON, HTMAXBUTTON, HTCLOSE}) {
        const float x = width_ - (code == HTCLOSE ? 46.f : code == HTMAXBUTTON ? 92.f : 138.f), cx = x + 23, cy = 20;
        const bool hot = caption_ == code;
        if (hot) pen.fill({x, 0, 46, bar}, tint(code == HTCLOSE ? RGB(0xc4, 0x2b, 0x1c) : palette_.contrast ? palette_.selection : palette_.button));
        const auto color = hot && code == HTCLOSE ? tint(RGB(255, 255, 255)) : hot && palette_.contrast ? tint(palette_.selected) : ink;
        if (code == HTMINBUTTON) pen.line(cx - 5, cy, cx + 5, cy, color);
        else if (code == HTMAXBUTTON) target->DrawRoundedRectangle({{cx - 5, cy - 5, cx + 5, cy + 5}, 1.5f, 1.5f}, pen.brush(color).Get(), 1);
        else { pen.line(cx - 5, cy - 5, cx + 5, cy + 5, color); pen.line(cx - 5, cy + 5, cx + 5, cy - 5, color); }
    }
    const bool ours = GetFocus() == window_ || !options_.screen;
    if (!narrow_) {
        pen.fill({0, bar, 236, height_ - bar}, tint(side_));
        if (palette_.contrast) pen.line(236, bar, 236, height_, tint(edge_));
        target->PushAxisAlignedClip({0, bar, 236, height_}, D2D1_ANTIALIAS_MODE_ALIASED);
        for (int i = 0; i < page_count; ++i) {
            const auto box = view(tab0 + i);
            const bool chosen = i == page_;
            if (over_ == tab0 + i) pen.fill(box, tint(palette_.button), 8);
            if (!chosen) pen.fill({box.x + 14, box.y + 17.5f, 12, 3}, tint(edge_), 1.5f);
            write(pen, page_names[i], {box.x + 42, box.y, box.w - 52, box.h}, chosen ? nav_strong : nav_type, chosen || over_ == tab0 + i ? palette_.ink : palette_.dim, flowing);
            if (chosen && at_ == tabs && keyed_ && ours) ring(pen, box, 8, -2);
        }
        const float goal = tab_top(page_) + 19, moving = static_cast<float>(curve(progress(paged_, .45)));
        pen.fill({18, mark_from_ + (goal - mark_from_) * (mark_from_ ? moving : 1) - 1.5f - drift_, 22, 3}, tint(palette_.live), 1.5f);
        target->PopAxisAlignedClip();
        write(pen, page_names[page_], view(title), title_type, palette_.ink);
    } else {
        paint_choice(pen, pages);
        if (at_ == pages && keyed_ && ours) ring(pen, view(pages), 9);
    }
    const float left = (narrow_ ? 20.f : 268.f), wide = width_ - left - (narrow_ ? 20 : 32);
    pen.fill({left, 110, wide, 2}, tint(palette_.line), 1);
    if (const double age = now() - saved_; age < 1.6) {
        const float p = static_cast<float>(std::clamp(age / .9, 0., 1.));
        // O vermelho entra pela esquerda e sai pela direita.
        const float from = p < .45f ? 0 : (p - .45f) / .55f, to = p < .45f ? p / .45f : 1;
        if (options_.motion && to > from) pen.fill({left + wide * from, 110, wide * (to - from), 2}, tint(palette_.live), 1);
        write(pen, L"Guardado", {left + wide - 80, 64, 80, 32}, count_type, palette_.dim, right, options_.motion ? static_cast<float>(std::clamp((1.6 - age) / .25, 0., 1.)) : 1);
    }
    const auto seen = viewport();
    if (seen.h > 0) {
        target->PushAxisAlignedClip(seen.rect(), D2D1_ANTIALIAS_MODE_ALIASED);
        const float come = static_cast<float>(curve(progress(paged_, .32)));
        if (come < 1) {
            target->PushLayer(D2D1::LayerParameters(seen.rect(), nullptr, D2D1_ANTIALIAS_MODE_PER_PRIMITIVE, D2D1::IdentityMatrix(), come), nullptr);
            target->SetTransform(D2D1::Matrix3x2F::Translation(0, 10 * (1 - come)) * D2D1::Matrix3x2F::Scale(s, s));
        }
        paint_page(pen, target);
        if (come < 1) target->PopLayer();
        target->SetTransform(D2D1::Matrix3x2F::Scale(s, s));
        if (length_ > seen.h) {
            const float thumb = std::max(32.f, seen.h * seen.h / length_), top = seen.y + offset_ / (length_ - seen.h) * (seen.h - thumb);
            pen.fill({width_ - 8, top + 2, 4, thumb - 4}, tint(edge_), 2);
        }
        target->PopAxisAlignedClip();
    }
    if (open_) paint_menu(pen);
}
void Panel::paint_page(Pen& pen, ID2D1DeviceContext* target) {
    const bool ours = GetFocus() == window_ || !options_.screen;
    const float left = (narrow_ ? 20.f : 268.f), wide = width_ - left - (narrow_ ? 20 : 32);
    if (page_ != dictionary) {
        write(pen, name(empty), view(empty), {Face::text, 14, 21}, palette_.dim, wrapped | flowing);
        return;
    }
    const auto seen = viewport();
    const auto visible = [&](const Box& box, float around = 0) { return box.y + box.h + around > seen.y && box.y - around < seen.y + seen.h; };
    if (visible(view(search), 4)) {
        if (over_ == search && at_ != search) pen.fill(view(search), tint(palette_.button, .4f), 9);
        paint_text(target, *search_, view(search), L"Buscar termo ou variante", pen);
        paint_choice(pen, order);
    }
    if (visible(view(add), 4)) paint_button(pen, view(add), L"Adicionar termo", true, Glyph::plus);
    const float most = 58 * kit_.width(L"0", help_type);
    for (const int id : {word, scope, learn, opacity, shortcut}) {
        const auto& n = *node(id);
        const auto box = view(id);
        if (!visible(box, 90)) continue;
        const float room = stacked_ ? wide : wide - box.w - 24;
        const float help = n.help.empty() ? 0 : 1 + kit_.height(n.help, help_type, std::min(room, most));
        const auto* refused = id == shortcut ? node(reason) : nullptr;
        const float text = 21 + help, all = text + (refused ? 6 + refused->box.h : 0);
        const float middle = box.y + box.h / 2;
        const float top = stacked_ ? middle - item / 2 - 8 - all : middle - all / 2;
        const float rule = (stacked_ ? top : middle - std::max(all, item) / 2) - 13;
        pen.fill({left, rule, wide, 1}, tint(palette_.line));
        write(pen, n.name, {left, top, room, 21}, label_type, palette_.ink, flowing);
        if (help) write(pen, n.help, {left, top + 22, std::min(room, most), help - 1}, help_type, palette_.dim, wrapped | flowing);
        if (refused) {
            const auto r = view(reason);
            pen.icon(Glyph::warn, r.x, r.y + 1, 16, tint(palette_.attention));
            write(pen, refusal_, {r.x + 24, r.y, r.w - 24, r.h}, help_type, palette_.attention, wrapped | flowing);
        }
        if (id == word) paint_text(target, *word_, box, L"", pen);
        if (id == scope) paint_choice(pen, scope);
        if (id == learn) {
            const float on = learn_ ? static_cast<float>(curve(progress(switched_, .3))) : 1 - static_cast<float>(curve(progress(switched_, .3)));
            const auto active = palette_.contrast ? palette_.selection : palette_.blue;
            if (on > 0) pen.fill(box, tint(active, on), 12);
            if (on < 1 || palette_.contrast) outline(pen, box, 12, edge_, 1.5f);
            const auto dot = palette_.contrast ? blend(edge_, palette_.selected, on) : blend(edge_, palette_.back, on);
            pen.fill({box.x + 5 + 20 * on, box.y + 5, 14, 14}, dot, 7);
        }
        if (id == opacity) {
            const float part = (level_ - 80) / 20.f, x = box.x + 9 + 202 * part;
            pen.fill({box.x, middle - 1.5f, 220, 3}, tint(edge_), 1.5f);
            pen.fill({box.x, middle - 1.5f, x - box.x, 3}, tint(palette_.ink), 1.5f);
            const D2D1_ELLIPSE knob{{x, middle}, 10.5f, 10.5f}, gap{{x, middle}, 9, 9}, core{{x, middle}, 6, 6};
            target->FillEllipse(knob, pen.brush(tint(palette_.ink)).Get());
            target->FillEllipse(gap, pen.brush(tint(palette_.back)).Get());
            target->FillEllipse(core, pen.brush(tint(palette_.ink)).Get());
            write(pen, std::to_wstring(level_) + L"%", {box.x + 228, box.y, 44, box.h}, control_type, palette_.ink, right | flowing);
        }
        if (id == shortcut) {
            if (over_ == id) pen.fill(box, tint(palette_.button), 9);
            outline(pen, box, 9, capturing_ ? palette_.live : edge_, capturing_ ? 2.f : 1.f);
            write(pen, capturing_ ? L"Aperte a nova tecla" : key_, {box.x + 4, box.y, box.w - 8, box.h}, capturing_ ? control_type : button_type, palette_.ink, centered | flowing);
        }
    }
    if (shown_.empty()) {
        const auto box = view(empty);
        write(pen, L"Nada com “" + search_->text() + L"”", {box.x, box.y + 24, box.w, 24}, {Face::strong, 17}, palette_.ink, centered | shortened | flowing);
        write(pen, L"A busca olha a grafia certa e as variantes.", {box.x, box.y + 52, box.w, 42}, {Face::text, 14, 21}, palette_.dim, centered | wrapped | flowing);
    } else paint_list(pen);
    // Em campo de texto o contorno aparece sempre. Nos outros, só pelo teclado.
    if (ours && !open_ && at_ != tabs && at_ != pages && at_ != list && (keyed_ || line(at_))) {
        auto box = view(at_);
        if (at_ == opacity) box.w = 220;
        ring(pen, box, at_ == learn ? 12.f : at_ == opacity ? 6.f : 9.f);
    }
}
void Panel::paint_list(Pen& pen) {
    const auto all = view(list), seen = viewport();
    const bool ours = GetFocus() == window_ || !options_.screen;
    const auto first = static_cast<std::size_t>(std::max(0.f, (seen.y - all.y) / row_height));
    const auto last = std::min(shown_.size(), static_cast<std::size_t>(std::max(0.f, (seen.y + seen.h - all.y) / row_height + 1)));
    for (auto i = first; i < last; ++i) {
        const auto& term = terms_[shown_[i]];
        const Box box{all.x, all.y + row_height * i, all.w, row_height - 1};
        const float x = box.x + 10, w = box.w - 20;
        const bool chosen = at_ == list && static_cast<int>(i) == row_;
        if (i) pen.fill({x, box.y - 1, w, 1}, tint(palette_.line));
        if (over_ == row0 + shown_[i] || (chosen && ours)) pen.fill(box, tint(palette_.button), 8);
        const auto count = uses(term.uses);
        const float count_w = kit_.width(count, count_type) + 1, name_w = w * .34f, from = x + name_w + 12;
        write(pen, term.name, {x, box.y, name_w, box.h}, nav_strong, palette_.ink, shortened | flowing);
        write(pen, term.variants.empty() ? L"Sem variantes" : term.variants, {from, box.y, std::max(1.f, x + w - 28 - count_w - 12 - from), box.h}, control_type, palette_.dim, shortened | flowing);
        write(pen, count, {x + w - 28 - count_w, box.y, count_w, box.h}, count_type, palette_.dim, right | flowing);
        pen.icon(Glyph::down, x + w - 16, box.y + 15, 16, tint(palette_.dim));
        if (chosen && keyed_ && ours) ring(pen, box, 8, -2);
    }
}
void Panel::paint_menu(Pen& pen) {
    const auto all = option_box(-1);
    const auto texts = options(open_);
    const float come = static_cast<float>(curve(progress(unfolded_, .22)));
    auto* target = pen.target();
    D2D1_MATRIX_3X2_F before{};
    target->GetTransform(&before);
    if (come < 1) {
        target->PushLayer(D2D1::LayerParameters(D2D1::InfiniteRect(), nullptr, D2D1_ANTIALIAS_MODE_PER_PRIMITIVE, D2D1::IdentityMatrix(), come), nullptr);
        target->SetTransform(D2D1::Matrix3x2F::Translation(0, -6 * (1 - come)) * *D2D1::Matrix3x2F::ReinterpretBaseType(&before));
    }
    if (!palette_.contrast) pen.shadow(all, 12, 0, 12, 32, tint(RGB(10, 20, 40), .34f));
    pen.fill(all, tint(palette_.solid), 12);
    outline(pen, all, 12, palette_.contrast ? edge_ : palette_.line);
    target->PushAxisAlignedClip(inset(all, 5).rect(), D2D1_ANTIALIAS_MODE_ALIASED);
    for (int i = 0; i < static_cast<int>(texts.size()); ++i) {
        const auto box = option_box(i);
        const bool on = i == pick_;
        if (on) pen.fill(box, tint(palette_.contrast ? palette_.selection : palette_.button), 8);
        const auto ink = on && palette_.contrast ? palette_.selected : palette_.ink;
        if (i == chosen(open_)) pen.icon(Glyph::check, box.x + 8, box.y + 10, 16, tint(on && palette_.contrast ? ink : palette_.blue));
        write(pen, texts[i], {box.x + 34, box.y, box.w - 40, box.h}, control_type, ink, flowing);
        if (on && keyed_) ring(pen, box, 8, -2);
    }
    target->PopAxisAlignedClip();
    if (come < 1) target->PopLayer();
    target->SetTransform(before);
}
} // namespace panel
