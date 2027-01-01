#include "editor_window.hpp"
#include "destination.hpp"
#include "clipboard.hpp"

#include <algorithm>
#include <cmath>
#include <cwctype>
#include <d2d1effects.h>
#include <dwmapi.h>
#include <shellscalingapi.h>
#include <windowsx.h>

namespace enuncy {
namespace {
constexpr wchar_t window_class[] = L"Enuncy.Editor", bubble_class[] = L"Enuncy.Aviso";
constexpr UINT_PTR frame_timer = 0xE001, offer_timer = 0xE002, consult_timer = 0xE003, read_timer = 0xE004, menu_timer = 0xE005, after_timer = 0xE006, aside_timer = 0xE007, ghost_timer = 0xE008, report_timer = 0xE009;
// O texto mudou fora das teclas. E o pedido de um leitor de tela, com a chave do botão.
constexpr UINT synced = WM_APP + 1, invoked = WM_APP + 2;
// Aviso curto do protótipo: entra e sai em 0,35 s e fica 2,4 s. O ícone volta antes.
constexpr double toast_move = .35, toast_stay = 2.4, tick_stay = 1.3, remark_stay = 7;
// O aviso com Reabrir fica 6 s. A lista se abre em 0,4 s e a troca de rascunho leva 0,34 s, como no protótipo.
constexpr double offer_stay = 6, note_stay = 7, alert_stay = 10, after_wait = .5, after_next = .25, aside_move = .5, fold_time = .4, turn_time = .34;
// O mouse tem 0,32 s para ir do destaque ao balão, como no protótipo.
constexpr UINT consult_stay = 320;
// O Narrador descarta o aviso que chega junto com o foco. Depois desta espera, ele fala o texto em seguida ao nome da janela.
constexpr UINT read_wait = 400;
constexpr std::size_t read_limit = 2000;
const std::wstring copied_text = L"Texto copiado";
constexpr wchar_t move_text[] = L"Usar este campo";
constexpr wchar_t soon_title[] = L"Falta 1 minuto", soon_body[] = L"A gravação para aos dez minutos. Pausar e retomar recomeça a conta.";
constexpr wchar_t restore_text[] = L"Restaurar o original", accept_text[] = L"Usar a sugestão";
constexpr wchar_t off_text[] = L". O envio fica desligado";
constexpr wchar_t send_word[] = L"Enviar";
constexpr wchar_t aim_text[] = L"Destino: ";
// A escolha da ação, com as medidas do protótipo.
constexpr double unfurl_time = .3;
constexpr float menu_width = 372, menu_head = 39.5f, menu_row = 56, menu_keys = 42, menu_foot = 43.2f, menu_margin = 56;
struct Choice { Act act; Glyph glyph; const wchar_t *title, *detail; };
constexpr Choice choices[]{{Act::insert, Glyph::check, L"Inserir", L"Põe o texto no campo"}, {Act::copy, Glyph::copy, L"Copiar", L"Você cola onde quiser"},
    {Act::send, Glyph::plane, L"Inserir e enviar", L"Só envia se o texto for conferido"}};
constexpr int choice_rows = static_cast<int>(std::size(choices));
// Depois das ações vêm as teclas do envio.
constexpr SendKey send_keys[]{SendKey::enter, SendKey::ctrl_enter, SendKey::alt_enter};
constexpr int choice_count = choice_rows + static_cast<int>(std::size(send_keys));
// A saída de um envio: as ondas descem, e a linha sai pela direita.
constexpr double size_time = .5, birth_time = .6, height_time = .38, button_time = .3, ghost_time = .18, fade_time = .2;
constexpr double fall_time = .34, exit_time = .56, small_exit_time = .72;
constexpr float side = 52, top = 52, wave_height = 74, bottom_height = 58, hint_height = 28, edge = 8;
constexpr Type status_type{Face::text, 14}, strong_type{Face::strong, 14}, button_type{Face::strong, 15}, keys_type{Face::keys, 13},
    hint_type{Face::text, 13}, title_type{Face::strong, 15, 22.5f}, detail_type{Face::text, 14, 21}, reason_type{Face::text, 13, 19.5f},
    original_type{Face::text, 16, 24};

const wchar_t* label(const Scene& scene) {
    if (scene.refused) return scene.tried == Act::undo ? L"Não desfeito" : L"Não inserido";
    switch (scene.mood) {
    case Mood::delivering: return scene.act == Act::copy ? L"Copiando" : scene.act == Act::undo ? L"Desfazendo" : scene.sent ? L"Enviando" : L"Inserindo";
    case Mood::opening: return L"Abrindo microfone";
    case Mood::recording: return L"Gravando";
    case Mood::transcribing: return L"Transcrevendo";
    case Mood::reviewing: return L"Revisando";
    case Mood::paused: return L"Pausado";
    case Mood::error: return L"Atenção";
    case Mood::done: return L"Confirmado";
    default: return L"Pronto";
    }
}
const Note& soon_note() {
    static const Note note{.glyph = Glyph::warn, .title = soon_title, .detail = L"Pausar e retomar recomeça a conta.", .attention = true};
    return note;
}
const wchar_t* consent(const Scene& scene) { return scene.act == Act::copy ? L"Copiar" : scene.act == Act::send ? L"Inserir e enviar" : scene.again ? L"Inserir de novo" : L"Inserir"; }
bool sends(const Scene& scene) { return scene.act == Act::send; }
// Já se sabe que não dá para inserir, ou algo falhou. O mesmo vale para um envio que virou só inserir.
bool alarmed(const Scene& scene) {
    return scene.mood == Mood::error || (scene.warning && (scene.act == Act::copy || (scene.act == Act::insert && scene.aim.wanted.act == Act::send)));
}
// Na pequena, o resultado à vista empresta o botão de confirmar, que já não serve, para Desfazer ou Reabrir.
bool answers(const Scene& scene) {
    return scene.note && !scene.note->button.empty() && !alarmed(scene) && scene.mood != Mood::recording && scene.mood != Mood::opening && scene.mood != Mood::delivering;
}
Glyph consent_glyph(const Scene& scene, bool compact) { return compact && answers(scene) ? Glyph::undo : scene.act == Act::copy ? Glyph::copy : scene.act == Act::send ? Glyph::plane : Glyph::check; }
const wchar_t* action(Mood mood) {
    return mood == Mood::recording ? L"Pausar" : mood == Mood::opening ? L"Cancelar" : mood == Mood::idle ? L"Ditar" : L"Retomar";
}
Glyph action_glyph(Mood mood) {
    return mood == Mood::recording ? Glyph::pause : mood == Mood::opening ? Glyph::cross : Glyph::mic;
}

// O protótipo aproxima os valores a cada quadro, a 60 por segundo.
float toward(float value, float goal, float rate, double seconds) {
    return goal + (value - goal) * static_cast<float>(std::pow(1 - rate, seconds * 60));
}
// Um trecho restaurado continua marcado, mas não conta como correção.
std::size_t corrected(const std::vector<Underline>& marks) { return std::ranges::count_if(marks, [](const Underline& m) { return !m.restored; }); }
std::wstring corrections(std::size_t count) { return count == 1 ? L"1 correção" : std::to_wstring(count) + L" correções"; }
bool blank(wchar_t c) { return c == L' ' || c == L'\n'; }
Box pixels(const RECT& r) {
    return {static_cast<float>(r.left), static_cast<float>(r.top), static_cast<float>(r.right - r.left), static_cast<float>(r.bottom - r.top)};
}
D2D1_MATRIX_3X2_F scaled(float s, float y = 0) { return D2D1::Matrix3x2F(s, 0, 0, s, 0, y); }

ComPtr<ID2D1LinearGradientBrush> gradient(ID2D1RenderTarget* target, D2D1_POINT_2F from, D2D1_POINT_2F to,
                                          std::initializer_list<D2D1_GRADIENT_STOP> stops) {
    ComPtr<ID2D1GradientStopCollection> list;
    ComPtr<ID2D1LinearGradientBrush> brush;
    if (SUCCEEDED(target->CreateGradientStopCollection(stops.begin(), static_cast<UINT32>(stops.size()), &list)))
        target->CreateLinearGradientBrush(D2D1_LINEAR_GRADIENT_BRUSH_PROPERTIES{from, to}, list.Get(), &brush);
    return brush;
}
} // namespace

class EditorRoot;

// Um botão para leitores de tela. A chave é a mesma da área que recebe cliques.
class EditorButton : public IRawElementProviderSimple, public IRawElementProviderFragment, public IInvokeProvider,
                     public IExpandCollapseProvider, public ISelectionItemProvider {
public:
    EditorButton(EditorRoot* root, int key);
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
        else if (id == __uuidof(IExpandCollapseProvider)) *out = static_cast<IExpandCollapseProvider*>(this);
        else if (id == __uuidof(ISelectionItemProvider)) *out = static_cast<ISelectionItemProvider*>(this);
        else return E_NOINTERFACE;
        AddRef();
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE get_ProviderOptions(ProviderOptions* value) override {
        *value = static_cast<ProviderOptions>(ProviderOptions_ServerSideProvider | ProviderOptions_UseComThreading);
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE GetPatternProvider(PATTERNID id, IUnknown** value) override {
        *value = nullptr;
        if (id == UIA_InvokePatternId) *value = static_cast<IInvokeProvider*>(this);
        if (id == UIA_ExpandCollapsePatternId && is(EditorWindow::Part::aim)) *value = static_cast<IExpandCollapseProvider*>(this);
        if (id == UIA_SelectionItemPatternId && is(EditorWindow::Part::choice)) *value = static_cast<ISelectionItemProvider*>(this);
        if (*value) AddRef();
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE GetPropertyValue(PROPERTYID id, VARIANT* value) override;
    HRESULT STDMETHODCALLTYPE get_HostRawElementProvider(IRawElementProviderSimple** value) override { *value = nullptr; return S_OK; }
    HRESULT STDMETHODCALLTYPE Navigate(NavigateDirection direction, IRawElementProviderFragment** value) override;
    HRESULT STDMETHODCALLTYPE GetRuntimeId(SAFEARRAY** value) override;
    HRESULT STDMETHODCALLTYPE get_BoundingRectangle(UiaRect* value) override;
    HRESULT STDMETHODCALLTYPE GetEmbeddedFragmentRoots(SAFEARRAY** value) override { *value = nullptr; return S_OK; }
    HRESULT STDMETHODCALLTYPE SetFocus() override;
    HRESULT STDMETHODCALLTYPE get_FragmentRoot(IRawElementProviderFragmentRoot** value) override;
    HRESULT STDMETHODCALLTYPE Invoke() override;
    // Só o botão do destino.
    HRESULT STDMETHODCALLTYPE Expand() override { return unfurl(true); }
    HRESULT STDMETHODCALLTYPE Collapse() override { return unfurl(false); }
    HRESULT STDMETHODCALLTYPE get_ExpandCollapseState(ExpandCollapseState* value) override;
    // Só as ações da escolha. Uma sempre está em uso.
    HRESULT STDMETHODCALLTYPE Select() override { return Invoke(); }
    HRESULT STDMETHODCALLTYPE AddToSelection() override { return UIA_E_INVALIDOPERATION; }
    HRESULT STDMETHODCALLTYPE RemoveFromSelection() override { return UIA_E_INVALIDOPERATION; }
    HRESULT STDMETHODCALLTYPE get_IsSelected(BOOL* value) override;
    HRESULT STDMETHODCALLTYPE get_SelectionContainer(IRawElementProviderSimple** value) override { *value = nullptr; return S_OK; }

private:
    bool is(EditorWindow::Part part) const { return key_ / 16 == static_cast<int>(part); }
    HRESULT unfurl(bool open);
    virtual ~EditorButton();
    const EditorWindow::Hit* hit() const;
    LONG count_ = 1;
    EditorRoot* root_;
    int key_;
};

// Moldura para leitores de tela, com o texto do controle e os botões dentro.
class EditorRoot : public IRawElementProviderSimple, public IRawElementProviderFragment, public IRawElementProviderFragmentRoot,
                   public IRawElementProviderWindowlessSite {
public:
    explicit EditorRoot(EditorWindow* owner) : owner_(owner), window_(owner->window()) {}
    EditorWindow* owner() const { return owner_; }
    IRawElementProviderFragment* text() const { return child_.Get(); }
    // Chaves na ordem da tela. Zero é o texto, que não aparece no modo pequeno.
    std::vector<int> order() const {
        std::vector<int> keys;
        if (!owner_) return keys;
        const bool wide = !owner_->compact();
        for (const auto* hit : owner_->stops(true)) {
            if (wide && std::find(keys.begin(), keys.end(), 0) == keys.end() && !EditorWindow::above(hit->part)) keys.push_back(0);
            keys.push_back(hit->key());
        }
        return keys;
    }
    HRESULT give(int key, IRawElementProviderFragment** value) {
        if (!key) return child_.CopyTo(value);
        *value = new EditorButton(this, key);
        return S_OK;
    }
    HRESULT beside(int key, bool forward, IRawElementProviderFragment** value) {
        *value = nullptr;
        const auto keys = order();
        const auto at = std::find(keys.begin(), keys.end(), key);
        if (at == keys.end() || (forward ? at + 1 == keys.end() : at == keys.begin())) return S_OK;
        return give(forward ? at[1] : at[-1], value);
    }
    void child(IRawElementProviderSimple* value) { if (value) value->QueryInterface(IID_PPV_ARGS(&child_)); }
    void detach() { child_.Reset(); owner_ = nullptr; }
    void rename(const wchar_t* state) { name_ = std::wstring(L"Enuncy, ") + state; }
    void name(const wchar_t* state) {
        rename(state);
        tell(state);
    }
    void tell(const wchar_t* state, const wchar_t* subject = L"Enuncy.Estado") {
        if (!UiaClientsAreListening()) return;
        const auto text = SysAllocString(state), activity = SysAllocString(subject);
        UiaRaiseNotificationEvent(this, NotificationKind_Other, NotificationProcessing_MostRecent, text, activity);
        SysFreeString(text);
        SysFreeString(activity);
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
        else if (id == __uuidof(IRawElementProviderWindowlessSite)) *out = static_cast<IRawElementProviderWindowlessSite*>(this);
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
        if (id == UIA_NamePropertyId) { value->vt = VT_BSTR; value->bstrVal = SysAllocString(name_.c_str()); }
        if (id == UIA_ControlTypePropertyId) { value->vt = VT_I4; value->lVal = UIA_WindowControlTypeId; }
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE get_HostRawElementProvider(IRawElementProviderSimple** value) override {
        return UiaHostProviderFromHwnd(window_, value);
    }
    HRESULT STDMETHODCALLTYPE Navigate(NavigateDirection direction, IRawElementProviderFragment** value) override {
        *value = nullptr;
        const auto keys = order();
        if (keys.empty()) return S_OK;
        if (direction == NavigateDirection_FirstChild) return give(keys.front(), value);
        if (direction == NavigateDirection_LastChild) return give(keys.back(), value);
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE GetRuntimeId(SAFEARRAY** value) override { *value = nullptr; return S_OK; }
    HRESULT STDMETHODCALLTYPE get_BoundingRectangle(UiaRect* value) override { *value = {}; return S_OK; }
    HRESULT STDMETHODCALLTYPE GetEmbeddedFragmentRoots(SAFEARRAY** value) override { *value = nullptr; return S_OK; }
    HRESULT STDMETHODCALLTYPE SetFocus() override { return S_OK; }
    HRESULT STDMETHODCALLTYPE get_FragmentRoot(IRawElementProviderFragmentRoot** value) override { *value = this; AddRef(); return S_OK; }
    HRESULT STDMETHODCALLTYPE ElementProviderFromPoint(double x, double y, IRawElementProviderFragment** value) override {
        *value = nullptr;
        if (!owner_) return S_OK;
        POINT p{static_cast<LONG>(x), static_cast<LONG>(y)};
        ScreenToClient(window_, &p);
        if (const auto* hit = owner_->hit(p)) return give(hit->key(), value);
        if (!owner_->compact() && owner_->layout_.scroll.contains(p.x / owner_->unit(), p.y / owner_->unit())) return child_.CopyTo(value);
        *value = this;
        AddRef();
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE GetFocus(IRawElementProviderFragment** value) override {
        *value = nullptr;
        if (!owner_ || ::GetFocus() != window_) return S_OK;
        return give(owner_->at_.value_or(0), value);
    }
    HRESULT STDMETHODCALLTYPE GetAdjacentFragment(NavigateDirection direction, IRawElementProviderFragment** value) override {
        *value = nullptr;
        if (direction == NavigateDirection_Parent) { *value = this; AddRef(); }
        if (direction == NavigateDirection_NextSibling) return beside(0, true, value);
        if (direction == NavigateDirection_PreviousSibling) return beside(0, false, value);
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE GetRuntimeIdPrefix(SAFEARRAY** value) override {
        const int parts[]{UiaAppendRuntimeId, 1};
        *value = SafeArrayCreateVector(VT_I4, 0, 2);
        for (LONG i = 0; *value && i < 2; ++i) SafeArrayPutElement(*value, &i, const_cast<int*>(&parts[i]));
        return *value ? S_OK : E_OUTOFMEMORY;
    }

private:
    virtual ~EditorRoot() = default;
    LONG count_ = 1;
    EditorWindow* owner_;
    HWND window_;
    std::wstring name_ = L"Enuncy, editor";
    ComPtr<IRawElementProviderFragment> child_;
};

// O Narrador só fala o aviso comum de quem está na frente. De trás, ele só fala um alerta do Windows, e lê o nome de quem o deu.
// Em uma janela à vista, ele também lê "barra de título". Por isso o alerta sai de uma janela própria, que nunca aparece.
class Herald : public IRawElementProviderSimple {
public:
    static Herald* create(HWND owner) {
        WNDCLASSW wc{};
        wc.lpfnWndProc = route;
        wc.hInstance = GetModuleHandleW(nullptr);
        wc.lpszClassName = L"Enuncy.Alerta";
        RegisterClassW(&wc);
        auto* made = new Herald;
        made->window_ = CreateWindowExW(WS_EX_NOACTIVATE | WS_EX_TOOLWINDOW, wc.lpszClassName, L"", WS_POPUP, 0, 0, 0, 0, owner, nullptr, wc.hInstance, made);
        return made;
    }
    // A janela sai antes. Um leitor de tela ainda pode segurar este objeto.
    void close() {
        if (window_) DestroyWindow(window_);
        Release();
    }
    void alert(std::wstring text) {
        if (!window_ || !UiaClientsAreListening()) return;
        text_ = std::move(text);
        UiaRaiseAutomationEvent(this, UIA_SystemAlertEventId);
    }
    ULONG STDMETHODCALLTYPE AddRef() override { return InterlockedIncrement(&count_); }
    ULONG STDMETHODCALLTYPE Release() override {
        const auto left = InterlockedDecrement(&count_);
        if (!left) delete this;
        return left;
    }
    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID id, void** out) override {
        *out = id == __uuidof(IUnknown) || id == __uuidof(IRawElementProviderSimple) ? static_cast<IRawElementProviderSimple*>(this) : nullptr;
        if (!*out) return E_NOINTERFACE;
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
        if (id == UIA_NamePropertyId) { value->vt = VT_BSTR; value->bstrVal = SysAllocString(text_.c_str()); }
        if (id == UIA_ControlTypePropertyId) { value->vt = VT_I4; value->lVal = UIA_TextControlTypeId; }
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE get_HostRawElementProvider(IRawElementProviderSimple** value) override { return UiaHostProviderFromHwnd(window_, value); }

private:
    virtual ~Herald() = default;
    static LRESULT CALLBACK route(HWND window, UINT message, WPARAM w, LPARAM l) {
        if (message == WM_NCCREATE) SetWindowLongPtrW(window, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(reinterpret_cast<CREATESTRUCTW*>(l)->lpCreateParams));
        auto* self = reinterpret_cast<Herald*>(GetWindowLongPtrW(window, GWLP_USERDATA));
        if (message == WM_GETOBJECT && self && static_cast<long>(l) == UiaRootObjectId) return UiaReturnRawElementProvider(window, w, l, self);
        if (message == WM_DESTROY && self) {
            UiaReturnRawElementProvider(window, 0, 0, nullptr);
            SetWindowLongPtrW(window, GWLP_USERDATA, 0);
            self->window_ = nullptr;
        }
        return DefWindowProcW(window, message, w, l);
    }
    LONG count_ = 1;
    HWND window_{};
    std::wstring text_;
};

EditorButton::EditorButton(EditorRoot* root, int key) : root_(root), key_(key) { root_->AddRef(); }
EditorButton::~EditorButton() { root_->Release(); }
const EditorWindow::Hit* EditorButton::hit() const {
    if (const auto* owner = root_->owner())
        for (const auto& hit : owner->layout_.hits) if (hit.key() == key_) return &hit;
    return nullptr;
}
HRESULT EditorButton::GetPropertyValue(PROPERTYID id, VARIANT* value) {
    VariantInit(value);
    const auto* found = hit();
    if (!found) return UIA_E_ELEMENTNOTAVAILABLE;
    const auto* owner = root_->owner();
    const auto flag = [&](bool on) { value->vt = VT_BOOL; value->boolVal = on ? VARIANT_TRUE : VARIANT_FALSE; };
    if (id == UIA_NamePropertyId) { value->vt = VT_BSTR; value->bstrVal = SysAllocString(owner->name(*found).c_str()); }
    if (id == UIA_ControlTypePropertyId) { value->vt = VT_I4; value->lVal = is(EditorWindow::Part::choice) ? UIA_RadioButtonControlTypeId : UIA_ButtonControlTypeId; }
    if (id == UIA_IsEnabledPropertyId || id == UIA_IsKeyboardFocusablePropertyId) flag(found->enabled);
    if (id == UIA_HasKeyboardFocusPropertyId) flag(owner->at_ == key_ && ::GetFocus() == owner->window_);
    if (id == UIA_AcceleratorKeyPropertyId) {
        const auto& named = owner->scene_.keys;
        std::wstring keys = found->part == EditorWindow::Part::main ? named[0] + L", Ctrl+Espaço" : found->part == EditorWindow::Part::confirm ? named[1] + L", Ctrl+Enter" :
            found->part != EditorWindow::Part::tool ? L"" : found->index == 1 ? L"Ctrl+Z" : found->index == 2 ? L"Ctrl+Y" : L"";
        if (found->part == EditorWindow::Part::next) keys = L"Alt+Seta para baixo";
        if (found->part == EditorWindow::Part::aim) keys = L"Alt+D";
        if (!keys.empty()) { value->vt = VT_BSTR; value->bstrVal = SysAllocString(keys.c_str()); }
    }
    return S_OK;
}
HRESULT EditorButton::Navigate(NavigateDirection direction, IRawElementProviderFragment** value) {
    *value = nullptr;
    if (direction == NavigateDirection_Parent) { *value = root_; root_->AddRef(); }
    if (direction == NavigateDirection_NextSibling) return root_->beside(key_, true, value);
    if (direction == NavigateDirection_PreviousSibling) return root_->beside(key_, false, value);
    return S_OK;
}
HRESULT EditorButton::GetRuntimeId(SAFEARRAY** value) {
    const int parts[]{UiaAppendRuntimeId, 100 + key_};
    *value = SafeArrayCreateVector(VT_I4, 0, 2);
    for (LONG i = 0; *value && i < 2; ++i) SafeArrayPutElement(*value, &i, const_cast<int*>(&parts[i]));
    return *value ? S_OK : E_OUTOFMEMORY;
}
HRESULT EditorButton::SetFocus() {
    const auto* found = hit();
    if (!found || !found->enabled) return UIA_E_ELEMENTNOTENABLED;
    root_->owner()->focus(key_);
    return S_OK;
}
HRESULT EditorButton::get_FragmentRoot(IRawElementProviderFragmentRoot** value) { *value = root_; root_->AddRef(); return S_OK; }
HRESULT EditorButton::Invoke() {
    const auto* found = hit();
    if (!found || !found->enabled) return UIA_E_ELEMENTNOTENABLED;
    // O leitor de tela não espera o resultado.
    PostMessageW(root_->owner()->window(), invoked, static_cast<WPARAM>(key_), 0);
    return S_OK;
}

HRESULT EditorButton::unfurl(bool open) {
    const auto* owner = root_->owner();
    if (!owner) return UIA_E_ELEMENTNOTAVAILABLE;
    return owner->choosing() == open ? S_OK : Invoke();
}
HRESULT EditorButton::get_ExpandCollapseState(ExpandCollapseState* value) {
    const auto* owner = root_->owner();
    *value = owner && owner->choosing() ? ExpandCollapseState_Expanded : ExpandCollapseState_Collapsed;
    return S_OK;
}
HRESULT EditorButton::get_IsSelected(BOOL* value) {
    const auto* owner = root_->owner();
    const int row = key_ % 16;
    *value = owner && (row < choice_rows ? owner->scene_.aim.kept.act == choices[row].act : row < choice_count && owner->scene_.aim.kept == Wish{Act::send, send_keys[row - choice_rows]});
    return S_OK;
}

// Nota embaixo da janela, consulta da correção e aviso curto. Só recebe cliques quem tem botão.
struct EditorWindow::Bubble {
    explicit Bubble(Kit& kit) : surface(kit) {}
    ~Bubble() { if (window) DestroyWindow(window); }
    static LRESULT CALLBACK route(HWND window, UINT message, WPARAM w, LPARAM l) {
        if (message == WM_NCCREATE)
            SetWindowLongPtrW(window, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(reinterpret_cast<CREATESTRUCTW*>(l)->lpCreateParams));
        const auto* self = reinterpret_cast<const Bubble*>(GetWindowLongPtrW(window, GWLP_USERDATA));
        const bool live = self && (self->button || self->pointer);
        if (message == WM_NCHITTEST) {
            POINT p{GET_X_LPARAM(l), GET_Y_LPARAM(l)};
            ScreenToClient(window, &p);
            return live && PtInRect(&self->solid, p) ? HTCLIENT : HTTRANSPARENT;
        }
        if (message == WM_MOUSEACTIVATE) return MA_NOACTIVATE;
        if (live && self->pointer) {
            POINT p{GET_X_LPARAM(l), GET_Y_LPARAM(l)};
            if (message == WM_MOUSEMOVE) {
                TRACKMOUSEEVENT event{sizeof(event), TME_LEAVE, window, 0};
                TrackMouseEvent(&event);
            }
            if (message == WM_MOUSELEAVE) p = {-1, -1};
            if (message == WM_MOUSEMOVE || message == WM_MOUSELEAVE || message == WM_LBUTTONDOWN || message == WM_LBUTTONUP) {
                self->pointer(message, p);
                return 0;
            }
            return DefWindowProcW(window, message, w, l);
        }
        if (live && self->near_by && (message == WM_MOUSEMOVE || message == WM_MOUSELEAVE)) {
            if (message == WM_MOUSEMOVE) {
                TRACKMOUSEEVENT event{sizeof(event), TME_LEAVE, window, 0};
                TrackMouseEvent(&event);
            }
            self->near_by(message == WM_MOUSEMOVE);
            return 0;
        }
        if (live && (message == WM_LBUTTONDOWN || message == WM_LBUTTONUP || message == WM_SETCURSOR)) {
            POINT p{GET_X_LPARAM(l), GET_Y_LPARAM(l)};
            if (message == WM_SETCURSOR) { GetCursorPos(&p); ScreenToClient(window, &p); }
            self->second = PtInRect(&self->other, p) != FALSE;
            const bool over = self->second || PtInRect(&self->press, p);
            if (message != WM_SETCURSOR) self->button(message == WM_LBUTTONDOWN, over);
            else SetCursor(LoadCursorW(nullptr, over ? IDC_HAND : IDC_ARROW));
            return message == WM_SETCURSOR;
        }
        return DefWindowProcW(window, message, w, l);
    }
    bool create(HWND owner, bool screen) {
        WNDCLASSW wc{};
        wc.lpfnWndProc = route;
        wc.hInstance = GetModuleHandleW(nullptr);
        wc.lpszClassName = bubble_class;
        RegisterClassW(&wc);
        window = CreateWindowExW(WS_EX_TOPMOST | WS_EX_NOACTIVATE | WS_EX_TOOLWINDOW | (button || pointer ? 0 : WS_EX_TRANSPARENT) | (screen ? WS_EX_NOREDIRECTIONBITMAP : 0),
            bubble_class, L"", WS_POPUP, 0, 0, 1, 1, owner, nullptr, wc.hInstance, this);
        return window && (!screen || surface.create(window));
    }
    HWND window{};
    Surface surface;
    // Recebe o apertar e o soltar, e se foi sobre o botão. Definido antes de criar a janela.
    std::function<void(bool, bool)> button;
    // Um balão com mais de um botão recebe o mouse inteiro. Fora dele, o ponto é negativo.
    std::function<void(UINT, POINT)> pointer;
    // O mouse está sobre o balão ou saiu dele.
    std::function<void(bool)> near_by;
    // Corpo do aviso e botão, em pixels da janela dele.
    RECT solid{}, press{};
    // O segundo botão, se houver, e se o mouse estava nele na última mensagem.
    RECT other{};
    mutable bool second = false;
    // Em pixels da tela, com a margem da sombra.
    RECT rect{};
    // Está acima da janela, e não embaixo.
    bool above = false;
    // Quanto dele está à vista, ao surgir e ao sair.
    Glide seen{1};
    std::function<void(ID2D1DeviceContext*)> paint;
};

struct EditorWindow::Aside {
    std::unique_ptr<Bubble> bubble;
    std::optional<Note> note;
    Id id = 0;
    double since = 0;
    float room = 0;
    // O desenho já chegou ao lugar final. Um atraso no meio da descida não a deixa pela metade.
    bool settled = false;
    bool pressed = false, second = false;
};

HRESULT EditorButton::get_BoundingRectangle(UiaRect* value) {
    *value = {};
    if (const auto* found = hit()) {
        const auto s = root_->owner()->unit();
        POINT p{};
        if (found->part == EditorWindow::Part::restore || found->part == EditorWindow::Part::guide) {
            const auto& bubble = found->part == EditorWindow::Part::guide ? root_->owner()->heard_ : root_->owner()->consult_;
            if (!bubble) return S_OK;
            const auto& r = bubble->press;
            ClientToScreen(bubble->window, &p);
            *value = {double(p.x + r.left), double(p.y + r.top), double(r.right - r.left), double(r.bottom - r.top)};
            return S_OK;
        }
        if (found->part == EditorWindow::Part::choice) {
            const auto& bubble = root_->owner()->menu_;
            if (!bubble) return S_OK;
            const auto& r = root_->owner()->rows_[found->index];
            ClientToScreen(bubble->window, &p);
            *value = {double(p.x + r.left), double(p.y + r.top), double(r.right - r.left), double(r.bottom - r.top)};
            return S_OK;
        }
        ClientToScreen(root_->owner()->window(), &p);
        *value = {p.x + found->box.x * s, p.y + found->box.y * s, found->box.w * s, found->box.h * s};
    }
    return S_OK;
}

EditorWindow::EditorWindow() = default;
EditorWindow::~EditorWindow() {
    note_.reset();
    consult_.reset();
    toast_.reset();
    heard_.reset();
    menu_.reset();
    offer_.reset();
    warn_.reset();
    ghost_.reset();
    for (auto& one : asides_) one.reset();
    if (herald_) herald_->close();
    if (window_) DestroyWindow(window_);
    if (root_) { root_->detach(); root_->Release(); }
}

double EditorWindow::now() const { return std::chrono::duration<double>(Clock::now().time_since_epoch()).count(); }

bool EditorWindow::create(const Look& look, Options options) {
    look_ = look;
    small_ = look.as_left && look.compact;
    options_ = options;
    WNDCLASSW wc{};
    wc.style = CS_DBLCLKS;
    wc.lpfnWndProc = route;
    wc.hInstance = GetModuleHandleW(nullptr);
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    wc.hIcon = LoadIconW(wc.hInstance, MAKEINTRESOURCEW(1));
    wc.lpszClassName = window_class;
    RegisterClassW(&wc);
    // Em janela sem o estilo de barra de título, o Narrador não fala letra nem linha quando o cursor anda.
    // A barra não aparece, porque WM_NCCALCSIZE devolve tudo ao conteúdo.
    window_ = CreateWindowExW(WS_EX_TOPMOST | WS_EX_NOACTIVATE | WS_EX_TOOLWINDOW | (options.screen ? WS_EX_NOREDIRECTIONBITMAP : 0),
        window_class, L"Enuncy", WS_POPUP | WS_THICKFRAME | WS_CAPTION, 0, 0, 1, 1, nullptr, nullptr, wc.hInstance, this);
    if (!window_ || !kit_.create() || !box_.create(window_, kit_.writing(), synced)) return false;
    root_ = new EditorRoot(this);
    root_->child(box_.provider(root_));
    herald_ = Herald::create(window_);
    motion_ = options_.motion() && !look_.still;
    recolor();
    // O primeiro ditado não pode esperar a placa de vídeo, então tudo fica pronto aqui.
    return !options.screen || surface_.create(window_);
}

void EditorWindow::backdrop() {
    // Com o estilo de barra, o Windows animaria a abertura por conta própria.
    const BOOL still = TRUE;
    DwmSetWindowAttribute(window_, DWMWA_TRANSITIONS_FORCEDISABLED, &still, sizeof(still));
    const DWORD round = DWMWCP_ROUND;
    DwmSetWindowAttribute(window_, DWMWA_WINDOW_CORNER_PREFERENCE, &round, sizeof(round));
    const BOOL night = GetRValue(palette_.back) < 128;
    DwmSetWindowAttribute(window_, DWMWA_USE_IMMERSIVE_DARK_MODE, &night, sizeof(night));
    const bool wanted = !palette_.contrast && windows_transparency();
    const DWORD type = wanted ? DWMSBT_TRANSIENTWINDOW : DWMSBT_NONE;
    const MARGINS margins{-1, -1, -1, -1};
    DwmExtendFrameIntoClientArea(window_, &margins);
    translucent_ = SUCCEEDED(DwmSetWindowAttribute(window_, DWMWA_SYSTEMBACKDROP_TYPE, &type, sizeof(type))) && wanted;
}
void EditorWindow::recolor() {
    // O alto contraste não deixa ver através.
    palette_ = veil(options_.colors(look_.theme), look_.opacity);
    box_.colors({palette_.back, palette_.ink, palette_.dim, palette_.selection, palette_.selected, palette_.live});
    backdrop();
    stale_ = true;
    words_.clear();
}
void EditorWindow::restyle(const Look& next) {
    if (look_ == next) return;
    const bool resized = next.as_left && next.compact != look_.compact;
    look_ = next;
    if (resized && small_ != next.compact) {
        ++alone_;
        resize(next.compact);
    }
    refresh();
    bubbles(IsWindowVisible(window_) != FALSE);
    InvalidateRect(window_, nullptr, FALSE);
}
// Escala, cores ou monitores mudaram.
void EditorWindow::refresh() {
    motion_ = options_.motion() && !look_.still;
    recolor();
    adopt(scene_, false);
}
void EditorWindow::scale(UINT dpi) {
    options_.dpi = dpi;
    adopt(scene_, false);
}

RECT EditorWindow::work() const {
    if (berth_) return berth_->work;
    HMONITOR monitor{};
    if (here_) monitor = MonitorFromPoint({(*here_)[0], (*here_)[1]}, MONITOR_DEFAULTTONEAREST);
    else if (look_.anchor) monitor = MonitorFromPoint({(*look_.anchor)[0], (*look_.anchor)[1]}, MONITOR_DEFAULTTONEAREST);
    // Sem posição lembrada, vale o monitor em que a pessoa está trabalhando.
    else if (IsWindowVisible(window_)) monitor = MonitorFromWindow(window_, MONITOR_DEFAULTTONEAREST);
    else if (const auto front = GetForegroundWindow()) monitor = MonitorFromWindow(front, MONITOR_DEFAULTTOPRIMARY);
    else monitor = MonitorFromPoint({}, MONITOR_DEFAULTTOPRIMARY);
    MONITORINFO info{sizeof(info), {}, {}, 0};
    if (!GetMonitorInfoW(monitor, &info)) SystemParametersInfoW(SPI_GETWORKAREA, 0, &info.rcWork, 0);
    return info.rcWork;
}

void EditorWindow::measure() {
    const auto area = work();
    UINT x = 96, y = 96;
    const POINT centre{(area.left + area.right) / 2, (area.top + area.bottom) / 2};
    if (options_.dpi) x = options_.dpi;
    else GetDpiForMonitor(MonitorFromPoint(centre, MONITOR_DEFAULTTONEAREST), MDT_EFFECTIVE_DPI, &x, &y);
    if (x != dpi_) {
        dpi_ = x;
        box_.scale(x);
        stale_ = true;
    }
    const float s = unit(), room = (area.right - area.left) / s - 24;
    // Perto de um campo, a altura vai só até ele.
    const float tall = (berth_ ? berth_->room : area.bottom - area.top) / s - (berth_ ? 0 : 16);
    Layout made;
    auto& hits = made.hits;
    const bool error = scene_.mood == Mood::error, card = card_.has_value();
    const bool delivering = scene_.mood == Mood::delivering;
    const bool text = !scene_.text.empty();
    const bool running = scene_.mood == Mood::recording || scene_.mood == Mood::opening;
    const bool act = scene_.mood != Mood::done && !delivering && !(scene_.card && scene_.card->command == Command::none);
    const bool confirm = (text || scene_.mood == Mood::recording) && scene_.mood != Mood::done && scene_.mood != Mood::opening && !delivering;
    if (compact()) {
        const bool noted = scene_.note && !running && !error;
        const bool alert = alarmed(scene_), reply = answers(scene_);
        const float ok = sends(scene_) && !reply ? 4 + 36 + 9 + kit_.width(send_word, button_type) + 13 : 42;
        made.width = alert ? 424.f : noted ? sends(scene_) ? 480.f : 430.f : 380.f;
        made.height = 56;
        const float right = made.width - 94 - ok;
        made.wave = {0, 0, right, 56};
        if (alert) {
            made.alert = {6, 6, 44, 44};
            made.wave = {50, 0, right - 50, 56};
            hits.push_back({made.alert, Part::alert, true, 0});
        } else if (noted) {
            made.note = {0, 0, right, 56};
            made.wave = {};
        } else if (scene_.left) {
            made.count = {18, 0, 40, 56};
            made.wave = {50, 0, right - 50, 56};
        }
        made.main = {right, 7, 42, 42};
        made.confirm = {right + 46, 7, ok, 42};
        made.expand = {right + 50 + ok, 11, 36, 34};
        hits.push_back({made.main, Part::main, act, 0});
        hits.push_back({made.confirm, reply ? Part::note : Part::confirm, reply || confirm, 0});
        hits.push_back({made.expand, Part::mini, true, 0});
        if (remark_ && !remark_->button.empty()) hits.push_back({{}, Part::guide, true, 0});
        layout_ = std::move(made);
        return;
    }
    made.width = std::max(380.f, std::min(static_cast<float>(std::clamp(look_.width, 380, 900)), room));
    // Estreita, a dica ganha uma linha própria. Saem do topo o tempo, a contagem, Desfazer e Refazer, que seguem no teclado.
    made.narrow = made.width <= 520;
    // Aí os botões também ficam mais juntos, para o estado e o aviso do limite caberem.
    const float pitch = made.narrow ? 34.f : 38.f, tools = made.narrow ? 210.f : 316.f;
    int slot = 0;
    // Os comandos de voz ficam ao lado da revisão.
    for (const int i : {0, 6, 1, 2, 3, 4, 5, mini_tool}) {
        if (made.narrow && (i == 1 || i == 2)) continue;
        made.tools[i] = {made.width - tools + slot++ * pitch, 9, pitch - 2, 34};
        if (i != mini_tool) hits.push_back({made.tools[i], Part::tool, scene_.tools[i], i});
        else hits.push_back({made.tools[i], Part::mini, true, i});
    }
    // Os rascunhos ficam por cima do texto. Fechada a lista, cada traço ainda leva ao dele.
    const bool list = listing(), still_open = scene_.mood != Mood::done && !scene_.fleeting;
    if (still_open && scene_.tools[5])
        for (std::size_t i = 0; i < scene_.drafts.size(); ++i) {
            const int index = static_cast<int>(i);
            if (list) {
                hits.push_back({{0, 62 + i * 56.f, 284, 54}, Part::open, true, index});
                hits.push_back({{284, 71 + i * 56.f, 36, 36}, Part::drop, !live() && !delivering, index});
            } else if (scene_.drafts.size() > 1) {
                hits.push_back({{0, 56 + i * 24.f, 40, 22}, Part::open, true, index});
            }
        }
    made.status = {side, 0, made.width - tools - side - 8, top};
    // Tudo menos o texto. O texto fica com o que sobra da tela, até o limite.
    float card_height = 0, card_width = made.width - 60, button = 0;
    if (card) {
        if (!card_->button.empty()) button = kit_.width(card_->button, strong_type) + 28;
        const float inner = card_width - 14 - 20 - 12 - 14 - (button ? button + 12 : 0);
        card_height = 24 + 22.5f + kit_.height(card_->body, detail_type, inner);
    }
    const bool counted = corrected(scene_.marks) > 0;
    made.rest = top + (counted ? 34 : 0) + (card ? card_height + 12 : 0) + wave_height + bottom_height;
    // Sem altura para mais uma linha, a dica sai. O botão já diz o que vai acontecer.
    const bool lined = made.narrow && made.rest + hint_height + 42 <= tall;
    const float line = lined ? hint_height : 0, bottom_space = bottom_height + line;
    made.rest += line;
    // Em tela pequena com escala alta, sobra ao menos uma linha de texto e os botões continuam à vista.
    const float cap = std::max(42.f, std::min(look_.height ? static_cast<float>(look_.height) : 250.f, tall - made.rest));
    // O controle desenha a linha 2 px abaixo do meio da entrelinha.
    RECT inner{std::lround(side * s), std::lround((top - 2) * s), std::lround((made.width - 50) * s), 0};
    inner.bottom = inner.top + std::lround(view_ * s);
    box_.area(inner);
    const float content = text ? box_.content_height() / s + 10 : 42;
    view_ = std::clamp(content, std::min(look_.height ? static_cast<float>(look_.height) : 72.f, cap), cap);
    // A lista aberta cabe inteira na janela.
    if (list) view_ = std::max(view_, 56 + 12 + scene_.drafts.size() * 56.f - 2 + 8 - made.rest);
    inner.bottom = inner.top + std::lround(view_ * s);
    box_.area(inner);
    float at = top;
    made.scroll = {side - 6, at, made.width - 50, view_};
    at += view_;
    if (counted) {
        const auto count = corrected(scene_.marks);
        made.corrections = {44, at, 40 + kit_.width(corrections(count), status_type), 34};
        hits.push_back({made.corrections, Part::next, !live() && !delivering && scene_.mood != Mood::done, 0});
        at += 34;
    }
    // Continua ao alcance do leitor de tela mesmo quando só restam trechos restaurados.
    if (scene_.consult && asked_) hits.push_back({{}, Part::restore, scene_.editable, 0});
    if (remark_ && !remark_->button.empty()) hits.push_back({{}, Part::guide, true, 0});
    if (card) {
        made.card = {40, at + 2, card_width, card_height};
        if (button) {
            made.card_button = {40 + card_width - 14 - button, made.card.y + (card_height - 38) / 2, button, 38};
            hits.push_back({made.card_button, Part::card, card_->command != Command::none, 0});
        }
        at += card_height + 12;
    }
    made.wave = {0, at, made.width, wave_height};
    at += wave_height;
    made.bottom = {0, at, made.width, bottom_space};
    // Até 600 de largura, os nomes das teclas saem para os botões caberem.
    const float main = 62 + kit_.width(action(scene_.mood), button_type), ok = (sends(scene_) ? 69 : 62) + kit_.width(consent(scene_), button_type);
    const float key4 = 10 + kit_.width(scene_.keys[0], keys_type), key5 = 10 + kit_.width(scene_.keys[1], keys_type);
    made.keys = made.width > 600;
    const float wide_ok = ok + (made.keys ? key5 : 0), wide_main = main + (made.keys ? key4 : 0);
    if (made.narrow) {
        // Os botões dividem o que sobra na mesma medida.
        const float all = made.width - 24 - 14 - 8;
        float spare = std::max(0.f, all - wide_main - wide_ok) / 2;
        // Inserir e enviar fica com uma vez e meia a largura do outro.
        if (sends(scene_)) spare = std::clamp(all / 2.5f - wide_main, 0.f, spare * 2);
        if (lined) made.hint = {24, at, made.width - 24 - 14, hint_height - 6};
        made.main = {24, at + line, wide_main + spare, 44};
        made.confirm = {made.main.x + made.main.w + 8, at + line, std::max(wide_ok, all - made.main.w), 44};
    } else {
        made.confirm = {made.width - 14 - wide_ok, at, wide_ok, 44};
        made.main = {made.confirm.x - 8 - wide_main, at, wide_main, 44};
        made.hint = {24, at + 4.2f, made.main.x - 8 - 24, 35.1f};
    }
    // No lugar do destino, que deixou de ser o campo em uso.
    if (scene_.movable && made.hint.w > 90) {
        const float wide = std::min(made.hint.w, kit_.width(move_text, strong_type) + 2);
        made.move = lined ? Box{made.hint.x + made.hint.w - wide, made.hint.y - 3, wide, 24} : Box{made.hint.x, made.hint.y + 15.55f, wide, 24};
        hits.push_back({made.move, Part::move, true, 0});
    } else if (made.hint.w > 90 && !scene_.aim.program.empty() && !place_name().empty()) {
        // O destino é também o botão que escolhe a ação. Espremido, o nome fica com reticências, e a dica cede o resto.
        const float whole = 12 + 19 + (made.width > 420 ? kit_.width(aim_text, hint_type) : 0) + kit_.width(place_name(), Type{Face::strong, 13}) + 1;
        const float said = kit_.width(scene_.hint, scene_.warning ? Type{Face::strong, 13} : hint_type) + 2;
        const float wide = lined ? std::min(whole, std::max(made.hint.w - said - 6, made.hint.w * .42f)) : std::min(whole, made.hint.w + 6);
        made.aim = lined ? Box{made.hint.x + made.hint.w - wide + 6, made.hint.y - 3, wide, 24} : Box{made.hint.x - 6, made.hint.y + 15.55f, wide, 24};
        hits.push_back({made.aim, Part::aim, selectable(), 0});
    }
    if (choosing()) for (int i = 0; i < (keyed() ? choice_count : choice_rows); ++i) hits.push_back({{}, Part::choice, offered(i), i});
    hits.push_back({made.main, Part::main, act, 0});
    hits.push_back({made.confirm, Part::confirm, confirm, 0});
    made.height = at + bottom_space;
    if (list) made.panel = {0, 56, 320, 12 + scene_.drafts.size() * 56.f - 2};
    layout_ = std::move(made);
}

RECT EditorWindow::destined() const {
    const auto area = work();
    const float s = unit();
    const LONG width = std::lround(layout_.width * s), height = std::lround(layout_.height * s);
    const auto& anchor = here_ ? here_ : look_.anchor;
    const LONG centre = berth_ ? berth_->x + width / 2 : anchor ? (*anchor)[0] : (area.left + area.right) / 2;
    const LONG high = berth_ ? (berth_->side == Berth::Side::above ? berth_->edge - height : berth_->edge) : anchor ? (*anchor)[1] : area.top + std::lround((area.bottom - area.top) * .09);
    // Sempre inteira na área de trabalho. A posição lembrada continua guardada, para quando o monitor voltar.
    const LONG x = std::max(area.left, std::min(centre - width / 2, area.right - width));
    const LONG y = std::max(area.top, std::min(high, area.bottom - height));
    return {x, y, x + width, y + height};
}
std::optional<Berth> find_berth(const RECT& work, const RECT& field, std::optional<POINT> pointer, SIZE wanted, LONG least, LONG gap) {
    // room é a parte da tela em que a janela pode crescer.
    const auto fits = [&](RECT around, LONG x, const RECT& room) -> std::optional<Berth> {
        if (!IntersectRect(&around, &around, &room)) return {};
        const LONG above = around.top - gap - room.top, below = room.bottom - around.bottom - gap;
        x = std::max(room.left, std::min(x, room.right - wanted.cx));
        const bool up = above >= wanted.cy || (below < wanted.cy && above >= below);
        if (std::max(above, below) >= std::min(least, wanted.cy))
            return up ? Berth{Berth::Side::above, x, around.top - gap, above, work} : Berth{Berth::Side::below, x, around.bottom + gap, below, work};
        const bool right = room.right - around.right - gap >= wanted.cx;
        if (room.bottom - room.top < std::min(least, wanted.cy)) return {};
        if (!right && around.left - gap - room.left < wanted.cx) return {};
        const LONG high = std::max(room.top, std::min(around.top, room.bottom - wanted.cy));
        return Berth{Berth::Side::beside, right ? around.right + gap : around.left - gap - wanted.cx, high, room.bottom - high, work};
    };
    if (!pointer) return fits(field, field.left, work);
    // O ponteiro pode estar na barra de tarefas. O desenho dele vai para baixo e para a direita.
    const LONG x = std::clamp(pointer->x, work.left, work.right - 1), y = std::clamp(pointer->y, work.top, work.bottom - 1);
    const RECT arrow{x, y, x + 2 * gap, y + 2 * gap};
    // Com o campo acima ou abaixo do ponteiro, a janela cresce só até ele. Assim ela não precisa ir para longe.
    RECT room = work, shown{};
    if (IntersectRect(&shown, &field, &work)) {
        if (shown.bottom <= arrow.top) room.top = shown.bottom + gap;
        else if (shown.top >= arrow.bottom) room.bottom = shown.top - gap;
        // O ponteiro está na altura do campo.
        else if (const auto beside = fits(field, x, work)) return beside;
    }
    if (room.bottom > room.top) if (const auto found = fits(arrow, x, room)) return found;
    // Sem espaço entre os dois, ela abre do outro lado do campo. Se nem ali couber, fica junto do ponteiro.
    if (const auto beside = fits(field, x, work)) return beside;
    return fits(arrow, x, work);
}
std::array<int, 2> transposed(const std::array<int, 2>& at, const RECT& from, const RECT& to) {
    return {static_cast<int>(to.left + MulDiv(at[0] - from.left, to.right - to.left, from.right - from.left)),
        static_cast<int>(to.top + MulDiv(at[1] - from.top, to.bottom - to.top, from.bottom - from.top))};
}
std::optional<Berth> EditorWindow::moor() {
    if (look_.placing == Placing::fixed) return {};
    std::optional<POINT> pointer;
    if (POINT at{}; look_.placing == Placing::pointer && options_.pointer(&at)) pointer = at;
    const auto field = locate ? locate().value_or(RECT{}) : RECT{};
    if (!pointer && IsRectEmpty(&field)) return {};
    MONITORINFO info{sizeof(info), {}, {}, 0};
    const auto monitor = pointer ? MonitorFromPoint(*pointer, MONITOR_DEFAULTTONEAREST) : MonitorFromRect(&field, MONITOR_DEFAULTTONULL);
    if (!monitor || !GetMonitorInfoW(monitor, &info)) return {};
    UINT x = 96, y = 96;
    if (options_.dpi) x = options_.dpi;
    else GetDpiForMonitor(monitor, MDT_EFFECTIVE_DPI, &x, &y);
    const float s = x / 96.f, width = std::min(static_cast<float>(look_.width), (info.rcWork.right - info.rcWork.left) / s - 24);
    // Tudo o que pode aparecer em volta do texto: o aviso, a contagem e a dica em linha própria.
    const float around = top + wave_height + bottom_height + hint_height + 34 + 100;
    const float text = look_.height ? static_cast<float>(look_.height) : 250.f;
    return find_berth(info.rcWork, field, pointer, {std::lround(std::max(380.f, width) * s), std::lround((around + text) * s)}, std::lround((around + 42) * s), std::lround(12 * s));
}
// A posição guardada, no monitor do programa em uso. Vazio se ela já está nele.
std::optional<std::array<int, 2>> EditorWindow::nearby() const {
    const auto front = options_.front();
    if (!front || !look_.anchor) return {};
    const auto there = MonitorFromWindow(front, MONITOR_DEFAULTTONULL), usual = MonitorFromPoint({(*look_.anchor)[0], (*look_.anchor)[1]}, MONITOR_DEFAULTTONEAREST);
    MONITORINFO from{sizeof(from), {}, {}, 0}, to{sizeof(to), {}, {}, 0};
    if (!there || there == usual || !GetMonitorInfoW(usual, &from) || !GetMonitorInfoW(there, &to)) return {};
    return transposed(*look_.anchor, from.rcWork, to.rcWork);
}
void EditorWindow::place(const RECT& r) {
    // O conteúdo fica parado enquanto a borda de cima se move.
    shift_ = to_.top - r.top;
    if (holding_) { bound_ = r; return; }
    RECT now{};
    GetWindowRect(window_, &now);
    if (!EqualRect(&now, &r)) SetWindowPos(window_, nullptr, r.left, r.top, r.right - r.left, r.bottom - r.top, SWP_NOZORDER | SWP_NOACTIVATE);
    trail();
}
// O Windows aplica a moldura e o desenho cada um no seu quadro. Pedidos juntos, logo depois de um quadro sair, os dois quase sempre entram no seguinte.
// Se não entrarem, sobra fundo embaixo dos botões, e nenhum fica cortado: ao crescer, a moldura vai na frente, e ao encolher, o desenho.
void EditorWindow::beat() {
    if (!bound_) return;
    await_frame();
    RECT now{};
    GetWindowRect(window_, &now);
    if (bound_->bottom - bound_->top > now.bottom - now.top) frame_in();
}
void EditorWindow::await_frame() {
    if (hurried_) return;
    const auto asked = Clock::now();
    // Uma tela parada não pode segurar a janela.
    hurried_ = FAILED(DwmFlush()) || Clock::now() - asked > std::chrono::milliseconds(40);
}
void EditorWindow::frame_in() {
    if (!bound_) return;
    holding_ = false;
    place(*std::exchange(bound_, std::nullopt));
}
Pose EditorWindow::drawn(const Layout& layout) const {
    return {layout.width, layout.height, layout.wave, layout.main, layout.confirm, small_ ? layout.expand : layout.tools[mini_tool], small_ ? 0.f : 1.f};
}
Box EditorWindow::now_at(const Hit& hit) const {
    if (hit.part == Part::main) return pose_.main;
    if (hit.part == Part::confirm || hit.part == Part::note) return pose_.confirm;
    if (hit.part == Part::mini) return pose_.expand;
    auto box = hit.box;
    box.y += shift_ / unit();
    return box;
}
void EditorWindow::arrange(bool moving) {
    measure();
    const auto next = destined();
    const auto goal = drawn(layout_);
    const bool visible = IsWindowVisible(window_) != FALSE;
    if (moving && motion_ && !frozen_) {
        const auto time = now();
        const bool still_there = EqualRect(&next, &to_) && goal == goal_;
        if (still_there && (visible || sliding_)) return;
        double lasts = birth_time;
        if (visible) {
            GetWindowRect(window_, &from_);
            pose_from_ = pose_;
            // Mudar de tamanho leva 0,5 s, acompanhar o texto 0,38 s, e só um botão que muda de largura, 0,3 s.
            lasts = goal.size != pose_.size || next.right - next.left != from_.right - from_.left ? size_time : next.bottom - next.top != from_.bottom - from_.top ? height_time : button_time;
        } else {
            const LONG middle = (next.top + next.bottom) / 2;
            from_ = {next.left, middle - 4, next.right, middle + 4};
            // As peças ficam paradas na tela, e a borda as revela.
            pose_from_ = lowered(goal, (next.top - from_.top) / unit());
            pose_from_.height = 8 / unit();
        }
        pace_ = lasts;
        to_ = next;
        goal_ = goal;
        sliding_ = time;
        hurried_ = false;
        pose_ = pose_from_;
        place(from_);
        return;
    }
    sliding_.reset();
    to_ = next;
    pose_ = goal_ = goal;
    place(to_);
}
void EditorWindow::slide(double time) {
    if (time > 1e17) {
        coming_.set(1);
        going_.set(0);
    }
    if (!sliding_) return;
    const double part = (time - *sliding_) / pace_;
    if (part >= 1) {
        sliding_.reset();
        pose_ = goal_;
        place(to_);
        return;
    }
    const double k = spring(part);
    const auto mix = [&](LONG a, LONG b) { return std::lround(a + (b - a) * k); };
    pose_ = between(pose_from_, goal_, static_cast<float>(k));
    place({mix(from_.left, to_.left), mix(from_.top, to_.top), mix(from_.right, to_.right), mix(from_.bottom, to_.bottom)});
}
std::optional<Pose> EditorWindow::posed(double seconds) const {
    if (!sliding_) return {};
    return between(pose_from_, goal_, static_cast<float>(spring(seconds / pace_)));
}
std::optional<EditorWindow::Shot> EditorWindow::passing(double seconds) {
    const auto pose = posed(seconds);
    if (!pose) return {};
    const double k = spring(seconds / pace_);
    const auto mix = [&](LONG a, LONG b) { return std::lround(a + (b - a) * k); };
    const RECT r{mix(from_.left, to_.left), mix(from_.top, to_.top), mix(from_.right, to_.right), mix(from_.bottom, to_.bottom)};
    const auto kept = std::exchange(pose_, *pose);
    const auto shift = std::exchange(shift_, to_.top - r.top);
    Shot shot{{}, {r.left, r.top}};
    const bool made = surface_.picture(r.right - r.left, r.bottom - r.top, shot.image, [&](ID2D1DeviceContext* target) { paint(target, *sliding_ + seconds); });
    pose_ = kept;
    shift_ = shift;
    layer_.Reset();
    owner_ = nullptr;
    return made ? std::optional(std::move(shot)) : std::nullopt;
}

void EditorWindow::resize(bool little) {
    if (small_ == little) return;
    const auto time = now();
    past_ = layout_;
    past_top_ = to_.top;
    small_ = little;
    // O que chegava passa a sair de onde está, e o contrário também.
    const float in = going_.at(time), out = coming_.at(time);
    if (IsWindowVisible(window_) && motion_ && !frozen_) {
        coming_.set(in);
        going_.set(out);
        // O que é novo só entra quando já há lugar. O que sai vai primeiro.
        coming_.go(1, time, .4, Ease::smooth, .1);
        going_.go(0, time, .13, Ease::straight);
    } else {
        coming_.set(1);
        going_.set(0);
    }
    panel_ = false;
    over_.reset();
    spot_.reset();
    stale_ = true;
}
// Todo ditado começa pequeno e se abre ao pausar. Quem insere direto nunca vê a grande.
void EditorWindow::suit(const Scene& scene, bool visible) {
    const auto mood = scene.mood;
    if (scene.rest || mood == Mood::done) return;
    const bool leaving = scene.leaving || mood == Mood::delivering, reached = scene.limited && !limited_ && !leaving;
    limited_ = scene.limited;
    const auto alone = [&](bool little) {
        if (small_ == little) return;
        ++alone_;
        resize(little);
    };
    // A janela ainda conta como terminou o ditado anterior, e outro já começou.
    const bool over = scene.dictation != scene_.dictation && (scene_.mood == Mood::delivering || scene_.mood == Mood::done);
    if (!visible || over) {
        shrunk_.reset();
        // Um erro sem texto nem ditado aberto só existe para ser lido, e o de um motor que não serve também.
        const bool speaking = mood == Mood::opening || mood == Mood::recording || leaving || (mood == Mood::error && !scene.fleeting && !scene.barred && scene.text.empty());
        return alone(look_.as_left ? look_.compact : speaking);
    }
    if (reached) {
        // O limite abre mesmo para quem encolheu, porque o microfone fechou sem ninguém pedir.
        shrunk_.reset();
        return alone(false);
    }
    // A janela às vezes aparece antes de se saber que o motor não serve.
    if (scene.barred && !scene_.barred && !look_.as_left) return alone(false);
    const bool closed = mood == Mood::transcribing || mood == Mood::reviewing || mood == Mood::paused || (mood == Mood::idle && scene.editable);
    if (closed && !leaving && !look_.as_left && shrunk_ != scene.dictation) alone(false);
}

void EditorWindow::adopt(const Scene& scene, bool moving) {
    const bool visible = IsWindowVisible(window_) != FALSE;
    const auto time = now();
    if (scene.dictation && scene.dictation != timeline_ && !frozen_) {
        if (timeline_ && !history_.empty()) histories_[timeline_] = std::move(history_);
        history_.clear();
        if (const auto kept = histories_.extract(scene.dictation)) history_ = std::move(kept.mapped());
        // Trocar de rascunho com a janela aberta desliza o texto. Um ditado novo começa parado.
        const auto place_of = [](const Scene& s, Id id) {
            return std::find_if(s.drafts.begin(), s.drafts.end(), [&](const DraftEntry& d) { return d.id == id; }) - s.drafts.begin();
        };
        if (visible && motion_ && timeline_ && scene.draft < scene.drafts.size() && scene_.draft < scene_.drafts.size()) {
            const auto before = place_of(scene, scene_.drafts[scene_.draft].id);
            turn_ = Turn{time, static_cast<std::ptrdiff_t>(scene.draft) >= before ? 36.f : -36.f};
        }
        timeline_ = scene.dictation;
        settle_ = history_.size() > 4 ? 1.f : 0.f;
        arrivals_.clear();
        box_.scroll(0);
        stale_ = true;
    }
    if (const std::wstring said = label(scene); !parked_ && (said != label(scene_) || !visible)) root_->name(said.c_str());
    if (scene.mood == Mood::delivering && scene_.mood != Mood::delivering) {
        put_ = time;
        away_.reset();
    }
    // Uma edição feita aqui já está no controle, e só o rascunho mudou.
    const bool written = box_.text() != scene.text, changed = written || scene.text != scene_.text;
    std::vector<CHARRANGE> dim;
    if (scene.mood == Mood::delivering) dim.push_back({0, static_cast<LONG>(scene.text.size())});
    if (scene.mood == Mood::transcribing)
        for (const auto& part : scene.provisional) dim.push_back({static_cast<LONG>(part.begin), static_cast<LONG>(part.end)});
    const auto equal = [](const CHARRANGE& a, const CHARRANGE& b) { return a.cpMin == b.cpMin && a.cpMax == b.cpMax; };
    // O que entra encostado em um trecho secundário herda a cor dele.
    const bool toned = written || (changed && !dim.empty()) || !std::equal(dim.begin(), dim.end(), dimmed_.begin(), dimmed_.end(), equal);
    // Destaque e consulta ficam na mesma camada do texto, que só é refeita quando algo muda.
    if (!asked_) linger(false);
    if (scene.marks != scene_.marks || scene.consult != scene_.consult) stale_ = true;
    const bool moved = scene.aim.program != scene_.aim.program || scene.aim.site != scene_.aim.site || scene.dictation != scene_.dictation;
    if (compact() && answers(scene) && !answers(scene_)) answered_ = time;
    scene_ = scene;
    const bool lively = visible && motion_ && !frozen_;
    // O estado do microfone nunca chega atrasado.
    state_.say(label(scene), false, time, .24, lively && scene.mood != Mood::recording);
    action_.say(action(scene.mood), false, time, .24, lively);
    consent_.say(consent(scene), false, time, .24, lively);
    hint_.say(scene.hint, scene.warning, time, .26, lively);
    const auto turn = [&](Glyph& glyph, Glyph& past, Glide& at, Glyph next) {
        if (lively && glyph == next) return;
        past = std::exchange(glyph, next);
        at.set(lively ? 0.f : 1.f);
        if (lively) at.go(1, time, .2);
    };
    turn(action_glyph_, action_past_, action_turn_, action_glyph(scene.mood));
    turn(consent_glyph_, consent_past_, consent_turn_, consent_glyph(scene, compact()));
    const auto strike = [&](Glide& line, bool struck) {
        if (!lively) line.set(struck);
        else if (line.goal() != static_cast<float>(struck)) line.go(struck, time, .3);
    };
    strike(star_, !scene.review);
    strike(mute_, !scene.voice);
    auto card = scene.card;
    if (!card && scene.soon) card = Card{soon_title, soon_body, L"", Command::none};
    if (!lively) {
        card_past_.reset();
        card_in_.set(1);
    } else if (card != card_) {
        // Um cartão só troca de texto no lugar.
        if (card && !card_) {
            card_in_.set(0);
            card_in_.go(1, time, .35);
        }
        if (!card && !small_ && layout_.card) {
            card_past_ = card_;
            card_box_ = layout_.card;
            card_press_ = layout_.card_button;
            card_out_.set(1);
            card_out_.go(0, time, .3);
        } else card_past_.reset();
    }
    card_ = std::move(card);
    std::erase_if(rows_seen_, [&](const auto& row) { return std::ranges::none_of(scene.drafts, [&](const DraftEntry& d) { return d.id == row.first; }); });
    for (std::size_t i = 0; i < scene.drafts.size(); ++i) {
        const auto place_at = static_cast<float>(i);
        const auto [row, fresh] = rows_seen_.try_emplace(scene.drafts[i].id, place_at);
        if (!lively) row->second.set(place_at);
        else if (!fresh && row->second.goal() != place_at) row->second.go(place_at, time, .32);
    }
    // A escolha é do programa que estava à vista. Com outro no lugar, ela não pode continuar aberta.
    if (menu_open_ && (moved || !selectable())) menu_open_ = false;
    if (changed) spot_.reset();
    if (written) {
        const auto fresh = box_.text(scene.text);
        std::erase_if(arrivals_, [&](const Arrival& a) { return a.end > fresh.cpMin; });
        // Só a prévia chega animada. O texto final toma o lugar dela sem chamar atenção.
        if (scene.mood == Mood::recording && motion_ && visible && !frozen_) {
            double start = time;
            for (const auto& part : scene.provisional) {
                auto i = std::max<std::size_t>(part.begin, fresh.cpMin);
                const auto end = std::min<std::size_t>(part.end, fresh.cpMax);
                while (i < end) {
                    if (blank(scene.text[i])) { ++i; continue; }
                    auto stop = i;
                    while (stop < end && !blank(scene.text[stop])) ++stop;
                    arrivals_.push_back({static_cast<LONG>(i), static_cast<LONG>(stop), start});
                    start = std::min(start + .045, time + .6);
                    i = stop;
                }
            }
        }
        stale_ = true;
    }
    if (toned) {
        box_.dim(dim);
        dimmed_ = std::move(dim);
        stale_ = true;
    }
    if (changed || words_.empty()) {
        const auto count = count_words(scene.text);
        words_ = count == 1 ? L"1 palavra" : std::to_wstring(count) + L" palavras";
        stale_ = true;
    }
    arrange(moving);
    // O aviso, a contagem ou o resultado que entrou na pequena.
    if (const int kind = !small_ ? 0 : layout_.alert ? 1 : layout_.note ? 2 : layout_.count ? 3 : 0; kind != extra_kind_) {
        extra_kind_ = kind;
        extra_.set(1);
        if (lively && coming_.resting(time)) {
            extra_.set(0);
            extra_.go(1, time, .32, Ease::smooth);
        }
    }
    // Durante a seleção com o mouse, o controle manda.
    if (!selecting_) box_.select(static_cast<LONG>(scene.selection.begin), static_cast<LONG>(scene.selection.end), changed && (!live() || !written) && GetFocus() == window_);
    if (at_ && !chosen()) focus(std::exchange(back_, {}));
    if (at_ && !chosen()) focus({});
    announce();
    if (written) {
        // O fim da prévia fica à vista enquanto a pessoa fala.
        if (live() && !scene.provisional.empty() && !compact()) {
            const auto edge_at = static_cast<WPARAM>(scene.provisional.back().end);
            POINTL point{};
            box_.send(EM_POSFROMCHAR, reinterpret_cast<WPARAM>(&point), static_cast<LPARAM>(edge_at));
            const auto& area = box_.area();
            const auto line = std::lround(42 * unit());
            if (point.y + line > area.bottom) box_.scroll(box_.scroll() + point.y + line - area.bottom);
            else if (point.y < area.top) box_.scroll(box_.scroll() + point.y - area.top);
        }
    }
    stale_ = stale_ || box_.dirty;
}

bool EditorWindow::show(const Scene& given) {
    if (!window_) return false;
    auto scene = given;
    listening_ = !given.rest && (given.mood == Mood::recording || given.mood == Mood::opening);
    // As linhas do tempo de ditados que saíram da memória saem também.
    std::erase_if(histories_, [&](const auto& h) { return std::find(scene.alive.begin(), scene.alive.end(), h.first) == scene.alive.end(); });
    if (scene.rest && scene.note && motion_ && IsWindowVisible(window_) && scene.closed != offered_ && scene.closed != parked_ &&
        scene_.mood != Mood::delivering && scene_.mood != Mood::done) {
        // Copiar termina na mesma hora. A animação ainda conta o que aconteceu.
        auto parting_scene = scene_;
        parting_scene.mood = Mood::delivering;
        parting_scene.act = scene.note->glyph == Glyph::copy ? Act::copy : scene.note->glyph == Glyph::plane ? Act::send : Act::insert;
        parting_scene.hint = parting_scene.act == Act::copy ? L"O texto já foi copiado" : L"";
        parting_scene.warning = parting_scene.refused = parting_scene.editable = parting_scene.panel = false;
        parting_scene.tools = {};
        parting_scene.card.reset();
        parting_scene.consult.reset();
        adopt(parting_scene, true);
        bubbles(true);
        InvalidateRect(window_, nullptr, FALSE);
    }
    if (scene.rest && scene_.mood == Mood::delivering && motion_ && scene.note && scene.note->glyph == Glyph::plane && !away_)
        away_ = std::max(now(), put_ + eating());
    if (scene.rest && scene_.mood == Mood::delivering && motion_ && IsWindowVisible(window_) && now() < put_ + parting()) {
        // A entrega já terminou. O aviso dela só chega depois da animação.
        leave();
        later_ = given;
        animate();
        return true;
    }
    later_.reset();
    const bool unwanted = scene.note && scene.note->fine && !look_.notes;
    if (scene.rest && scene.note && compact() && !unwanted) {
        if (parked_ == scene.closed) return true;
        // Sem espaço para o balão, o resultado toma o lugar do fio.
        parked_ = scene.closed;
        scene.rest = false;
        scene.mood = Mood::done;
        // O botão não encolhe só para mostrar o resultado.
        if (sends(scene_)) scene.act = Act::send;
        if (!scene.note->brief.empty()) scene.note->title = scene.note->brief;
        // O que pede para olhar o destino fica um pouco mais. O texto continua guardado e reabre pela bandeja.
        scene.fleeting = static_cast<unsigned>((scene.note->attention ? alert_stay : note_stay) * 1000);
        leave();
        said_ = scene.note->title;
        // Vale como estado da janela. Um "Confirmado" logo depois calaria o resultado, até o que não foi conferido.
        root_->rename(said_.c_str());
        report(said_);
    } else {
        if (!scene.rest) parked_ = 0;
        offer(scene);
    }
    if (!scene.consult || scene.consult != closed_) closed_.reset();
    else scene.consult.reset();
    answer(scene);
    const bool visible = IsWindowVisible(window_) != FALSE;
    // O ditado acabou. As teclas voltam ao programa de antes, mesmo com a despedida na tela.
    if (scene.rest || scene.fleeting) leave();
    if (visible) yard_ = work();
    if (scene.rest) {
        // A despedida termina sozinha.
        if (visible && !leave_) {
            depart();
            hide();
        }
        dismissed_.reset();
        blocked_.reset();
        return true;
    }
    if (dismissed_ && *dismissed_ == scene) return true;
    dismissed_.reset();
    auto calm = scene;
    calm.level = scene_.level;
    const bool same = visible && calm == scene_;
    scene_.level = scene.level;
    if (!visible) {
        if (broken_ || options_.screen) {
            // A placa de vídeo pode ter sido trocada ou reiniciada em repouso.
            if (broken_ && !surface_.create(window_)) return false;
            broken_ = false;
        }
        history_.clear();
        timeline_ = 0;
        settle_ = swing_ = level_ = warm_ = stroke_ = lift_ = 0;
        ticked_ = sampled_ = now();
    }
    if (!same) suit(scene, visible);
    // Quem usa leitor de tela sabe do limite sem procurar o cartão.
    const bool soon = scene.soon && !(visible && scene_.soon);
    if (!visible) {
        here_.reset();
        berth_ = moor();
        if (!berth_ && look_.placing != Placing::fixed) here_ = nearby();
        raised_ = berth_ && berth_->side == Berth::Side::above;
    }
    if (!same) {
        if (!scene.fleeting) leave_.reset();
        else if (!visible || scene.fleeting != scene_.fleeting) leave_ = now() + scene.fleeting / 1000.;
        adopt(scene, true);
        if (!visible) {
            tick_ghost(true);
            ShowWindow(window_, SW_SHOWNOACTIVATE);
            // Quem nunca foi ativada é inativa para o Windows, que pinta cor sólida no lugar do fundo translúcido.
            SendMessageW(window_, WM_NCACTIVATE, TRUE, 0);
            SetWindowPos(window_, HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
        }
        bubbles(true);
        InvalidateRect(window_, nullptr, FALSE);
    }
    // Na frente, o cartão está ao alcance do Tab. Atrás, ouvir é o único jeito de saber o que impede ditar ou inserir.
    if (const auto before = std::exchange(blocked_, scene.card); scene.card && before != scene.card && !ahead()) report(scene.card->title + L". " + scene.card->body);
    if (soon) root_->tell((std::wstring(soon_title) + L". " + soon_body).c_str());
    // Cada fala é avisada uma vez, mesmo que a pessoa volte ao rascunho dela.
    if (scene.heard && scene.echo > echo_) {
        echo_ = scene.echo;
        notice(*scene.heard);
    }
    animate();
    return IsWindowVisible(window_) && !broken_;
}

void EditorWindow::hide() {
    if (!window_) return;
    leave_.reset();
    later_.reset();
    berth_.reset();
    here_.reset();
    sliding_.reset();
    arrivals_.clear();
    over_.reset();
    down_.reset();
    spot_.reset();
    inside_ = tip_ = false;
    selecting_ = panel_ = menu_open_ = false;
    back_.reset();
    folded_ = -1e9;
    turn_.reset();
    copied_.reset();
    said_.clear();
    remark_.reset();
    closed_.reset();
    asked_.reset();
    returning_.reset();
    hovered_.reset();
    linger(false);
    if (grip_) { grip_ = 0; ReleaseCapture(); }
    leave();
    at_.reset();
    ShowWindow(window_, SW_HIDE);
    bubbles(false);
    if (timer_) KillTimer(window_, frame_timer);
    timer_ = false;
    scene_ = {};
    // Só o volume da fala, sem texto. Volta com o rascunho e sai quando ele for apagado.
    if (timeline_ && !history_.empty()) histories_[timeline_] = std::move(history_);
    timeline_ = 0;
    history_.clear();
    words_.clear();
    dimmed_.clear();
    told_.clear();
    shrunk_.reset();
    limited_ = false;
    card_.reset();
    card_past_.reset();
    rows_seen_.clear();
    glow_ = {};
    coming_.set(1);
    going_.set(0);
    pose_ = goal_;
    for (auto* phrase : {&state_, &action_, &consent_, &hint_}) *phrase = {};
    box_.text(L"");
    layer_.Reset();
    // Na próxima abertura, o quadro antigo não pode aparecer por um instante.
    if (options_.screen && !broken_)
        for (int i = 0; i < 3; ++i) surface_.present(1, 1, [](ID2D1DeviceContext* target) { target->Clear(D2D1_COLOR_F{}); });
}

bool EditorWindow::restless() const {
    if (leave_ || copied_ || remark_ || turn_ || later_ || scene_.mood == Mood::delivering || now() - folded_ < fold_time || sliding_ || moving(now()) || !arrivals_.empty() || live() || scene_.mood == Mood::transcribing || scene_.mood == Mood::reviewing) return true;
    const auto close_to = [](float a, float b) { return std::abs(a - b) < .004f; };
    const bool main = over_ && over_->part == Part::main && over_->enabled, ok = over_ && (over_->part == Part::confirm || over_->part == Part::note) && over_->enabled;
    return !close_to(settle_, history_.size() > 4 ? 1.f : 0.f) || !close_to(swing_, 0) || !close_to(warm_, awake() ? 1.f : 0.f) ||
        !close_to(stroke_, main ? 1.f : 0.f) || !close_to(lift_, ok ? 1.f : 0.f);
}
bool EditorWindow::lit_tool(int index) const {
    return over_ && over_->enabled && (over_->part == Part::tool || over_->part == Part::mini) && (over_->part == Part::mini ? mini_tool : over_->index) == index;
}
bool EditorWindow::moving(double time) const {
    for (const auto* one : {&coming_, &going_, &star_, &mute_, &extra_, &card_in_, &action_turn_, &consent_turn_, &warning_}) if (!one->resting(time)) return true;
    for (const auto* phrase : {&state_, &action_, &consent_, &hint_}) if (!phrase->resting(time)) return true;
    for (const auto& row : rows_seen_) if (!row.second.resting(time)) return true;
    for (int i = 0; i < 8; ++i) if (std::abs(glow_[i] - (lit_tool(i) ? 1.f : 0.f)) >= .004f) return true;
    for (const auto* bubble : {consult_.get(), menu_.get()}) if (bubble && IsWindowVisible(bubble->window) && (!bubble->seen.resting(time) || bubble->seen.goal() < .5f)) return true;
    // O fio da nota ainda está sendo traçado.
    return sliding_ || card_past_ || (warning_.goal() > .5f && time - warned_ < 1.35);
}
void EditorWindow::animate() {
    if (timer_ || !IsWindowVisible(window_) || !restless()) return;
    ticked_ = now();
    timer_ = SetTimer(window_, frame_timer, 15, nullptr) != 0;
}
void EditorWindow::tick() {
    const double time = now(), passed = std::clamp(time - ticked_, 0., .25);
    ticked_ = time;
    if (later_ && time >= put_ + parting()) {
        const auto next = *std::exchange(later_, std::nullopt);
        show(next);
        if (!IsWindowVisible(window_)) return;
    }
    if (away_ && time >= *away_ && scene_.mood == Mood::delivering && !scene_.sent) {
        auto gone = scene_;
        gone.sent = true;
        gone.hint = L"O texto já entrou";
        adopt(gone, true);
    }
    if (leave_ && time >= *leave_ && !inside_) {
        const auto gone = scene_;
        depart();
        hide();
        dismissed_ = gone;
        return;
    }
    const bool recording = scene_.mood == Mood::recording;
    const float voice = recording ? scene_.level : 0;
    level_ = toward(level_, voice, voice > level_ ? .45f : .16f, passed);
    if (recording) {
        // O fio usa o relógio e não o número de quadros, para a linha do tempo não encurtar se a tela atrasar.
        for (int most = 40; time - sampled_ >= .05 && most; --most) {
            history_.push_back(level_);
            sampled_ += .05;
        }
        if (time - sampled_ >= .05) sampled_ = time;
    } else {
        sampled_ = time;
    }
    const bool main = recording || (over_ && over_->part == Part::main && over_->enabled);
    const bool ok = over_ && (over_->part == Part::confirm || over_->part == Part::note) && over_->enabled;
    if (motion_) {
        settle_ = toward(settle_, live() || history_.size() <= 4 ? 0.f : 1.f, .09f, passed);
        swing_ = toward(swing_, recording ? .05f + level_ : scene_.mood == Mood::opening ? .05f : 0.f, .25f, passed);
        warm_ = toward(warm_, awake() ? 1.f : 0.f, .15f, passed);
        stroke_ = toward(stroke_, main ? 1.f : 0.f, .18f, passed);
        lift_ = toward(lift_, ok ? 1.f : 0.f, .25f, passed);
        for (int i = 0; i < 8; ++i) glow_[i] = toward(glow_[i], lit_tool(i) ? 1.f : 0.f, .25f, passed);
    } else {
        settle_ = live() || history_.size() <= 4 ? 0.f : 1.f;
        swing_ = recording ? .05f + level_ : scene_.mood == Mood::opening ? .05f : 0.f;
        warm_ = awake() ? 1.f : 0.f;
        stroke_ = main ? 1.f : 0.f;
        lift_ = ok ? 1.f : 0.f;
        for (int i = 0; i < 8; ++i) glow_[i] = lit_tool(i) ? 1.f : 0.f;
    }
    holding_ = sliding_ && options_.screen && !frozen_;
    slide(time);
    if (turn_ && time - turn_->start >= turn_time) turn_.reset();
    const auto before = arrivals_.size();
    std::erase_if(arrivals_, [&](const Arrival& a) { return time - a.start > 1.1; });
    if (before) stale_ = true;
    if (copied_) {
        const double age = time - *copied_;
        if (age > toast_stay + toast_move) copied_.reset();
        if (!copied_) said_.clear();
        if (!copied_ || age < toast_move + .05 || age > toast_stay) bubbles(true);
    }
    if (remark_) {
        const double age = time - noted_;
        // Com o teclado no botão, a nota espera.
        if (at_ && chosen() && chosen()->part == Part::guide) noted_ = std::max(noted_, time - remark_stay);
        if (age > remark_stay + toast_move && time - noted_ > remark_stay + toast_move) unremark();
        if (!remark_ || age < toast_move + .05 || age > remark_stay) bubbles(true);
    }
    if (card_past_ && card_out_.resting(time)) card_past_.reset();
    // O que acompanha a moldura só anda depois dela.
    const bool held = bound_.has_value();
    if (!held) warn(time);
    fade_bubbles(time);
    // Conferido antes de desenhar, para o último quadro ser o do lugar final.
    bool more = restless();
    present();
    // Encolhendo, a moldura espera o desenho chegar.
    if (bound_) await_frame();
    frame_in();
    holding_ = false;
    if (held) warn(time), more = more || restless();
    if (!more) {
        KillTimer(window_, frame_timer);
        timer_ = false;
    }
}

bool EditorWindow::present() {
    if (!options_.screen || !IsWindowVisible(window_)) return true;
    RECT client{};
    GetClientRect(window_, &client);
    if (bound_) client = {0, 0, bound_->right - bound_->left, bound_->bottom - bound_->top};
    const auto width = static_cast<UINT>(std::max(1L, client.right)), height = static_cast<UINT>(std::max(1L, client.bottom));
    const int edits = box_.changes;
    const auto draw = [&] { return surface_.present(width, height, [&](ID2D1DeviceContext* target) { paint(target, now()); }, [this] { beat(); }); };
    if (!draw()) {
        layer_.Reset();
        owner_ = nullptr;
        // A placa de vídeo pode ter reiniciado. Sem quadro novo, a pessoa não vê o estado do microfone.
        broken_ = !surface_.create(window_) || !draw();
    }
    ++frames;
    painted = edits;
    shown = Clock::now();
    return !broken_;
}

template<class Paint> void EditorWindow::sized(bool little, Paint paint) {
    if (little == small_) return paint();
    // O que sai continua onde estava na tela.
    const auto shift = shift_;
    std::swap(layout_, past_);
    shift_ += past_top_ - to_.top;
    paint();
    shift_ = shift;
    std::swap(layout_, past_);
}
void EditorWindow::paint(ID2D1DeviceContext* target, double time) {
    target->SetAntialiasMode(D2D1_ANTIALIAS_MODE_PER_PRIMITIVE);
    // Fundo translúcido não aceita suavização colorida das letras.
    target->SetTextAntialiasMode(D2D1_TEXT_ANTIALIAS_MODE_GRAYSCALE);
    target->SetTransform(D2D1::Matrix3x2F::Identity());
    target->Clear(tint(palette_.back, translucent_ || frozen_ ? palette_.opacity : 1));
    Pen pen(kit_, target);
    const float s = unit(), large = seen_large(time), little = seen_small(time);
    const auto base = [&] { return scaled(s, static_cast<float>(shift_)); };
    // Só com texto na tela, o que fica embaixo dele acompanha a borda.
    const auto lower = [&] { return pose_.size < 1 || compact() ? base() : scaled(s, (pose_.wave.y - layout_.wave.y) * s); };
    const auto arriving = [&](float seen, float blur, float rise, auto part) { veiled(target, seen, (1 - seen) * blur * s, (1 - seen) * rise * s, part); };
    if (large > 0) sized(false, [&] {
        if (!layout_.scroll) return;
        paint_text(target, time, large);
        target->SetTransform(base());
        arriving(large, 6, -6, [&] { paint_top(pen, time); });
        target->SetTransform(lower());
        if (layout_.corrections) arriving(large, 6, 6, [&] {
            const auto& box = layout_.corrections;
            if (over_ && over_->part == Part::next) pen.fill(box, tint(palette_.button), 8);
            pen.icon(Glyph::spark, box.x + 8, box.y + 9, 16, tint(palette_.blue));
            const auto count = corrected(scene_.marks);
            pen.text(corrections(count), {box.x + 32, box.y, 200, box.h}, status_type, tint(palette_.ink));
        });
        if (card_past_) {
            target->SetTransform(base());
            arriving(card_out_.at(time) * large, 5, -6, [&] { paint_card(pen, *card_past_, card_box_, card_press_); });
            target->SetTransform(lower());
        }
        if (layout_.card && card_) arriving(card_in_.at(time) * large, 5, -6, [&] { paint_card(pen, *card_, layout_.card, layout_.card_button); });
        arriving(large, 6, 6, [&] { paint_hint(pen, time); });
    });
    if (little > 0) sized(true, [&] {
        target->SetTransform(base());
        arriving(little * extra_.at(time), 7, 6, [&] { paint_compact(pen, time); });
    });
    target->SetTransform(scaled(s));
    paint_wave(pen, time);
    if (compact() && scene_.mood == Mood::delivering && scene_.act != Act::undo) paint_word(pen, time);
    paint_button(pen, Part::main, time);
    paint_button(pen, Part::confirm, time);
    paint_mini(pen);
    if (large > 0) sized(false, [&] {
        if (!layout_.scroll) return;
        target->SetTransform(base());
        arriving(large, 6, 0, [&] { paint_drafts(pen, time); });
    });
    target->SetTransform(scaled(s));
    // O botão de restaurar fica no balão, que desenha o próprio contorno.
    if (const auto* found = GetFocus() == window_ ? chosen() : nullptr; found && found->part != Part::restore && found->part != Part::choice && found->part != Part::guide) {
        // Contorno de 2, afastado 2 do botão.
        const auto b = now_at(*found);
        const float round = found->part == Part::main || found->part == Part::confirm || found->part == Part::note ? 15.f : found->part == Part::card ? 12.f : found->part == Part::aim ? 10.f : 11.f;
        target->DrawRoundedRectangle({{b.x - 3, b.y - 3, b.x + b.w + 3, b.y + b.h + 3}, round, round},
                                     pen.brush(tint(palette_.contrast ? palette_.ink : palette_.blue)).Get(), 2);
    }
    if (palette_.contrast) {
        const auto ink = pen.brush(tint(palette_.ink));
        target->DrawRectangle({1, 1, pose_.width - 1, pose_.height - 1}, ink.Get(), 2);
    }
}

void EditorWindow::paint_top(Pen& pen, double time) {
    const auto& p = palette_;
    const auto mood = scene_.mood;
    const auto state = mood == Mood::recording ? p.recording : mood == Mood::opening || mood == Mood::error ? p.attention : p.ink;
    const bool delivering = mood == Mood::delivering;
    float x = layout_.status.x;
    const float end = layout_.status.x + layout_.status.w;
    float used = kit_.width(state_.text, strong_type);
    spoken(pen.target(), state_, time, unit(), [&](const std::wstring& text, bool, float part) {
        const float wide = pen.text(text, {x, 0, end - x, top}, strong_type, part < 1 ? blend(p.live, state, part) : tint(state));
        if (state_.resting(time)) used = wide;
    });
    x += used + 10;
    wchar_t clock[32]{};
    swprintf_s(clock, L"%u:%02u", scene_.seconds / 60, scene_.seconds % 60);
    // Sem espaço, sai primeiro a contagem de palavras e depois o tempo. O aviso do limite fica.
    const auto last = scene_.left ? L"restam " + std::to_wstring(*scene_.left) + L" s" : words_;
    const float timed = kit_.width(clock, status_type), counted = kit_.width(last, scene_.left ? strong_type : status_type);
    if (!layout_.narrow && x + timed <= end && !(scene_.left && x + timed + 10 + counted > end)) {
        pen.text(clock, {x, 0, timed + 2, top}, status_type, tint(p.dim));
        x += timed + 10;
    }
    if ((!layout_.narrow || scene_.left) && x + counted <= end) pen.text(last, {x, 0, counted + 2, top}, scene_.left ? strong_type : status_type, tint(scene_.left ? p.attention : p.dim));

    constexpr Glyph glyphs[]{Glyph::spark, Glyph::undo, Glyph::redo, Glyph::copy, Glyph::plus, Glyph::layers, Glyph::voice};
    const float shown_at = .75f + .25f * warm_;
    // O de encolher também existe na pequena, então é desenhado à parte.
    for (int i = 0; i < mini_tool; ++i) {
        const auto& box = layout_.tools[i];
        if (!box) continue;
        const bool on = scene_.tools[i], over = on && over_ && over_->index == i && over_->part == Part::tool;
        const float opacity = delivering ? .35f : on ? shown_at : shown_at * .4f;
        if (glow_[i] > .01f) pen.fill(box, tint(p.button, glow_[i] > .99f ? 1 : glow_[i]), 8);
        const auto color = tint((i == 0 && scene_.review) || (i == 6 && scene_.voice) ? p.blue : over ? p.ink : p.dim, opacity);
        const bool done = i == 3 && copied_ && said_ == copied_text && now() - *copied_ < tick_stay;
        const float left = box.x + box.w / 2 - 10, up = box.y + 7;
        if (i == 0 && scene_.mode == Reviewing::model) {
            // A segunda estrela diz que o modelo também revisa, e a primeira cede o canto.
            pen.icon(Glyph::spark, left - .4f, up + 3.433f, 16.8f, color);
            pen.icon(Glyph::gleam, left, up, 20, color);
        } else pen.icon(done ? Glyph::check : glyphs[i], left, up, 20, color);
        if (const float struck = i == 0 ? star_.at(time) : i == 6 ? mute_.at(time) : 0; struck > .01f) {
            // O risco se traça, e volta pelo mesmo caminho.
            const float cx = box.x + box.w / 2, cy = box.y + 17, half = 12 * .7071f, reach = half * (2 * struck - 1);
            pen.line(cx - half, cy - half, cx + reach, cy + reach, color, 1.8f);
        }
    }
}

void EditorWindow::paint_card(Pen& pen, const Card& card, const Box& box, const Box& button) {
    const auto& p = palette_;
    pen.fill(box, tint(p.button), 12);
    if (p.contrast) pen.target()->DrawRoundedRectangle({box.rect(), 12, 12}, pen.brush(tint(p.ink)).Get(), 1);
    pen.icon(Glyph::warn, box.x + 14, box.y + box.h / 2 - 10, 20, tint(p.attention));
    const float x = box.x + 46, right = button ? button.x - 12 : box.x + box.w - 14;
    pen.text(card.title, {x, box.y + 12, right - x, 22.5f}, {Face::bold, 15}, tint(p.ink));
    pen.paragraph(card.body, {x, box.y + 34.5f, right - x, 100}, detail_type, tint(p.dim));
    if (button) {
        pen.fill(button, tint(p.inverse), 9);
        pen.text(card.button, button, strong_type, tint(p.inverted), true);
    }
}

void EditorWindow::paint_wave(Pen& pen, double time) {
    const auto& box = pose_.wave;
    if (!box) return;
    auto* target = pen.target();
    const auto& p = palette_;
    const float middle = box.y + box.h / 2, half = box.h / 2;
    const double t = motion_ || frozen_ ? std::fmod(time, 3600.) : 0;
    const bool recorded = history_.size() > 4;
    if (scene_.mood == Mood::delivering && scene_.sent) return paint_leave(pen, frozen_ ? time : time - away_.value_or(time));
    if (settle_ < .98f) {
        // Corda que vibra com a voz.
        const auto color = scene_.mood == Mood::recording ? p.live : p.line;
        for (int q = 2; q >= 0; --q) {
            ComPtr<ID2D1PathGeometry> path;
            ComPtr<ID2D1GeometrySink> sink;
            if (FAILED(kit_.drawing()->CreatePathGeometry(&path)) || FAILED(path->Open(&sink))) return;
            for (float x = 0; x <= box.w + 2.9f; x += 3) {
                const double u = std::min(x, box.w) / box.w, bow = std::sin(3.14159265 * u);
                const auto y = static_cast<float>(middle + bow * swing_ * (half - 5) *
                    (std::sin(u * 3.14159265 * (3 + q * 2) + t * (9 + q * 3)) * .62 + std::sin(u * 3.14159265 * (9 + q * 4) - t * (14 + q * 2)) * .38) * (1 - q * .28));
                const D2D1_POINT_2F at{box.x + std::min(x, box.w), y};
                if (x == 0) sink->BeginFigure(at, D2D1_FIGURE_BEGIN_HOLLOW);
                else sink->AddLine(at);
            }
            sink->EndFigure(D2D1_FIGURE_END_OPEN);
            sink->Close();
            constexpr float strength[]{1, .4f, .2f};
            target->DrawGeometry(path.Get(), pen.brush(tint(color, (1 - settle_) * strength[q])).Get(), q ? 1.5f : 2.5f);
        }
    }
    if (settle_ > .02f && recorded) {
        // Linha do tempo da fala.
        const float pad = 24;
        const bool delivering = scene_.mood == Mood::delivering, back = scene_.act == Act::copy;
        const double gone = delivering ? eaten(time) * 1.15 : 0;
        const double sweep = std::fmod(t * .7, 1.3) - .15;
        // Entre um tamanho e outro, as barras de um dão lugar às do outro sem piscar. Cada uma vai com o fio.
        const float now_large = compact() ? past_.wave.w : layout_.wave.w, now_small = compact() ? layout_.wave.w : past_.wave.w;
        for (const auto& [reference, share] : {std::pair(now_large, pose_.size), std::pair(now_small, 1 - pose_.size)}) {
        if (share <= .01f || reference <= pad * 2) continue;
        const int count = std::max(1, static_cast<int>((reference - pad * 2) / 4));
        const float pitch = reference == box.w ? 4 : 4 * (box.w - pad * 2) / (reference - pad * 2);
        const auto calm = pen.brush(tint(p.ink, settle_ * .42f * share)), lit = pen.brush(tint(p.live, settle_ * share));
        for (int i = 0; i < count; ++i) {
            const double u = double(i) / count, ahead = (back ? 1 - u : u) - gone;
            // O vermelho anda e as ondas somem atrás dele.
            const bool passed = delivering && ahead < 0;
            // Para enviar, elas ficam todas vermelhas até a tecla sair.
            if (passed && !sends(scene_)) continue;
            const auto first = static_cast<std::size_t>(u * history_.size());
            const auto last = std::max(first + 1, static_cast<std::size_t>(double(i + 1) / count * history_.size()));
            float value = 0;
            for (auto j = first; j < last && j < history_.size(); ++j) value = std::max(value, history_[j]);
            const double span = spot_ ? std::max(.012, spot_->length * .8) : 1, away = spot_ ? (u - spot_->at) / span : 0;
            const auto close_to = spot_ ? static_cast<float>(std::exp(-away * away)) : 0.f;
            const float y = std::max(1.f, value * (half - 12) * settle_ * (1 + close_to * .35f));
            const bool bright = passed || close_to > .35f || (delivering && gone > 0 && ahead < .07) || (scene_.mood == Mood::transcribing && std::abs(u - sweep) < .05);
            const float x = box.x + pad + i * pitch;
            target->DrawLine({x, middle - y}, {x, middle + y}, (bright ? lit : calm).Get(), 2, kit_.round());
        }
        }
    }
    if (spot_ && tip_ && !compact()) {
        const auto said = scene_.text.substr(spot_->begin, spot_->end - spot_->begin);
        const float width = kit_.width(said, hint_type) + 18, x = 24 + spot_->at * (box.w - 48);
        const Box tip{std::clamp(x - width / 2, 4.f, std::max(4.f, box.w - width - 4)), box.y - 25.5f, width, 25.5f};
        pen.fill(tip, tint(p.inverse), 6);
        pen.text(said, tip, hint_type, tint(p.inverted), true);
    }
}

void EditorWindow::paint_leave(Pen& pen, double age) {
    const auto& box = pose_.wave;
    const auto& p = palette_;
    auto* target = pen.target();
    const float middle = box.y + box.h / 2, half = box.h / 2, pad = 24;
    const auto down = static_cast<float>(std::clamp(age / fall_time, 0., 1.)), f = down * down * (3 - 2 * down);
    const auto out = static_cast<float>(std::clamp((age - fall_time) / (compact() ? small_exit_time : exit_time), 0., 1.)), tail = box.w * out * out;
    const float from = compact() ? 48 + kit_.width(label(scene_), title_type) : 0;
    target->DrawLine({box.x + from, middle}, {box.x + box.w, middle}, pen.brush(tint(p.line, f)).Get(), 2.5f);
    if (f < 1 && history_.size() > 4) {
        const int count = std::max(1, static_cast<int>((box.w - pad * 2) / 4));
        const auto lit = pen.brush(tint(p.live));
        for (int i = 0; i < count; ++i) {
            const auto first = static_cast<std::size_t>(double(i) / count * history_.size());
            const auto last = std::max(first + 1, static_cast<std::size_t>(double(i + 1) / count * history_.size()));
            float value = 0;
            for (auto j = first; j < last && j < history_.size(); ++j) value = std::max(value, history_[j]);
            const float y = std::max(1.f, value * (half - 12) * (1 - f)), x = box.x + pad + i * 4;
            target->DrawLine({x, middle - y}, {x, middle + y}, lit.Get(), 2, kit_.round());
        }
    }
    const float begin = std::max(pad * (1 - f), tail), end = box.w - pad * (1 - f);
    if (out < 1 && begin < end) target->DrawLine({box.x + begin, middle}, {box.x + end, middle}, pen.brush(tint(p.live, f)).Get(), 2.5f);
}

void EditorWindow::paint_hint(Pen& pen, double time) {
    const auto& p = palette_;
    const auto enabled = [&](Part part) {
        return std::any_of(layout_.hits.begin(), layout_.hits.end(), [&](const Hit& h) { return h.part == part && h.enabled; });
    };
    if (layout_.hint.w > 90) {
        const auto& box = layout_.hint;
        const auto place = place_name().empty() ? std::wstring() : (layout_.width > 420 ? L"Destino: " : L"") + place_name();
        // Na linha própria, o destino fica à direita e a dica, que pode ser um aviso, tem preferência.
        const float said = std::min(box.w, kit_.width(scene_.hint, scene_.warning ? Type{Face::strong, 13} : hint_type) + 2), left = box.w - said - 12;
        if (layout_.move) {
            const auto& at = layout_.move;
            const auto ink = tint(p.ink);
            const float wide = pen.text(move_text, at, strong_type, ink);
            pen.fill({at.x, at.y + 20, wide, 1}, ink);
        } else if (layout_.aim) {
            auto at = layout_.aim;
            const bool ready = enabled(Part::aim), lit = ready && ((over_ && over_->part == Part::aim) || choosing());
            if (lit) pen.fill(at, tint(p.button), 7);
            const float end = at.x + at.w - (ready ? 25 : 6);
            at.x += 6;
            // Enquanto o texto vai para o destino, é só o nome dele.
            if (layout_.width > 420) at.x += std::ceil(pen.text(aim_text, {at.x, at.y, 200, at.h}, hint_type, tint(lit ? p.ink : p.dim)) + 3.5f);
            pen.text(place_name(), {at.x, at.y, end - at.x + 1, at.h}, {Face::strong, 13}, tint(ready ? p.ink : p.dim));
            if (ready) {
                D2D1_MATRIX_3X2_F before{};
                pen.target()->GetTransform(&before);
                if (choosing())
                    pen.target()->SetTransform(D2D1::Matrix3x2F::Rotation(180, {end + 11.5f, at.y + 12}) * *D2D1::Matrix3x2F::ReinterpretBaseType(&before));
                pen.icon(Glyph::down, end + 4, at.y + 4.5f, 15, tint(p.ink));
                pen.target()->SetTransform(before);
            }
        } else if (layout_.narrow && !place.empty() && left > 40) {
            const float wide = std::min(left, kit_.width(place, hint_type) + 2);
            pen.text(place, {box.x + box.w - wide, box.y, wide, 17.55f}, hint_type, tint(p.dim));
        }
        spoken(pen.target(), hint_, time, unit(), [&](const std::wstring& text, bool warning, float part) {
            const auto color = warning ? p.attention : p.dim;
            pen.text(text, {box.x, box.y, box.w - (!layout_.narrow ? 0 : layout_.move ? layout_.move.w + 12 : layout_.aim ? layout_.aim.w + 2 : 0), 17.55f}, warning ? Type{Face::strong, 13} : hint_type, part < 1 ? blend(p.live, color, part) : tint(color));
        });
        if (!layout_.narrow && !layout_.move && !layout_.aim && !place.empty()) pen.text(place, {box.x, box.y + 17.55f, box.w, 17.55f}, hint_type, tint(p.dim));
    }
}
// O mesmo botão nos dois tamanhos: a caixa e o ícone andam, e o nome só existe na grande.
void EditorWindow::paint_button(Pen& pen, Part part, double time) {
    const auto& p = palette_;
    const bool main = part == Part::main;
    auto box = main ? pose_.main : pose_.confirm;
    if (!box) return;
    auto* target = pen.target();
    const float s = unit(), k = pose_.size, large = seen_large(time), little = seen_small(time);
    // Enviar tem um bloco próprio, para não ser confundido com inserir.
    const bool reply = !main && compact() && answers(scene_), block = !main && sends(scene_) && !reply;
    const bool ready = std::ranges::any_of(layout_.hits, [&](const Hit& h) { return h.part == (reply ? Part::note : part) && h.enabled; });
    const auto back = main ? p.button : p.inverse, ink = main ? p.ink : p.inverted;
    const auto& phrase = main ? action_ : consent_;
    const auto& turn = main ? action_turn_ : consent_turn_;
    const auto glyph = main ? action_glyph_ : consent_glyph_, past = main ? action_past_ : consent_past_;
    const auto& whole = compact() ? past_ : layout_;
    const auto mix = [k](float a, float b) { return a + (b - a) * k; };
    const float name = block ? 53.f : 46.f;

    D2D1_MATRIX_3X2_F before{};
    target->GetTransform(&before);
    if (!compact() && down_ && down_->part == part)
        target->SetTransform(D2D1::Matrix3x2F::Scale(.96f, .96f, {box.x + box.w / 2, box.y + box.h / 2}) * *D2D1::Matrix3x2F::ReinterpretBaseType(&before));
    if (const float lift = main ? 0 : lift_ * k; lift > .01f) {
        box.y -= 2 * lift;
        pen.shadow(box, 12, 0, 6, 16, tint(0, .22f * lift));
    }
    const auto face = [&] {
        pen.fill(box, tint(back), 12);
        if (p.contrast) target->DrawRoundedRectangle({box.rect(), mix(8, 12), mix(8, 12)}, pen.brush(tint(p.ink)).Get(), 1);
        float x = box.x;
        // Esticado, o botão centra o conteúdo.
        if (k > 0 && whole.narrow) x += std::max(0.f, box.w - name - 16 - kit_.width(phrase.text, button_type)) / 2 * k;
        if (block) pen.fill({x + mix(4, 5), box.y + mix(4, 5), 36, 34}, tint(p.alert), 8);
        const auto icon = [&](Glyph one, float seen) {
            const float size = 20 * (.7f + .3f * seen), inset = (20 - size) / 2;
            pen.icon(one, x + (block ? mix(12, 13) : mix(11, 16)) + inset, box.y + mix(11, 12) + inset, size, tint(block ? back : ink, seen));
        };
        const float turned = turn.at(time);
        if (turned < 1 && past != Glyph::none) icon(past, 1 - turned);
        if (turned > 0) icon(glyph, turned);
        if (little > 0 && block) pen.text(send_word, {x + 49, box.y, std::max(1.f, box.w - 49), box.h}, button_type, tint(ink, little));
        if (large <= 0) return;
        const auto& full = main ? whole.main : whole.confirm;
        veiled(target, large, (1 - large) * 4 * s, 0, [&] {
            spoken(target, phrase, time, s, [&](const std::wstring& text, bool, float part) {
                const auto shade = [&](float opacity) { return part < 1 ? blend(p.live, ink, part, opacity) : tint(ink, opacity); };
                // A frase que sai pode ser maior do que o botão novo.
                const float room = (text == phrase.text ? full.w : std::max(full.w, 300.f)) - name;
                const float used = pen.text(text, {x + name, box.y, room, box.h}, button_type, shade(1));
                if (whole.keys) pen.text(scene_.keys[main ? 0 : 1], {x + name + 10 + used, box.y, 120, box.h}, keys_type, shade(.78f));
            });
        });
    };
    const bool calm = phrase.resting(time) && (large <= 0 || large >= 1);
    if (ready) face();
    else if (calm) {
        pen.fade(box, .4f);
        face();
        pen.solid();
    } else veiled(target, .4f, 0, 0, face);
    if (const float drawn = !main ? 0 : frozen_ ? (scene_.mood == Mood::recording ? 1.f : 0.f) : stroke_; drawn > .01f && k > .01f)
        pen.fill({box.x + 14, box.y + mix(33, 35), (box.w - 28) * drawn, 2}, tint(p.live, k));
    target->SetTransform(before);
}
// As duas setas trocam no caminho.
void EditorWindow::paint_mini(Pen& pen) {
    const auto& p = palette_;
    const auto& box = pose_.expand;
    if (!box) return;
    const float k = pose_.size;
    const bool over = over_ && over_->part == Part::mini && over_->enabled;
    if (glow_[mini_tool] > .01f) pen.fill(box, tint(p.button, glow_[mini_tool] > .99f ? 1 : glow_[mini_tool]), 8);
    const float left = box.x + box.w / 2 - 10, up = box.y + 7;
    if (k < 1) pen.icon(Glyph::down, left, up, 20, tint(over ? p.ink : p.dim, 1 - k));
    if (k > 0) pen.icon(Glyph::mini, left, up, 20, tint(over ? p.ink : p.dim, (scene_.mood == Mood::delivering ? .35f : .75f + .25f * warm_) * k));
    if (p.contrast && k <= 0) pen.target()->DrawRoundedRectangle({box.rect(), 8, 8}, pen.brush(tint(p.ink)).Get(), 1);
}

float EditorWindow::unfolded(double time) const {
    if (frozen_ || !motion_) return listing() ? 1.f : 0.f;
    const auto part = static_cast<float>(spring((time - folded_) / fold_time));
    return listing() ? part : 1 - part;
}
void EditorWindow::fold(bool open) {
    if (panel_ == open) return;
    if (open) {
        consult({});
        unfurl(false);
    }
    panel_ = open;
    folded_ = now();
    // Um botão da lista que deixou de existir não pode continuar com o foco.
    if (IsWindowVisible(window_)) {
        adopt(scene_, true);
        InvalidateRect(window_, nullptr, FALSE);
        animate();
    }
}
void EditorWindow::paint_drafts(Pen& pen, double time) {
    const auto& p = palette_;
    const auto count = std::max<std::size_t>(1, scene_.drafts.size());
    const auto dash = [&](std::size_t i, float middle) {
        if (i == scene_.draft) pen.fill({12, middle - 1.5f, 20, 3}, tint(p.live), 1.5f);
        else pen.fill({16, middle - 1.5f, 12, 3}, tint(p.dim, .6f), 1.5f);
    };
    const float open = unfolded(time);
    if (open < .01f || scene_.drafts.empty()) {
        for (std::size_t i = 0; i < count; ++i) dash(i, 67 + i * 24.f);
        return;
    }
    auto* target = pen.target();
    // Do traço de 46 até a lista de 320, com a altura de cada linha crescendo junto.
    const float line = 24 + 32 * open;
    const Box box{0, 56, 46 + 274 * open, 12 + count * line - 2};
    const auto ink = [&](COLORREF color, float opacity = 1) { return tint(color, opacity * open); };
    // Só os cantos da direita são redondos. A lista nasce da borda da janela.
    target->PushAxisAlignedClip({0, 0, layout_.width, layout_.height}, D2D1_ANTIALIAS_MODE_PER_PRIMITIVE);
    const Box body{box.x - 14, box.y, box.w + 14, box.h};
    pen.shadow(body, 14, 12, 10, 34, {10 / 255.f, 20 / 255.f, 40 / 255.f, .22f * open});
    pen.fill(body, ink(p.solid), 14);
    if (p.contrast) target->DrawRoundedRectangle({body.rect(), 14, 14}, pen.brush(tint(p.ink)).Get(), 1);
    for (std::size_t i = 0; i < scene_.drafts.size(); ++i) {
        const auto row = rows_seen_.find(scene_.drafts[i].id);
        const float y = box.y + 6 * open + (row == rows_seen_.end() ? static_cast<float>(i) : row->second.at(time)) * line, middle = y + (line - 2) / 2;
        const bool over = over_ && (over_->part == Part::open || over_->part == Part::drop) && over_->index == static_cast<int>(i);
        if (over && listing()) pen.fill({0, y, box.w, line - 2}, ink(p.button));
        dash(i, middle);
        const auto& entry = scene_.drafts[i];
        const float lift = entry.place.empty() ? 9.75f : 0;
        target->PushAxisAlignedClip({0, y, box.w, y + line - 2}, D2D1_ANTIALIAS_MODE_PER_PRIMITIVE);
        pen.text(entry.title, {46, middle - 20.25f + lift, 215, 21}, strong_type, ink(p.ink));
        if (!entry.place.empty()) pen.text(entry.place, {46, middle + .75f, 215, 19.5f}, hint_type, ink(p.dim));
        if (!live()) pen.icon(Glyph::cross, 292, middle - 10, 20, ink(over && over_->part == Part::drop ? p.ink : p.dim));
        target->PopAxisAlignedClip();
    }
    target->PopAxisAlignedClip();
}

// Só o que a grande não tem: o aviso, a contagem do fim e o resultado.
void EditorWindow::paint_compact(Pen& pen, double) {
    const auto& p = palette_;
    if (layout_.alert) {
        if (over_ && over_->part == Part::alert) pen.fill(layout_.alert, tint(p.button), 10);
        pen.icon(Glyph::warn, layout_.alert.x + 12, layout_.alert.y + 12, 20, tint(p.attention));
    }
    if (layout_.count && scene_.left) pen.text(std::to_wstring(*scene_.left) + L" s", layout_.count, strong_type, tint(p.attention));
    if (layout_.note && scene_.note) {
        pen.icon(scene_.note->glyph, 18, 18, 20, tint(scene_.note->attention ? p.attention : p.live));
        pen.text(scene_.note->title, {48, 0, layout_.note.w - 52, 56}, button_type, tint(p.ink));
    }
}

// O texto fica em uma camada que só é refeita quando muda. A corda não paga o custo dele a cada quadro.
void EditorWindow::paint_layer(ID2D1DeviceContext* target, double time) {
    const float s = unit();
    const D2D1_SIZE_U size{static_cast<UINT>(std::lround(layout_.width * s)), static_cast<UINT>(std::lround((layout_.scroll.y + layout_.scroll.h) * s))};
    if (layer_ && owner_ == target) {
        const auto old = layer_->GetPixelSize();
        if (old.width != size.width || old.height != size.height) layer_.Reset();
    }
    if (!layer_ || owner_ != target) {
        layer_.Reset();
        const D2D1_SIZE_F wide{static_cast<float>(size.width), static_cast<float>(size.height)};
        const D2D1_PIXEL_FORMAT format{DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED};
        if (FAILED(target->CreateCompatibleRenderTarget(&wide, &size, &format, D2D1_COMPATIBLE_RENDER_TARGET_OPTIONS_NONE, &layer_))) return;
        owner_ = target;
        stale_ = true;
    }
    if (!stale_ && !box_.dirty) return;
    layer_->BeginDraw();
    layer_->Clear(D2D1_COLOR_F{});
    const auto& area = box_.area();
    layer_->PushAxisAlignedClip({area.left - 4 * s, static_cast<float>(area.top), area.right + 4 * s, static_cast<float>(area.bottom)}, D2D1_ANTIALIAS_MODE_ALIASED);
    if (scene_.text.empty()) {
        Pen pen(kit_, layer_.Get());
        layer_->SetTextAntialiasMode(D2D1_TEXT_ANTIALIAS_MODE_GRAYSCALE);
        layer_->SetTransform(scaled(s));
        pen.text(L"Comece a falar", {side, top, 300, 32}, {Face::text, 20}, tint(palette_.dim));
        layer_->SetTransform(D2D1::Matrix3x2F::Identity());
        box_.look();
        box_.draw(layer_.Get());
    } else {
        box_.look();
        // Realces ficam atrás das letras.
        Pen pen(kit_, layer_.Get());
        const auto glow = [&](LONG begin, LONG end, COLORREF color) {
            for (const auto& piece : box_.pieces(begin, end))
                pen.fill({piece.left, piece.base - 21.6f * s, piece.right - piece.left, 26.6f * s}, tint(color), 4 * s);
        };
        if (scene_.consult && scene_.consult->mark < scene_.marks.size()) {
            const auto& range = scene_.marks[scene_.consult->mark].range;
            glow(static_cast<LONG>(range.begin), static_cast<LONG>(range.end), palette_.selection);
        }
        if (spot_) glow(spot_->begin, spot_->end, palette_.voice);
        box_.draw(layer_.Get());
        paint_marks(layer_.Get());
        int letters = 0;
        for (const auto& arrival : arrivals_) paint_arrival(layer_.Get(), arrival, time, letters);
    }
    layer_->PopAxisAlignedClip();
    layer_->EndDraw();
    stale_ = false;
    ++layers;
}

void EditorWindow::paint_marks(ID2D1RenderTarget* layer) {
    const float s = unit();
    Pen pen(kit_, layer);
    for (const auto& mark : scene_.marks) {
        for (const auto& [left, right, base] : box_.pieces(static_cast<LONG>(mark.range.begin), static_cast<LONG>(mark.range.end))) {
            if (mark.restored) {
                // Pontos de 2, com 2 entre eles, como no protótipo.
                for (float x = left; x < right; x += 4 * s) pen.fill({x, base + 4 * s, std::min(2 * s, right - x), 2 * s}, tint(palette_.dim), s);
                continue;
            }
            if (!mark.attention) {
                pen.fill({left, base + 4 * s, right - left, 2 * s}, tint(palette_.blue));
                continue;
            }
            // Mesma onda do protótipo: 11 de comprimento e 3 de altura para cada lado.
            const float y = base + 8.6f * s, half = 5.5f * s;
            ComPtr<ID2D1PathGeometry> path;
            ComPtr<ID2D1GeometrySink> sink;
            if (FAILED(kit_.drawing()->CreatePathGeometry(&path)) || FAILED(path->Open(&sink))) continue;
            sink->BeginFigure({left, y}, D2D1_FIGURE_BEGIN_HOLLOW);
            for (float x = left; x < right; x += 2 * half) {
                sink->AddQuadraticBezier({{x + half / 2, y + half}, {x + half, y}});
                sink->AddQuadraticBezier({{x + 1.5f * half, y - half}, {x + 2 * half, y}});
            }
            sink->EndFigure(D2D1_FIGURE_END_OPEN);
            sink->Close();
            layer->PushAxisAlignedClip({left, y - 5 * s, right, y + 5 * s}, D2D1_ANTIALIAS_MODE_PER_PRIMITIVE);
            layer->DrawGeometry(path.Get(), pen.brush(tint(palette_.attention)).Get(), 1.5f * s);
            layer->PopAxisAlignedClip();
        }
    }
}

// Palavra que chega: as letras se juntam da direita para a esquerda, perdem o desfoque e o vermelho.
void EditorWindow::paint_arrival(ID2D1RenderTarget* layer, const Arrival& arrival, double time, int& letters) {
    const float s = unit();
    const double age = time - arrival.start, part = ease_out(age / .5);
    Pen pen(kit_, layer);
    for (const auto& [left, right, base] : box_.pieces(arrival.begin, arrival.end)) {
        if (age < .5) {
            layer->PushAxisAlignedClip({left, base - 24 * s, right, base + 8 * s}, D2D1_ANTIALIAS_MODE_ALIASED);
            layer->Clear(D2D1_COLOR_F{});
            layer->PopAxisAlignedClip();
        }
        if (age < 0) continue;
        if (age < .5) {
            float x = left;
            const Type type{Face::text, 20 * s};
            const float opening = static_cast<float>(.12 * 20 * s * (1 - part));
            for (LONG i = arrival.begin; i < arrival.end; ++i) {
                LONG stop = i + 1;
                if (IS_HIGH_SURROGATE(scene_.text[i]) && stop < arrival.end) ++stop;
                const auto letter = scene_.text.substr(i, stop - i);
                const float width = kit_.width(letter, type);
                const auto sigma = static_cast<float>((3 + (i - arrival.begin) * 1.1) * (1 - part)) * s;
                const auto color = blend(palette_.live, palette_.ink, static_cast<float>(part), static_cast<float>(part));
                const auto made = kit_.layout(letter, type);
                DWRITE_LINE_METRICS line{};
                UINT32 count = 0;
                if (!made || FAILED(made->GetLineMetrics(&line, 1, &count))) break;
                ComPtr<ID2D1DeviceContext> context;
                ComPtr<ID2D1BitmapRenderTarget> stamp;
                ComPtr<ID2D1Bitmap> bitmap;
                ComPtr<ID2D1Effect> blur;
                // Muitas letras de uma vez chegam sem desfoque, para não atrasar o quadro.
                if (sigma > .3f && ++letters <= 90 && SUCCEEDED(layer->QueryInterface(IID_PPV_ARGS(&context))) &&
                    SUCCEEDED(layer->CreateCompatibleRenderTarget({width + 4 * s, 36 * s}, &stamp))) {
                    stamp->BeginDraw();
                    stamp->Clear(D2D1_COLOR_F{});
                    stamp->SetTextAntialiasMode(D2D1_TEXT_ANTIALIAS_MODE_GRAYSCALE);
                    ComPtr<ID2D1SolidColorBrush> ink;
                    stamp->CreateSolidColorBrush(color, &ink);
                    stamp->DrawTextLayout({2 * s, 24 * s - line.baseline}, made.Get(), ink.Get());
                    if (SUCCEEDED(stamp->EndDraw()) && SUCCEEDED(stamp->GetBitmap(&bitmap)) && SUCCEEDED(context->CreateEffect(CLSID_D2D1GaussianBlur, &blur))) {
                        blur->SetInput(0, bitmap.Get());
                        blur->SetValue(D2D1_GAUSSIANBLUR_PROP_STANDARD_DEVIATION, sigma);
                        context->DrawImage(blur.Get(), D2D1_POINT_2F{x - 2 * s, base - 24 * s});
                    }
                } else {
                    layer->DrawTextLayout({x, base - line.baseline}, made.Get(), pen.brush(color).Get());
                }
                x += width + opening;
                i = stop - 1;
            }
        }
        if (age < 1.1) {
            const double run = age / 1.1;
            const auto grown = static_cast<float>(run < .4 ? ease_out(run / .4) : 1 - ease_out((run - .4) / .6));
            const float wide = (right - left) * grown;
            pen.fill({run < .4 ? left : right - wide, base + 4 * s, wide, 2 * s}, tint(palette_.live));
        }
    }
}

void EditorWindow::paint_text(ID2D1DeviceContext* target, double time, float seen) {
    paint_layer(target, time);
    ComPtr<ID2D1Bitmap> bitmap;
    if (!layer_ || FAILED(layer_->GetBitmap(&bitmap))) return;
    veiled(target, seen, (1 - seen) * 8 * unit(), (1 - seen) * 9 * unit(), [&] { paint_words(target, time, seen, bitmap.Get()); });
}
void EditorWindow::paint_words(ID2D1DeviceContext* target, double time, float seen, ID2D1Bitmap* bitmap) {
    const float s = unit(), offset = static_cast<float>(shift_);
    const auto& area = box_.area();
    const auto size = layer_->GetSize();
    const D2D1_RECT_F source{0, static_cast<float>(area.top), size.width, static_cast<float>(area.bottom)};
    // Ao trocar de rascunho, o texto chega de lado.
    const float part = turn_ && !frozen_ ? static_cast<float>(curve((time - turn_->start) / turn_time, .2, .9, .3, 1)) : 1.f;
    const float aside = turn_ ? turn_->from * (1 - part) * s : 0;
    const D2D1_RECT_F place{source.left + aside, source.top + offset, source.right + aside, source.bottom + offset};
    target->SetTransform(D2D1::Matrix3x2F::Identity());

    const float view = static_cast<float>(area.bottom - area.top);
    const float content = box_.content_height() + 10 * s, at = static_cast<float>(box_.scroll());
    const bool more = content > view + 2 * s;
    if (more) {
        const float above = at > 4 * s ? 20 * s / view : 0, below = at + view < content - 4 * s ? 28 * s / view : 0;
        const auto fade = gradient(target, {0, place.top}, {0, place.bottom}, {{0, {0, 0, 0, above ? 0.f : 1.f}}, {above, {0, 0, 0, 1}},
            {1 - below, {0, 0, 0, 1}}, {1, {0, 0, 0, below ? 0.f : 1.f}}});
        target->PushLayer(D2D1_LAYER_PARAMETERS1{place, nullptr, D2D1_ANTIALIAS_MODE_ALIASED, D2D1::Matrix3x2F::Identity(), 1, fade.Get(), D2D1_LAYER_OPTIONS1_NONE}, nullptr);
    }
    if (scene_.mood == Mood::reviewing && (motion_ || frozen_) && !palette_.contrast) {
        // Um brilho percorre o texto, porque o trabalho é nele.
        const double turn = frozen_ ? .5 : 1.09 - 1.18 * std::fmod(time / 1.7, 1.);
        const float w = static_cast<float>(area.right - area.left), h = view, sine = .9848f, cosine = .1736f;
        const float wide = 2.6f * w, reach = (wide * sine + h * cosine) / 2;
        const float cx = area.left - 1.6f * w * static_cast<float>(turn) + wide / 2, cy = place.top + h / 2;
        const auto shine = gradient(target, {cx - reach * sine, cy - reach * cosine}, {cx + reach * sine, cy + reach * cosine},
            {{.36f, tint(palette_.ink)}, {.47f, tint(palette_.live)}, {.53f, tint(palette_.live)}, {.64f, tint(palette_.ink)}});
        target->SetAntialiasMode(D2D1_ANTIALIAS_MODE_ALIASED);
        target->FillOpacityMask(bitmap, shine.Get(), D2D1_OPACITY_MASK_CONTENT_GRAPHICS, place, source);
        target->SetAntialiasMode(D2D1_ANTIALIAS_MODE_PER_PRIMITIVE);
    } else {
        target->DrawBitmap(bitmap, place, std::clamp(part, 0.f, 1.f), D2D1_BITMAP_INTERPOLATION_MODE_NEAREST_NEIGHBOR, source);
        if (seen < 1 && !palette_.contrast) {
            // Ao surgir com a janela, ele também vem do vermelho.
            Pen pen(kit_, target);
            target->SetAntialiasMode(D2D1_ANTIALIAS_MODE_ALIASED);
            target->FillOpacityMask(bitmap, pen.brush(tint(palette_.live, 1 - seen)).Get(), D2D1_OPACITY_MASK_CONTENT_GRAPHICS, place, source);
            target->SetAntialiasMode(D2D1_ANTIALIAS_MODE_PER_PRIMITIVE);
        }
    }
    if (more) {
        target->PopLayer();
        Pen pen(kit_, target);
        const float length = std::max(24 * s, view * view / content), run = (view - length) * std::min(1.f, at / std::max(1.f, content - view));
        const float x = (layout_.scroll.x + layout_.scroll.w - 8) * s;
        pen.fill({x, place.top + run, 5 * s, length}, tint(palette_.dim, .7f), 2.5f * s);
    }
}

// drawn é quanto do fio de baixo já foi traçado.
void EditorWindow::paint_note(Pen& pen, const Note& note, float width, float drawn) {
    const auto ink = tint(palette_.inverted), accent = tint(note.attention ? palette_.alert : palette_.live);
    pen.fill({0, 0, width, 66}, tint(palette_.inverse), 14);
    pen.icon(note.glyph, 16, 22, 20, note.attention ? accent : ink);
    pen.text(note.title, {50, 11, width, 22.5f}, button_type, ink);
    pen.text(note.detail, {50, 33.5f, width, 19.5f}, hint_type, tint(palette_.inverted, .82f));
    float right = width - 18;
    for (const auto* text : {&note.other, &note.button}) if (!text->empty()) {
        const float wide = kit_.width(*text, button_type), x = right - wide;
        pen.text(*text, {x, 12, wide + 2, 40}, button_type, ink);
        pen.fill({x, 41, wide, 1}, ink);
        right = x - 22;
    }
    const float length = (width - 34) * std::clamp(drawn, 0.f, 1.f);
    if (!note.attention) return pen.fill({16, 64, length, 2}, accent);
    // Ondulado, para não depender só da cor.
    for (float x = 0; x + 1 < length; x += 1)
        pen.line(16 + x, 61.5f - 1.75f * std::sin(x * 3.14159265f / 6), 17 + x, 61.5f - 1.75f * std::sin((x + 1) * 3.14159265f / 6), accent, 1.5f);
}

void EditorWindow::bubbles(bool visible) {
    const float s = unit();
    const auto area = work();
    const auto prepare = [&](std::unique_ptr<Bubble>& bubble, bool wanted, float width, float height, float margin, LONG x, LONG below, LONG above, float gap, auto paint, bool up = false) {
        if (!visible || !wanted) {
            if (bubble) drop_bubble(*bubble, visible && (&bubble == &consult_ || &bubble == &menu_));
            return;
        }
        if (!bubble) {
            bubble = std::make_unique<Bubble>(kit_);
            if (&bubble == &consult_) {
                bubble->button = [this](bool down, bool over) {
                    if (down) { held_ = over; return; }
                    if (std::exchange(held_, false) && over) restore();
                };
                bubble->near_by = [this](bool near_by) { linger(!near_by); };
            }
            if (&bubble == &heard_ && !remark_->button.empty()) bubble->button = [this](bool down, bool over) {
                if (down) { held_ = over; return; }
                if (std::exchange(held_, false) && over) press({{}, Part::guide, true, 0});
            };
            if (&bubble == &menu_) bubble->pointer = [this](UINT message, POINT p) { point_menu(message, p); };
            if (!bubble->create(window_, options_.screen)) { bubble.reset(); return; }
        }
        const LONG w = std::lround(width * s), h = std::lround(height * s), m = std::lround(margin * s), g = std::lround(gap * s);
        up = up || raised_;
        x = std::max(area.left, std::min(x, area.right - w));
        // Sem espaço embaixo, vai para cima.
        const bool under = below + g + h <= area.bottom, high = above - g - h >= area.top;
        const LONG y = (up ? high : !under) ? std::max(area.top, above - g - h) : std::max(area.top, std::min(below + g, area.bottom - h));
        bubble->rect = {x - m, y - m, x + w + m, y + h + m};
        bubble->paint = [this, paint, margin](ID2D1DeviceContext* target) {
            target->Clear(D2D1_COLOR_F{});
            target->SetTextAntialiasMode(D2D1_TEXT_ANTIALIAS_MODE_GRAYSCALE);
            target->SetTransform(D2D1::Matrix3x2F(unit(), 0, 0, unit(), margin * unit(), margin * unit()));
            Pen pen(kit_, target);
            paint(pen);
        };
        bubble->above = up ? high : !under;
        if (frozen_) return;
        const auto& r = bubble->rect;
        const bool fresh = !IsWindowVisible(bubble->window) || bubble->seen.goal() < .5f;
        SetWindowPos(bubble->window, HWND_TOPMOST, r.left, r.top, r.right - r.left, r.bottom - r.top, SWP_NOACTIVATE | SWP_SHOWWINDOW);
        if (options_.screen) bubble->surface.present(r.right - r.left, r.bottom - r.top, bubble->paint);
        if (!fresh) return;
        const float at = IsWindowVisible(bubble->window) ? bubble->seen.at(now()) : 0;
        bubble->seen.set(1);
        // A lista de ações já se abre sozinha.
        if (&bubble == &consult_ && motion_) {
            bubble->seen.set(at < 1 ? at : 0);
            bubble->seen.go(1, now(), fade_time, Ease::smooth);
        }
        bubble->surface.veil(bubble->seen.at(now()));
    };
    const bool told = copied_.has_value(), noted = scene_.note && !compact() && !told;
    const auto span = [&](const Note& note) {
        return 68 + std::max(kit_.width(note.title, button_type), kit_.width(note.detail, hint_type)) +
            (note.button.empty() ? 0 : 22 + kit_.width(note.button, button_type));
    };
    const float note_width = noted ? span(*scene_.note) : 0;
    prepare(note_, noted, note_width, 66, 0, to_.left, to_.bottom, to_.top, 12, [this, note = scene_.note, note_width](Pen& pen) {
        paint_note(pen, *note, note_width, 1);
    });
    const bool heard = remark_ && !told && !scene_.note;
    const float heard_width = heard ? span(*remark_) : 0;
    // Só a nota com botão recebe o mouse. A outra deixa passar.
    if (heard && heard_ && (heard_->button != nullptr) == remark_->button.empty()) heard_.reset();
    // A nota do limite fica encostada na janela, e esta vem depois.
    prepare(heard_, heard, heard_width, 66, 14, to_.left, to_.bottom, to_.top, 12.f + (warning_.goal() > .5f ? 78 : 0), [this, note = remark_, heard_width](Pen& pen) {
        const double age = now() - noted_;
        const auto in = static_cast<float>(!motion_ || frozen_ ? 1 : spring(age / toast_move) * (1 - spring((age - remark_stay) / toast_move)));
        const Box box{0, -14 * (1 - in), heard_width, 66};
        pen.fade(box, in);
        paint_note(pen, *note, heard_width, 1);
        if (const auto* found = GetFocus() == window_ ? chosen() : nullptr; found && found->part == Part::guide) {
            const float wide = kit_.width(note->button, button_type) + 12;
            pen.target()->DrawRoundedRectangle({{heard_width - 12 - wide, 14, heard_width - 12, 52}, 8, 8}, pen.brush(tint(palette_.inverted)).Get(), 2);
        }
        pen.solid();
    });
    if (heard && heard_) SetWindowTextW(heard_->window, remark_->title.c_str());
    if (heard && heard_ && heard_->button) {
        const float wide = kit_.width(remark_->button, button_type) + 20;
        const auto spot = [&](float left, float up, float w, float h) {
            return RECT{std::lround((14 + left) * s), std::lround((14 + up) * s), std::lround((14 + left + w) * s), std::lround((14 + up + h) * s)};
        };
        heard_->solid = spot(0, 0, heard_width, 66);
        heard_->press = spot(heard_width - 8 - wide, 11, wide, 44);
    }

    const auto said = said_;
    const float room = told ? kit_.width(said, status_type) + 32 : 0;
    prepare(toast_, told, room, 42, 14, to_.right - std::lround((16 + room) * s), to_.bottom, to_.top, 10, [this, said, room](Pen& pen) {
        const double age = copied_ ? now() - *copied_ : 0;
        const auto in = static_cast<float>(!motion_ || frozen_ ? 1 : spring(age / toast_move) * (1 - spring((age - toast_stay) / toast_move)));
        const Box box{0, -14 * (1 - in), room, 42};
        pen.fade(box, in);
        pen.fill(box, tint(palette_.inverse), 10);
        pen.text(said, box, status_type, tint(palette_.inverted), true);
        pen.solid();
    });

    if (choosing()) {
        const auto spot = [&](float left, float up, float w, float h) {
            return RECT{std::lround((menu_margin + left) * s), std::lround((menu_margin + up) * s), std::lround((menu_margin + left + w) * s), std::lround((menu_margin + up + h) * s)};
        };
        rows_ = {};
        for (int i = 0; i < choice_rows; ++i) rows_[i] = spot(6, menu_head + i * menu_row, menu_width - 12, menu_row);
        float x = 44;
        for (int i = choice_rows; keyed() && i < choice_count; ++i) {
            const float wide = 20 + kit_.width(key_name(send_keys[i - choice_rows]), hint_type);
            rows_[i] = spot(x, menu_head + choice_rows * menu_row + 2, wide, 32);
            x += wide + 4;
        }
        const float tall = menu_height();
        // Sem o botão, em uma janela baixa, a escolha sai de cima dos botões de baixo.
        const auto& box = layout_.aim ? layout_.aim : layout_.main;
        const auto& line = layout_.hint ? layout_.hint : box;
        prepare(menu_, true, menu_width, tall, menu_margin, to_.left + std::lround((layout_.narrow && layout_.aim ? box.x + box.w - menu_width : 18) * s),
            to_.top + std::lround((box.y + box.h) * s), to_.top + std::lround(line.y * s), 8, [this](Pen& pen) {
                paint_menu(pen, static_cast<float>(!motion_ || frozen_ ? 1 : spring((now() - unfurled_) / unfurl_time)));
            }, true);
        if (menu_) menu_->solid = spot(0, 0, menu_width, tall);
    } else if (menu_) drop_bubble(*menu_, visible);

    const bool consulted = scene_.consult && !compact() && scene_.consult->mark < scene_.marks.size();
    float width = 0, height = 0, inner = 0, button = 0;
    LONG x = 0, under = 0, over = 0;
    if (consulted) {
        const auto& consult = *scene_.consult;
        button = kit_.width(consult.restored ? accept_text : restore_text, strong_type) + 28;
        inner = std::min(414 - 16 - button, std::max(21 + kit_.width(consult.reason, hint_type), kit_.width(consult.original, original_type) + 1));
        width = 16 + inner + 16 + button + 10;
        height = 10 + 19.5f + kit_.height(consult.original, original_type, inner) + 10;
        box_.look();
        const auto& range = scene_.marks[consult.mark].range;
        const auto found = box_.pieces(static_cast<LONG>(range.begin), static_cast<LONG>(range.end));
        if (!found.empty()) {
            const auto& first = found.front();
            x = to_.left + std::lround((first.left + first.right) / 2 - width * s / 2);
            under = to_.top + std::lround(first.base + 5 * s);
            over = to_.top + std::lround(first.base - 21.6f * s);
        }
    }
    prepare(consult_, consulted, width, height, 40, x, under, over, 10, [this, consult = scene_.consult, width, height, inner, button](Pen& pen) {
        const auto ink = tint(palette_.inverted);
        pen.shadow({0, 0, width, height}, 12, 0, 12, 34, tint(0, .3f));
        pen.fill({0, 0, width, height}, tint(palette_.inverse), 12);
        pen.icon(scene_.marks[consult->mark].attention ? Glyph::warn : Glyph::spark, 16, 12.25f, 15, ink);
        pen.text(consult->reason, {37, 10, inner, 19.5f}, hint_type, ink);
        pen.paragraph(consult->original, {16, 29.5f, inner, height}, original_type, ink, true);
        const Box box{width - 10 - button, (height - 40) / 2, button, 40};
        pen.fill(box, tint(palette_.inverted), 8);
        pen.text(consult->restored ? accept_text : restore_text, box, strong_type, tint(palette_.inverse), true);
        if (const auto* found = GetFocus() == window_ ? chosen() : nullptr; found && found->part == Part::restore)
            pen.target()->DrawRoundedRectangle({{box.x - 3, box.y - 3, box.x + box.w + 3, box.y + box.h + 3}, 10, 10}, pen.brush(ink).Get(), 2);
    });
    if (consulted && consult_) {
        // Posições dentro do balão, com a margem da sombra.
        const auto spot = [&](float left, float up, float w, float h) {
            return RECT{std::lround((40 + left) * s), std::lround((40 + up) * s), std::lround((40 + left + w) * s), std::lround((40 + up + h) * s)};
        };
        consult_->solid = spot(0, 0, width, height);
        consult_->press = spot(width - 10 - button, (height - 40) / 2, button, 40);
    }
    warn(now());
    trail();
    animate();
}
void EditorWindow::drop_bubble(Bubble& bubble, bool slowly) {
    if (!IsWindowVisible(bubble.window)) return;
    if (!slowly || !motion_ || frozen_ || !options_.screen) {
        ShowWindow(bubble.window, SW_HIDE);
        bubble.seen.set(1);
        return;
    }
    // Some com o último desenho, porque a cena dele já pode ter mudado. O mouse passa por ele.
    if (bubble.seen.goal() > .5f) bubble.seen.go(0, now(), fade_time, Ease::smooth);
    bubble.solid = bubble.press = bubble.other = {};
}
void EditorWindow::fade_bubbles(double time) {
    for (auto* bubble : {consult_.get(), menu_.get()}) {
        if (!bubble || !IsWindowVisible(bubble->window)) continue;
        const bool gone = bubble->seen.goal() < .5f && bubble->seen.resting(time);
        if (gone) ShowWindow(bubble->window, SW_HIDE);
        else bubble->surface.veil(bubble->seen.at(time));
        if (gone) bubble->seen.set(1);
    }
}
// As notas presas ao canto da janela vão com ele enquanto ela muda de tamanho.
void EditorWindow::trail() {
    if (frozen_ || !heard_ || !remark_ || !IsWindowVisible(heard_->window)) return;
    RECT r{};
    GetWindowRect(window_, &r);
    const auto& home = heard_->rect;
    const LONG x = home.left + (sliding_ ? r.left - to_.left : 0), y = home.top + (!sliding_ ? 0 : heard_->above ? r.top - to_.top : r.bottom - to_.bottom);
    SetWindowPos(heard_->window, nullptr, x, y, 0, 0, SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
}
HWND EditorWindow::warned() const { return warn_ && warning_.goal() > .5f && IsWindowVisible(warn_->window) ? warn_->window : nullptr; }
// Falta 1 minuto, embaixo da pequena e com a largura dela. Na grande, quem diz é o cartão.
void EditorWindow::warn(double time) {
    if (frozen_) return;
    const bool visible = IsWindowVisible(window_) != FALSE, wanted = visible && scene_.soon && small_;
    if (!visible) warning_.set(0);
    const float s = unit(), width = (small_ ? layout_ : past_).width;
    const LONG m = std::lround(14 * s), tall = std::lround(66 * s), gap = std::lround(12 * s);
    RECT r{};
    GetWindowRect(window_, &r);
    if (wanted && warning_.goal() < .5f) {
        if (!warn_) {
            warn_ = std::make_unique<Bubble>(kit_);
            if (!warn_->create(window_, options_.screen)) { warn_.reset(); return; }
            SetWindowTextW(warn_->window, soon_title);
        }
        const auto area = work();
        const bool under = to_.bottom + gap + tall <= area.bottom, high = to_.top - gap - tall >= area.top;
        // Decidido uma vez. Ela não troca de lado enquanto some.
        if (warning_.at(time) <= 0) warning_under_ = under && !(high && raised_);
        warned_ = time;
        if (motion_) warning_.go(1, time, .4);
        else warning_.set(1);
    } else if (!wanted && warning_.goal() > .5f) {
        if (motion_) warning_.go(0, time, .3, Ease::smooth);
        else warning_.set(0);
    }
    if (!warn_) return;
    const float seen = warning_.at(time);
    if (!wanted && seen <= 0) {
        if (IsWindowVisible(warn_->window)) ShowWindow(warn_->window, SW_HIDE);
        return;
    }
    const float drawn = static_cast<float>(motion_ ? spring((time - warned_ - .15) / 1.1) : 1);
    warn_->paint = [this, width, drawn](ID2D1DeviceContext* target) {
        target->Clear(D2D1_COLOR_F{});
        target->SetTextAntialiasMode(D2D1_TEXT_ANTIALIAS_MODE_GRAYSCALE);
        target->SetTransform(D2D1::Matrix3x2F(unit(), 0, 0, unit(), 14 * unit(), 14 * unit()));
        Pen pen(kit_, target);
        paint_note(pen, soon_note(), width, drawn);
    };
    const LONG rise = wanted ? std::lround(14 * (1 - seen) * s) : 0, top_at = warning_under_ ? r.bottom + gap - rise : r.top - gap - tall + rise;
    warn_->rect = {r.left - m, top_at - m, r.left + std::lround(width * s) + m, top_at + tall + m};
    warn_->solid = {m, m, m + std::lround(width * s), m + tall};
    const auto& at = warn_->rect;
    const bool fresh = !IsWindowVisible(warn_->window);
    if (options_.screen) {
        if (wanted && (fresh || time - warned_ < 1.35 || !sliding_)) warn_->surface.present(at.right - at.left, at.bottom - at.top, warn_->paint);
        warn_->surface.veil(seen * (1 - pose_.size));
    }
    SetWindowPos(warn_->window, HWND_TOPMOST, at.left, at.top, at.right - at.left, at.bottom - at.top, SWP_NOACTIVATE | SWP_SHOWWINDOW);
}

void EditorWindow::depart() {
    if (!options_.screen || broken_ || !motion_ || !IsWindowVisible(window_)) return;
    if (!ghost_) {
        ghost_ = std::make_unique<Bubble>(kit_);
        if (!ghost_->create(window_, true)) { ghost_.reset(); return; }
        const DWORD round = DWMWCP_ROUND;
        const BOOL still_window = TRUE;
        DwmSetWindowAttribute(ghost_->window, DWMWA_WINDOW_CORNER_PREFERENCE, &round, sizeof(round));
        DwmSetWindowAttribute(ghost_->window, DWMWA_TRANSITIONS_FORCEDISABLED, &still_window, sizeof(still_window));
    }
    auto& r = ghost_->rect;
    GetWindowRect(window_, &r);
    // Sem o fundo do Windows atrás, a cópia é opaca.
    const bool through = std::exchange(translucent_, false);
    const bool made = ghost_->surface.present(r.right - r.left, r.bottom - r.top, [&](ID2D1DeviceContext* target) { paint(target, now()); });
    translucent_ = through;
    layer_.Reset();
    owner_ = nullptr;
    if (!made) return;
    ghosting_ = true;
    ghosted_ = now();
    ghost_->surface.veil(1);
    SetWindowPos(ghost_->window, HWND_TOPMOST, r.left, r.top, r.right - r.left, r.bottom - r.top, SWP_NOACTIVATE | SWP_SHOWWINDOW);
    SetTimer(window_, ghost_timer, 15, nullptr);
}
void EditorWindow::tick_ghost(bool over) {
    if (!ghosting_) return;
    const double part = (now() - ghosted_) / ghost_time;
    if (over || part >= 1) {
        ghosting_ = false;
        KillTimer(window_, ghost_timer);
        ShowWindow(ghost_->window, SW_HIDE);
        // O texto não fica na memória da placa.
        for (int i = 0; i < 3; ++i) ghost_->surface.present(1, 1, [](ID2D1DeviceContext* target) { target->Clear(D2D1_COLOR_F{}); });
        return;
    }
    const auto& r = ghost_->rect;
    const LONG tall = r.bottom - r.top, now_tall = std::lround(tall * (1 - .45 * part)), cut = (tall - now_tall) / 2;
    ghost_->surface.veil(static_cast<float>(1 - part), static_cast<float>(-cut));
    SetWindowPos(ghost_->window, nullptr, r.left, r.top + cut, r.right - r.left, now_tall, SWP_NOZORDER | SWP_NOACTIVATE);
}

// Uma confirmação com o texto ainda a caminho não muda. O balão mostra o que vale na próxima.
void EditorWindow::paint_menu(Pen& pen, float seen) {
    const auto& p = palette_;
    const float tall = menu_height();
    const Box body{0, 0, menu_width, tall};
    // Nasce de baixo, encostado no botão.
    pen.target()->PushAxisAlignedClip({-menu_margin, seen < 1 ? tall * .6f * (1 - seen) : -menu_margin, menu_width + menu_margin, tall + menu_margin}, D2D1_ANTIALIAS_MODE_PER_PRIMITIVE);
    pen.shadow(body, 14, 0, 16, 44, {10 / 255.f, 20 / 255.f, 40 / 255.f, .34f * seen});
    pen.fill({-1, -1, menu_width + 2, tall + 2}, p.contrast ? tint(p.ink) : D2D1_COLOR_F{120 / 255.f, 130 / 255.f, 145 / 255.f, .28f * seen}, 15);
    pen.fill(body, tint(p.solid, seen), 14);
    const auto ink = [&](COLORREF color) { return tint(color, seen); };
    const float said = std::ceil(pen.text(scene_.keys[1] + L" em ", {18, 14, 200, 19.5f}, hint_type, ink(p.dim)) + 3.5f);
    pen.text(place_name(), {18 + said, 14, menu_width - 36 - said, 19.5f}, {Face::strong, 13}, ink(p.ink));
    const auto* found = GetFocus() == window_ ? chosen() : nullptr;
    const auto ring = [&](int index, const Box& box, float round) {
        if (found && found->part == Part::choice && found->index == index)
            pen.target()->DrawRoundedRectangle({box.rect(), round, round}, pen.brush(ink(p.contrast ? p.ink : p.blue)).Get(), 2);
    };
    const auto* blocked = unsendable(scene_.aim);
    for (int i = 0; i < choice_rows; ++i) {
        const auto& choice = choices[i];
        const float y = menu_head + i * menu_row;
        const bool on = scene_.aim.kept.act == choice.act, ready = offered(i);
        const auto shade = [&](COLORREF color) { return ink(ready ? color : p.dim); };
        if (row_ == i) pen.fill({6, y, menu_width - 12, menu_row}, ink(p.button), 10);
        pen.icon(choice.glyph, 18, y + 18, 20, shade(on && choice.act == Act::send ? p.attention : p.ink));
        pen.text(choice.title, {50, y + 8, 270, 22.5f}, button_type, shade(p.ink));
        pen.text(ready ? choice.detail : blocked, {50, y + 30.5f, ready ? 270.f : menu_width - 62, 17.55f}, hint_type, ink(p.dim));
        if (on) pen.icon(Glyph::check, menu_width - 38, y + 18, 20, ink(p.blue));
        ring(i, {8, y + 2, menu_width - 16, menu_row - 4}, 9);
    }
    if (keyed()) {
        float x = 44;
        const float y = menu_head + choice_rows * menu_row + 2;
        for (int i = 0; i < static_cast<int>(std::size(send_keys)); ++i) {
            const auto* name = key_name(send_keys[i]);
            const bool on = scene_.aim.kept.key == send_keys[i];
            const Box box{x, y, 20 + kit_.width(name, hint_type), 32};
            pen.fill(box, ink(on ? p.inverse : p.button), 8);
            if (row_ == choice_rows + i && !on) pen.fill(box, ink(p.button), 8);
            pen.text(name, box, on ? Type{Face::strong, 13} : hint_type, ink(on ? p.inverted : p.ink), true);
            ring(choice_rows + i, {box.x - 3, box.y - 3, box.w + 6, box.h + 6}, 11);
            x += box.w + 4;
        }
    }
    const float foot = tall - menu_foot + 4;
    pen.fill({18, foot, menu_width - 36, 1}, ink(p.line));
    pen.text(scene_.aim.lasting ? scene_.aim.site.name.empty() ? L"Fica guardado para este programa." : L"Fica guardado para este site." : L"Não deu para guardar. Vale até o Enuncy fechar.",
        {18, foot + 9, menu_width - 36, 18.2f}, scene_.aim.lasting ? hint_type : Type{Face::strong, 13}, ink(scene_.aim.lasting ? p.dim : p.attention));
    pen.target()->PopAxisAlignedClip();
}
void EditorWindow::point_menu(UINT message, POINT point) {
    std::optional<int> at;
    for (int i = 0; i < choice_count; ++i) if (offered(i) && PtInRect(&rows_[i], point)) at = i;
    if (message == WM_LBUTTONDOWN) row_down_ = at;
    if (at != row_) {
        row_ = at;
        bubbles(true);
    }
    if (message == WM_LBUTTONUP && std::exchange(row_down_, {}) == at && at) choose_row(*at);
}
void EditorWindow::choose_row(int row) {
    if (!choosing() || !offered(row)) return;
    // Por cópia, porque a cena muda no meio do caminho.
    const auto at = scene_.aim;
    const auto wish = row < choice_rows ? Wish{choices[row].act, at.kept.act == Act::send ? at.kept.key : SendKey::enter} : Wish{Act::send, send_keys[row - choice_rows]};
    const std::wstring said = wish.act == Act::copy ? L"Vai copiar em " : wish.act == Act::insert ? L"Vai inserir em " : L"Vai inserir e enviar com " + std::wstring(key_name(wish.key)) + L" em ";
    root_->tell((said + place_of(at)).c_str());
    // Depois de escolher enviar, ainda falta mostrar a tecla.
    if (row >= choice_rows || wish.act != Act::send) unfurl(false);
    if (choose) choose(at, wish);
    if (scene_.aim.program == at.program && scene_.aim.site == at.site && scene_.aim.kept == wish && scene_.aim.wanted != wish && scene_.aim.lasting) tell(L"Vale a partir da próxima confirmação");
}
bool EditorWindow::offered(int choice) const {
    return choice < choice_rows ? choices[choice].act != Act::send || !unsendable(scene_.aim) : choice < choice_count && keyed();
}
float EditorWindow::menu_height() const { return menu_head + choice_rows * menu_row + (keyed() ? menu_keys : 0) + menu_foot; }
void EditorWindow::unfurl(bool open) {
    if (menu_open_ == open || (open && (!selectable() || !IsWindowVisible(window_)))) return;
    const bool ours = GetFocus() == window_;
    if (open) {
        consult({});
        fold(false);
        back_ = at_;
        unfurled_ = now();
        // Só conta o clique de agora em diante.
        GetAsyncKeyState(VK_LBUTTON);
        SetTimer(window_, menu_timer, 15, nullptr);
    }
    row_.reset();
    row_down_.reset();
    menu_open_ = open;
    adopt(scene_, true);
    if (open && ours)
        for (int i = 0; i < choice_rows; ++i)
            // Um envio que não vale ali começa em inserir, que é o que vai acontecer.
            if (choices[i].act == (scene_.aim.kept.act == Act::send && !keyed() ? Act::insert : scene_.aim.kept.act)) focus(Hit{{}, Part::choice, true, i}.key());
    if (UiaClientsAreListening() && layout_.aim) {
        ComPtr<IRawElementProviderFragment> element;
        ComPtr<IRawElementProviderSimple> simple;
        root_->give(Hit{{}, Part::aim, true, 0}.key(), &element);
        VARIANT before, after;
        VariantInit(&before);
        VariantInit(&after);
        before.vt = after.vt = VT_I4;
        before.lVal = open ? ExpandCollapseState_Collapsed : ExpandCollapseState_Expanded;
        after.lVal = open ? ExpandCollapseState_Expanded : ExpandCollapseState_Collapsed;
        if (SUCCEEDED(element.As(&simple))) UiaRaiseAutomationPropertyChangedEvent(simple.Get(), UIA_ExpandCollapseExpandCollapseStatePropertyId, before, after);
    }
    bubbles(IsWindowVisible(window_) != FALSE);
    InvalidateRect(window_, nullptr, FALSE);
    animate();
}
HWND EditorWindow::selection(Act act, POINT* point, std::optional<SendKey> key) const {
    if (!choosing() || !menu_ || !IsWindowVisible(menu_->window)) return nullptr;
    for (int i = 0; point && i < choice_count; ++i)
        if (i < choice_rows ? !key && choices[i].act == act : key == send_keys[i - choice_rows]) *point = {(rows_[i].left + rows_[i].right) / 2, (rows_[i].top + rows_[i].bottom) / 2};
    return menu_->window;
}
POINT EditorWindow::destination() const {
    const auto& box = layout_.aim;
    return box ? POINT{std::lround((box.x + box.w / 2) * unit()), std::lround((box.y + box.h / 2) * unit()) + shift_} : POINT{-1, -1};
}

std::wstring EditorWindow::status() const { return label(scene_); }
std::vector<EditorWindow::Shot> EditorWindow::still(const Scene& scene, std::vector<float> history, double time) {
    frozen_ = true;
    small_ = look_.compact;
    coming_.set(1);
    going_.set(0);
    history_ = std::move(history);
    settle_ = scene.mood == Mood::recording || scene.mood == Mood::opening || history_.size() <= 4 ? 0.f : 1.f;
    level_ = scene.level;
    swing_ = scene.mood == Mood::recording ? .05f + level_ : scene.mood == Mood::opening ? .05f : 0.f;
    adopt(scene, false);
    remark_ = scene.heard;
    bubbles(true);
    std::vector<Shot> shots(1);
    shots[0].at = {to_.left, to_.top};
    const auto draw = [&](Surface& surface, const RECT& r, Image& image, auto paint) { return surface.picture(r.right - r.left, r.bottom - r.top, image, paint); };
    if (!draw(surface_, to_, shots[0].image, [&](ID2D1DeviceContext* target) { paint(target, time); })) shots.clear();
    for (const auto& [bubble, wanted] : {std::pair(note_.get(), scene.note && !compact()), std::pair(heard_.get(), remark_ && !scene.note), std::pair(consult_.get(), scene.consult.has_value()), std::pair(menu_.get(), choosing())}) {
        if (!bubble || !wanted || shots.empty()) continue;
        Shot shot{{}, {bubble->rect.left, bubble->rect.top}};
        if (draw(bubble->surface, bubble->rect, shot.image, bubble->paint)) shots.push_back(std::move(shot));
    }
    layer_.Reset();
    owner_ = nullptr;
    frozen_ = false;
    return shots;
}
POINT EditorWindow::middle(Command command) const {
    const auto part = command == Command::main ? Part::main : command == Command::confirm ? Part::confirm : command == Command::none ? Part::mini : command == Command::move ? Part::move : Part::card;
    POINT point{-1, -1};
    for (const auto& h : layout_.hits)
        if (h.part == part) {
            // Um botão que está andando é clicado onde está.
            const auto box = part == Part::main || part == Part::confirm || part == Part::mini ? now_at(h) : h.box;
            point = {std::lround((box.x + box.w / 2) * unit()), std::lround((box.y + box.h / 2) * unit())};
        }
    return point;
}

const EditorWindow::Hit* EditorWindow::hit(POINT point) const {
    const float x = point.x / unit(), y = (point.y - shift_) / unit(), flat = point.y / unit();
    // A lista aberta cobre o que está embaixo dela.
    const bool covered = layout_.panel && layout_.panel.contains(x, y);
    // O botão que anda fica por cima do que ainda chega.
    if (sliding_ && !covered)
        for (const auto& h : layout_.hits) if ((h.part == Part::main || h.part == Part::confirm || h.part == Part::note || h.part == Part::mini) && now_at(h).contains(x, flat)) return &h;
    for (const auto& h : layout_.hits) {
        if (sliding_ && (h.part == Part::main || h.part == Part::confirm || h.part == Part::note || h.part == Part::mini)) continue;
        const bool draft = h.part == Part::open || h.part == Part::drop;
        if ((draft || !covered) && h.part != Part::restore && h.part != Part::choice && h.part != Part::guide && h.box.contains(x, y)) return &h;
    }
    return nullptr;
}

std::optional<Id> EditorWindow::marked(POINT point) {
    const float x = point.x / unit(), y = (point.y - shift_) / unit();
    if (compact() || live() || scene_.fleeting || layout_.panel.contains(x, y) || !layout_.scroll.contains(x, y)) return {};
    if (scene_.marks.empty()) return {};
    box_.look();
    const float across = static_cast<float>(point.x), down = static_cast<float>(point.y - shift_), s = unit();
    for (const auto& mark : scene_.marks)
        for (const auto& [left, right, base] : box_.pieces(static_cast<LONG>(mark.range.begin), static_cast<LONG>(mark.range.end)))
            if (mark.id && across >= left && across < right && down >= base - 21.6f * s && down < base + 10 * s) return mark.id;
    return {};
}
void EditorWindow::linger(bool on) {
    if (on == lingering_) return;
    lingering_ = on;
    if (on) SetTimer(window_, consult_timer, consult_stay, nullptr);
    else KillTimer(window_, consult_timer);
}
// Completa a cena com o destaque em consulta, enquanto ele existir.
void EditorWindow::answer(Scene& scene) {
    const auto find = [&](std::optional<Id> id) {
        return std::find_if(scene.marks.begin(), scene.marks.end(), [&](const Underline& m) { return id && m.id == *id; });
    };
    if (const auto now = find(returning_); returning_) {
        const auto before = std::find_if(scene_.marks.begin(), scene_.marks.end(), [&](const Underline& m) { return m.id == *returning_; });
        if (now == scene.marks.end() || before == scene_.marks.end() || now->restored != before->restored) {
            if (now != scene.marks.end()) root_->tell(now->restored ? L"Original restaurado. Ctrl+Z desfaz" : L"Sugestão de volta. Ctrl+Z desfaz");
            returning_.reset();
            // A consulta cumpriu o papel. O mesmo trecho pode ser consultado de novo.
            asked_.reset();
            keyed_ = false;
            linger(false);
        }
    }
    if (!asked_) return;
    const auto mark = find(asked_);
    if (mark == scene.marks.end() || scene.mood == Mood::recording || scene.mood == Mood::opening || scene.fleeting || scene.rest) {
        asked_.reset();
        keyed_ = false;
        return;
    }
    scene.consult = Consult{static_cast<std::size_t>(mark - scene.marks.begin()), mark->reason, mark->restored ? mark->suggestion : mark->original, mark->restored};
}
void EditorWindow::consult(std::optional<Id> id, bool keys) {
    linger(false);
    if (asked_ == id && keyed_ == keys) return;
    asked_ = id;
    keyed_ = id && keys;
    held_ = false;
    returning_.reset();
    auto scene = scene_;
    scene.consult.reset();
    answer(scene);
    adopt(scene, true);
    bubbles(IsWindowVisible(window_) != FALSE);
    InvalidateRect(window_, nullptr, FALSE);
}
void EditorWindow::next(bool back) {
    const auto& marks = scene_.marks;
    if (marks.empty() || compact() || live()) return;
    const auto now = std::find_if(marks.begin(), marks.end(), [&](const Underline& m) { return asked_ && m.id == *asked_; }) - marks.begin();
    const auto size = static_cast<std::ptrdiff_t>(marks.size());
    const auto at = now == size ? (back ? size - 1 : 0) : (now + (back ? size - 1 : 1)) % size;
    const auto mark = marks[at];
    POINTL point{};
    box_.send(EM_POSFROMCHAR, reinterpret_cast<WPARAM>(&point), static_cast<LPARAM>(mark.range.begin));
    const auto& area = box_.area();
    const auto line = std::lround(32 * unit());
    if (point.y < area.top || point.y + line > area.bottom) box_.scroll(box_.scroll() + point.y - area.top - std::lround(40 * unit()));
    consult(mark.id, true);
    root_->tell((std::to_wstring(at + 1) + L" de " + std::to_wstring(size) + L". " + mark.reason + L". No texto: " +
        scene_.text.substr(mark.range.begin, mark.range.end - mark.range.begin) + (mark.restored ? L". Sugestão: " + mark.suggestion : L". Você falou: " + mark.original)).c_str());
}
void EditorWindow::restore() {
    if (!asked_ || !scene_.editable || !manage) return;
    returning_ = asked_;
    manage(Command::restore, *asked_, scene_.generation);
}
HWND EditorWindow::consultation(POINT* button) const {
    if (!scene_.consult || !consult_ || !IsWindowVisible(consult_->window)) return nullptr;
    const auto& r = consult_->press;
    if (button) *button = {(r.left + r.right) / 2, (r.top + r.bottom) / 2};
    return consult_->window;
}
POINT EditorWindow::middle(std::size_t mark) {
    if (mark >= scene_.marks.size()) return {-1, -1};
    const auto& range = scene_.marks[mark].range;
    box_.look();
    const auto pieces = box_.pieces(static_cast<LONG>(range.begin), static_cast<LONG>(range.end));
    if (pieces.empty()) return {-1, -1};
    return {std::lround((pieces[0].left + pieces[0].right) / 2), std::lround(pieces[0].base - 6 * unit()) + shift_};
}
POINT EditorWindow::counter() const {
    const auto& box = layout_.corrections;
    return {std::lround((box.x + box.w / 2) * unit()), std::lround((box.y + box.h / 2) * unit())};
}
POINT EditorWindow::timeline(float ratio) const {
    const auto& box = layout_.wave;
    return {std::lround((24 + ratio * (box.w - 48)) * unit()), std::lround((box.y + box.h / 2) * unit()) + shift_};
}

POINT EditorWindow::middle(Command command, std::size_t draft) const {
    const auto part = command == Command::open ? Part::open : Part::drop;
    for (const auto& h : layout_.hits)
        if (h.part == part && h.index == static_cast<int>(draft)) return {std::lround((h.box.x + h.box.w / 2) * unit()), std::lround((h.box.y + h.box.h / 2) * unit())};
    return {-1, -1};
}

// Liga um ponto da linha do tempo à palavra. É uma estimativa pela posição no texto, como no protótipo.
std::optional<EditorWindow::Spot> EditorWindow::word(float ratio) const {
    const auto heard = voiced();
    const auto total = static_cast<LONG>(heard.size());
    if (!total) return {};
    LONG at = std::clamp(static_cast<LONG>(ratio * total), 0L, total - 1);
    while (at > 0 && blank(scene_.text[heard[at]])) --at;
    if (blank(scene_.text[heard[at]])) return {};
    return word(heard, at);
}
// Posições do texto que têm lugar na linha do tempo. Uma palavra só digitada sai com o espaço que vem depois dela.
std::vector<LONG> EditorWindow::voiced() const {
    const auto& text = scene_.text;
    const auto size = static_cast<LONG>(text.size());
    std::vector<LONG> list;
    list.reserve(size);
    auto part = scene_.spoken.begin();
    for (LONG at = 0; at < size;) {
        const auto begin = at;
        while (at < size && !blank(text[at])) ++at;
        const auto end = at;
        while (at < size && blank(text[at])) ++at;
        while (part != scene_.spoken.end() && part->end <= static_cast<std::size_t>(begin)) ++part;
        if (begin == end ? !list.empty() : part != scene_.spoken.end() && part->begin < static_cast<std::size_t>(end))
            for (LONG i = begin; i < at; ++i) list.push_back(i);
    }
    return list;
}
EditorWindow::Spot EditorWindow::word(const std::vector<LONG>& heard, LONG at) const {
    const auto& text = scene_.text;
    const auto size = static_cast<LONG>(text.size());
    LONG begin = heard[at], end = begin;
    while (begin > 0 && !blank(text[begin - 1])) --begin;
    while (end < size && !blank(text[end])) ++end;
    const auto total = static_cast<float>(heard.size()), first = static_cast<float>(at - (heard[at] - begin)), length = static_cast<float>(end - begin);
    return {begin, end, (first + length / 2) / total, length / total};
}
void EditorWindow::hover(POINT point, bool inside) {
    const auto before = over_ ? static_cast<int>(over_->part) * 16 + over_->index : -1;
    const auto old = spot_;
    inside_ = inside;
    over_.reset();
    spot_.reset();
    tip_ = false;
    if (inside) {
        if (const auto* found = hit(point); found && found->enabled) over_ = *found;
        const float x = point.x / unit(), y = (point.y - shift_) / unit();
        const bool settled = !layout_.panel.contains(x, y) && !live() && scene_.mood != Mood::transcribing && history_.size() > 4 && !compact();
        if (settled && !over_ && layout_.wave.contains(x, y)) {
            spot_ = word(std::clamp((x - 24) / (layout_.wave.w - 48), 0.f, 1.f));
            tip_ = spot_.has_value();
        } else if (settled && !over_ && layout_.scroll.contains(x, y)) {
            const auto at = box_.character({point.x, point.y - shift_});
            const auto heard = voiced();
            const auto found = std::ranges::lower_bound(heard, at);
            if (found != heard.end() && *found == at && !blank(scene_.text[at])) spot_ = word(heard, static_cast<LONG>(found - heard.begin()));
        }
    }
    // Apontar um destaque mostra o original. Sair dele dá tempo de chegar ao balão.
    // Com o mouse parado, nada abre nem troca, mesmo que o texto ande embaixo dele.
    if (!selecting_ && !grip_ && (!inside || point.x != pointed_.x || point.y != pointed_.y)) {
        const auto mark = inside && !over_ ? marked(point) : std::nullopt;
        if (std::exchange(hovered_, mark) != mark && mark) consult(mark);
        if (asked_ && !keyed_) linger(mark != asked_);
        pointed_ = point;
    }
    const auto after = over_ ? static_cast<int>(over_->part) * 16 + over_->index : -1;
    const bool lit = old.has_value() != spot_.has_value() || (old && spot_ && old->begin != spot_->begin);
    if (lit) {
        stale_ = true;
        if (tip_) {
            // A palavra apontada fica à vista.
            POINTL place_at{};
            box_.send(EM_POSFROMCHAR, reinterpret_cast<WPARAM>(&place_at), spot_->begin);
            const auto& area = box_.area();
            const auto line = std::lround(32 * unit());
            if (place_at.y < area.top || place_at.y + line > area.bottom) box_.scroll(box_.scroll() + place_at.y - area.top - std::lround(40 * unit()));
        }
    }
    if (lit || before != after) InvalidateRect(window_, nullptr, FALSE);
    animate();
}

void EditorWindow::toggle() {
    consult({});
    unfurl(false);
    resize(!small_);
    look_.compact = small_;
    if (small_) shrunk_ = scene_.dictation;
    else shrunk_.reset();
    adopt(scene_, true);
    bubbles(true);
    InvalidateRect(window_, nullptr, FALSE);
    animate();
    if (keep) keep(look_);
}
// Por cópia, porque o pedido pode refazer a lista de botões no meio do caminho.
void EditorWindow::press(const Hit found) {
    const auto send = [&](Command command) { if (ask && command != Command::none) ask(command, scene_.generation); };
    const auto send_draft = [&](Command command) {
        const auto index = static_cast<std::size_t>(found.index);
        if (manage && index < scene_.drafts.size()) manage(command, scene_.drafts[index].id, scene_.generation);
    };
    if (found.part == Part::main || found.part == Part::confirm) fold(false);
    if (found.part != Part::aim && found.part != Part::choice) unfurl(false);
    switch (found.part) {
    case Part::open: {
        const bool open = listing();
        send_draft(Command::open);
        if (open) fold(false);
        break;
    }
    case Part::drop: send_draft(Command::drop); break;
    case Part::main: send(Command::main); break;
    case Part::confirm: send(Command::confirm); break;
    case Part::card:
        // Sem a cópia, o aviso continua.
        if (scene_.card && (scene_.card->command != Command::copy || copy({0, scene_.text.size()}))) send(scene_.card->command);
        break;
    case Part::mini: case Part::alert:
        // Com o resultado à vista não há texto na janela. Mostrar é reabrir.
        if (const auto closed = parked_; closed && scene_.mood == Mood::done) {
            toggle();
            hide();
            if (manage) manage(Command::reopen, closed, 0);
        } else toggle();
        break;
    case Part::note:
        // O mesmo pedido do aviso da grande. O texto volta em uma janela que se abre de novo.
        if (const auto closed = parked_; closed && scene_.mood == Mood::done && scene_.note) {
            const auto command = scene_.note->command;
            replied_ = now();
            hide();
            if (manage) manage(command, closed, 0);
        }
        break;
    case Part::move: if (manage) manage(Command::move, 0, scene_.generation); break;
    case Part::aim: unfurl(!menu_open_); break;
    case Part::choice: choose_row(found.index); break;
    case Part::next: next(false); break;
    case Part::restore: restore(); break;
    case Part::guide:
        if (remark_) {
            const auto command = remark_->command;
            // O balão pode estar chamando esta função, então só some depois.
            noted_ = now() - remark_stay;
            send(command);
        }
        break;
    case Part::tool:
        if (found.index == 0) send(Command::rules);
        else if (found.index == 6) send(Command::voice);
        else if (found.index == 1) send(Command::undo);
        else if (found.index == 2) send(Command::redo);
        else if (found.index == 3) copy({0, scene_.text.size()});
        else if (found.index == 4) { fold(false); if (manage) manage(Command::add, 0, scene_.generation); }
        else if (found.index == 5) fold(!panel_);
        break;
    default: break;
    }
}

void EditorWindow::enter() {
    if (!IsWindowVisible(window_) || scene_.fleeting) return;
    if (compact()) toggle();
    focus({});
}
void EditorWindow::focus(std::optional<int> key) {
    if (const auto front = options_.front(); front != window_ && IsWindowVisible(window_)) {
        // Ajustar o botão com a janela atrás não pode trazê-la para a frente.
        if (at_ && !key && GetFocus() != window_) { at_.reset(); return; }
        origin_ = front;
        owner_process_ = 0;
        GetWindowThreadProcessId(front, &owner_process_);
        options_.raise(window_);
    }
    at_ = key;
    if (GetFocus() != window_) SetFocus(window_);
    // Com o foco em um botão, o texto não pode dizer ao leitor de tela que ainda está com ele.
    else box_.send(at_ ? WM_KILLFOCUS : WM_SETFOCUS);
    box_.focus(!at_);
    if (UiaClientsAreListening()) {
        ComPtr<IRawElementProviderFragment> element;
        ComPtr<IRawElementProviderSimple> simple;
        if (SUCCEEDED(root_->give(at_.value_or(0), &element)) && element && SUCCEEDED(element.As(&simple)))
            UiaRaiseAutomationEvent(simple.Get(), UIA_AutomationFocusChangedEventId);
    }
    stale_ = true;
    InvalidateRect(window_, nullptr, FALSE);
    animate();
}
void EditorWindow::leave() {
    const auto back = std::exchange(origin_, nullptr);
    if (options_.front() != window_ || !back) return;
    DWORD process = 0;
    // O número de uma janela fechada pode ser reaproveitado por outro programa.
    if (IsWindowVisible(back) && !IsIconic(back) && GetWindowThreadProcessId(back, &process) && process == owner_process_) options_.raise(back);
}
bool EditorWindow::dismiss() {
    if (menu_open_) {
        unfurl(false);
        return true;
    }
    if (!scene_.consult) {
        if (!panel_ || compact()) return false;
        fold(false);
        return true;
    }
    if (asked_) { consult({}); return true; }
    closed_ = std::exchange(scene_.consult, std::nullopt);
    stale_ = true;
    bubbles(IsWindowVisible(window_) != FALSE);
    InvalidateRect(window_, nullptr, FALSE);
    return true;
}

void EditorWindow::settle() {
    if (settling_ || !root_ || scene_.rest) return;
    settling_ = true;
    if (const auto change = box_.take()) {
        const auto range = to_document(scene_, {static_cast<std::size_t>(change->begin), static_cast<std::size_t>(change->end)});
        if (!scene_.editable || !edit || !edit(range, change->text, true)) {
            // O rascunho não aceitou. A tela volta ao que ele tem.
            box_.text(scene_.text);
            box_.dim(dimmed_);
            box_.select(static_cast<LONG>(scene_.selection.begin), static_cast<LONG>(scene_.selection.end), true);
            stale_ = true;
        }
        // Quem voltou a escrever saiu da consulta, e o próximo Enter é do texto.
        if (keyed_) consult({});
    }
    const auto at = box_.selection();
    if (const Range now{static_cast<std::size_t>(at.cpMin), static_cast<std::size_t>(at.cpMax)}; now != scene_.selection) {
        scene_.selection = now;
        if (keyed_) consult({});
        if (pick) pick(to_document(scene_, now));
    }
    settling_ = false;
    if (box_.dirty || stale_) InvalidateRect(window_, nullptr, FALSE);
}
bool EditorWindow::put(std::wstring_view value, bool typed) {
    settle();
    const auto at = box_.selection();
    return scene_.editable && edit && edit(to_document(scene_, {static_cast<std::size_t>(at.cpMin), static_cast<std::size_t>(at.cpMax)}), value, typed);
}
bool EditorWindow::copy(Range part) {
    const auto text = excerpt(scene_, part);
    if (!copy_text(window_, text)) {
        // Outro programa pode estar com a área de transferência. Sem aviso, a pessoa colaria o texto antigo.
        if (!text.empty()) tell(L"Não foi possível copiar. Tente de novo");
        return false;
    }
    tell(copied_text);
    return true;
}
void EditorWindow::tell(const std::wstring& text) {
    said_ = text;
    unremark();
    if (!IsWindowVisible(window_)) return;
    copied_ = now();
    report(text);
    bubbles(true);
    InvalidateRect(window_, nullptr, FALSE);
    animate();
}

bool EditorWindow::ahead() const {
    DWORD process = 0;
    const auto front = options_.front();
    return front && GetWindowThreadProcessId(front, &process) && process == GetCurrentProcessId();
}
// O resultado e o que impede ditar. Nunca leva o texto ditado. parting diz que o foco vai voltar ao outro programa, e o Narrador perderia um aviso que chegasse junto.
void EditorWindow::report(const std::wstring& text, bool parting) {
    if (ahead() && !parting) return root_->tell(text.c_str());
    if (reported_.empty()) reported_ = text;
    else if (reported_ != text) reported_ += (reported_.back() == L'.' ? L" " : L". ") + text;
    SetTimer(window_, report_timer, read_wait, nullptr);
}

void EditorWindow::notice(const Note& note) {
    if (!IsWindowVisible(window_)) return;
    root_->tell((note.title + L". " + note.detail).c_str());
    copied_.reset();
    said_.clear();
    remark_ = note;
    noted_ = now();
    measure();
    announce();
    bubbles(true);
    animate();
}
void EditorWindow::unremark() {
    const bool pressed = remark_ && !remark_->button.empty();
    remark_.reset();
    if (!pressed) return;
    if (at_ && chosen() && chosen()->part == Part::guide) at_.reset();
    measure();
    announce();
}
HWND EditorWindow::remarked(POINT* button) const {
    if (!heard_ || !IsWindowVisible(heard_->window)) return nullptr;
    if (button) *button = {(heard_->press.left + heard_->press.right) / 2, (heard_->press.top + heard_->press.bottom) / 2};
    return heard_->window;
}

double EditorWindow::eaten(double time) const {
    // Desfazer devolve o rascunho, então a fala continua na linha.
    if (scene_.act == Act::undo) return 0;
    if (!motion_) return 1;
    // Nas imagens paradas, time já é o tempo de animação.
    return std::clamp((frozen_ ? time : time - put_) / eating(), 0., 1.);
}
double EditorWindow::eating() const { return compact() && !sends(scene_) ? .9 : .65; }
double EditorWindow::parting() const {
    if (away_) return *away_ - put_ + fall_time + (compact() ? small_exit_time + .48 : exit_time + .12);
    return eating() + (compact() && !sends(scene_) ? .3 : .15);
}
// Cada letra espera a onda sair daquele ponto. Copiar vem da direita, então a palavra fica daquele lado.
void EditorWindow::paint_word(Pen& pen, double time) {
    // Um envio só tem palavra depois de a tecla sair.
    if (sends(scene_) && !scene_.sent) return;
    const std::wstring word = label(scene_);
    const bool back = scene_.act == Act::copy;
    const float width = pose_.wave.w, span = std::max(1.f, width - 48);
    float x = back ? width - 18 - kit_.width(word, title_type) : 18;
    const double age = frozen_ ? time : time - (scene_.sent ? away_.value_or(put_) : put_);
    for (std::size_t i = 0; i < word.size(); ++i) {
        const std::wstring letter(1, word[i]);
        const float wide = kit_.width(letter, title_type);
        const double at = std::clamp((x - 24) / span, 0.f, 1.f), wait = scene_.sent ? fall_time + small_exit_time * std::sqrt(std::clamp((x + wide + 6) / width, 0.f, 1.f)) : .9 * (back ? 1 - at : at) / 1.15;
        const auto part = static_cast<float>(motion_ ? ease_out((age - wait) / .5) : 1);
        if (part > 0) pen.text(letter, {x, 0, wide + 4, 56}, title_type, blend(palette_.live, palette_.ink, part, part));
        x += wide;
    }
}

static double stay_of(const Note& note) { return note.attention || !note.other.empty() ? alert_stay : note_stay; }
HWND EditorWindow::farewell() const { return offer_ && IsWindowVisible(offer_->window) ? offer_->window : nullptr; }
std::vector<HWND> EditorWindow::beside() const {
    std::vector<HWND> list;
    for (const auto& one : asides_) if (one && one->note) list.push_back(one->bubble->window);
    std::ranges::sort(list, {}, [](HWND window) { RECT r{}; GetWindowRect(window, &r); return r.top; });
    return list;
}
std::optional<EditorWindow::Shot> EditorWindow::aside_still(HWND window) {
    for (const auto& one : asides_) if (one && one->note && one->bubble->window == window) {
        const auto& r = one->bubble->rect;
        Shot shot{{}, {r.left, r.top}};
        if (one->bubble->surface.picture(r.right - r.left, r.bottom - r.top, shot.image, one->bubble->paint)) return shot;
    }
    return {};
}
void EditorWindow::end_offer() {
    if (!offered_at_) return;
    offered_at_.reset();
    pressed_ = false;
    KillTimer(window_, offer_timer);
    if (offer_) ShowWindow(offer_->window, SW_HIDE);
}
void EditorWindow::after(const Note& note, Id id) {
    if (after_.empty()) after_at_ = std::max(after_at_, now() + after_wait);
    after_.emplace_back(note, id);
    // Sem espaço para a frase inteira ao lado do ditado, o modo pequeno usa a curta.
    if (compact() && !note.brief.empty()) after_.back().first.title = note.brief;
    SetTimer(window_, after_timer, 30, nullptr);
}
void EditorWindow::answered(Id id) {
    std::erase_if(after_, [&](const auto& one) { return one.second == id; });
    for (auto& one : asides_) if (one && one->note && one->id == id) end_aside(*one);
}
// As notas do dicionário vêm logo depois do resultado, que continua à vista. Durante um ditado, nenhuma.
void EditorWindow::follow_on() {
    if (after_.empty()) { KillTimer(window_, after_timer); return; }
    const bool open = IsWindowVisible(window_) && !(parked_ && scene_.mood == Mood::done);
    if (open || later_) {
        // Sem botão, ela só interessa na hora. Depois de outro ditado, não diz mais do que se trata. A entrega que ainda se despede não é outro ditado.
        if (open && !later_) std::erase_if(after_, [](const auto& one) { return one.first.button.empty(); });
        after_at_ = now() + after_wait;
        return;
    }
    if (now() < after_at_) return;
    const auto place = std::ranges::find_if(asides_, [](const auto& one) { return !one || !one->note; });
    if (place == asides_.end()) return;
    auto [note, id] = std::move(after_.front());
    after_.pop_front();
    if (welcome && !welcome(id)) return;
    // Quem não quer ver o aviso ainda ouve pelo leitor de tela.
    if (note.fine && !look_.notes) return root_->tell((note.title + L". " + note.detail).c_str());
    if (!*place) *place = std::make_unique<Aside>();
    if (!raise_aside(**place, std::move(note), id)) return;
    after_at_ = now() + after_next;
    if (appeared) appeared(id);
}
// Logo abaixo do que já está à vista. Sem espaço, ou com o campo ali, a pilha sobe.
LONG EditorWindow::aside_top(LONG height) const {
    const float s = unit();
    const LONG gap = std::lround(8 * s), away = std::lround(12 * s);
    std::vector<RECT> taken;
    const auto body = [](const Bubble& bubble) { auto r = bubble.solid; OffsetRect(&r, bubble.rect.left, bubble.rect.top); return r; };
    if (IsWindowVisible(window_)) taken.push_back(to_);
    const auto windows = taken.size();
    if (offered_at_) taken.push_back(body(*offer_));
    for (const auto& one : asides_) if (one && one->note) taken.push_back(body(*one->bubble));
    const auto slide = [&](LONG y, bool down) {
        for (bool moved = true; std::exchange(moved, false);)
            for (const auto& r : taken) if (y < r.bottom + gap && r.top < y + height + gap) y = down ? r.bottom + gap : r.top - gap - height, moved = true;
        return y;
    };
    const auto fits = [&](LONG y) { return y >= yard_.top && y + height <= yard_.bottom; };
    const LONG below = slide(to_.bottom + away, true), above = slide(to_.top - away - height, false);
    if (raised_ ? !fits(above) && fits(below) : fits(below)) return below;
    // Com a janela do ditado já fora da tela, a pilha sobe encostada no resultado.
    if (!raised_ && !windows && !taken.empty()) if (const LONG y = slide(std::ranges::min(taken, {}, &RECT::top).top - gap - height, false); fits(y)) return y;
    return std::max(yard_.top, above);
}
bool EditorWindow::raise_aside(Aside& at, Note note, Id id) {
    if (!at.bubble) {
        auto made = std::make_unique<Bubble>(kit_);
        made->button = [this, &at](bool down, bool over) {
            if (down) { at.pressed = over; at.second = at.bubble->second; return; }
            if (!std::exchange(at.pressed, false) || !over || at.second != at.bubble->second || !manage || !at.note) return;
            const auto command = at.second ? at.note->second : at.note->command;
            const auto id = at.id;
            end_aside(at);
            manage(command, id, 0);
        };
        if (!made->create(window_, options_.screen)) return false;
        at.bubble = std::move(made);
    }
    const float s = unit();
    if (IsRectEmpty(&yard_)) yard_ = work();
    const float room = note_room(note);
    const LONG w = std::lround(room * s), x = std::max(yard_.left, std::min(to_.left, yard_.right - w)), y = aside_top(std::lround(66 * s));
    // Ela sai de trás da que está acima.
    HWND behind = HWND_TOPMOST;
    LONG nearest = LONG_MIN;
    const auto over = [&](const Bubble& one) { if (one.rect.top < y && one.rect.top > nearest) nearest = one.rect.top, behind = one.window; };
    if (offered_at_) over(*offer_);
    for (const auto& one : asides_) if (one && one->note) over(*one->bubble);
    at.note = std::move(note);
    at.id = id;
    at.room = room;
    at.since = now();
    at.settled = at.pressed = at.second = false;
    shape_note(*at.bubble, *at.note, room, x, y);
    SetWindowTextW(at.bubble->window, at.note->title.c_str());
    root_->tell((at.note->title + L". " + at.note->detail + (at.note->button.empty() ? L"" : at.note->other.empty() ? L". " + at.note->button + L" também fica na bandeja" : L". Responda também pela bandeja")).c_str());
    paint_aside(at);
    SetWindowPos(at.bubble->window, behind, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
    SetTimer(window_, aside_timer, 15, nullptr);
    return true;
}
// Desce de trás do aviso de cima enquanto surge. Quem prefere menos movimento a vê já no lugar.
void EditorWindow::paint_aside(Aside& at) {
    const double age = now() - at.since;
    const double come = motion_ ? spring(age / aside_move) : 1, gone = motion_ ? spring((age - stay_of(*at.note)) / toast_move) : 0;
    const float s = unit(), in = static_cast<float>(come * (1 - gone)), drawn = static_cast<float>(motion_ ? spring((age - .15) / 1.1) : 1);
    at.bubble->paint = [this, &at, in, s, drawn](ID2D1DeviceContext* target) {
        target->Clear(D2D1_COLOR_F{});
        if (!at.note) return;
        target->SetTextAntialiasMode(D2D1_TEXT_ANTIALIAS_MODE_GRAYSCALE);
        target->SetTransform(D2D1::Matrix3x2F(s, 0, 0, s, 14 * s, 14 * s));
        Pen pen(kit_, target);
        pen.fade({0, 0, at.room, 66}, in);
        paint_note(pen, *at.note, at.room, drawn);
        pen.solid();
    };
    const auto& r = at.bubble->rect;
    const LONG rise = std::lround((34 * (1 - come) + 12 * gone) * s);
    if (options_.screen) at.bubble->surface.present(r.right - r.left, r.bottom - r.top, at.bubble->paint);
    SetWindowPos(at.bubble->window, nullptr, r.left, r.top - rise, r.right - r.left, r.bottom - r.top, SWP_NOZORDER | SWP_NOACTIVATE | SWP_SHOWWINDOW);
}
// A janela fica para a próxima: quem termina a nota pode ser o próprio clique nela.
void EditorWindow::end_aside(Aside& at) {
    at.note.reset();
    at.pressed = false;
    ShowWindow(at.bubble->window, SW_HIDE);
}
void EditorWindow::shelve_asides() {
    std::vector<Aside*> list;
    for (auto& one : asides_) if (one && one->note) list.push_back(one.get());
    std::ranges::sort(list, std::greater{}, &Aside::since);
    for (auto* one : list) {
        if (!one->note->fine && !one->note->button.empty() && now() - one->since < stay_of(*one->note)) {
            after_.emplace_front(*one->note, one->id);
            SetTimer(window_, after_timer, 30, nullptr);
        }
        end_aside(*one);
    }
}
void EditorWindow::tick_asides() {
    bool any = false, moving = false;
    POINT p{};
    GetCursorPos(&p);
    for (auto& one : asides_) if (one && one->note) {
        const double age = now() - one->since, stay = stay_of(*one->note);
        // Com o mouse por cima, ela espera. Com outra na fila, não: um mouse esquecido ali a seguraria para sempre.
        if (after_.empty() && age > stay - .1 && age < stay + .05 && WindowFromPoint(p) == one->bubble->window) one->since = now() - stay + .1;
        else if (age > stay + toast_move) { end_aside(*one); continue; }
        any = true;
        if (!one->settled || age > stay - .1) {
            paint_aside(*one);
            one->settled = age > 1.3;
            moving = true;
        }
    }
    if (any) SetTimer(window_, aside_timer, moving ? 15 : 60, nullptr);
    else KillTimer(window_, aside_timer);
}
void EditorWindow::offer(const Scene& scene) {
    if (!scene.closed) { shelve_asides(); return end_offer(); }
    if (scene.closed == offered_) return;
    end_offer();
    offered_ = scene.closed;
    // Quem não quer ver o aviso ainda ouve o resultado pelo leitor de tela.
    if (scene.note && scene.note->fine && !look_.notes) return report(scene.note->title + L". " + scene.note->detail, origin_ != nullptr);
    farewell_ = scene.farewell;
    notice_ = scene.note;
    raise_offer();
}
void EditorWindow::raise_offer() {
    if (!offer_) {
        offer_ = std::make_unique<Bubble>(kit_);
        offer_->button = [this](bool down, bool over) {
            if (down) { pressed_ = over; second_ = offer_->second; return; }
            if (!std::exchange(pressed_, false) || !over || second_ != offer_->second || !manage) return;
            manage(notice_ ? notice_->command : Command::reopen, offered_, 0);
        };
        if (!offer_->create(window_, options_.screen)) { offer_.reset(); return; }
    }
    // No mesmo lugar do aviso curto, a 16 da borda direita e 10 abaixo da janela, que pode já ter saído.
    const float s = unit();
    const float told = kit_.width(farewell_, status_type), again = kit_.width(L"Reabrir", strong_type);
    room_ = 16 + told + 14 + again + 16;
    float tall = 42;
    if (notice_) {
        room_ = note_room(*notice_);
        tall = 66;
    }
    SetWindowTextW(offer_->window, (notice_ ? notice_->title : farewell_).c_str());
    const LONG m = std::lround(14 * s), w = std::lround(room_ * s), h = std::lround(tall * s), g = std::lround((notice_ ? 12 : 10) * s);
    const auto area = work();
    // O resultado de uma entrega fica à esquerda, como as outras notas.
    const LONG x = std::max(area.left, std::min(notice_ ? to_.left : to_.right - std::lround(16 * s) - w, area.right - w));
    // Com o campo logo abaixo, o aviso sobe.
    const bool under = to_.bottom + g + h <= area.bottom, high = to_.top - g - h >= area.top;
    const LONG y = under && !(high && raised_) ? to_.bottom + g : std::max(area.top, to_.top - g - h);
    if (notice_) shape_note(*offer_, *notice_, room_, x, y);
    else {
        offer_->rect = {x - m, y - m, x + w + m, y + h + m};
        offer_->solid = {m, m, m + w, m + h};
        offer_->press = {m + std::lround((16 + told + 7) * s), m, m + w, m + h};
        offer_->other = {};
    }
    offered_at_ = now();
    offer_settled_ = false;
    report(notice_ ? notice_->title + L". " + notice_->detail : farewell_ + L". Dá para reabrir pela bandeja", origin_ != nullptr);
    paint_offer();
    SetTimer(window_, offer_timer, 15, nullptr);
}
// O que pede para olhar o destino fica um pouco mais.
double EditorWindow::staying() const { return notice_ ? stay_of(*notice_) : offer_stay; }
float EditorWindow::note_room(const Note& note) {
    return 68 + std::max(kit_.width(note.title, button_type), kit_.width(note.detail, hint_type)) +
        (note.button.empty() ? 0 : 22 + kit_.width(note.button, button_type)) + (note.other.empty() ? 0 : 22 + kit_.width(note.other, button_type));
}
void EditorWindow::shape_note(Bubble& bubble, const Note& note, float room, LONG x, LONG y) {
    const float s = unit(), far_one = note.other.empty() ? 0 : 18 + kit_.width(note.other, button_type) + 11;
    const LONG m = std::lround(14 * s), w = std::lround(room * s), h = std::lround(66 * s), right = m + w - std::lround(far_one * s);
    bubble.rect = {x - m, y - m, x + w + m, y + h + m};
    bubble.solid = {m, m, m + w, m + h};
    bubble.other = far_one ? RECT{right, m, m + w, m + h} : RECT{};
    bubble.press = note.button.empty() ? RECT{} : RECT{right - std::lround(((far_one ? 11 : 18) + kit_.width(note.button, button_type) + 11) * s), m, right, m + h};
}
void EditorWindow::paint_offer() {
    const double age = now() - *offered_at_;
    const auto in = static_cast<float>(!motion_ ? 1 : spring(age / toast_move) * (1 - spring((age - staying()) / toast_move)));
    const float s = unit();
    offer_->paint = [this, in, s](ID2D1DeviceContext* target) {
        target->Clear(D2D1_COLOR_F{});
        target->SetTextAntialiasMode(D2D1_TEXT_ANTIALIAS_MODE_GRAYSCALE);
        target->SetTransform(D2D1::Matrix3x2F(s, 0, 0, s, 14 * s, 14 * s));
        Pen pen(kit_, target);
        if (notice_) {
            const Box all{0, -12 * (1 - in), room_, 66};
            pen.fade(all, in);
            target->SetTransform(D2D1::Matrix3x2F(s, 0, 0, s, 14 * s, (14 + all.y) * s));
            paint_note(pen, *notice_, room_, static_cast<float>(motion_ ? spring((now() - offered_at_.value_or(0) - .15) / 1.1) : 1));
            pen.solid();
            return;
        }
        const Box box{0, -14 * (1 - in), room_, 42};
        const auto ink = tint(palette_.inverted);
        pen.fade(box, in);
        pen.fill(box, tint(palette_.inverse), 10);
        const float told = pen.text(farewell_, {16, box.y, room_, 42}, status_type, ink), x = 16 + kit_.width(farewell_, status_type) + 14;
        (void)told;
        const float wide = pen.text(L"Reabrir", {x, box.y, room_ - x, 42}, strong_type, ink);
        pen.fill({x, box.y + 30, wide, 1}, ink);
        pen.solid();
    };
    const auto& r = offer_->rect;
    SetWindowPos(offer_->window, HWND_TOPMOST, r.left, r.top, r.right - r.left, r.bottom - r.top, SWP_NOACTIVATE | SWP_SHOWWINDOW);
    if (options_.screen) offer_->surface.present(r.right - r.left, r.bottom - r.top, offer_->paint);
}

std::vector<const EditorWindow::Hit*> EditorWindow::stops(bool all) const {
    std::vector<const Hit*> list;
    for (const auto& h : layout_.hits) if (all || h.enabled) list.push_back(&h);
    return list;
}
const EditorWindow::Hit* EditorWindow::chosen() const {
    if (at_) for (const auto& h : layout_.hits) if (h.key() == *at_ && h.enabled) return &h;
    return nullptr;
}
std::wstring EditorWindow::name(const Hit& hit) const {
    constexpr const wchar_t* tools[]{L"Revisão automática", L"Desfazer", L"Refazer", L"Copiar", L"Novo rascunho", L"Rascunhos", L"Comandos de voz"};
    switch (hit.part) {
    case Part::main: return action(scene_.mood);
    case Part::confirm: return consent(scene_) + (scene_.act == Act::copy || place_name().empty() ? std::wstring() : L" em " + place_name()) +
        (sends(scene_) ? std::wstring(L", com ") + key_name(scene_.aim.wanted.key) : std::wstring());
    case Part::mini: return compact() ? L"Mostrar o texto" : L"Só o indicador";
    case Part::alert: return L"Há um aviso. Abrir para ver";
    case Part::open: case Part::drop: {
        const auto index = static_cast<std::size_t>(hit.index);
        if (index >= scene_.drafts.size()) return L"";
        const auto& entry = scene_.drafts[index];
        if (hit.part == Part::drop) return L"Descartar rascunho: " + entry.title;
        return (index == scene_.draft ? L"Rascunho aberto: " : L"Abrir rascunho: ") + entry.title + (entry.place.empty() ? L"" : L", " + entry.place);
    }
    case Part::card: return scene_.card ? scene_.card->button : L"";
    case Part::move: return std::wstring(move_text) + L" como destino";
    case Part::aim: return aim_text + place_name() + (scene_.aim.kept.act == Act::copy ? L", copiar" : scene_.aim.kept.act == Act::insert ? std::wstring(L", inserir") : std::wstring(L", inserir e enviar com ") + key_name(scene_.aim.kept.key));
    case Part::choice:
        if (hit.index >= choice_rows) return std::wstring(L"Enviar com ") + key_name(send_keys[hit.index - choice_rows]);
        return std::wstring(choices[hit.index].title) + L". " + (hit.enabled ? choices[hit.index].detail : unsendable(scene_.aim) + std::wstring(off_text));
    case Part::tool:
        if (hit.index == 6 && hit.enabled) return tools[6] + std::wstring(scene_.voice ? L", ligados" : L", desligados");
        if (hit.index || !hit.enabled) return tools[hit.index];
        return std::wstring(L"Revisão: ") + mode_name(scene_.mode) + (scene_.mode == Reviewing::direct ? L"" : scene_.review ? L", ligada" : L", suspensa");
    case Part::next: return corrections(corrected(scene_.marks)) + L". Ir para a próxima";
    case Part::guide: return remark_ ? remark_->button : L"";
    case Part::note: return scene_.note ? scene_.note->button : L"";
    case Part::restore: return scene_.consult && scene_.consult->restored ? accept_text : restore_text;
    default: return L"";
    }
}
void EditorWindow::step(bool back) {
    std::vector<std::optional<int>> order;
    // Com a escolha aberta e o foco nela, o Tab não sai para trás do balão.
    if (const auto* now = chosen(); now && now->part == Part::choice) {
        int next = now->index;
        do next = (next + (back ? choice_count - 1 : 1)) % choice_count; while (!offered(next));
        return focus(Hit{{}, Part::choice, true, next}.key());
    }
    for (const auto* h : stops(false)) {
        if (!compact() && !above(h->part) && std::find(order.begin(), order.end(), std::nullopt) == order.end()) order.push_back({});
        order.push_back(h->key());
    }
    // Com tudo desligado abaixo do texto, ele ainda faz parte da volta.
    if (!compact() && std::find(order.begin(), order.end(), std::nullopt) == order.end()) order.push_back({});
    if (order.empty()) return;
    const auto at = std::find(order.begin(), order.end(), at_);
    const auto size = order.size(), now = at == order.end() ? size - 1 : static_cast<std::size_t>(at - order.begin());
    focus(order[(now + (back ? size - 1 : 1)) % size]);
}
// Avisa o leitor de tela só do que mudou.
void EditorWindow::announce() {
    std::vector<std::pair<int, std::wstring>> now;
    for (const auto* h : stops(true)) now.push_back({h->key(), name(*h) + (h->enabled ? L"" : L"\n")});
    if (now == told_) return;
    const auto old = std::exchange(told_, now);
    if (!UiaClientsAreListening()) return;
    const bool same = std::equal(old.begin(), old.end(), now.begin(), now.end(), [](const auto& a, const auto& b) { return a.first == b.first; });
    if (!same) {
        int id[]{UiaAppendRuntimeId, 1};
        UiaRaiseStructureChangedEvent(root_, StructureChangeType_ChildrenInvalidated, id, 2);
        return;
    }
    for (std::size_t i = 0; i < now.size(); ++i) {
        if (old[i] == now[i]) continue;
        ComPtr<IRawElementProviderFragment> element;
        ComPtr<IRawElementProviderSimple> simple;
        root_->give(now[i].first, &element);
        if (FAILED(element.As(&simple))) continue;
        for (const auto id : {UIA_NamePropertyId, UIA_IsEnabledPropertyId}) {
            VARIANT before, after;
            VariantInit(&before);
            if (SUCCEEDED(simple->GetPropertyValue(id, &after))) UiaRaiseAutomationPropertyChangedEvent(simple.Get(), id, before, after);
            VariantClear(&after);
        }
    }
}

bool EditorWindow::command(WPARAM key) {
    const auto held = [](int code) { return GetKeyState(code) < 0; };
    const bool shift = held(VK_SHIFT);
    // AltGr chega como Ctrl e Alt juntos, e escreve caracteres.
    const bool control = held(VK_CONTROL) && !held(VK_MENU);
    const auto request = [&](Command value) { if (ask) ask(value, scene_.generation); };
    const auto selected = [&] {
        const auto at = box_.selection();
        return Range{static_cast<std::size_t>(at.cpMin), static_cast<std::size_t>(at.cpMax)};
    };
    const auto cut = [&] { if (scene_.editable && !at_ && !compact() && copy(selected())) put(L"", false); };
    const auto paste = [&] { if (scene_.editable && !at_ && !compact()) if (const auto value = paste_text(window_)) put(*value, false); };
    if (keyed_ && (key == VK_LEFT || key == VK_RIGHT || key == VK_UP || key == VK_DOWN || key == VK_HOME || key == VK_END || key == VK_PRIOR || key == VK_NEXT)) consult({});
    if (key == VK_TAB && !control) { step(shift); return true; }
    // Com a tecla de cancelar em uso, o Esc nem chega aqui. O host pergunta por dismiss antes.
    if (key == VK_ESCAPE) { dismiss(); return true; }
    if (control) {
        switch (key) {
        case 'Z': request(shift ? Command::redo : Command::undo); return true;
        case 'Y': request(Command::redo); return true;
        case 'C': case VK_INSERT: copy(selected()); return true;
        case 'X': cut(); return true;
        case 'V': paste(); return true;
        case 'A': box_.select(0, static_cast<LONG>(box_.text().size()), false); settle(); return true;
        case VK_SPACE: case VK_RETURN: {
            const auto part = key == VK_SPACE ? Part::main : Part::confirm;
            for (const auto* h : stops(false)) if (h->part == part) { press(*h); break; }
            return true;
        }
        case VK_LEFT: case VK_RIGHT: case VK_UP: case VK_DOWN: case VK_HOME: case VK_END: break;
        case VK_BACK: case VK_DELETE: return at_ || compact() || !scene_.editable;
        case VK_CONTROL: return false;
        // Ctrl+B, Ctrl+1 e outros atalhos do controle mudariam a formatação.
        default: return true;
        }
        return at_ || compact();
    }
    if (const auto* found = chosen()) {
        if (found->part == Part::choice && (key == VK_UP || key == VK_DOWN || key == VK_LEFT || key == VK_RIGHT)) {
            step(key == VK_UP || key == VK_LEFT);
            return true;
        }
        if (key == VK_RETURN || key == VK_SPACE) press(Hit(*found));
        return true;
    }
    if (compact()) return true;
    if (shift && key == VK_INSERT) { paste(); return true; }
    if (shift && key == VK_DELETE) { cut(); return true; }
    if (key == VK_RETURN) {
        // Só a consulta aberta pelo teclado recebe o Enter. O mouse parado em um destaque não muda nada.
        if (asked_ && keyed_) restore();
        else put(L"\n", true);
        return true;
    }
    return !scene_.editable && (key == VK_BACK || key == VK_DELETE);
}

// O laço modal do Windows ativaria a janela. Arrastar e redimensionar são próprios.
void EditorWindow::pull(int x, int y) {
    const float s = unit();
    const LONG middle = (start_.left + start_.right) / 2;
    // Quem abre perto do campo não tem a posição fixa mudada por um arraste.
    if (berth_) {
        berth_.reset();
        raised_ = false;
        here_ = std::array<int, 2>{middle, start_.top};
    }
    auto& anchor = here_ ? here_ : look_.anchor;
    if (grip_ == HTCAPTION) {
        anchor = std::array<int, 2>{middle + x, start_.top + y};
    } else {
        const float width = (start_.right - start_.left) / s;
        const bool left = grip_ == HTLEFT || grip_ == HTBOTTOMLEFT, right = grip_ == HTRIGHT || grip_ == HTBOTTOMRIGHT;
        if (left || right) {
            look_.width = std::clamp(static_cast<int>(std::lround(width + (left ? -x : x) / s)), 380, 900);
            const auto grown = std::lround((look_.width - width) * s / 2);
            anchor = std::array<int, 2>{middle + (left ? -grown : grown), start_.top};
        }
        if (grip_ != HTLEFT && grip_ != HTRIGHT) {
            const float text = (start_.bottom - start_.top) / s - layout_.rest;
            look_.height = std::clamp(static_cast<int>(std::lround(text + y / s)), 72, 560);
            if (!anchor) anchor = std::array<int, 2>{middle, start_.top};
        }
    }
    stale_ = true;
    arrange(false);
    bubbles(true);
    InvalidateRect(window_, nullptr, FALSE);
}

LRESULT CALLBACK EditorWindow::route(HWND window, UINT message, WPARAM w, LPARAM l) {
    if (message == WM_NCCREATE)
        SetWindowLongPtrW(window, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(reinterpret_cast<CREATESTRUCTW*>(l)->lpCreateParams));
    auto* self = reinterpret_cast<EditorWindow*>(GetWindowLongPtrW(window, GWLP_USERDATA));
    if (!self) return DefWindowProcW(window, message, w, l);
    if (message == WM_NCDESTROY) {
        self->window_ = nullptr;
        SetWindowLongPtrW(window, GWLP_USERDATA, 0);
        return DefWindowProcW(window, message, w, l);
    }
    if (!self->window_) self->window_ = window;
    return self->handle(message, w, l);
}

LRESULT EditorWindow::handle(UINT message, WPARAM w, LPARAM l) {
    const auto standard = [&] { return DefWindowProcW(window_, message, w, l); };
    if (message == WM_NCCALCSIZE) return w ? 0 : standard();
    if (message == WM_GETMINMAXINFO) {
        // A abertura começa como um fio. O limite do Windows impediria.
        auto* limits = reinterpret_cast<MINMAXINFO*>(l);
        limits->ptMinTrackSize = {1, 1};
        limits->ptMaxTrackSize = {8000, 8000};
        return 0;
    }
    if (!root_) return standard();
    const auto client = [&](bool screen) {
        POINT p{GET_X_LPARAM(l), GET_Y_LPARAM(l)};
        if (screen) ScreenToClient(window_, &p);
        return p;
    };
    const auto track = [&](DWORD flags) {
        TRACKMOUSEEVENT event{sizeof(event), TME_LEAVE | flags, window_, 0};
        TrackMouseEvent(&event);
    };
    switch (message) {
    case WM_NCACTIVATE:
        // Sem isto o Windows troca o fundo translúcido por cor sólida quando a janela está inativa.
        return DefWindowProcW(window_, message, TRUE, -1);
    case WM_ACTIVATE:
        if (LOWORD(w) != WA_INACTIVE) ++activations;
        return standard();
    case WM_MOUSEACTIVATE:
        return MA_NOACTIVATE;
    case WM_NCHITTEST: {
        const auto p = client(true);
        if (hit(p)) return HTCLIENT;
        RECT r{};
        GetClientRect(window_, &r);
        const int border = std::lround(edge * unit());
        if (!compact()) {
            const bool left = p.x < border, right = p.x >= r.right - border, low = p.y >= r.bottom - border;
            if (low) return left ? HTBOTTOMLEFT : right ? HTBOTTOMRIGHT : HTBOTTOM;
            if (left) return HTLEFT;
            if (right) return HTRIGHT;
        }
        const float x = p.x / unit(), y = (p.y - shift_) / unit();
        if (!compact() && (layout_.wave.contains(x, y) || layout_.scroll.contains(x, y) || layout_.panel.contains(x, y))) return HTCLIENT;
        return HTCAPTION;
    }
    case WM_NCLBUTTONDOWN:
        if (w != HTCAPTION && w != HTLEFT && w != HTRIGHT && w != HTBOTTOM && w != HTBOTTOMLEFT && w != HTBOTTOMRIGHT) return standard();
        slide(1e18);
        unfurl(false);
        grip_ = w;
        before_ = look_;
        GetCursorPos(&grab_);
        GetWindowRect(window_, &start_);
        SetCapture(window_);
        return 0;
    case WM_NCLBUTTONDBLCLK: case WM_NCRBUTTONDOWN: case WM_NCRBUTTONUP:
        return 0;
    case WM_NCMOUSEMOVE:
        track(TME_NONCLIENT);
        hover(client(true), true);
        return standard();
    case WM_LBUTTONDOWN: case WM_LBUTTONDBLCLK: {
        const auto p = client(false);
        // O botão do destino fecha ao soltar. Qualquer outro lugar fecha já.
        if (const auto* found = hit(p); !found || found->part != Part::aim) unfurl(false);
        if (const auto* found = hit(p)) {
            // O segundo clique de quem confirmou não pode desfazer, nem o de quem desfez cair em um botão da janela que se abre.
            const double twice = GetDoubleClickTime() / 1000.;
            const bool early = (found->part == Part::note && now() - answered_ < twice) || now() - replied_ < twice;
            if (found->enabled && !early) {
                down_ = *found;
                down_box_ = now_at(*found);
                SetCapture(window_);
                InvalidateRect(window_, nullptr, FALSE);
            }
            return 0;
        }
        // Só o clique no texto ou na linha do tempo toma o foco.
        const float x = p.x / unit(), y = (p.y - shift_) / unit();
        if (compact() || scene_.fleeting || !edit || layout_.panel.contains(x, y)) return 0;
        if (layout_.wave.contains(x, y)) {
            // Clicar na linha põe o cursor no fim da palavra apontada.
            hover(p, true);
            if (!spot_) return 0;
            const auto end = spot_->end;
            enter();
            box_.select(end, end, true);
            settle();
        } else if (layout_.scroll.contains(x, y)) {
            slide(1e18);
            if (keyed_) consult({});
            enter();
            selecting_ = true;
            box_.send(message, w, l);
            settle();
        }
        return 0;
    }
    case WM_MOUSEMOVE:
        if (grip_) {
            POINT p{};
            GetCursorPos(&p);
            if (p.x != grab_.x || p.y != grab_.y || here_ || !(look_ == before_)) pull(p.x - grab_.x, p.y - grab_.y);
            return 0;
        }
        track(0);
        if (selecting_) {
            box_.send(message, w, l);
            settle();
            return 0;
        }
        hover(client(false), true);
        return 0;
    case WM_LBUTTONUP:
        if (grip_) {
            ReleaseCapture();
            return 0;
        }
        if (down_) {
            const auto chosen = *down_;
            const auto* found = hit(client(false));
            const auto spot = client(false);
            // O botão pode ter andado com a pessoa ainda apertando.
            const bool kept = sliding_ && down_box_.contains(spot.x / unit(), spot.y / unit()) && std::ranges::any_of(layout_.hits, [&](const Hit& h) { return h.enabled && h.key() == chosen.key(); });
            ReleaseCapture();
            if (kept || (found && found->part == chosen.part && found->index == chosen.index && found->enabled)) press(chosen);
            return 0;
        }
        if (selecting_) {
            box_.send(message, w, l);
            settle();
            selecting_ = false;
        }
        return 0;
    case WM_CAPTURECHANGED:
        if (selecting_) {
            box_.send(message, w, l);
            selecting_ = false;
        }
        if (grip_) {
            grip_ = 0;
            if (!(look_ == before_) && keep) keep(look_);
        }
        if (down_) {
            down_.reset();
            InvalidateRect(window_, nullptr, FALSE);
        }
        return 0;
    case WM_MOUSELEAVE: case WM_NCMOUSELEAVE: {
        POINT p{};
        RECT r{};
        GetCursorPos(&p);
        GetWindowRect(window_, &r);
        const bool still_in = PtInRect(&r, p) && WindowFromPoint(p) == window_;
        ScreenToClient(window_, &p);
        hover(p, still_in);
        return 0;
    }
    case WM_MOUSEWHEEL:
        if (compact()) return 0;
        consult({});
        unfurl(false);
        box_.scroll(box_.scroll() - MulDiv(GET_WHEEL_DELTA_WPARAM(w), std::lround(96 * unit()), WHEEL_DELTA));
        InvalidateRect(window_, nullptr, FALSE);
        return 0;
    case WM_SETCURSOR:
        if (LOWORD(l) == HTCLIENT) {
            POINT p{};
            GetCursorPos(&p);
            ScreenToClient(window_, &p);
            const auto* found = hit(p);
            const bool words = !found && !compact() && !layout_.panel.contains(p.x / unit(), (p.y - shift_) / unit()) && layout_.scroll.contains(p.x / unit(), (p.y - shift_) / unit());
            SetCursor(LoadCursorW(nullptr, words ? IDC_IBEAM : found && found->enabled ? IDC_HAND : IDC_ARROW));
            return TRUE;
        }
        return standard();
    case WM_DPICHANGED: case WM_DISPLAYCHANGE: case WM_SYSCOLORCHANGE: case WM_SETTINGCHANGE: case WM_THEMECHANGED: case WM_DWMCOMPOSITIONCHANGED:
        // Uma janela parada não recebe WM_DPICHANGED. As outras mensagens também conferem a escala.
        // Durante o arrasto, a troca de monitor já é medida a cada passo.
        if (!grip_) {
            refresh();
            bubbles(IsWindowVisible(window_) != FALSE);
        }
        InvalidateRect(window_, nullptr, FALSE);
        return message == WM_DPICHANGED ? 0 : standard();
    case WM_GETOBJECT:
        if (static_cast<long>(l) == UiaRootObjectId) return UiaReturnRawElementProvider(window_, w, l, root_);
        return standard();
    case WM_SETFOCUS:
        box_.focus(!at_);
        if (!at_) box_.send(message, w, l);
        // Sozinho, o Narrador diz "editando" e nem sempre lê o que está escrito.
        if (!at_ && UiaClientsAreListening()) SetTimer(window_, read_timer, read_wait, nullptr);
        animate();
        return 0;
    case WM_KILLFOCUS:
        KillTimer(window_, read_timer);
        if (keyed_) consult({});
        // Quem saiu da janela saiu da escolha, e o foco não pode ser puxado de volta.
        if (menu_open_) {
            if (const auto* found = chosen(); found && found->part == Part::choice) at_.reset();
            back_.reset();
            unfurl(false);
        }
        box_.send(message, w, l);
        box_.focus(false);
        InvalidateRect(window_, nullptr, FALSE);
        animate();
        return 0;
    case WM_ERASEBKGND: return 1;
    case WM_PAINT: {
        PAINTSTRUCT area{};
        BeginPaint(window_, &area);
        EndPaint(window_, &area);
        present();
        return 0;
    }
    case WM_CLOSE: return 0;
    case synced:
        settle();
        return 0;
    case invoked:
        for (const auto* h : stops(false)) if (h->key() == static_cast<int>(w)) { press(Hit(*h)); break; }
        return 0;
    case WM_DESTROY:
        UiaReturnRawElementProvider(window_, 0, 0, nullptr);
        return 0;
    case WM_TIMER:
        if (w == frame_timer) {
            tick();
            return 0;
        }
        if (w == ghost_timer) {
            tick_ghost();
            return 0;
        }
        if (w == read_timer) {
            KillTimer(window_, read_timer);
            // Com o microfone aberto, a leitura entraria no ditado.
            if (!at_ && !compact() && !live() && !scene_.text.empty()) root_->tell(scene_.text.substr(0, read_limit).c_str(), L"Enuncy.Texto");
            return 0;
        }
        if (w == report_timer) {
            KillTimer(window_, report_timer);
            const auto text = std::exchange(reported_, {});
            // Com o microfone aberto, a voz entraria no ditado.
            if (listening_) return 0;
            if (ahead()) root_->tell(text.c_str());
            else herald_->alert(text);
            return 0;
        }
        if (w == after_timer) {
            follow_on();
            return 0;
        }
        if (w == aside_timer) {
            tick_asides();
            return 0;
        }
        if (w == offer_timer) {
            if (!offered_at_) return 0;
            const double age = now() - *offered_at_;
            POINT p{};
            GetCursorPos(&p);
            // Com o mouse por cima, o aviso espera.
            const double stay = staying();
            if (age > stay - .1 && age < stay + .05 && WindowFromPoint(p) == offer_->window) offered_at_ = now() - stay + .1;
            else if (age > stay + toast_move) {
                end_offer();
                return 0;
            }
            const bool still_now = offer_settled_ && age < stay - .1;
            if (!still_now) paint_offer();
            offer_settled_ = age > (notice_ ? 1.3 : toast_move + .05);
            SetTimer(window_, offer_timer, still_now ? 60 : 15, nullptr);
            return 0;
        }
        if (w == menu_timer) {
            const bool opening = now() - unfurled_ < unfurl_time + .05;
            POINT p{};
            GetCursorPos(&p);
            const auto under = WindowFromPoint(p);
            // Sem o foco, um clique em outro programa não chega aqui.
            if (menu_open_ && GetAsyncKeyState(VK_LBUTTON) && under != window_ && !(menu_ && under == menu_->window)) unfurl(false);
            if (!menu_open_) {
                KillTimer(window_, menu_timer);
                return 0;
            }
            if (opening) bubbles(true);
            SetTimer(window_, menu_timer, opening ? 15 : 60, nullptr);
            return 0;
        }
        if (w == consult_timer) {
            linger(false);
            if (!keyed_) consult({});
            return 0;
        }
        [[fallthrough]];
    case WM_KEYDOWN: case WM_KEYUP: case WM_CHAR: case WM_DEADCHAR: case WM_SYSKEYDOWN: case WM_SYSKEYUP: case WM_SYSCHAR:
    case WM_UNICHAR: case WM_IME_STARTCOMPOSITION: case WM_IME_COMPOSITION: case WM_IME_ENDCOMPOSITION: case WM_IME_NOTIFY: case WM_IME_CHAR:
    case WM_IME_REQUEST: case WM_IME_SETCONTEXT: case WM_IME_SELECT: {
        // As setas do teclado numérico, com Alt, escrevem um caractere pelo código.
        if (message == WM_SYSKEYDOWN && (w == VK_DOWN || w == VK_UP) && (HIWORD(l) & KF_EXTENDED) && !scene_.marks.empty() && !compact()) {
            next(w == VK_UP);
            return 0;
        }
        if (message == WM_SYSKEYDOWN && w == 'D' && !(HIWORD(l) & KF_REPEAT) && GetKeyState(VK_CONTROL) >= 0 && selectable()) {
            unfurl(!menu_open_);
            // A letra já traduzida apitaria.
            for (MSG extra{}; PeekMessageW(&extra, window_, WM_SYSCHAR, WM_SYSDEADCHAR, PM_REMOVE);) {}
            return 0;
        }
        if (message == WM_KEYDOWN) {
            received = Clock::now();
            // Quem já começou a andar ou escrever quer ouvir a letra. Ctrl e F2 ainda podem ser do atalho que trouxe o foco.
            if (w != VK_CONTROL && w != VK_SHIFT && w != VK_MENU && w != VK_F2) KillTimer(window_, read_timer);
            if (command(w)) {
                // A letra desta tecla já foi traduzida e não pode chegar ao texto.
                for (MSG extra{}; PeekMessageW(&extra, window_, WM_CHAR, WM_DEADCHAR, PM_REMOVE);) {}
                return 0;
            }
        }
        const bool writes = message == WM_CHAR || message == WM_UNICHAR || message == WM_IME_STARTCOMPOSITION || message == WM_IME_COMPOSITION || message == WM_IME_CHAR;
        if (writes && (!scene_.editable || at_ || compact())) return 0;
        // Apagar e quebrar a linha já foram atendidos pela tecla.
        if (message == WM_CHAR && (w < 32 || w == 127)) return 0;
        LRESULT result = 0;
        // Um emoji chega em duas mensagens e entra de uma vez. Metade dele não é texto.
        if (message == WM_CHAR && IS_HIGH_SURROGATE(w)) { half_ = static_cast<wchar_t>(w); return 0; }
        const auto half = std::exchange(half_, L'\0');
        if (message == WM_CHAR && IS_LOW_SURROGATE(w)) {
            if (!half) return 0;
            box_.route(message, half, l, result);
        }
        const bool used = box_.route(message, w, l, result);
        settle();
        return used ? result : standard();
    }
    default:
        return standard();
    }
}
} // namespace enuncy
