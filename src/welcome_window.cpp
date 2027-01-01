#include "welcome_window.hpp"

#include "tray.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <dwmapi.h>
#include <shellscalingapi.h>
#include <uiautomation.h>
#include <utility>
#include <windowsx.h>

namespace enuncy {
namespace {
constexpr UINT_PTR frame_timer = 0xF501;
constexpr UINT invoked = WM_APP + 2;
constexpr float bar = 40, title_height = 31.2f, small_width = 440, small_height = 128;
constexpr Type title_type{Face::strong, 24, title_height}, body_type{Face::text, 15, 22.5f}, small_type{Face::text, 13, 19.5f}, box_type{Face::text, 14, 21}, key_type{Face::keys, 14},
    button_type{Face::strong, 14}, tag_type{Face::strong, 13}, clock_type{Face::text, 12, 16.2f};
constexpr const wchar_t* titles[]{L"", L"Bem-vindo ao Enuncy", L"O que você quer guardar?", L"O Enuncy fica perto do relógio"};
constexpr int steps = 3;
using Kind = WelcomeWindow::Kind;

float mix(float a, float b, float part) { return a + (b - a) * part; }
float part_of(double age, double length) { return static_cast<float>(std::clamp(age / length, 0., 1.)); }
// Sem os asteriscos, que marcam o que vai em negrito.
std::wstring plain(std::wstring text) {
    std::erase(text, L'*');
    return text;
}
} // namespace

struct WelcomeWindow::Rich {
    ComPtr<IDWriteTextLayout> layout;
    std::vector<DWRITE_TEXT_RANGE> bold;
    float width = 0, height = 0;
};

// ---------- leitor de tela ----------

class WelcomeElement;
class WelcomeRoot final : public IRawElementProviderSimple, public IRawElementProviderFragment, public IRawElementProviderFragmentRoot {
public:
    explicit WelcomeRoot(WelcomeWindow* owner) : owner_(owner), window_(owner->window()) {}
    WelcomeWindow* owner() const { return owner_; }
    void detach() { owner_ = nullptr; }
    HRESULT give(int id, IRawElementProviderFragment** value);
    HRESULT beside(int id, int by, IRawElementProviderFragment** value) {
        *value = nullptr;
        if (!owner_) return UIA_E_ELEMENTNOTAVAILABLE;
        const auto& all = owner_->nodes();
        const auto at = std::ranges::find(all, id, &WelcomeWindow::Node::id) - all.begin() + by;
        return at >= 0 && at < static_cast<std::ptrdiff_t>(all.size()) ? give(all[at].id, value) : S_OK;
    }
    void focused(int id) {
        ComPtr<IRawElementProviderSimple> element;
        if (UiaClientsAreListening() && SUCCEEDED(simple(id, &element)) && element) UiaRaiseAutomationEvent(element.Get(), UIA_AutomationFocusChangedEventId);
    }
    void switched(int id, bool on) {
        VARIANT from{}, to{};
        from.vt = to.vt = VT_I4;
        from.lVal = on ? ToggleState_Off : ToggleState_On;
        to.lVal = on ? ToggleState_On : ToggleState_Off;
        ComPtr<IRawElementProviderSimple> element;
        if (UiaClientsAreListening() && SUCCEEDED(simple(id, &element)) && element) UiaRaiseAutomationPropertyChangedEvent(element.Get(), UIA_ToggleToggleStatePropertyId, from, to);
    }
    void renewed() {
        int id[]{UiaAppendRuntimeId, 1};
        if (UiaClientsAreListening()) UiaRaiseStructureChangedEvent(this, StructureChangeType_ChildrenInvalidated, id, 2);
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
        if (id == UIA_NamePropertyId) { value->vt = VT_BSTR; value->bstrVal = SysAllocString(L"Boas-vindas do Enuncy"); }
        if (id == UIA_ControlTypePropertyId) { value->vt = VT_I4; value->lVal = UIA_WindowControlTypeId; }
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE get_HostRawElementProvider(IRawElementProviderSimple** value) override { return UiaHostProviderFromHwnd(window_, value); }
    HRESULT STDMETHODCALLTYPE Navigate(NavigateDirection direction, IRawElementProviderFragment** value) override {
        *value = nullptr;
        if (!owner_) return UIA_E_ELEMENTNOTAVAILABLE;
        const auto& all = owner_->nodes();
        if (all.empty()) return S_OK;
        if (direction == NavigateDirection_FirstChild) return give(all.front().id, value);
        if (direction == NavigateDirection_LastChild) return give(all.back().id, value);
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
        const float px = p.x / owner_->unit(), py = p.y / owner_->unit();
        if (const int id = owner_->hit(px, py)) return give(id, value);
        for (const auto& n : owner_->nodes()) if (owner_->view(n).contains(px, py)) return give(n.id, value);
        *value = this;
        AddRef();
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE GetFocus(IRawElementProviderFragment** value) override {
        *value = nullptr;
        return owner_ ? give(owner_->focused(), value) : UIA_E_ELEMENTNOTAVAILABLE;
    }

private:
    ~WelcomeRoot() = default;
    HRESULT simple(int id, IRawElementProviderSimple** value) {
        ComPtr<IRawElementProviderFragment> made;
        *value = nullptr;
        const auto result = give(id, &made);
        return made ? made->QueryInterface(IID_PPV_ARGS(value)) : result;
    }
    LONG count_ = 1;
    WelcomeWindow* owner_;
    HWND window_;
};

class WelcomeElement final : public IRawElementProviderSimple, public IRawElementProviderFragment, public IInvokeProvider, public IToggleProvider, public IScrollItemProvider {
public:
    WelcomeElement(WelcomeRoot* root, int id, Kind kind) : root_(root), id_(id), kind_(kind) { root_->AddRef(); }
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
        else if (id == __uuidof(IScrollItemProvider)) *out = static_cast<IScrollItemProvider*>(this);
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
        if (pattern == UIA_InvokePatternId && kind_ == Kind::button) *value = static_cast<IInvokeProvider*>(this);
        if (pattern == UIA_TogglePatternId && kind_ == Kind::toggle) *value = static_cast<IToggleProvider*>(this);
        if (const auto* n = node(); pattern == UIA_ScrollItemPatternId && n && n->flow) *value = static_cast<IScrollItemProvider*>(this);
        if (*value) AddRef();
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE GetPropertyValue(PROPERTYID id, VARIANT* value) override {
        VariantInit(value);
        const auto* n = node();
        if (!n) return UIA_E_ELEMENTNOTAVAILABLE;
        const auto* owner = root_->owner();
        const auto flag = [&](bool on) { value->vt = VT_BOOL; value->boolVal = on ? VARIANT_TRUE : VARIANT_FALSE; };
        const auto number = [&](int of) { value->vt = VT_I4; value->lVal = of; };
        const auto text = [&](const std::wstring& of) { value->vt = VT_BSTR; value->bstrVal = SysAllocString(of.c_str()); };
        switch (id) {
        case UIA_NamePropertyId: text(n->name); break;
        case UIA_HelpTextPropertyId: if (!n->help.empty()) text(n->help); break;
        case UIA_ControlTypePropertyId: number(kind_ == Kind::image ? UIA_ImageControlTypeId : kind_ == Kind::toggle || kind_ == Kind::button ? UIA_ButtonControlTypeId : UIA_TextControlTypeId); break;
        case UIA_LocalizedControlTypePropertyId: if (kind_ == Kind::toggle) text(L"chave"); break;
        case UIA_HeadingLevelPropertyId: if (kind_ == Kind::heading) number(HeadingLevel1); break;
        case UIA_IsEnabledPropertyId: flag(n->enabled); break;
        // O título recebe o foco a cada passo, para o leitor começar por ele.
        case UIA_IsKeyboardFocusablePropertyId: flag(n->enabled && (kind_ == Kind::toggle || kind_ == Kind::button || kind_ == Kind::heading)); break;
        case UIA_HasKeyboardFocusPropertyId: flag(owner->focused() == id_ && ::GetFocus() == owner->window()); break;
        case UIA_IsOffscreenPropertyId: {
            const auto box = owner->view(*n), seen = owner->viewport();
            flag(n->flow && (box.y + box.h <= seen.y || box.y >= seen.y + seen.h));
            break;
        }
        default: break;
        }
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE get_HostRawElementProvider(IRawElementProviderSimple** value) override { *value = nullptr; return S_OK; }
    HRESULT STDMETHODCALLTYPE Navigate(NavigateDirection direction, IRawElementProviderFragment** value) override {
        *value = nullptr;
        if (!node()) return UIA_E_ELEMENTNOTAVAILABLE;
        if (direction == NavigateDirection_Parent) {
            *value = root_;
            root_->AddRef();
            return S_OK;
        }
        if (direction == NavigateDirection_FirstChild || direction == NavigateDirection_LastChild) return S_OK;
        return root_->beside(id_, direction == NavigateDirection_NextSibling ? 1 : -1, value);
    }
    HRESULT STDMETHODCALLTYPE GetRuntimeId(SAFEARRAY** value) override {
        const int parts[]{UiaAppendRuntimeId, id_};
        *value = SafeArrayCreateVector(VT_I4, 0, 2);
        for (LONG i = 0; *value && i < 2; ++i) SafeArrayPutElement(*value, &i, const_cast<int*>(&parts[i]));
        return *value ? S_OK : E_OUTOFMEMORY;
    }
    HRESULT STDMETHODCALLTYPE get_BoundingRectangle(UiaRect* value) override {
        *value = {};
        const auto* n = node();
        if (!n) return UIA_E_ELEMENTNOTAVAILABLE;
        const auto* owner = root_->owner();
        const auto box = owner->view(*n);
        const float s = owner->unit();
        POINT corner{};
        ClientToScreen(owner->window(), &corner);
        *value = {corner.x + box.x * s, corner.y + box.y * s, box.w * s, box.h * s};
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE GetEmbeddedFragmentRoots(SAFEARRAY** value) override { *value = nullptr; return S_OK; }
    HRESULT STDMETHODCALLTYPE SetFocus() override {
        const auto* n = node();
        if (!n) return UIA_E_ELEMENTNOTAVAILABLE;
        if (!n->enabled || n->kind == Kind::text || n->kind == Kind::image) return UIA_E_INVALIDOPERATION;
        ::SetFocus(root_->owner()->window());
        root_->owner()->focus(id_, true);
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE get_FragmentRoot(IRawElementProviderFragmentRoot** value) override { *value = root_; root_->AddRef(); return S_OK; }
    HRESULT STDMETHODCALLTYPE Invoke() override { return press(); }
    HRESULT STDMETHODCALLTYPE Toggle() override { return press(); }
    HRESULT STDMETHODCALLTYPE get_ToggleState(ToggleState* value) override {
        if (!node()) return UIA_E_ELEMENTNOTAVAILABLE;
        *value = root_->owner()->toggled(id_) ? ToggleState_On : ToggleState_Off;
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE ScrollIntoView() override {
        if (!node()) return UIA_E_ELEMENTNOTAVAILABLE;
        root_->owner()->reveal(id_);
        return S_OK;
    }

private:
    ~WelcomeElement() { root_->Release(); }
    const WelcomeWindow::Node* node() const { return root_->owner() ? root_->owner()->node(id_) : nullptr; }
    // O leitor não espera a janela terminar.
    HRESULT press() {
        const auto* n = node();
        if (!n) return UIA_E_ELEMENTNOTAVAILABLE;
        if (!n->enabled) return UIA_E_ELEMENTNOTENABLED;
        PostMessageW(root_->owner()->window(), invoked, id_, 0);
        return S_OK;
    }
    LONG count_ = 1;
    WelcomeRoot* root_;
    int id_;
    Kind kind_;
};
HRESULT WelcomeRoot::give(int id, IRawElementProviderFragment** value) {
    *value = nullptr;
    if (!owner_) return UIA_E_ELEMENTNOTAVAILABLE;
    if (!id) return S_OK;
    const auto* found = owner_->node(id);
    if (!found) return UIA_E_ELEMENTNOTAVAILABLE;
    *value = new WelcomeElement(this, id, found->kind);
    return S_OK;
}

// ---------- janela ----------

double WelcomeWindow::now() const { return options_.time ? options_.time() : std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count(); }

SIZE WelcomeWindow::fit(const RECT& work) const {
    return {std::min<LONG>(MulDiv(720, dpi_, 96), work.right - work.left), std::min<LONG>(MulDiv(704, dpi_, 96), work.bottom - work.top)};
}

bool WelcomeWindow::open(Theme theme, bool still, const Options& options) {
    if (window_) return raise(), true;
    options_ = options;
    theme_ = theme;
    still_ = still;
    motion_ = options_.motion() && !still;
    on_ = {};
    step_ = 1;
    offset_ = 0;
    left_ = -1e9;
    leaving_ = keyed_ = false;
    failures_ = 0;
    WNDCLASSW type{};
    type.lpfnWndProc = route;
    type.style = CS_DBLCLKS;
    type.hInstance = GetModuleHandleW(nullptr);
    type.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    // O ícone do programa, na barra de tarefas e no Alt+Tab.
    type.hIcon = LoadIconW(type.hInstance, MAKEINTRESOURCEW(1));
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
    auto work = info.rcWork;
    if (options.room) work = {0, 0, options.room->cx, options.room->cy};
    const auto size = fit(work);
    full_.left = work.left + (work.right - work.left - size.cx) / 2;
    full_.top = work.top + (work.bottom - work.top - size.cy) / 2;
    full_.right = full_.left + size.cx;
    full_.bottom = full_.top + size.cy;
    const double time = now();
    if (motion_) {
        opened_ = spelt_ = time;
        landed_ = time + 1.25;
        turned_ = -1e9;
        from_x_ = 0, from_y_ = -22;
        thread_.set(0);
        thread_.go(1.f / steps, time, .5, Ease::spring, 1.25);
    } else {
        opened_ = spelt_ = landed_ = turned_ = -1e9;
        thread_.set(1.f / steps);
    }
    for (auto& knob : knobs_) knob.set(0);
    dim_.set(.5f);
    gone_.clear();
    const auto at = frame(time);
    // Com barra de título de verdade, o Narrador fala nas setas. A parte dela é desenhada aqui.
    if (!CreateWindowExW(options.screen ? WS_EX_NOREDIRECTIONBITMAP : 0, window_class, L"Boas-vindas do Enuncy", WS_CAPTION | WS_SYSMENU, at.left, at.top, at.right - at.left, at.bottom - at.top,
            nullptr, nullptr, type.hInstance, this)) return false;
    const MARGINS edge{0, 0, 1, 0};
    DwmExtendFrameIntoClientArea(window_, &edge);
    // O tamanho muda a cada quadro, então a animação do Windows ao abrir só atrapalharia.
    const BOOL off = TRUE;
    DwmSetWindowAttribute(window_, DWMWA_TRANSITIONS_FORCEDISABLED, &off, sizeof(off));
    SetWindowPos(window_, nullptr, at.left, at.top, at.right - at.left, at.bottom - at.top, SWP_NOZORDER | SWP_NOACTIVATE | SWP_FRAMECHANGED);
    root_ = new WelcomeRoot(this);
    recolor();
    arrange();
    at_ = nodes_.front().id;
    if (!options.screen) return true;
    // Os quadros já no tamanho final, para não serem refeitos enquanto ela cresce.
    if (!surface_.create(window_) || !surface_.present(size.cx, size.cy, [&](ID2D1DeviceContext* target) { target->Clear(tint(palette_.back)); })) { destroy(); return false; }
    if (motion_) surface_.veil(0);
    ShowWindow(window_, SW_SHOWNORMAL);
    options_.raise(window_);
    SetFocus(window_);
    animate();
    return true;
}
void WelcomeWindow::raise() {
    if (!window_ || leaving_) return;
    if (IsIconic(window_)) ShowWindow(window_, SW_RESTORE);
    options_.raise(window_);
}

void WelcomeWindow::destroy() {
    if (!window_) return;
    KillTimer(window_, frame_timer);
    moving_ = false;
    if (root_) {
        root_->detach();
        UiaReturnRawElementProvider(window_, 0, 0, nullptr);
        UiaDisconnectProvider(root_);
    }
    DestroyWindow(window_);
    surface_.drop();
    if (root_) std::exchange(root_, nullptr)->Release();
    nodes_.clear();
    pieces_.clear();
    gone_.clear();
    leaving_ = false;
    if (closed) closed();
}

void WelcomeWindow::recolor() {
    palette_ = options_.colors ? *options_.colors : choose_palette(theme_);
    const BOOL dark = GetRValue(palette_.back) < 128;
    edge_ = palette_.contrast ? palette_.ink : dark ? RGB(0x76, 0x7c, 0x85) : RGB(0x86, 0x8d, 0x97);
    bar_ = palette_.contrast ? palette_.back : dark ? RGB(0x1a, 0x1c, 0x1f) : RGB(0xf5, 0xf6, 0xf8);
    DwmSetWindowAttribute(window_, DWMWA_USE_IMMERSIVE_DARK_MODE, &dark, sizeof(dark));
    InvalidateRect(window_, nullptr, FALSE);
}

const WelcomeWindow::Node* WelcomeWindow::node(int id) const {
    const auto found = std::ranges::find(nodes_, id, &Node::id);
    return found == nodes_.end() ? nullptr : &*found;
}
bool WelcomeWindow::toggled(int id) const {
    const int gift = id - gift0;
    return gift >= 0 && gift < static_cast<int>(gifts) && on_[gift] && (gift != static_cast<int>(prizes) || on_[statistics]);
}
Box WelcomeWindow::viewport() const { return {0, bar, width_, std::max(0.f, height_ - bar - 75)}; }
Box WelcomeWindow::view(const Node& n) const {
    auto box = n.box;
    if (n.flow) box.y += bar - offset_;
    return box;
}
int WelcomeWindow::hit(float x, float y) const {
    const auto seen = viewport();
    for (const auto& n : nodes_) {
        if ((n.kind != Kind::toggle && n.kind != Kind::button) || !n.enabled || (n.flow && !seen.contains(x, y))) continue;
        auto area = n.area ? n.area : n.box;
        if (n.flow) area.y += bar - offset_;
        if (area.contains(x, y)) return n.id;
    }
    return nothing;
}

// ---------- conteúdo ----------

WelcomeWindow::Rich WelcomeWindow::rich(const std::wstring& marked, Type type, float width) {
    Rich made;
    std::wstring text;
    std::optional<UINT32> from;
    for (const auto c : marked) {
        if (c != L'*') { text += c; continue; }
        const auto at = static_cast<UINT32>(text.size());
        if (from) made.bold.push_back({*from, at - *from}), from.reset();
        else from = at;
    }
    made.layout = kit_.layout(text, type, width, width > 0);
    if (!made.layout) return made;
    for (const auto& range : made.bold) made.layout->SetFontWeight(DWRITE_FONT_WEIGHT_SEMI_BOLD, range);
    DWRITE_TEXT_METRICS size{};
    made.layout->GetMetrics(&size);
    made.width = size.width;
    made.height = size.height;
    return made;
}
void WelcomeWindow::write(Pen& pen, const Rich& text, float x, float y, COLORREF color, float heat, float opacity) {
    if (!text.layout) return;
    const auto strong = pen.brush(warm(palette_.ink, heat, opacity));
    for (const auto& range : text.bold) text.layout->SetDrawingEffect(strong.Get(), range);
    pen.target()->DrawTextLayout({x, y}, text.layout.Get(), pen.brush(warm(color, heat, opacity)).Get(), D2D1_DRAW_TEXT_OPTIONS_NONE);
}
void WelcomeWindow::say(const std::wstring& text, const Box& box, Kind kind) {
    nodes_.push_back({.id = step_ * 100 + static_cast<int>(nodes_.size()), .kind = kind, .box = box, .name = plain(text), .flow = true});
}

// Uma linha com nome, explicação e chave. Devolve onde a próxima começa.
float WelcomeWindow::row(int gift, const wchar_t* title, const wchar_t* detail, float y, bool last) {
    const bool sub = gift == static_cast<int>(prizes);
    const float left = side() + (sub ? 24 : 0), right = width_ - side(), wide = right - left - 64;
    const auto name = rich(std::wstring(L"*") + title + L"*", body_type, wide), about = rich(detail, small_type, wide);
    const float tall = 22 + name.height + about.height;
    const Box knob{right - 44, y + (tall - 24) / 2, 44, 24};
    const int id = gift0 + gift;
    nodes_.push_back({.id = id, .kind = Kind::toggle, .box = knob, .area = {left, y, right - left, tall}, .name = title, .help = detail, .flow = true, .enabled = !sub || on_[statistics]});
    pieces_.push_back([this, name, about, left, right, y, tall, last, knob, id, sub](Pen& pen, float heat) {
        const float seen = sub ? dim_.at(now()) : 1;
        write(pen, name, left, y + 11, palette_.dim, heat, seen);
        write(pen, about, left, y + 11 + name.height, palette_.dim, heat, seen);
        paint_switch(pen, knob, id);
        if (!last) pen.fill({side(), y + tall, right - side(), 1}, tint(palette_.line));
    });
    return y + tall + (last ? 0 : 1);
}

void WelcomeWindow::arrange() {
    const float s = unit();
    width_ = (full_.right - full_.left) / s;
    height_ = (full_.bottom - full_.top) / s;
    nodes_.clear();
    pieces_.clear();
    title_ = titles[step_];
    const float left = side(), wide = width_ - 2 * left;
    const bool narrow = width_ < 560;
    say(title_, {left, top(), std::min(wide, kit_.width(title_, title_type)), title_height}, Kind::heading);
    // Abaixo do fio.
    float y = top() + title_height + 10 + 2 + 14;
    const auto paragraph = [&](const wchar_t* text) {
        const auto made = rich(text, body_type, wide);
        say(text, {left, y, wide, made.height});
        pieces_.push_back([this, made, left, y](Pen& pen, float heat) { write(pen, made, left, y, palette_.dim, heat); });
        y += made.height + 14;
    };
    if (step_ == 1) {
        paragraph(L"Você fala, confere o texto e ele entra no programa que estiver usando. Tudo acontece neste computador, sem internet.");
        constexpr std::pair<const wchar_t*, const wchar_t*> keys[]{
            {L"Ctrl + Mouse 4", L"*Começar.* Clique antes onde o texto deve entrar. Fale quando aparecer *Gravando*."},
            {L"Mouse 4", L"*Pausar.* O texto aparece, e você pode corrigir. Aperte de novo para continuar falando."},
            {L"Mouse 5", L"*Inserir.* O texto entra no seu programa."},
            {L"Esc", L"*Cancelar.* Nada é inserido."}};
        for (const auto& [key, text] : keys) {
            const bool ruled = key != keys[0].first;
            const float up = y + (ruled ? 1 : 0) + 14, x = narrow ? left : left + 168;
            const auto label = rich(std::wstring(L"*") + key + L"*", key_type), about = rich(text, body_type, width_ - left - x);
            constexpr float cap = 35;
            const float tall = narrow ? cap + 8 + about.height : std::max(cap, about.height);
            const float key_y = narrow ? up : up + (tall - cap) / 2, text_y = narrow ? up + cap + 8 : up + (tall - about.height) / 2;
            say(std::wstring(key) + L". " + text, {left, up, wide, tall});
            pieces_.push_back([this, label, about, left, wide, x, y, key_y, text_y, ruled](Pen& pen, float heat) {
                if (ruled) pen.fill({left, y, wide, 1}, tint(palette_.line));
                const Box keycap{left, key_y, label.width + 24, cap};
                pen.fill(keycap, tint(palette_.button), 9);
                if (palette_.contrast) pen.target()->DrawRoundedRectangle({keycap.rect(), 9, 9}, pen.brush(tint(edge_)).Get(), 1);
                write(pen, label, left + 12, key_y + (cap - label.height) / 2, palette_.ink, heat);
                write(pen, about, x, text_y, palette_.dim, heat);
            });
            y = up + tall + 14;
        }
        y += 12;
        paragraph(L"Mouse 4 e Mouse 5 são os botões laterais. Se o seu mouse não tem, troque os atalhos depois, em *Painéis*, *Áudio e atalhos*. O microfone só abre quando você começa a ditar.");
    } else if (step_ == 2) {
        constexpr auto promise = L"*Fica só neste computador e não é enviado para lugar nenhum.* Tudo começa desligado. Dá para mudar ou apagar quando quiser, em Painéis, Privacidade.";
        const auto made = rich(promise, box_type, wide - 60);
        const Box box{left, y, wide, made.height + 24};
        say(promise, box);
        pieces_.push_back([this, made, box](Pen& pen, float heat) {
            pen.fill(box, tint(palette_.button), 12);
            if (palette_.contrast) pen.target()->DrawRoundedRectangle({box.rect(), 12, 12}, pen.brush(tint(edge_)).Get(), 1);
            pen.icon(Glyph::lock, box.x + 14, box.y + 13, 20, tint(palette_.blue));
            write(pen, made, box.x + 46, box.y + 12, palette_.ink, heat);
        });
        y += box.h + 6;
        y = row(history, L"Histórico", L"Guarda os textos que você confirmou, cifrados, por 30 dias. Serve para achar e copiar de novo algo que já ditou.", y, false);
        y = row(statistics, L"Estatísticas", L"Conta palavras, dias seguidos e tempo poupado. Guarda só números e datas, nunca o que você disse. O arquivo não é cifrado.", y, false);
        y = row(prizes, L"Avisar conquistas", L"Uma nota quando você alcança um marco ou um recorde. No máximo três por dia. Precisa das estatísticas.", y, false);
        y = row(drafts, L"Rascunhos", L"Guarda, cifrado, o ditado que você ainda não terminou. Serve para continuar mesmo depois de fechar o programa.", y, false);
        y = row(learning, L"Aprender com as correções", L"Quando você corrige um nome, o Enuncy lembra dele nos próximos textos. Ele avisa, e dá para desfazer. O arquivo não é cifrado.", y, true);
    } else {
        paragraph(L"Daqui em diante ele não abre uma janela como esta. Procure o ícone na bandeja, no canto da barra de tarefas. Se não aparecer, clique na setinha *^*.");
        const Box tray{left, y + 30, wide, 52};
        say(L"Canto da barra de tarefas, com o ícone do Enuncy ao lado do relógio", tray, Kind::image);
        pieces_.push_back([this, tray](Pen& pen, float heat) { paint_tray(pen, tray, heat); });
        y = tray.y + tray.h + 18;
        paragraph(L"*Clique com o botão direito no ícone* para abrir os painéis, começar um ditado ou sair. Fechar a janela do ditado não fecha o Enuncy.");
        y = row(startup, L"Iniciar com o Windows", L"Abre só o ícone na bandeja. O microfone continua fechado.", y, true);
    }
    // O leitor de tela diz a primeira explicação logo depois do título.
    nodes_[0].help = nodes_[1].name;
    length_ = y + 12;
    offset_ = std::clamp(offset_, 0.f, std::max(0.f, length_ - viewport().h));
    // O rodapé, da direita para a esquerda, na ordem em que o teclado passa.
    std::vector<Node> foot;
    float right = width_ - left;
    const auto button = [&](int id, const wchar_t* name) {
        const float w = kit_.width(name, button_type) + 36;
        foot.insert(foot.begin(), {.id = id, .kind = Kind::button, .box = {right - w, height_ - 60, w, 40}, .name = name});
        right -= w + 8;
    };
    button(next, step_ == steps ? L"Concluir" : L"Continuar");
    if (step_ == steps) button(panels, L"Abrir os painéis");
    if (step_ > 1) button(back, L"Voltar");
    const auto count = std::to_wstring(step_) + L" de " + std::to_wstring(steps);
    nodes_.push_back({.id = step_ * 100 + 99, .kind = Kind::text, .box = {left, height_ - 60, kit_.width(count, small_type), 40}, .name = count});
    nodes_.insert(nodes_.end(), foot.begin(), foot.end());
    nodes_.push_back({.id = cross, .kind = Kind::button, .box = {width_ - 46, 0, 46, bar}, .name = L"Fechar"});
    if (window_) InvalidateRect(window_, nullptr, FALSE);
}

// ---------- ações ----------

void WelcomeWindow::reveal(int id) {
    const auto* n = node(id);
    if (!n || !n->flow) return;
    const auto area = n->area ? n->area : n->box;
    if (area.y < offset_) scroll(area.y - 8);
    else if (area.y + area.h > offset_ + viewport().h) scroll(area.y + area.h + 8 - viewport().h);
}
void WelcomeWindow::scroll(float to) {
    to = std::clamp(to, 0.f, std::max(0.f, length_ - viewport().h));
    if (to == offset_) return;
    offset_ = to;
    if (window_) InvalidateRect(window_, nullptr, FALSE);
}
void WelcomeWindow::focus(int id, bool keyed) {
    keyed_ = keyed;
    const auto* n = node(id);
    if (!n) return;
    at_ = id;
    if (n->kind == Kind::heading) scroll(0);
    else reveal(id);
    if (root_) root_->focused(id);
    if (window_) InvalidateRect(window_, nullptr, FALSE);
}
// O passo novo já vale agora. O de antes só termina de sumir.
void WelcomeWindow::go(int step) {
    if (step < 1 || step > steps || step == step_) return;
    const double time = now();
    side_ = step > step_ ? 1.f : -1.f;
    gone_ = std::move(pieces_);
    gone_title_ = title_;
    gone_offset_ = offset_;
    offset_ = 0;
    step_ = step;
    over_ = pressed_ = nothing;
    arrange();
    if (motion_) {
        turned_ = time;
        landed_ = spelt_ = time + .13;
        from_x_ = 26 * side_, from_y_ = 0;
        thread_.go(float(step) / steps, time, .5, Ease::spring, .13);
    } else {
        gone_.clear();
        thread_.set(float(step) / steps);
    }
    if (root_) root_->renewed();
    focus(nodes_.front().id, false);
    animate();
}
void WelcomeWindow::act(int id) {
    if (!window_ || leaving_) return;
    skip();
    const auto* n = node(id);
    if (!n || !n->enabled) return;
    if (id == cross) return leave(Exit::fade);
    if (id == back) return go(step_ - 1);
    if (id == panels) return finish(true);
    if (id == next) return step_ < steps ? go(step_ + 1) : finish(false);
    const int gift = id - gift0;
    if (gift < 0 || gift >= static_cast<int>(gifts)) return;
    const auto turn = [&](int which, bool on) {
        on_[which] = on;
        const float to = on ? 1.f : 0.f;
        motion_ ? knobs_[which].go(to, now(), .3) : knobs_[which].set(to);
        if (root_) root_->switched(gift0 + which, on);
    };
    turn(gift, !on_[gift]);
    if (gift == static_cast<int>(statistics)) {
        const bool on = on_[gift];
        std::ranges::find(nodes_, gift0 + static_cast<int>(prizes), &Node::id)->enabled = on;
        turn(prizes, on);
        motion_ ? dim_.go(on ? 1.f : .5f, now(), .3, Ease::smooth) : dim_.set(on ? 1.f : .5f);
    }
    at_ = id;
    animate();
}
void WelcomeWindow::finish(bool panels) {
    unsigned chosen = 0;
    for (int i = 0; i < static_cast<int>(gifts); ++i) if (toggled(gift0 + i)) chosen |= 1u << i;
    leave(panels ? Exit::fade : Exit::tray);
    if (done) done(chosen, panels);
}
// Um clique ou uma tecla na abertura vai direto para a janela pronta.
bool WelcomeWindow::skip() {
    const double time = now();
    if (!motion_ || time >= opened_ + 1.8) return false;
    opened_ = landed_ = spelt_ = -1e9;
    thread_.set(1.f / steps);
    if (options_.screen) present();
    animate();
    return true;
}
void WelcomeWindow::leave(Exit exit) {
    if (!window_ || leaving_) return;
    skip();
    if (!motion_ || (!options_.screen && !options_.time)) return destroy();
    GetWindowRect(window_, &full_);
    exit_ = exit;
    leaving_ = true;
    left_ = now();
    landed_ = spelt_ = turned_ = -1e9;
    gone_.clear();
    if (exit == Exit::tray) {
        MONITORINFO info{sizeof(info), {}, {}, 0};
        GetMonitorInfoW(MonitorFromWindow(window_, MONITOR_DEFAULTTONEAREST), &info);
        goal_ = {info.rcWork.right - MulDiv(110, dpi_, 96), info.rcMonitor.bottom - MulDiv(24, dpi_, 96)};
        if (home) goal_ = home().value_or(goal_);
    }
    animate();
}
bool WelcomeWindow::key(WPARAM key) {
    if (skip()) return true;
    if (leaving_) return true;
    const float page = viewport().h;
    switch (key) {
    case VK_TAB: {
        std::vector<int> ids;
        for (const auto& n : nodes_) if (n.enabled && (n.kind == Kind::toggle || n.kind == Kind::button)) ids.push_back(n.id);
        const bool backwards = GetKeyState(VK_SHIFT) < 0;
        const auto found = std::ranges::find(ids, at_);
        const auto count = static_cast<std::ptrdiff_t>(ids.size());
        // Do título, a próxima parada é a primeira, e a anterior, a última.
        const auto at = found == ids.end() ? (backwards ? 0 : -1) : found - ids.begin();
        focus(ids[(at + (backwards ? -1 : 1) + count) % count], true);
        return true;
    }
    case VK_SPACE: case VK_RETURN: keyed_ = true; act(at_); return true;
    case VK_ESCAPE: leave(Exit::fade); return true;
    case VK_DOWN: scroll(offset_ + 48); return true;
    case VK_UP: scroll(offset_ - 48); return true;
    case VK_NEXT: scroll(offset_ + page * .9f); return true;
    case VK_PRIOR: scroll(offset_ - page * .9f); return true;
    case VK_HOME: scroll(0); return true;
    case VK_END: scroll(length_); return true;
    default: return false;
    }
}

// ---------- mensagens ----------

LRESULT CALLBACK WelcomeWindow::route(HWND window, UINT message, WPARAM w, LPARAM l) {
    if (message == WM_NCCREATE) SetWindowLongPtrW(window, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(reinterpret_cast<CREATESTRUCTW*>(l)->lpCreateParams));
    auto* self = reinterpret_cast<WelcomeWindow*>(GetWindowLongPtrW(window, GWLP_USERDATA));
    if (!self) return DefWindowProcW(window, message, w, l);
    if (message == WM_NCDESTROY) {
        SetWindowLongPtrW(window, GWLP_USERDATA, 0);
        self->window_ = nullptr;
        return DefWindowProcW(window, message, w, l);
    }
    self->window_ = window;
    return self->handle(message, w, l);
}
LRESULT WelcomeWindow::handle(UINT message, WPARAM w, LPARAM l) {
    const auto standard = [&] { return DefWindowProcW(window_, message, w, l); };
    if (message == WM_NCCALCSIZE) return w ? 0 : standard();
    if (message == WM_GETMINMAXINFO) {
        auto* limits = reinterpret_cast<MINMAXINFO*>(l);
        limits->ptMinTrackSize = {1, 1};
        if (!options_.screen) limits->ptMaxTrackSize = {8000, 8000};
        return 0;
    }
    if (!root_) return standard();
    const float s = unit(), x = GET_X_LPARAM(l) / s, y = GET_Y_LPARAM(l) / s;
    switch (message) {
    case WM_NCHITTEST: {
        POINT p{GET_X_LPARAM(l), GET_Y_LPARAM(l)};
        ScreenToClient(window_, &p);
        // Na abertura e na saída, um clique é só um clique.
        return !leaving_ && now() >= opened_ + 1.8 && p.y / s < bar && p.x / s < width_ - 46 ? HTCAPTION : HTCLIENT;
    }
    case WM_NCACTIVATE: return DefWindowProcW(window_, message, w, -1);
    case WM_EXITSIZEMOVE: GetWindowRect(window_, &full_); return 0;
    case WM_DPICHANGED: {
        if (options_.dpi || leaving_) return 0;
        skip();
        dpi_ = HIWORD(w);
        const auto& r = *reinterpret_cast<RECT*>(l);
        MONITORINFO info{sizeof(info), {}, {}, 0};
        GetMonitorInfoW(MonitorFromRect(&r, MONITOR_DEFAULTTONEAREST), &info);
        const auto size = fit(info.rcWork);
        full_ = {r.left, r.top, r.left + size.cx, r.top + size.cy};
        SetWindowPos(window_, nullptr, r.left, r.top, size.cx, size.cy, SWP_NOZORDER | SWP_NOACTIVATE);
        arrange();
        return 0;
    }
    case WM_SYSCOLORCHANGE: case WM_SETTINGCHANGE: case WM_THEMECHANGED: {
        const bool wanted = options_.motion() && !still_;
        if (!wanted) skip();
        motion_ = wanted;
        recolor();
        return standard();
    }
    case WM_GETOBJECT:
        if (static_cast<long>(l) == UiaRootObjectId) return UiaReturnRawElementProvider(window_, w, l, root_);
        return standard();
    case WM_SETFOCUS: case WM_KILLFOCUS:
        if (message == WM_SETFOCUS) root_->focused(at_);
        InvalidateRect(window_, nullptr, FALSE);
        return 0;
    case WM_ERASEBKGND: return 1;
    case WM_PAINT: {
        PAINTSTRUCT area{};
        BeginPaint(window_, &area);
        EndPaint(window_, &area);
        if (options_.screen && !present()) ++failures_;
        return 0;
    }
    case WM_CLOSE: leave(Exit::fade); return 0;
    case invoked: act(static_cast<int>(w)); return 0;
    case WM_TIMER:
        if (w != frame_timer) return standard();
        animate();
        return 0;
    case WM_MOUSEWHEEL: scroll(offset_ - GET_WHEEL_DELTA_WPARAM(w) / 120.f * 100); return 0;
    case WM_LBUTTONDOWN: case WM_LBUTTONDBLCLK: {
        if (skip() || leaving_) return 0;
        keyed_ = false;
        if (GetFocus() != window_) SetFocus(window_);
        SetCapture(window_);
        const auto seen = viewport();
        if (length_ > seen.h && x >= width_ - 12 && seen.contains(x, y)) {
            grab_ = y - offset_ * seen.h / length_;
            return 0;
        }
        pressed_ = hit(x, y);
        // O segundo clique no mesmo lugar não pula um passo.
        if (message == WM_LBUTTONDBLCLK && (pressed_ == next || pressed_ == back)) pressed_ = nothing;
        if (pressed_) focus(pressed_, false);
        return 0;
    }
    case WM_MOUSEMOVE: {
        if (grab_) { scroll((y - *grab_) * length_ / viewport().h); return 0; }
        if (const int id = leaving_ || closed_in(now()) ? static_cast<int>(nothing) : hit(x, y); id != over_) {
            over_ = id;
            TRACKMOUSEEVENT track{sizeof(track), TME_LEAVE, window_, 0};
            TrackMouseEvent(&track);
            InvalidateRect(window_, nullptr, FALSE);
        }
        return 0;
    }
    case WM_LBUTTONUP: {
        const int was = std::exchange(pressed_, static_cast<int>(nothing));
        ReleaseCapture();
        if (was && was == hit(x, y)) act(was);
        return 0;
    }
    case WM_CAPTURECHANGED: pressed_ = nothing; grab_.reset(); return 0;
    case WM_MOUSELEAVE: over_ = nothing; InvalidateRect(window_, nullptr, FALSE); return 0;
    case WM_KEYDOWN:
        // Uma tecla presa não repete a ação.
        if (l & (1 << 30) && (w == VK_SPACE || w == VK_RETURN || w == VK_ESCAPE)) return 0;
        return key(w) ? 0 : standard();
    default: return standard();
    }
}

// ---------- movimento ----------

float WelcomeWindow::grown(double time) const { return static_cast<float>(spring((time - opened_ - 1.25) / .55)); }
RECT WelcomeWindow::frame(double time) const {
    const float w = static_cast<float>(full_.right - full_.left), h = static_cast<float>(full_.bottom - full_.top), cx = full_.left + w / 2, cy = full_.top + h / 2;
    const auto around = [](float x, float y, float wide, float tall) {
        const LONG a = std::max(1L, std::lround(wide)), b = std::max(1L, std::lround(tall)), left = std::lround(x - a / 2.f), top = std::lround(y - b / 2.f);
        return RECT{left, top, left + a, top + b};
    };
    if (leaving_ && motion_) {
        if (exit_ == Exit::fade) {
            const float k = mix(1, .96f, static_cast<float>(spring((time - left_) / .18)));
            return around(cx, cy, w * k, h * k);
        }
        const float part = static_cast<float>(curve((time - left_) / .55, .5, 0, .3, 1)), k = mix(1, .06f, part);
        return around(mix(cx, static_cast<float>(goal_.x), part), mix(cy, static_cast<float>(goal_.y), part), w * k, h * k);
    }
    if (time >= opened_ + 1.8) return full_;
    const float s = unit(), sw = std::min(small_width * s, w), sh = std::min(small_height * s, h) * mix(.2f, 1, static_cast<float>(spring((time - opened_) / .4))), g = grown(time);
    return around(cx, cy, mix(sw, w, g), mix(sh, h, g));
}
bool WelcomeWindow::moving() const {
    const double time = now();
    return leaving_ || (motion_ && (time < opened_ + 2 || time < landed_ + .75 || time < spelt_ + .62 || time < turned_ + .14 || !thread_.resting(time) || !dim_.resting(time) ||
        std::ranges::any_of(knobs_, [&](const Glide& one) { return !one.resting(time); })));
}
void WelcomeWindow::animate() {
    if (!window_) return;
    if (leaving_ && now() >= left_ + (exit_ == Exit::tray ? .55 : .18)) return destroy();
    const bool wanted = options_.screen && moving();
    if (wanted && !moving_) SetTimer(window_, frame_timer, 15, nullptr);
    if (!wanted && moving_) KillTimer(window_, frame_timer);
    moving_ = wanted;
    if (now() > turned_ + .13) gone_.clear();
    InvalidateRect(window_, nullptr, FALSE);
}
bool WelcomeWindow::present() {
    // Mudar o tamanho pede outro quadro. O deste já está a caminho.
    if (drawing_) return true;
    drawing_ = true;
    const double time = now();
    const auto at = frame(time);
    const auto draw = [&] {
        return surface_.present(at.right - at.left, at.bottom - at.top, [&](ID2D1DeviceContext* target) { paint(target, time); }, [&] {
            RECT was{};
            GetWindowRect(window_, &was);
            // Parada, a janela fica onde a pessoa a deixar.
            if (moving() && !EqualRect(&was, &at) && (leaving_ || time < opened_ + 2)) SetWindowPos(window_, nullptr, at.left, at.top, at.right - at.left, at.bottom - at.top, SWP_NOZORDER | SWP_NOACTIVATE | SWP_NOCOPYBITS);
            else if (was.right - was.left != at.right - at.left) SetWindowPos(window_, nullptr, at.left, at.top, at.right - at.left, at.bottom - at.top, SWP_NOZORDER | SWP_NOACTIVATE);
        });
    };
    bool good = draw();
    if (!good) good = surface_.create(window_) && draw();
    float seen = 1;
    if (leaving_) seen = exit_ == Exit::fade ? 1 - static_cast<float>(spring((time - left_) / .18)) : 1 - part_of(curve((time - left_) / .55, .5, 0, .3, 1) - .6, .4);
    else if (motion_ && time < opened_ + .4) seen = static_cast<float>(spring((time - opened_) / .4));
    if (good && motion_) surface_.veil(seen);
    drawing_ = false;
    return good;
}
bool WelcomeWindow::still(Image& image) {
    const double time = now();
    const auto at = frame(time);
    return surface_.picture(at.right - at.left, at.bottom - at.top, image, [&](ID2D1DeviceContext* target) { paint(target, time); });
}

// ---------- desenho ----------

void WelcomeWindow::ring(Pen& pen, const Box& box, float radius) {
    pen.target()->DrawRoundedRectangle({{box.x - 3, box.y - 3, box.x + box.w + 3, box.y + box.h + 3}, radius + 3, radius + 3}, pen.brush(tint(palette_.blue)).Get(), 2);
}
void WelcomeWindow::paint(ID2D1DeviceContext* target, double time) {
    const auto at = frame(time);
    // Ao sair, a janela encolhe com tudo o que tem dentro.
    const float s = unit() * (leaving_ ? float(at.right - at.left) / (full_.right - full_.left) : 1);
    target->SetDpi(96, 96);
    target->SetTextAntialiasMode(D2D1_TEXT_ANTIALIAS_MODE_GRAYSCALE);
    target->SetTransform(D2D1::Matrix3x2F::Scale(s, s));
    target->Clear(tint(palette_.back));
    Pen pen(kit_, target);
    const auto all = [&] {
        if (!closed_in(time)) paint_page(pen, time);
        paint_title(pen, time);
        const float seen = static_cast<float>(spring((time - opened_ - 1.37) / .4));
        veiled(target, seen, 0, 0, [&] { paint_foot(pen); });
    };
    if (!leaving_) return all();
    const float gone = exit_ == Exit::tray ? static_cast<float>(spring((time - left_) / .38)) : 0;
    veiled(target, 1 - gone, gone * 8 * s, 0, all);
}
void WelcomeWindow::paint_page(Pen& pen, double time) {
    auto* target = pen.target();
    D2D1_MATRIX_3X2_F before{};
    target->GetTransform(&before);
    const auto base = *D2D1::Matrix3x2F::ReinterpretBaseType(&before);
    const float s = before._11;
    const auto put = [&](const Piece& piece, float offset, float x, float y, float seen, float blur, float heat) {
        target->SetTransform(D2D1::Matrix3x2F::Translation(x, bar - offset + y) * base);
        veiled(target, seen, blur * s, 0, [&] { piece(pen, heat); });
    };
    if (time < turned_ + .13) {
        const float part = static_cast<float>(curve((time - turned_) / .13, .42, 0, 1, 1));
        for (const auto& piece : gone_) put(piece, gone_offset_, -18 * side_ * part, 0, 1 - part, 6 * part, 0);
    } else for (std::size_t i = 0; i < pieces_.size(); ++i) {
        const double age = time - landed_ - (pieces_.size() > 1 ? .12 * i / (pieces_.size() - 1) : 0);
        const float part = static_cast<float>(spring(age / .5)), cool = static_cast<float>(ease_out(age / .6));
        put(pieces_[i], offset_, from_x_ * (1 - part), from_y_ * (1 - part), part, 9 * (1 - part), palette_.contrast ? 0 : 1 - std::clamp((cool - .25f) / .75f, 0.f, 1.f));
    }
    target->SetTransform(before);
    // O fio, que anda com os passos.
    const float line = bar + top() + title_height + 10 - (time < turned_ + .13 ? gone_offset_ : offset_), wide = width_ - 2 * side(), seen = static_cast<float>(spring((time - opened_ - 1.37) / .4));
    pen.fill({side(), line, wide, 2}, tint(palette_.line, seen));
    pen.fill({side(), line, wide * thread_.at(time), 2}, tint(palette_.live, seen));
    if (keyed_ && GetFocus() == window_) if (const auto* n = node(at_); n && n->flow && n->kind == Kind::toggle) ring(pen, view(*n), 12);
    const auto view = viewport();
    if (length_ > view.h && !closed_in(time)) {
        const float thumb = std::max(32.f, view.h * view.h / length_);
        pen.fill({width_ - 7, view.y + offset_ / (length_ - view.h) * (view.h - thumb), 4, thumb}, tint(edge_), 2);
    }
}
void WelcomeWindow::paint_title(Pen& pen, double time) {
    auto* target = pen.target();
    D2D1_MATRIX_3X2_F before{};
    target->GetTransform(&before);
    const auto base = *D2D1::Matrix3x2F::ReinterpretBaseType(&before);
    if (time < turned_ + .13) {
        const float part = static_cast<float>(curve((time - turned_) / .13, .42, 0, 1, 1));
        target->SetTransform(D2D1::Matrix3x2F::Translation(side() - 18 * side_ * part, bar + top() - gone_offset_) * base);
        veiled(target, 1 - part, 6 * part * before._11, 0, [&] { write(pen, rich(gone_title_, title_type), 0, 0, palette_.ink, 0); });
        return target->SetTransform(before);
    }
    float x = side(), y = bar + top() - offset_, k = 1;
    if (time < opened_ + 1.8) {
        const float wide = kit_.width(title_, title_type), room = std::min(small_width, width_), tall = (frame(time).bottom - frame(time).top) / unit(), g = grown(time);
        const float big = std::min(1.3f, (room - 48) / wide), height = closed_in(time) ? tall : small_height;
        x = mix((room - wide * big) / 2, x, g);
        y = mix((height - title_height * big) / 2, y, g);
        k = mix(big, 1, g);
    }
    target->SetTransform(D2D1::Matrix3x2F::Scale(k, k) * D2D1::Matrix3x2F::Translation(x, y) * base);
    paint_letters(pen, time - spelt_);
    target->SetTransform(before);
}
// Cada letra chega de um pouco mais longe do que a anterior.
void WelcomeWindow::paint_letters(Pen& pen, double age) {
    const auto whole = rich(title_, title_type);
    if (!whole.layout || age >= .6) return write(pen, whole, 0, 0, palette_.ink, 0);
    auto* target = pen.target();
    D2D1_MATRIX_3X2_F before{};
    target->GetTransform(&before);
    const auto base = *D2D1::Matrix3x2F::ReinterpretBaseType(&before);
    const float part = static_cast<float>(spring(age / .6)), come = std::min(part / .55f, 1.f), heat = palette_.contrast ? 0 : 1 - std::clamp((part - .55f) / .45f, 0.f, 1.f);
    for (UINT32 i = 0; i < title_.size(); ++i) {
        float x = 0, y = 0;
        DWRITE_HIT_TEST_METRICS spot{};
        if (title_[i] == L' ' || FAILED(whole.layout->HitTestTextPosition(i, FALSE, &x, &y, &spot))) continue;
        target->SetTransform(D2D1::Matrix3x2F::Translation((1 - come) * (10 + i * 1.5f), 0) * base);
        veiled(target, come, (1 - come) * (3 + i * .6f) * before._11, 0, [&] { write(pen, rich(title_.substr(i, 1), title_type), x, 0, palette_.ink, heat); });
    }
    target->SetTransform(before);
}
// A barra e o rodapé ficam por cima do que rola.
void WelcomeWindow::paint_foot(Pen& pen) {
    pen.fill({0, 0, width_, bar}, tint(bar_));
    pen.text(L"Enuncy", {16, 0, 200, bar}, small_type, tint(palette_.dim));
    pen.fill({0, height_ - 75, width_, 75}, tint(palette_.back));
    pen.fill({0, height_ - 75, width_, 1}, tint(palette_.line));
    const bool keyed = keyed_ && GetFocus() == window_;
    for (const auto& n : nodes_) {
        if (n.flow) continue;
        const bool hot = over_ == n.id;
        if (n.kind == Kind::text) pen.text(n.name, {n.box.x, n.box.y, n.box.w + 4, n.box.h}, small_type, tint(palette_.dim));
        else if (n.id == cross) {
            if (hot) pen.fill(n.box, tint(RGB(0xc4, 0x2b, 0x1c)));
            const float cx = n.box.x + 23;
            const auto color = tint(hot ? RGB(255, 255, 255) : palette_.dim);
            pen.line(cx - 4.7f, 15.3f, cx + 4.7f, 24.7f, color, 1.2f);
            pen.line(cx + 4.7f, 15.3f, cx - 4.7f, 24.7f, color, 1.2f);
            if (keyed && at_ == cross) ring(pen, {n.box.x + 5, 5, 36, 30}, 5);
        } else {
            const bool main = n.id == next;
            if (main || hot) pen.fill(n.box, tint(main ? palette_.inverse : palette_.contrast ? palette_.selection : palette_.button, main && hot ? .88f : 1), 9);
            if (palette_.contrast) pen.target()->DrawRoundedRectangle({n.box.rect(), 9, 9}, pen.brush(tint(edge_)).Get(), 1);
            pen.text(n.name, n.box, button_type, tint(main ? palette_.inverted : hot && palette_.contrast ? palette_.selected : palette_.ink), true);
            if (keyed && at_ == n.id) ring(pen, n.box, 9);
        }
    }
}
void WelcomeWindow::paint_switch(Pen& pen, const Box& box, int id) {
    const int gift = id - gift0;
    const float on = knobs_[gift].at(now()), seen = gift == static_cast<int>(prizes) ? dim_.at(now()) : 1;
    pen.fill(box, tint(palette_.contrast ? palette_.selection : palette_.blue, on * seen), 12);
    if (on < 1 || palette_.contrast) pen.target()->DrawRoundedRectangle({{box.x + .75f, box.y + .75f, box.x + box.w - .75f, box.y + box.h - .75f}, 11.25f, 11.25f}, pen.brush(tint(edge_, palette_.contrast ? 1 : (1 - on) * seen)).Get(), 1.5f);
    const Box dot{box.x + 6 + 20 * on, box.y + 6, 12, 12};
    pen.fill(dot, blend(edge_, palette_.contrast ? palette_.selected : palette_.back, on, seen), 6);
}
// O canto da barra de tarefas, com o ícone do Enuncy em destaque.
void WelcomeWindow::paint_tray(Pen& pen, const Box& box, float heat) {
    pen.fill(box, tint(bar_), 10);
    pen.target()->DrawRoundedRectangle({{box.x + .5f, box.y + .5f, box.x + box.w - .5f, box.y + box.h - .5f}, 9.5f, 9.5f}, pen.brush(tint(palette_.contrast ? edge_ : palette_.line)).Get(), 1);
    const auto hour = rich(L"14:32", clock_type), day = rich(L"31/12/2026", clock_type);
    float x = box.x + box.w - 18 - std::max(hour.width, day.width);
    write(pen, hour, box.x + box.w - 18 - hour.width, box.y + 9.8f, palette_.dim, heat);
    write(pen, day, box.x + box.w - 18 - day.width, box.y + 26, palette_.dim, heat);
    const float middle = box.y + 17;
    pen.icon(Glyph::speaker, x -= 34, middle, 18, tint(palette_.dim));
    pen.icon(Glyph::network, x -= 34, middle, 18, tint(palette_.dim));
    const Box mine{x -= 52, box.y + 8, 36, 36};
    pen.fill({mine.x - 2, mine.y - 2, 40, 40}, tint(palette_.live), 10);
    pen.fill(mine, tint(palette_.contrast ? palette_.back : palette_.button), 8);
    auto* target = pen.target();
    D2D1_MATRIX_3X2_F before{};
    target->GetTransform(&before);
    target->SetTransform(D2D1::Matrix3x2F(1.2f, 0, 0, 1.2f, mine.x + 8.4f, mine.y + 8.4f) * *D2D1::Matrix3x2F::ReinterpretBaseType(&before));
    draw_tray_idle(kit_, target, tint(palette_.ink));
    target->SetTransform(before);
    pen.icon(Glyph::chevron, x - 34, middle, 18, tint(palette_.dim));
    const std::wstring tag = L"O Enuncy fica aqui";
    const float wide = kit_.width(tag, tag_type) + 22;
    const Box label{mine.x + 18 - wide / 2, mine.y - 42, wide, 28};
    pen.fill(label, tint(palette_.inverse), 8);
    pen.text(tag, label, tag_type, warm(palette_.inverted, heat), true);
}
} // namespace enuncy
