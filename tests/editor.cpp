#include "editor.hpp"

#include <algorithm>
#include <cmath>
#include <shellscalingapi.h>

namespace proof {
namespace {
constexpr wchar_t window_class[] = L"Enuncy.ProvaD2";
constexpr int header = 52, footer = 40, side = 24, edge = 8;
// Os identificadores ficam em DLLs sem biblioteca de importação no SDK.
constexpr GUID text_services2{0x8d33f741, 0xcf58, 0x11ce, {0xa8, 0x9d, 0x00, 0xaa, 0x00, 0x6c, 0xad, 0xc5}};
constexpr GUID text_host2{0x13e670f5, 0x1a5a, 0x11cf, {0xab, 0xeb, 0x00, 0xaa, 0x00, 0xb6, 0x5e, 0xa1}};

D2D1_COLOR_F color(COLORREF value, float opacity = 1) {
    return {GetRValue(value) / 255.f, GetGValue(value) / 255.f, GetBValue(value) / 255.f, opacity};
}
D2D1_RECT_F box(const RECT& r) {
    return {static_cast<float>(r.left), static_cast<float>(r.top), static_cast<float>(r.right), static_cast<float>(r.bottom)};
}
} // namespace

Palette light() {
    return {RGB(255, 255, 255), RGB(0x15, 0x17, 0x1b), RGB(0x5c, 0x63, 0x6e), RGB(0x0b, 0x63, 0xd8), RGB(0xbe, 0x41, 0x00),
            RGB(0xcf, 0xe1, 0xfb), RGB(0x15, 0x17, 0x1b), RGB(0xe0, 0x36, 0x1f), .93f, false};
}
Palette dark() {
    return {RGB(0x14, 0x15, 0x17), RGB(0xf3, 0xf3, 0xf1), RGB(0xa8, 0xac, 0xb3), RGB(0x78, 0xb0, 0xff), RGB(0xff, 0x9d, 0x52),
            RGB(0x1f, 0x44, 0x7a), RGB(0xf3, 0xf3, 0xf1), RGB(0xff, 0x6a, 0x52), .92f, false};
}
Palette system_contrast() {
    const auto ink = GetSysColor(COLOR_WINDOWTEXT);
    return {GetSysColor(COLOR_WINDOW), ink, ink, GetSysColor(COLOR_HOTLIGHT), ink,
            GetSysColor(COLOR_HIGHLIGHT), GetSysColor(COLOR_HIGHLIGHTTEXT), ink, 1, true};
}

bool put_clipboard(UINT format, const void* data, std::size_t size) {
    const auto memory = GlobalAlloc(GMEM_MOVEABLE, size);
    if (!memory) return false;
    memcpy(GlobalLock(memory), data, size);
    GlobalUnlock(memory);
    if (SetClipboardData(format, memory)) return true;
    GlobalFree(memory);
    return false;
}

bool write_png(const Image& image, const std::wstring& path) {
    ComPtr<IWICBitmap> bitmap;
    ComPtr<IWICImagingFactory> imaging;
    ComPtr<IWICStream> stream;
    ComPtr<IWICBitmapEncoder> encoder;
    ComPtr<IWICBitmapFrameEncode> frame;
    return SUCCEEDED(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&imaging))) &&
        SUCCEEDED(imaging->CreateBitmapFromMemory(image.width, image.height, GUID_WICPixelFormat32bppPBGRA, image.width * 4,
            static_cast<UINT>(image.data.size()), const_cast<BYTE*>(image.data.data()), &bitmap)) &&
        SUCCEEDED(imaging->CreateStream(&stream)) && SUCCEEDED(stream->InitializeFromFilename(path.c_str(), GENERIC_WRITE)) &&
        SUCCEEDED(imaging->CreateEncoder(GUID_ContainerFormatPng, nullptr, &encoder)) &&
        SUCCEEDED(encoder->Initialize(stream.Get(), WICBitmapEncoderNoCache)) && SUCCEEDED(encoder->CreateNewFrame(&frame, nullptr)) &&
        SUCCEEDED(frame->Initialize(nullptr)) && SUCCEEDED(frame->WriteSource(bitmap.Get(), nullptr)) &&
        SUCCEEDED(frame->Commit()) && SUCCEEDED(encoder->Commit());
}

class Root : public IRawElementProviderSimple, public IRawElementProviderFragment, public IRawElementProviderFragmentRoot,
             public IRawElementProviderWindowlessSite {
public:
    explicit Root(HWND window) : window_(window) {}
    void child(IRawElementProviderSimple* value) { if (value) value->QueryInterface(IID_PPV_ARGS(&child_)); }
    void detach() { child_.Reset(); }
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
        if (id == UIA_NamePropertyId) { value->vt = VT_BSTR; value->bstrVal = SysAllocString(L"Enuncy, prova do editor"); }
        if (id == UIA_ControlTypePropertyId) { value->vt = VT_I4; value->lVal = UIA_WindowControlTypeId; }
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE get_HostRawElementProvider(IRawElementProviderSimple** value) override {
        return UiaHostProviderFromHwnd(window_, value);
    }
    HRESULT STDMETHODCALLTYPE Navigate(NavigateDirection direction, IRawElementProviderFragment** value) override {
        *value = nullptr;
        if (direction == NavigateDirection_FirstChild || direction == NavigateDirection_LastChild) child_.CopyTo(value);
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE GetRuntimeId(SAFEARRAY** value) override { *value = nullptr; return S_OK; }
    HRESULT STDMETHODCALLTYPE get_BoundingRectangle(UiaRect* value) override { *value = {}; return S_OK; }
    HRESULT STDMETHODCALLTYPE GetEmbeddedFragmentRoots(SAFEARRAY** value) override { *value = nullptr; return S_OK; }
    HRESULT STDMETHODCALLTYPE SetFocus() override { return S_OK; }
    HRESULT STDMETHODCALLTYPE get_FragmentRoot(IRawElementProviderFragmentRoot** value) override { *value = this; AddRef(); return S_OK; }
    HRESULT STDMETHODCALLTYPE ElementProviderFromPoint(double, double, IRawElementProviderFragment** value) override { return child_.CopyTo(value); }
    HRESULT STDMETHODCALLTYPE GetFocus(IRawElementProviderFragment** value) override { return child_.CopyTo(value); }
    HRESULT STDMETHODCALLTYPE GetAdjacentFragment(NavigateDirection direction, IRawElementProviderFragment** value) override {
        *value = nullptr;
        if (direction == NavigateDirection_Parent) { *value = this; AddRef(); }
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE GetRuntimeIdPrefix(SAFEARRAY** value) override {
        const int parts[]{UiaAppendRuntimeId, 1};
        *value = SafeArrayCreateVector(VT_I4, 0, 2);
        for (LONG i = 0; *value && i < 2; ++i) SafeArrayPutElement(*value, &i, const_cast<int*>(&parts[i]));
        return *value ? S_OK : E_OUTOFMEMORY;
    }

private:
    LONG count_ = 1;
    HWND window_;
    ComPtr<IRawElementProviderFragment> child_;
};

Editor::~Editor() {
    marks_.clear();
    if (window_) DestroyWindow(window_);
    if (root_) { root_->detach(); root_->Release(); }
    provider_.Reset();
    document_.Reset();
    // ShutdownTextServices derrubou o processo na liberação seguinte, depois do desenho por Direct2D. A liberação simples basta.
    if (services_) services_->OnTxInPlaceDeactivate();
    services_.Reset();
}

HRESULT Editor::QueryInterface(REFIID id, void** out) {
    *out = id == __uuidof(IUnknown) || id == text_host2 ? static_cast<ITextHost2*>(this) : nullptr;
    return *out ? S_OK : E_NOINTERFACE;
}

void Editor::formats() {
    character_ = {};
    character_.cbSize = sizeof(character_);
    character_.dwMask = CFM_FACE | CFM_SIZE | CFM_COLOR | CFM_CHARSET;
    // 20 px e entrelinha de 1,6 na escala de 100%. O zoom do controle cuida das outras escalas.
    character_.yHeight = 300;
    character_.crTextColor = options_.palette.ink;
    character_.bCharSet = DEFAULT_CHARSET;
    wcscpy_s(character_.szFaceName, L"Segoe UI Variable Text");
    paragraph_ = {};
    paragraph_.cbSize = sizeof(paragraph_);
    paragraph_.dwMask = PFM_LINESPACING;
    paragraph_.bLineSpacingRule = 4;
    paragraph_.dyLineSpacing = 480;
}

bool Editor::create(int x, int y, int width, int height, bool screen) {
    screen_ = screen;
    formats();
    WNDCLASSW wc{};
    wc.style = CS_DBLCLKS;
    wc.lpfnWndProc = route;
    wc.hInstance = GetModuleHandleW(nullptr);
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    wc.lpszClassName = window_class;
    RegisterClassW(&wc);
    window_ = CreateWindowExW(WS_EX_TOPMOST | WS_EX_NOACTIVATE | WS_EX_TOOLWINDOW | (screen ? WS_EX_NOREDIRECTIONBITMAP : 0),
        window_class, L"Enuncy prova D2", WS_POPUP | WS_THICKFRAME, x, y, width, height, nullptr, nullptr, wc.hInstance, this);
    if (!window_) return false;
    dpi_ = GetDpiForWindow(window_);
    library_ = LoadLibraryExW(L"msftedit.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
    const auto make = library_ ? reinterpret_cast<PCreateTextServices>(GetProcAddress(library_, "CreateTextServices")) : nullptr;
    ComPtr<IUnknown> unknown;
    if (!make || FAILED(make(nullptr, this, &unknown))) return false;
    const auto* id = reinterpret_cast<const GUID*>(GetProcAddress(library_, "IID_ITextServices2"));
    if (FAILED(unknown->QueryInterface(id ? *id : text_services2, reinterpret_cast<void**>(services_.GetAddressOf())))) return false;
    if (FAILED(unknown.As(&document_))) return false;
    send(EM_SETEDITSTYLE, SES_USECTF | SES_NOFOCUSLINKNOTIFY, SES_USECTF);
    // Seleção opaca, com a cor de texto própria. O padrão mistura a cor com a do fundo.
    // O estado do botão vem da mensagem, e não do mouse real.
    constexpr LPARAM extended = SES_EX_NOACETATESELECTION | SES_EX_USEMOUSEWPARAM;
    send(EM_SETEDITSTYLEEX, extended, extended);
    send(EM_SETEVENTMASK, 0, ENM_CHANGE);
    send(EM_SETUNDOLIMIT, 1000);
    if (FAILED(D2D1CreateFactory(D2D1_FACTORY_TYPE_SINGLE_THREADED, IID_PPV_ARGS(&factory_))) ||
        FAILED(DWriteCreateFactory(DWRITE_FACTORY_TYPE_SHARED, __uuidof(IDWriteFactory), &writing_))) return false;
    const auto rect = area();
    services_->OnTxInPlaceActivate(&rect);
    root_ = new Root(window_);
    ComPtr<IRicheditWindowlessAccessibility> access;
    if (SUCCEEDED(unknown.As(&access)) && SUCCEEDED(access->CreateProvider(root_, &provider_))) root_->child(provider_.Get());
    scale(dpi_);
    backdrop();
    return !screen || graphics();
}

void Editor::backdrop() {
    const DWORD round = DWMWCP_ROUND;
    DwmSetWindowAttribute(window_, DWMWA_WINDOW_CORNER_PREFERENCE, &round, sizeof(round));
    const BOOL night = GetRValue(options_.palette.back) < 128;
    DwmSetWindowAttribute(window_, DWMWA_USE_IMMERSIVE_DARK_MODE, &night, sizeof(night));
    // A preferência de transparência do Windows e o alto contraste mandam na aparência.
    DWORD allowed = 1, size = sizeof(allowed);
    RegGetValueW(HKEY_CURRENT_USER, L"Software\\Microsoft\\Windows\\CurrentVersion\\Themes\\Personalize",
                 L"EnableTransparency", RRF_RT_REG_DWORD, nullptr, &allowed, &size);
    const bool wanted = options_.acrylic && allowed && !options_.palette.contrast;
    const DWORD type = wanted ? DWMSBT_TRANSIENTWINDOW : DWMSBT_NONE;
    const MARGINS margins{-1, -1, -1, -1};
    DwmExtendFrameIntoClientArea(window_, &margins);
    translucent = SUCCEEDED(DwmSetWindowAttribute(window_, DWMWA_SYSTEMBACKDROP_TYPE, &type, sizeof(type))) && wanted;
}

bool Editor::graphics() {
    ComPtr<ID3D11Device> d3d;
    if (FAILED(D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_HARDWARE, nullptr, D3D11_CREATE_DEVICE_BGRA_SUPPORT,
                                 nullptr, 0, D3D11_SDK_VERSION, &d3d, nullptr, nullptr)) &&
        FAILED(D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_WARP, nullptr, D3D11_CREATE_DEVICE_BGRA_SUPPORT,
                                 nullptr, 0, D3D11_SDK_VERSION, &d3d, nullptr, nullptr))) return false;
    ComPtr<IDXGIDevice> dxgi;
    ComPtr<ID2D1Device> drawing;
    ComPtr<IDXGIFactory2> maker;
    RECT rect{};
    GetClientRect(window_, &rect);
    DXGI_SWAP_CHAIN_DESC1 desc{};
    desc.Width = std::max(1L, rect.right);
    desc.Height = std::max(1L, rect.bottom);
    desc.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
    desc.SampleDesc.Count = 1;
    desc.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
    // Com dois quadros, a entrega esperava a atualização da tela e atrasava a digitação.
    desc.BufferCount = 3;
    desc.SwapEffect = DXGI_SWAP_EFFECT_FLIP_DISCARD;
    desc.AlphaMode = DXGI_ALPHA_MODE_PREMULTIPLIED;
    device = SUCCEEDED(d3d.As(&dxgi)) && SUCCEEDED(factory_->CreateDevice(dxgi.Get(), &drawing)) &&
        SUCCEEDED(drawing->CreateDeviceContext(D2D1_DEVICE_CONTEXT_OPTIONS_NONE, &context_)) &&
        SUCCEEDED(CreateDXGIFactory2(0, IID_PPV_ARGS(&maker))) &&
        SUCCEEDED(maker->CreateSwapChainForComposition(dxgi.Get(), &desc, nullptr, &chain_)) &&
        SUCCEEDED(DCompositionCreateDevice(dxgi.Get(), IID_PPV_ARGS(&composition_))) &&
        SUCCEEDED(composition_->CreateTargetForHwnd(window_, TRUE, &target_)) &&
        SUCCEEDED(composition_->CreateVisual(&visual_)) && SUCCEEDED(visual_->SetContent(chain_.Get())) &&
        SUCCEEDED(target_->SetRoot(visual_.Get())) && SUCCEEDED(composition_->Commit());
    return device;
}

RECT Editor::area() const {
    RECT rect{};
    GetClientRect(window_, &rect);
    const float s = unit();
    return {std::lround(side * s), std::lround(header * s), std::max<LONG>(std::lround(side * s) + 1, rect.right - std::lround(side * s)),
            std::max<LONG>(std::lround(header * s) + 1, rect.bottom - std::lround(footer * s))};
}

HRESULT Editor::TxGetExtent(LPSIZEL extent) {
    const auto rect = area();
    HDC dc = GetDC(window_);
    extent->cx = MulDiv(rect.right - rect.left, 2540, GetDeviceCaps(dc, LOGPIXELSX));
    extent->cy = MulDiv(rect.bottom - rect.top, 2540, GetDeviceCaps(dc, LOGPIXELSY));
    ReleaseDC(window_, dc);
    return S_OK;
}

HRESULT Editor::TxGetPropertyBits(DWORD mask, DWORD* bits) {
    *bits = mask & (TXTBIT_RICHTEXT | TXTBIT_MULTILINE | TXTBIT_WORDWRAP | TXTBIT_D2DDWRITE);
    return S_OK;
}

COLORREF Editor::TxGetSysColor(int index) {
    const auto& p = options_.palette;
    switch (index) {
    case COLOR_WINDOW: return p.back;
    case COLOR_WINDOWTEXT: return p.ink;
    case COLOR_HIGHLIGHT: return p.selection;
    case COLOR_HIGHLIGHTTEXT: return p.selected;
    default: return GetSysColor(index);
    }
}

BOOL Editor::TxCreateCaret(HBITMAP, INT width, INT height) {
    caret_.right = caret_.left + std::max(1, width);
    caret_.bottom = caret_.top + height;
    // O cursor do sistema fica invisível. Serve à Lupa e a outros recursos que o seguem.
    return CreateCaret(window_, nullptr, std::max(1, width), height);
}
BOOL Editor::TxShowCaret(BOOL show) {
    caret_visible_ = show != FALSE;
    InvalidateRect(window_, nullptr, FALSE);
    return TRUE;
}
BOOL Editor::TxSetCaretPos(INT x, INT y) {
    OffsetRect(&caret_, x - caret_.left, y - caret_.top);
    InvalidateRect(window_, nullptr, FALSE);
    return SetCaretPos(x, y);
}

LRESULT Editor::send(UINT message, WPARAM w, LPARAM l) {
    LRESULT result = 0;
    if (services_) services_->TxSendMessage(message, w, l, &result);
    return result;
}

void Editor::text(const std::wstring& value) {
    marks_.clear();
    services_->TxSetText(value.c_str());
    send(EM_SETCHARFORMAT, SCF_ALL, reinterpret_cast<LPARAM>(&character_));
    const auto keep = selection();
    select(0, -1);
    send(EM_SETPARAFORMAT, 0, reinterpret_cast<LPARAM>(&paragraph_));
    select(keep.cpMin, keep.cpMax);
    send(EM_EMPTYUNDOBUFFER);
}
std::wstring Editor::text() {
    BSTR raw = nullptr;
    services_->TxGetText(&raw);
    std::wstring value = raw ? std::wstring(raw, SysStringLen(raw)) : L"";
    SysFreeString(raw);
    // Com formatação, o controle sempre conserva um fim de parágrafo.
    if (!value.empty() && value.back() == L'\r') value.pop_back();
    return value;
}
CHARRANGE Editor::selection() {
    CHARRANGE range{};
    send(EM_EXGETSEL, 0, reinterpret_cast<LPARAM>(&range));
    return range;
}
void Editor::select(LONG begin, LONG end) {
    CHARRANGE range{begin, end};
    send(EM_EXSETSEL, 0, reinterpret_cast<LPARAM>(&range));
}
void Editor::mark(LONG begin, LONG end, Mark kind) {
    Span span{{}, kind};
    if (SUCCEEDED(document_->Range(begin, end, &span.range))) marks_.push_back(span);
    InvalidateRect(window_, nullptr, FALSE);
}
bool Editor::native_underline(LONG begin, LONG end, Mark kind) {
    const long index = kind == Mark::rewrite ? 1 : 2;
    if (FAILED(document_->SetEffectColor(index, kind == Mark::rewrite ? options_.palette.blue : options_.palette.orange))) return false;
    const auto keep = selection();
    select(begin, end);
    CHARFORMAT2W format{};
    format.cbSize = sizeof(format);
    format.dwMask = CFM_UNDERLINETYPE | CFM_UNDERLINE;
    format.dwEffects = CFE_UNDERLINE;
    format.bUnderlineType = kind == Mark::rewrite ? CFU_UNDERLINETHICK : CFU_UNDERLINEWAVE;
    format.bUnderlineColor = static_cast<BYTE>(index);
    const bool done = send(EM_SETCHARFORMAT, SCF_SELECTION, reinterpret_cast<LPARAM>(&format)) != 0;
    select(keep.cpMin, keep.cpMax);
    return done;
}

// Texto simples, fora do histórico e da nuvem da área de transferência do Windows.
bool Editor::copy(bool cut) {
    const auto range = selection();
    if (range.cpMax <= range.cpMin || !OpenClipboard(window_)) return false;
    ComPtr<ITextRange> piece;
    BSTR raw = nullptr;
    bool done = false;
    if (SUCCEEDED(document_->Range(range.cpMin, range.cpMax, &piece)) && SUCCEEDED(piece->GetText(&raw)) && raw && EmptyClipboard()) {
        std::wstring value;
        for (UINT i = 0; i < SysStringLen(raw); ++i) value += raw[i] == L'\r' ? std::wstring(L"\r\n") : std::wstring(1, raw[i]);
        const DWORD no = 0;
        done = put_clipboard(RegisterClipboardFormatW(L"ExcludeClipboardContentFromMonitorProcessing"), &no, sizeof(no)) &&
            put_clipboard(RegisterClipboardFormatW(L"CanIncludeInClipboardHistory"), &no, sizeof(no)) &&
            put_clipboard(RegisterClipboardFormatW(L"CanUploadToCloudClipboard"), &no, sizeof(no)) &&
            put_clipboard(CF_UNICODETEXT, value.c_str(), (value.size() + 1) * sizeof(wchar_t));
    }
    SysFreeString(raw);
    CloseClipboard();
    if (done && cut) send(EM_REPLACESEL, TRUE, reinterpret_cast<LPARAM>(L""));
    return done;
}
void Editor::paste() { send(EM_PASTESPECIAL, CF_UNICODETEXT); }

void Editor::palette(const Palette& value) {
    options_.palette = value;
    formats();
    // Mudança de aparência não entra no histórico de edição.
    document_->Undo(tomSuspend, nullptr);
    send(EM_SETCHARFORMAT, SCF_ALL, reinterpret_cast<LPARAM>(&character_));
    document_->Undo(tomResume, nullptr);
    services_->OnTxPropertyBitsChange(TXTBIT_CHARFORMATCHANGE, TXTBIT_CHARFORMATCHANGE);
    backdrop();
    InvalidateRect(window_, nullptr, FALSE);
}

void Editor::refresh() {
    services_->OnTxPropertyBitsChange(TXTBIT_CLIENTRECTCHANGE | TXTBIT_EXTENTCHANGE, TXTBIT_CLIENTRECTCHANGE | TXTBIT_EXTENTCHANGE);
    InvalidateRect(window_, nullptr, FALSE);
}
void Editor::scale(UINT dpi) {
    dpi_ = dpi;
    HDC dc = GetDC(window_);
    const int base = GetDeviceCaps(dc, LOGPIXELSY);
    ReleaseDC(window_, dc);
    send(EM_SETZOOM, dpi_, base);
    refresh();
}

POINT Editor::place(LONG position) {
    POINTL point{};
    send(EM_POSFROMCHAR, reinterpret_cast<WPARAM>(&point), position);
    return {point.x, point.y};
}

// Um retângulo por linha visível do trecho.
std::vector<Editor::Piece> Editor::pieces(LONG begin, LONG end) {
    std::vector<Piece> found;
    for (LONG at = std::max(begin, visible_.cpMin); at < end && at <= visible_.cpMax;) {
        const auto line = send(EM_EXLINEFROMCHAR, 0, at);
        const auto next = static_cast<LONG>(send(EM_LINEINDEX, line + 1));
        const LONG stop = next > at ? std::min(end, next) : end;
        ComPtr<ITextRange> range;
        POINT a{}, b{};
        // A borda direita é a do último caractere, para não avançar sobre o espaço nem sobre a linha seguinte.
        const bool placed = SUCCEEDED(document_->Range(at, stop, &range)) &&
            range->GetPoint(tomStart | TA_BASELINE | TA_LEFT, &a.x, &a.y) == S_OK &&
            SUCCEEDED(range->SetRange(stop - 1, stop)) &&
            range->GetPoint(tomStart | TA_BASELINE | TA_RIGHT, &b.x, &b.y) == S_OK;
        at = stop;
        if (!placed) continue;
        ScreenToClient(window_, &a);
        ScreenToClient(window_, &b);
        if (b.x > a.x) found.push_back({static_cast<float>(a.x), static_cast<float>(b.x), static_cast<float>(a.y)});
    }
    return found;
}

void Editor::underline(ID2D1RenderTarget* target) {
    const float s = unit();
    const auto& p = options_.palette;
    for (const auto& span : marks_) {
        long begin = 0, end = 0;
        if (FAILED(span.range->GetStart(&begin)) || FAILED(span.range->GetEnd(&end))) continue;
        if (end <= visible_.cpMin || begin > visible_.cpMax) continue;
        ComPtr<ID2D1SolidColorBrush> brush;
        target->CreateSolidColorBrush(color(span.kind == Mark::rewrite ? p.blue : p.orange), &brush);
        for (const auto& [left, right, base] : pieces(begin, end)) {
            const float y = base + 5 * s;
            if (span.kind == Mark::rewrite) {
                target->FillRectangle({left, y - s, right, y + s}, brush.Get());
                continue;
            }
            ComPtr<ID2D1PathGeometry> path;
            ComPtr<ID2D1GeometrySink> sink;
            if (FAILED(factory_->CreatePathGeometry(&path)) || FAILED(path->Open(&sink))) continue;
            sink->BeginFigure({left, y}, D2D1_FIGURE_BEGIN_HOLLOW);
            const float half = 3 * s;
            for (float x = left; x < right; x += 2 * half) {
                sink->AddQuadraticBezier({{x + half / 2, y - 3 * s}, {x + half, y}});
                sink->AddQuadraticBezier({{x + 1.5f * half, y + 3 * s}, {x + 2 * half, y}});
            }
            sink->EndFigure(D2D1_FIGURE_END_OPEN);
            sink->Close();
            target->PushAxisAlignedClip({left, y - 4 * s, right, y + 4 * s}, D2D1_ANTIALIAS_MODE_PER_PRIMITIVE);
            target->DrawGeometry(path.Get(), brush.Get(), 1.5f * s);
            target->PopAxisAlignedClip();
        }
    }
}

// O controle desenha emoji sem cor. A prova cobre cada um com a versão colorida do DirectWrite.
void Editor::emoji(ID2D1RenderTarget* target) {
    const float s = unit();
    const auto first = visible_.cpMin, last = visible_.cpMax;
    ComPtr<ITextRange> range;
    BSTR raw = nullptr;
    if (FAILED(document_->Range(first, last + 2, &range)) || FAILED(range->GetText(&raw)) || !raw) return;
    const std::wstring seen(raw, SysStringLen(raw));
    SysFreeString(raw);
    const auto chosen = selection();
    const auto pair = [&](std::size_t i) {
        return i + 1 < seen.size() && IS_HIGH_SURROGATE(seen[i]) && seen[i] >= 0xd83c && seen[i] <= 0xd83e && IS_LOW_SURROGATE(seen[i + 1]);
    };
    ComPtr<IDWriteTextFormat> format;
    ComPtr<ID2D1SolidColorBrush> ink;
    for (std::size_t i = 0; i < seen.size();) {
        if (!pair(i)) { ++i; continue; }
        auto end = i + 2;
        for (;;) {
            // Tom de pele, variação colorida e ligações formam um só desenho.
            if (pair(end) && seen[end] == 0xd83c && seen[end + 1] >= 0xdffb) end += 2;
            else if (end < seen.size() && seen[end] == 0xfe0f) ++end;
            else if (end + 1 < seen.size() && seen[end] == 0x200d) end += pair(end + 1) ? 3 : 2;
            else break;
        }
        const LONG begin = first + static_cast<LONG>(i), stop = first + static_cast<LONG>(end);
        const auto text = seen.substr(i, end - i);
        i = end;
        POINT a{}, b{};
        if (FAILED(range->SetRange(begin, stop)) || range->GetPoint(tomStart | TA_BASELINE | TA_LEFT, &a.x, &a.y) != S_OK ||
            range->GetPoint(tomEnd | TA_BASELINE | TA_LEFT, &b.x, &b.y) != S_OK) continue;
        ScreenToClient(window_, &a);
        ScreenToClient(window_, &b);
        if (b.y != a.y || b.x <= a.x) b.x = a.x + std::lround(28 * s);
        if (!format && FAILED(writing_->CreateTextFormat(L"Segoe UI Emoji", nullptr, DWRITE_FONT_WEIGHT_NORMAL,
                DWRITE_FONT_STYLE_NORMAL, DWRITE_FONT_STRETCH_NORMAL, 20 * s, L"pt-BR", &format))) return;
        if (!ink) target->CreateSolidColorBrush(color(options_.palette.ink), &ink);
        ComPtr<IDWriteTextLayout> layout;
        DWRITE_TEXT_METRICS metrics{};
        DWRITE_LINE_METRICS line{};
        UINT32 count = 0;
        const auto length = static_cast<UINT32>(text.size());
        if (FAILED(writing_->CreateTextLayout(text.c_str(), length, format.Get(), 1000, 1000, &layout)) ||
            FAILED(layout->GetMetrics(&metrics))) continue;
        // O controle reserva a largura do desenho sem cor, um pouco menor.
        const auto room = static_cast<float>(b.x - a.x);
        if (metrics.width > room) layout->SetFontSize(20 * s * room / metrics.width, {0, length});
        if (FAILED(layout->GetLineMetrics(&line, 1, &count))) continue;
        const auto& p = options_.palette;
        const bool picked = begin >= chosen.cpMin && stop <= chosen.cpMax;
        const auto left = static_cast<float>(a.x), base = static_cast<float>(a.y);
        target->PushAxisAlignedClip({left, base - 20 * s, static_cast<float>(b.x), base + 6 * s}, D2D1_ANTIALIAS_MODE_ALIASED);
        target->Clear(picked ? color(p.selection) : color(p.back, translucent ? p.opacity : 1));
        target->DrawTextLayout({left, base - line.baseline}, layout.Get(), ink.Get(), D2D1_DRAW_TEXT_OPTIONS_ENABLE_COLOR_FONT);
        target->PopAxisAlignedClip();
        ++emojis;
    }
}

void Editor::paint(ID2D1RenderTarget* target) {
    const auto& p = options_.palette;
    RECT client{};
    GetClientRect(window_, &client);
    const auto rect = area();
    const float s = unit();
    auto back = color(p.back, translucent ? p.opacity : 1);
    target->Clear(back);
    ComPtr<ID2D1SolidColorBrush> ink, dim, live;
    target->CreateSolidColorBrush(color(p.ink), &ink);
    target->CreateSolidColorBrush(color(p.dim), &dim);
    target->CreateSolidColorBrush(color(p.caret), &live);
    // Fundo translúcido não aceita suavização colorida das letras.
    target->SetTextAntialiasMode(D2D1_TEXT_ANTIALIAS_MODE_GRAYSCALE);
    ComPtr<IDWriteTextFormat> format;
    if (SUCCEEDED(writing_->CreateTextFormat(L"Segoe UI Variable Text", nullptr, DWRITE_FONT_WEIGHT_NORMAL,
                                            DWRITE_FONT_STYLE_NORMAL, DWRITE_FONT_STRETCH_NORMAL, 14 * s, L"pt-BR", &format))) {
        constexpr wchar_t title[] = L"Prova D2 · texto fictício";
        target->DrawTextW(title, ARRAYSIZE(title) - 1, format.Get(),
                          {side * s, 16 * s, client.right - side * s, header * s}, dim.Get());
    }
    if (p.contrast) target->DrawRectangle({1, 1, client.right - 1.f, client.bottom - 1.f}, ink.Get(), 2 * s);
    target->PushAxisAlignedClip(box(rect), D2D1_ANTIALIAS_MODE_ALIASED);
    RECTL bounds{rect.left, rect.top, rect.right, rect.bottom};
    services_->TxDrawD2D(target, &bounds, nullptr, TXTVIEW_ACTIVE);
    // Só o que está à vista. Consultar isto por trecho destacado deixava cada quadro com 15 ms.
    POINTL top{rect.left, rect.top}, low{rect.right - 1, rect.bottom - 1};
    visible_ = {static_cast<LONG>(send(EM_CHARFROMPOS, 0, reinterpret_cast<LPARAM>(&top))),
                static_cast<LONG>(send(EM_CHARFROMPOS, 0, reinterpret_cast<LPARAM>(&low)))};
    emoji(target);
    underline(target);
    if (caret_visible_ && GetFocus() == window_) {
        auto bar = box(caret_);
        bar.right = bar.left + 2 * s;
        target->FillRectangle(bar, live.Get());
    }
    target->PopAxisAlignedClip();
}

void Editor::present() {
    if (!context_) return;
    ComPtr<IDXGISurface> surface;
    ComPtr<ID2D1Bitmap1> bitmap;
    if (FAILED(chain_->GetBuffer(0, IID_PPV_ARGS(&surface)))) return;
    const auto properties = D2D1::BitmapProperties1(D2D1_BITMAP_OPTIONS_TARGET | D2D1_BITMAP_OPTIONS_CANNOT_DRAW,
        D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED));
    if (FAILED(context_->CreateBitmapFromDxgiSurface(surface.Get(), &properties, &bitmap))) return;
    context_->SetTarget(bitmap.Get());
    context_->BeginDraw();
    const int edits = changes;
    const auto start = std::chrono::steady_clock::now();
    paint(context_.Get());
    context_->EndDraw();
    context_->SetTarget(nullptr);
    const auto drawn = std::chrono::steady_clock::now();
    chain_->Present(0, 0);
    draw_time += drawn - start;
    present_time += std::chrono::steady_clock::now() - drawn;
    ++frames;
    shown = std::chrono::steady_clock::now();
    painted = edits;
}

// O mesmo desenho da tela, em um dispositivo por software.
bool Editor::picture(Image& image) {
    RECT rect{};
    GetClientRect(window_, &rect);
    if (!offline_) {
        ComPtr<ID3D11Device> d3d;
        ComPtr<IDXGIDevice> dxgi;
        ComPtr<ID2D1Device> drawing;
        if (FAILED(D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_WARP, nullptr, D3D11_CREATE_DEVICE_BGRA_SUPPORT,
                                     nullptr, 0, D3D11_SDK_VERSION, &d3d, nullptr, nullptr)) || FAILED(d3d.As(&dxgi)) ||
            FAILED(factory_->CreateDevice(dxgi.Get(), &drawing)) ||
            FAILED(drawing->CreateDeviceContext(D2D1_DEVICE_CONTEXT_OPTIONS_NONE, &offline_))) return false;
    }
    image.width = rect.right;
    image.height = rect.bottom;
    const D2D1_SIZE_U size{image.width, image.height};
    auto properties = D2D1::BitmapProperties1(D2D1_BITMAP_OPTIONS_TARGET,
        D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED), 96, 96);
    ComPtr<ID2D1Bitmap1> bitmap, copy;
    if (FAILED(offline_->CreateBitmap(size, nullptr, 0, properties, &bitmap))) return false;
    offline_->SetTarget(bitmap.Get());
    offline_->BeginDraw();
    paint(offline_.Get());
    const auto drawn = offline_->EndDraw();
    offline_->SetTarget(nullptr);
    properties.bitmapOptions = D2D1_BITMAP_OPTIONS_CPU_READ | D2D1_BITMAP_OPTIONS_CANNOT_DRAW;
    D2D1_MAPPED_RECT map{};
    if (FAILED(drawn) || FAILED(offline_->CreateBitmap(size, nullptr, 0, properties, &copy)) ||
        FAILED(copy->CopyFromBitmap(nullptr, bitmap.Get(), nullptr)) || FAILED(copy->Map(D2D1_MAP_OPTIONS_READ, &map))) return false;
    image.data.resize(size.width * size.height * 4);
    for (UINT y = 0; y < size.height; ++y) memcpy(&image.data[y * size.width * 4], map.bits + y * map.pitch, size.width * 4);
    copy->Unmap();
    return true;
}

bool Editor::save(const std::wstring& path) {
    Image image;
    return picture(image) && write_png(image, path);
}

Zone Editor::zone(POINT p) const {
    RECT client{};
    GetClientRect(window_, &client);
    const int border = std::lround(edge * unit());
    if (p.x < border || p.y < border || p.x >= client.right - border || p.y >= client.bottom - border) return Zone::resize;
    const auto text = area();
    return PtInRect(&text, p) ? Zone::text : Zone::drag;
}

// Uma janela parada não recebeu WM_DPICHANGED quando a escala do monitor mudou. Só depois de ser movida.
void Editor::follow() {
    UINT x = 0, y = 0;
    if (FAILED(GetDpiForMonitor(MonitorFromWindow(window_, MONITOR_DEFAULTTONEAREST), MDT_EFFECTIVE_DPI, &x, &y)) || x == dpi_) return;
    RECT r{};
    GetWindowRect(window_, &r);
    const int width = MulDiv(r.right - r.left, x, dpi_), height = MulDiv(r.bottom - r.top, x, dpi_);
    dpi_ = x;
    SetWindowPos(window_, nullptr, 0, 0, width, height, SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE);
    scale(x);
}

void Editor::pull(int x, int y) {
    auto r = start_;
    if (grip_ == HTCAPTION) OffsetRect(&r, x, y);
    const auto least = std::lround(380 * unit()), most = std::lround(900 * unit()), low = std::lround(160 * unit());
    const auto width = [&](LONG value) { return std::clamp(value, least, most); };
    if (grip_ == HTRIGHT || grip_ == HTTOPRIGHT || grip_ == HTBOTTOMRIGHT) r.right = r.left + width(r.right - r.left + x);
    if (grip_ == HTLEFT || grip_ == HTTOPLEFT || grip_ == HTBOTTOMLEFT) r.left = r.right - width(r.right - r.left - x);
    if (grip_ == HTBOTTOM || grip_ == HTBOTTOMLEFT || grip_ == HTBOTTOMRIGHT) r.bottom = r.top + std::max(low, r.bottom - r.top + y);
    if (grip_ == HTTOP || grip_ == HTTOPLEFT || grip_ == HTTOPRIGHT) r.top = r.bottom - std::max(low, r.bottom - r.top - y);
    SetWindowPos(window_, nullptr, r.left, r.top, r.right - r.left, r.bottom - r.top, SWP_NOZORDER | SWP_NOACTIVATE);
}

LRESULT CALLBACK Editor::route(HWND window, UINT message, WPARAM w, LPARAM l) {
    if (message == WM_NCCREATE)
        SetWindowLongPtrW(window, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(reinterpret_cast<CREATESTRUCTW*>(l)->lpCreateParams));
    auto* self = reinterpret_cast<Editor*>(GetWindowLongPtrW(window, GWLP_USERDATA));
    if (!self) return DefWindowProcW(window, message, w, l);
    if (message == WM_NCDESTROY) {
        self->window_ = nullptr;
        SetWindowLongPtrW(window, GWLP_USERDATA, 0);
        return DefWindowProcW(window, message, w, l);
    }
    if (!self->window_) self->window_ = window;
    return self->handle(message, w, l);
}

LRESULT Editor::handle(UINT message, WPARAM w, LPARAM l) {
    const auto standard = [&] { return DefWindowProcW(window_, message, w, l); };
    if (!services_) return message == WM_NCCALCSIZE && w ? 0 : standard();
    switch (message) {
    case WM_NCCALCSIZE:
        return w ? 0 : standard();
    case WM_NCACTIVATE:
        // Sem isto o Windows troca o fundo translúcido por cor sólida quando a janela está inativa.
        return options_.keep_active ? DefWindowProcW(window_, message, TRUE, -1) : standard();
    case WM_ACTIVATE:
        if (LOWORD(w) != WA_INACTIVE) ++activations;
        return standard();
    case WM_MOUSEACTIVATE:
        return MA_NOACTIVATE;
    case WM_NCHITTEST: {
        POINT p{GET_X_LPARAM(l), GET_Y_LPARAM(l)};
        ScreenToClient(window_, &p);
        const auto where = zone(p);
        if (where == Zone::text) return HTCLIENT;
        if (where == Zone::drag) return HTCAPTION;
        RECT client{};
        GetClientRect(window_, &client);
        const int border = std::lround(edge * unit());
        const int column = p.x < border ? 0 : p.x >= client.right - border ? 2 : 1;
        const int row = p.y < border ? 0 : p.y >= client.bottom - border ? 2 : 1;
        constexpr LRESULT codes[3][3]{{HTTOPLEFT, HTTOP, HTTOPRIGHT}, {HTLEFT, HTCLIENT, HTRIGHT}, {HTBOTTOMLEFT, HTBOTTOM, HTBOTTOMRIGHT}};
        return codes[row][column];
    }
    case WM_NCLBUTTONDOWN:
        // O laço modal do Windows ativa a janela dentro do processo, mesmo sem trazê-la para a frente.
        if (options_.native_drag || w < HTCAPTION || w > HTBOTTOMRIGHT) return standard();
        grip_ = w;
        GetCursorPos(&grab_);
        GetWindowRect(window_, &start_);
        SetCapture(window_);
        return 0;
    case WM_LBUTTONDOWN:
        // Só o clique no texto ativa a janela.
        if (GetForegroundWindow() != window_) SetForegroundWindow(window_);
        SetFocus(window_);
        return send(message, w, l);
    case WM_MOUSEMOVE:
        if (grip_) {
            POINT p{};
            GetCursorPos(&p);
            pull(p.x - grab_.x, p.y - grab_.y);
            return 0;
        }
        return send(message, w, l);
    case WM_LBUTTONUP:
        if (grip_) {
            grip_ = 0;
            ReleaseCapture();
            return 0;
        }
        return send(message, w, l);
    case WM_SETCURSOR:
        if (LOWORD(l) == HTCLIENT) {
            POINT p{};
            GetCursorPos(&p);
            ScreenToClient(window_, &p);
            const auto rect = area();
            if (zone(p) == Zone::text) {
                services_->OnTxSetCursor(DVASPECT_CONTENT, -1, nullptr, nullptr, nullptr, nullptr, &rect, p.x, p.y);
                return TRUE;
            }
        }
        return standard();
    case WM_MOVE: ++moves; return 0;
    case WM_SIZE:
        ++sizes;
        if (chain_) chain_->ResizeBuffers(0, std::max<UINT>(1, LOWORD(l)), std::max<UINT>(1, HIWORD(l)), DXGI_FORMAT_UNKNOWN, 0);
        refresh();
        return 0;
    case WM_GETMINMAXINFO: {
        auto* limits = reinterpret_cast<MINMAXINFO*>(l);
        limits->ptMinTrackSize = {std::lround(380 * unit()), std::lround(160 * unit())};
        limits->ptMaxTrackSize.x = std::lround(900 * unit());
        return 0;
    }
    case WM_DPICHANGED: {
        const auto* rect = reinterpret_cast<const RECT*>(l);
        ++scales;
        // O aviso pode chegar depois da conferência própria. O tamanho já está certo.
        if (dpi_ == HIWORD(w)) return 0;
        dpi_ = HIWORD(w);
        SetWindowPos(window_, nullptr, rect->left, rect->top, rect->right - rect->left, rect->bottom - rect->top, SWP_NOZORDER | SWP_NOACTIVATE);
        scale(dpi_);
        return 0;
    }
    case WM_DISPLAYCHANGE:
        follow();
        return standard();
    case WM_SYSCOLORCHANGE:
    case WM_SETTINGCHANGE:
    case WM_THEMECHANGED: {
        follow();
        HIGHCONTRASTW state{sizeof(state), 0, nullptr};
        SystemParametersInfoW(SPI_GETHIGHCONTRAST, sizeof(state), &state, 0);
        const bool contrast = (state.dwFlags & HCF_HIGHCONTRASTON) != 0;
        if (contrast) { ++contrasts; palette(system_contrast()); }
        else if (options_.palette.contrast) palette(light());
        else backdrop();
        return 0;
    }
    case WM_GETOBJECT:
        if (static_cast<long>(l) == UiaRootObjectId) return UiaReturnRawElementProvider(window_, w, l, root_);
        return standard();
    case WM_SETFOCUS:
        ++focuses;
        services_->OnTxUIActivate();
        send(message, w, l);
        // O leitor de tela precisa saber que o foco está no texto, e não na moldura.
        if (provider_ && UiaClientsAreListening()) UiaRaiseAutomationEvent(provider_.Get(), UIA_AutomationFocusChangedEventId);
        return 0;
    case WM_KILLFOCUS:
        send(message, w, l);
        services_->OnTxUIDeactivate();
        return 0;
    case WM_ERASEBKGND: return 1;
    case WM_PAINT: {
        PAINTSTRUCT paint_{};
        BeginPaint(window_, &paint_);
        EndPaint(window_, &paint_);
        present();
        return 0;
    }
    case WM_DESTROY:
        UiaReturnRawElementProvider(window_, 0, 0, nullptr);
        return 0;
    case WM_KEYDOWN:
        received = std::chrono::steady_clock::now();
        // Sem isto, Ctrl+B, Ctrl+1 e outros atalhos do controle mudariam a formatação.
        if (GetKeyState(VK_CONTROL) < 0 && GetKeyState(VK_MENU) >= 0) {
            constexpr WORD allowed[]{'A', 'Z', 'Y', VK_LEFT, VK_RIGHT, VK_UP, VK_DOWN, VK_HOME, VK_END, VK_BACK, VK_DELETE};
            if (w == 'C' || w == 'X') { copy(w == 'X'); return 0; }
            if (w == 'V') { paste(); return 0; }
            if (std::find(std::begin(allowed), std::end(allowed), w) == std::end(allowed)) return 0;
        }
        [[fallthrough]];
    case WM_CHAR:
        // A tradução da tecla ainda enviaria o caractere de controle, e Ctrl+I viraria tabulação.
        if (message == WM_CHAR && w < 32 && GetKeyState(VK_CONTROL) < 0 && GetKeyState(VK_MENU) >= 0) return 0;
        [[fallthrough]];
    case WM_LBUTTONDBLCLK: case WM_RBUTTONDOWN: case WM_RBUTTONUP: case WM_MOUSEWHEEL:
    case WM_KEYUP: case WM_DEADCHAR: case WM_SYSKEYDOWN: case WM_SYSKEYUP: case WM_SYSCHAR:
    case WM_SYSDEADCHAR: case WM_UNICHAR: case WM_TIMER: case WM_CAPTURECHANGED: case WM_INPUTLANGCHANGE:
    case WM_IME_STARTCOMPOSITION: case WM_IME_COMPOSITION: case WM_IME_ENDCOMPOSITION: case WM_IME_NOTIFY: case WM_IME_CHAR:
    case WM_IME_REQUEST: case WM_IME_SETCONTEXT: case WM_IME_SELECT: {
        LRESULT result = 0;
        // S_FALSE e S_MSG_KEY_IGNORED devolvem a mensagem ao Windows.
        return services_->TxSendMessage(message, w, l, &result) == S_OK ? result : standard();
    }
    default:
        return standard();
    }
}
} // namespace proof
