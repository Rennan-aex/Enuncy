#include "text_box.hpp"

#include <algorithm>
#include <cmath>

namespace enuncy {
namespace {
// Os identificadores ficam em DLLs sem biblioteca de importação no SDK.
constexpr GUID text_services2{0x8d33f741, 0xcf58, 0x11ce, {0xa8, 0x9d, 0x00, 0xaa, 0x00, 0x6c, 0xad, 0xc5}};
constexpr GUID text_host2{0x13e670f5, 0x1a5a, 0x11cf, {0xab, 0xeb, 0x00, 0xaa, 0x00, 0xb6, 0x5e, 0xa1}};
D2D1_COLOR_F color(COLORREF value, float opacity = 1) {
    return {GetRValue(value) / 255.f, GetGValue(value) / 255.f, GetBValue(value) / 255.f, opacity};
}
} // namespace

TextBox::~TextBox() {
    provider_.Reset();
    document_.Reset();
    // ShutdownTextServices derrubou o processo na prova de D2. A liberação simples basta.
    if (services_) services_->OnTxInPlaceDeactivate();
    services_.Reset();
}

HRESULT TextBox::QueryInterface(REFIID id, void** out) {
    *out = id == __uuidof(IUnknown) || id == text_host2 ? static_cast<ITextHost2*>(this) : nullptr;
    return *out ? S_OK : E_NOINTERFACE;
}

void TextBox::formats() {
    character_ = {};
    character_.cbSize = sizeof(character_);
    character_.dwMask = CFM_FACE | CFM_SIZE | CFM_COLOR | CFM_CHARSET;
    // 20 px, entrelinha de 1,6 e 0,7 linha entre parágrafos a 100%. O zoom do controle cuida das outras escalas.
    character_.yHeight = 300;
    character_.crTextColor = colors_.ink;
    character_.bCharSet = DEFAULT_CHARSET;
    wcscpy_s(character_.szFaceName, L"Segoe UI Variable Text");
    paragraph_ = {};
    paragraph_.cbSize = sizeof(paragraph_);
    paragraph_.dwMask = PFM_LINESPACING | PFM_SPACEAFTER;
    paragraph_.bLineSpacingRule = 4;
    paragraph_.dyLineSpacing = 480;
    paragraph_.dySpaceAfter = 210;
}

bool TextBox::create(HWND window, IDWriteFactory* writing, UINT synced) {
    window_ = window;
    writing_ = writing;
    synced_ = synced;
    formats();
    // Fica carregada até o processo sair. O provedor de acessibilidade pode sobreviver à janela.
    const auto library = LoadLibraryExW(L"msftedit.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
    const auto make = library ? reinterpret_cast<PCreateTextServices>(GetProcAddress(library, "CreateTextServices")) : nullptr;
    ComPtr<IUnknown> unknown;
    if (!make || FAILED(make(nullptr, this, &unknown))) return false;
    const auto* id = reinterpret_cast<const GUID*>(GetProcAddress(library, "IID_ITextServices2"));
    if (FAILED(unknown->QueryInterface(id ? *id : text_services2, reinterpret_cast<void**>(services_.GetAddressOf()))) ||
        FAILED(unknown.As(&document_))) return false;
    send(EM_SETEDITSTYLE, SES_USECTF | SES_NOFOCUSLINKNOTIFY, SES_USECTF);
    // Seleção opaca, com a cor de texto própria. O padrão mistura a cor com a do fundo.
    constexpr LPARAM extended = SES_EX_NOACETATESELECTION | SES_EX_USEMOUSEWPARAM;
    send(EM_SETEDITSTYLEEX, extended, extended);
    send(EM_SETEVENTMASK, 0, ENM_CHANGE);
    // O histórico é o do núcleo.
    send(EM_SETUNDOLIMIT, 0);
    services_->OnTxInPlaceActivate(&area_);
    services_->TxSetText(L"");
    edited_ = false;
    // Sem nome próprio, o leitor de tela anuncia "RichEdit Control".
    send(EM_SETUIANAME, 0, reinterpret_cast<LPARAM>(L"Texto do ditado"));
    send(EM_SETPARAFORMAT, 0, reinterpret_cast<LPARAM>(&paragraph_));
    scale(dpi_);
    return true;
}

HRESULT TextBox::TxGetExtent(LPSIZEL extent) {
    HDC dc = GetDC(window_);
    extent->cx = MulDiv(area_.right - area_.left, 2540, GetDeviceCaps(dc, LOGPIXELSX));
    extent->cy = MulDiv(area_.bottom - area_.top, 2540, GetDeviceCaps(dc, LOGPIXELSY));
    ReleaseDC(window_, dc);
    return S_OK;
}

HRESULT TextBox::TxGetPropertyBits(DWORD mask, DWORD* bits) {
    *bits = mask & (TXTBIT_RICHTEXT | TXTBIT_MULTILINE | TXTBIT_WORDWRAP | TXTBIT_D2DDWRITE | TXTBIT_DISABLEDRAG);
    return S_OK;
}

COLORREF TextBox::TxGetSysColor(int index) {
    switch (index) {
    case COLOR_WINDOW: return colors_.back;
    case COLOR_WINDOWTEXT: return colors_.ink;
    case COLOR_HIGHLIGHT: return colors_.selection;
    case COLOR_HIGHLIGHTTEXT: return colors_.selected;
    default: return GetSysColor(index);
    }
}

BOOL TextBox::TxCreateCaret(HBITMAP, INT width, INT height) {
    caret_.right = caret_.left + std::max(1, width);
    caret_.bottom = caret_.top + height;
    // O cursor do sistema fica invisível. Serve à Lupa e a outros recursos que o seguem.
    return CreateCaret(window_, nullptr, std::max(1, width), height);
}
BOOL TextBox::TxShowCaret(BOOL show) {
    caret_visible_ = show != FALSE;
    dirty = true;
    return TRUE;
}
BOOL TextBox::TxSetCaretPos(INT x, INT y) {
    OffsetRect(&caret_, x - caret_.left, y - caret_.top);
    dirty = true;
    return SetCaretPos(x, y);
}

LRESULT TextBox::send(UINT message, WPARAM w, LPARAM l) {
    LRESULT result = 0;
    if (services_) services_->TxSendMessage(message, w, l, &result);
    return result;
}
bool TextBox::route(UINT message, WPARAM w, LPARAM l, LRESULT& result) {
    // S_FALSE e S_MSG_KEY_IGNORED devolvem a mensagem ao Windows.
    routing_ = true;
    const bool used = services_ && services_->TxSendMessage(message, w, l, &result) == S_OK;
    routing_ = false;
    return used;
}
HRESULT TextBox::TxNotify(DWORD code, void*) {
    if (code != EN_CHANGE || writing_text_) return S_OK;
    ++changes;
    edited_ = true;
    if (!routing_) PostMessageW(window_, synced_, 0, 0);
    return S_OK;
}

CHARRANGE TextBox::selection() {
    CHARRANGE range{};
    send(EM_EXGETSEL, 0, reinterpret_cast<LPARAM>(&range));
    // O controle tem uma marca de parágrafo a mais no fim.
    const auto size = static_cast<LONG>(text_.size());
    return {std::clamp(range.cpMin, 0L, size), std::clamp(range.cpMax, 0L, size)};
}
void TextBox::select(LONG begin, LONG end, bool reveal) {
    const auto now = selection();
    const LONG at = scroll();
    if (now.cpMin != begin || now.cpMax != end) {
        CHARRANGE range{begin, end};
        send(EM_EXSETSEL, 0, reinterpret_cast<LPARAM>(&range));
        dirty = true;
    }
    if (reveal) send(EM_SCROLLCARET);
    else scroll(at);
}

std::optional<TextBox::Edit> TextBox::take() {
    if (!edited_) return {};
    edited_ = false;
    ComPtr<ITextRange> all;
    BSTR raw = nullptr;
    if (FAILED(document_->Range(0, tomForward, &all)) || FAILED(all->GetText(&raw))) return {};
    std::wstring value(raw ? raw : L"", SysStringLen(raw));
    SysFreeString(raw);
    if (!value.empty() && value.back() == L'\r') value.pop_back();
    for (auto& c : value) if (c == L'\r' || c == L'\v') c = L'\n';
    if (value == text_) return {};
    CHARRANGE caret{};
    send(EM_EXGETSEL, 0, reinterpret_cast<LPARAM>(&caret));
    // A mudança termina no cursor. Sem isto, uma letra repetida pareceria digitada no fim da repetição.
    const auto stop = std::clamp<std::size_t>(caret.cpMax, 0, value.size());
    auto last = value.size() - stop;
    if (last > text_.size() || value.compare(stop, last, text_, text_.size() - last, last) != 0) {
        last = 0;
        const auto least = std::min(value.size(), text_.size());
        while (last < least && value[value.size() - 1 - last] == text_[text_.size() - 1 - last]) ++last;
    }
    if (last && IS_LOW_SURROGATE(value[value.size() - last])) --last;
    const auto least = std::min(value.size(), text_.size()) - last;
    std::size_t first = 0;
    while (first < least && value[first] == text_[first]) ++first;
    if (first && IS_HIGH_SURROGATE(value[first - 1])) --first;
    Edit edit{static_cast<LONG>(first), static_cast<LONG>(text_.size() - last), value.substr(first, value.size() - last - first)};
    text_ = std::move(value);
    return edit;
}

void TextBox::colors(const TextColors& value) {
    colors_ = value;
    formats();
    send(EM_SETCHARFORMAT, SCF_ALL, reinterpret_cast<LPARAM>(&character_));
    if (services_) services_->OnTxPropertyBitsChange(TXTBIT_CHARFORMATCHANGE, TXTBIT_CHARFORMATCHANGE);
    dirty = true;
}
void TextBox::scale(UINT dpi) {
    dpi_ = dpi;
    HDC dc = GetDC(window_);
    const int base = GetDeviceCaps(dc, LOGPIXELSY);
    ReleaseDC(window_, dc);
    send(EM_SETZOOM, dpi_, base);
    dirty = true;
}
void TextBox::area(const RECT& value) {
    if (EqualRect(&area_, &value)) return;
    area_ = value;
    if (services_) services_->OnTxPropertyBitsChange(TXTBIT_CLIENTRECTCHANGE | TXTBIT_EXTENTCHANGE, TXTBIT_CLIENTRECTCHANGE | TXTBIT_EXTENTCHANGE);
    dirty = true;
}

CHARRANGE TextBox::text(const std::wstring& value) {
    if (value == text_) return {0, 0};
    std::size_t first = 0, last = 0;
    const auto least = std::min(value.size(), text_.size());
    while (first < least && value[first] == text_[first]) ++first;
    while (last < least - first && value[value.size() - 1 - last] == text_[text_.size() - 1 - last]) ++last;
    // Um par substituto muda inteiro.
    if (first && IS_HIGH_SURROGATE(value[first - 1])) --first;
    if (last && IS_LOW_SURROGATE(value[value.size() - last])) --last;
    auto piece = value.substr(first, value.size() - first - last);
    const auto length = static_cast<LONG>(piece.size());
    std::replace(piece.begin(), piece.end(), L'\n', L'\r');
    ComPtr<ITextRange> range;
    if (document_ && SUCCEEDED(document_->Range(static_cast<long>(first), static_cast<long>(text_.size() - last), &range))) {
        const auto raw = SysAllocStringLen(piece.data(), static_cast<UINT>(piece.size()));
        writing_text_ = true;
        range->SetText(raw);
        writing_text_ = false;
        SysFreeString(raw);
    }
    text_ = value;
    dirty = true;
    return {static_cast<LONG>(first), static_cast<LONG>(first) + length};
}

void TextBox::dim(const std::vector<CHARRANGE>& ranges) {
    const auto paint = [&](LONG begin, LONG end, COLORREF value) {
        ComPtr<ITextRange> range;
        ComPtr<ITextFont> font;
        if (document_ && SUCCEEDED(document_->Range(begin, end, &range)) && SUCCEEDED(range->GetFont(&font))) font->SetForeColor(value);
    };
    writing_text_ = true;
    paint(0, static_cast<LONG>(text_.size()) + 1, colors_.ink);
    for (const auto& r : ranges) paint(r.cpMin, r.cpMax, colors_.dim);
    writing_text_ = false;
    dirty = true;
}

LONG TextBox::content_height() {
    POINTL first{}, last{};
    const auto end = static_cast<LPARAM>(text_.size());
    send(EM_POSFROMCHAR, reinterpret_cast<WPARAM>(&first), 0);
    send(EM_POSFROMCHAR, reinterpret_cast<WPARAM>(&last), end);
    return last.y - first.y + std::lround(32 * unit());
}
LONG TextBox::scroll() {
    POINT at{};
    send(EM_GETSCROLLPOS, 0, reinterpret_cast<LPARAM>(&at));
    return at.y;
}
void TextBox::scroll(LONG y) {
    const LONG most = std::max<LONG>(0, content_height() + std::lround(10 * unit()) - (area_.bottom - area_.top));
    POINT at{0, std::clamp<LONG>(y, 0, most)};
    if (at.y == scroll()) return;
    send(EM_SETSCROLLPOS, 0, reinterpret_cast<LPARAM>(&at));
    dirty = true;
}

LONG TextBox::character(POINT point) {
    POINTL at{point.x, point.y};
    return static_cast<LONG>(send(EM_CHARFROMPOS, 0, reinterpret_cast<LPARAM>(&at)));
}

std::vector<TextBox::Piece> TextBox::pieces(LONG begin, LONG end) {
    std::vector<Piece> found;
    for (LONG at = std::max(begin, visible_.cpMin); at < end && at <= visible_.cpMax;) {
        const auto line = send(EM_EXLINEFROMCHAR, 0, at);
        const auto next = static_cast<LONG>(send(EM_LINEINDEX, line + 1));
        LONG stop = next > at ? std::min(end, next) : end;
        const auto after = stop;
        // A borda direita é a do último caractere visível, para não avançar sobre o espaço nem sobre a linha seguinte.
        while (stop > at + 1 && (text_[stop - 1] == L' ' || text_[stop - 1] == L'\n')) --stop;
        ComPtr<ITextRange> range;
        POINT a{}, b{};
        const bool placed = SUCCEEDED(document_->Range(at, stop, &range)) &&
            range->GetPoint(tomStart | TA_BASELINE | TA_LEFT, &a.x, &a.y) == S_OK &&
            SUCCEEDED(range->SetRange(stop - 1, stop)) &&
            range->GetPoint(tomStart | TA_BASELINE | TA_RIGHT, &b.x, &b.y) == S_OK;
        if (placed) {
            ScreenToClient(window_, &a);
            ScreenToClient(window_, &b);
            if (b.x > a.x) found.push_back({static_cast<float>(a.x), static_cast<float>(b.x), static_cast<float>(a.y)});
        }
        at = after;
    }
    return found;
}

void TextBox::look() {
    // Só o que está à vista. Consultar tudo deixava cada quadro com 15 ms na prova.
    visible_ = {character({area_.left, area_.top}), character({area_.right - 1, area_.bottom - 1})};
}

void TextBox::draw(ID2D1RenderTarget* target) {
    if (!services_) return;
    target->SetTextAntialiasMode(D2D1_TEXT_ANTIALIAS_MODE_GRAYSCALE);
    RECTL bounds{area_.left, area_.top, area_.right, area_.bottom};
    services_->TxDrawD2D(target, &bounds, nullptr, TXTVIEW_ACTIVE);
    emoji(target);
    if (caret_visible_ && focused_) {
        ComPtr<ID2D1SolidColorBrush> live;
        target->CreateSolidColorBrush(color(colors_.caret), &live);
        const auto left = static_cast<float>(caret_.left);
        target->FillRectangle({left, static_cast<float>(caret_.top), left + 2 * unit(), static_cast<float>(caret_.bottom)}, live.Get());
    }
    dirty = false;
}

void TextBox::focus(bool on) {
    focused_ = on;
    if (!services_) return;
    if (on) services_->OnTxUIActivate();
    else services_->OnTxUIDeactivate();
}

IRawElementProviderSimple* TextBox::provider(IRawElementProviderWindowlessSite* site) {
    ComPtr<IRicheditWindowlessAccessibility> access;
    if (!provider_ && services_ && SUCCEEDED(services_.As(&access))) access->CreateProvider(site, &provider_);
    return provider_.Get();
}

// O controle desenha emoji sem cor. Cada um é coberto pela versão colorida do DirectWrite.
void TextBox::emoji(ID2D1RenderTarget* target) {
    const float s = unit();
    const auto pair = [&](std::size_t i) {
        return i + 1 < text_.size() && IS_HIGH_SURROGATE(text_[i]) && text_[i] >= 0xd83c && text_[i] <= 0xd83e && IS_LOW_SURROGATE(text_[i + 1]);
    };
    ComPtr<ITextRange> range;
    if (FAILED(document_->Range(0, 0, &range))) return;
    ComPtr<IDWriteTextFormat> format;
    ComPtr<ID2D1SolidColorBrush> ink;
    const auto last = std::min<std::size_t>(text_.size(), std::max<LONG>(0, visible_.cpMax) + 2);
    for (std::size_t i = std::max<LONG>(0, visible_.cpMin); i < last;) {
        if (!pair(i)) { ++i; continue; }
        auto end = i + 2;
        for (;;) {
            // Tom de pele, variação colorida e ligações formam um só desenho.
            if (pair(end) && text_[end] == 0xd83c && text_[end + 1] >= 0xdffb) end += 2;
            else if (end < text_.size() && text_[end] == 0xfe0f) ++end;
            else if (end + 1 < text_.size() && text_[end] == 0x200d) end += pair(end + 1) ? 3 : 2;
            else break;
        }
        const auto begin = static_cast<LONG>(i), stop = static_cast<LONG>(end);
        const auto piece = text_.substr(i, end - i);
        i = end;
        POINT a{}, b{};
        if (FAILED(range->SetRange(begin, stop)) || range->GetPoint(tomStart | TA_BASELINE | TA_LEFT, &a.x, &a.y) != S_OK ||
            range->GetPoint(tomEnd | TA_BASELINE | TA_LEFT, &b.x, &b.y) != S_OK) continue;
        ScreenToClient(window_, &a);
        ScreenToClient(window_, &b);
        if (b.y != a.y || b.x <= a.x) b.x = a.x + std::lround(28 * s);
        if (!format && FAILED(writing_->CreateTextFormat(L"Segoe UI Emoji", nullptr, DWRITE_FONT_WEIGHT_NORMAL,
                DWRITE_FONT_STYLE_NORMAL, DWRITE_FONT_STRETCH_NORMAL, 20 * s, L"pt-BR", &format))) return;
        if (!ink) target->CreateSolidColorBrush(color(colors_.ink), &ink);
        ComPtr<IDWriteTextLayout> layout;
        DWRITE_TEXT_METRICS metrics{};
        DWRITE_LINE_METRICS line{};
        UINT32 count = 0;
        const auto length = static_cast<UINT32>(piece.size());
        if (FAILED(writing_->CreateTextLayout(piece.c_str(), length, format.Get(), 1000, 1000, &layout)) ||
            FAILED(layout->GetMetrics(&metrics))) continue;
        // O controle reserva a largura do desenho sem cor, um pouco menor.
        const auto room = static_cast<float>(b.x - a.x);
        if (metrics.width > room) layout->SetFontSize(20 * s * room / metrics.width, {0, length});
        if (FAILED(layout->GetLineMetrics(&line, 1, &count))) continue;
        const auto left = static_cast<float>(a.x), base = static_cast<float>(a.y);
        target->PushAxisAlignedClip({left, base - 20 * s, static_cast<float>(b.x), base + 6 * s}, D2D1_ANTIALIAS_MODE_ALIASED);
        // O texto fica em uma camada própria. Limpar deixa ver o fundo da janela.
        target->Clear(D2D1_COLOR_F{});
        target->DrawTextLayout({left, base - line.baseline}, layout.Get(), ink.Get(), D2D1_DRAW_TEXT_OPTIONS_ENABLE_COLOR_FONT);
        target->PopAxisAlignedClip();
    }
}
} // namespace enuncy
