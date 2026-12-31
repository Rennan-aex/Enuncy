#include "surface.hpp"

#include <array>
#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdlib>
#include <d2d1effects.h>

namespace enuncy {
namespace {
DWORD personalize(const wchar_t* name, DWORD fallback) {
    DWORD value = fallback, size = sizeof(value);
    RegGetValueW(HKEY_CURRENT_USER, L"Software\\Microsoft\\Windows\\CurrentVersion\\Themes\\Personalize",
                 name, RRF_RT_REG_DWORD, nullptr, &value, &size);
    return value;
}

// Os desenhos do protótipo, em uma grade de 24. Retângulos arredondados viraram caminhos.
constexpr const char* paths[]{
    "",
    "M12 3a3 3 0 0 1 3 3v5a3 3 0 0 1 -6 0V6a3 3 0 0 1 3 -3zM5.5 11.5a6.5 6.5 0 0 0 13 0M12 18v3",
    "M9 6v12M15 6v12",
    "M5 12.5l4.5 4.5L19 7.5",
    "M7 7l10 10M17 7L7 17",
    "M12 9h5a3 3 0 0 1 3 3v5a3 3 0 0 1 -3 3h-5a3 3 0 0 1 -3 -3v-5a3 3 0 0 1 3 -3zM5 15a2 2 0 0 1 -1 -2V6a2 2 0 0 1 2 -2h7a2 2 0 0 1 2 1",
    "M8 5L4 9l4 4M4 9h10a5.5 5.5 0 0 1 0 11h-3",
    "M16 5l4 4l-4 4M20 9H10a5.5 5.5 0 0 0 0 11h3",
    "M12 5v14M5 12h14",
    "M12 4l8 4.5l-8 4.5l-8 -4.5zM4 13l8 4.5l8 -4.5",
    "M19 5l-6 6M13 6v5h5M5 19l6 -6M11 18v-5H6",
    "M12 3c.6 5 3.5 8.4 9 9c-5.5 .6 -8.4 4 -9 9c-.6 -5 -3.5 -8.4 -9 -9c5.5 -.6 8.4 -4 9 -9z",
    "M12 4L3 19.5h18zM12 10v4.5M12 17v.1",
    "M6 9l6 6l6 -6",
    "M6 21V4M6 5c4 -2.5 7 2 12 0v9c-5 2 -8 -2.5 -12 0",
    "M12 4l2.4 5l5.6 .7l-4.1 3.8l1.1 5.5l-5 -2.7l-5 2.7l1.1 -5.5L4 9.7L9.6 9z",
    "M5 5.5A2.5 2.5 0 0 1 7.5 3H19v15H7.5A2.5 2.5 0 0 0 5 20.5zM5 20.5A2.5 2.5 0 0 0 7.5 21H19M9 8h6",
    "M5 6h14v14H5zM5 10h14M9 3v4M15 3v4m-6.5 8l2.5 2.5l4.5 -4.5",
    "M4 10v4M8 7v10M12 4v16M16 8v8M20 10.5v3",
    "M2.5 12C2.5 12 6 5.5 12 5.5C18 5.5 21.5 12 21.5 12C21.5 12 18 18.5 12 18.5C6 18.5 2.5 12 2.5 12zM9.2 12A2.8 2.8 0 0 1 14.8 12A2.8 2.8 0 0 1 9.2 12z",
    "M20.5 3.5L3.5 10.5l6.5 3l3 6.5zM10 13.5l4.5 -4.5",
    "M3.5 18.5v-13h6l2 2.5h9v10.5z",
    "M3.5 12A8.5 8.5 0 0 1 20.5 12A8.5 8.5 0 0 1 3.5 12zM12 11v5M12 8v.1",
    "M7 11h10a2 2 0 0 1 2 2v5a2 2 0 0 1 -2 2h-10a2 2 0 0 1 -2 -2v-5a2 2 0 0 1 2 -2zM8 11V8a4 4 0 0 1 8 0v3",
    "M8 5.5v13l10.5 -6.5z",
    "M8.5 6.5h7a2 2 0 0 1 2 2v7a2 2 0 0 1 -2 2h-7a2 2 0 0 1 -2 -2v-7a2 2 0 0 1 2 -2zM10 3v3.5M14 3v3.5M10 17.5V21M14 17.5V21M3 10h3.5M3 14h3.5M17.5 10H21M17.5 14H21",
    "M4.5 7h15M9.5 7V4.5h5V7M7 7l1 13h8l1 -13",
    "M4 7h9M19 7h1M4 17h1M11 17h9M13.5 7A2.5 2.5 0 0 1 18.5 7A2.5 2.5 0 0 1 13.5 7zM5.5 17A2.5 2.5 0 0 1 10.5 17A2.5 2.5 0 0 1 5.5 17z",
    "M12 4v8M7.5 6.8a7.5 7.5 0 1 0 9 0",
    "M19.5 .5c.4 2.7 1.5 3.8 4 4.2c-2.5 .4 -3.6 1.5 -4 4.2c-.4 -2.7 -1.5 -3.8 -4 -4.2c2.5 -.4 3.6 -1.5 4 -4.2z",
    "M5 5h14v10l-4 4H5zM15 19v-4h4M8.5 9.5h7M8.5 13h4",
    "M4 6h16v12H4zM4.5 7l7.5 6 7.5-6",
    "M7 4h10v16H7zM10 8.5h4M10 12h4M10 15.5h2",
    "M9 4h10v13H9zM5 8v12h10M12 8.5h4M12 12h4",
    "M4 5h13v14H6a2 2 0 0 1-2-2zM17 9h3v8a2 2 0 0 1-2 2h-1M7 8.5h7M7 12h3M7 15h3M12.5 12H14v3h-1.5z",
    "M12 7c-2-1.5-5-2-8-1.5V18c3-.5 6 0 8 1.5 2-1.5 5-2 8-1.5V5.5C17 5 14 5.5 12 7zM12 7v12.5",
    "M12 7c-2-1.5-5-2-8-1.5V18c3-.5 6 0 8 1.5 2-1.5 5-2 8-1.5V5.5C17 5 14 5.5 12 7zM12 7v12.5M7 10c1 0 2 .2 2.5.5M7 13.5c1 0 2 .2 2.5.5M17 10c-1 0-2 .2-2.5.5M17 13.5c-1 0-2 .2-2.5.5",
    "M20 4C12 4 7 9 6 18M6 18l-1.5 2.5M8 14h5c3-1.5 6-5 7-10M10 10.5h6",
    "M6 4h12v16H6zM9 4v16M12 8h3",
    "M6 5.5A1.5 1.5 0 0 1 7.5 4H18v13H7.5A1.5 1.5 0 0 0 6 18.5 1.5 1.5 0 0 0 7.5 20H18v-3",
    "M6 5.5A1.5 1.5 0 0 1 7.5 4H18v13H7.5A1.5 1.5 0 0 0 6 18.5 1.5 1.5 0 0 0 7.5 20H18v-3M14.5 4v7l-2-1.5-2 1.5V4",
    "M4 15.5h15V20H4zM6 11h15v4.5H6zM4 6.5h14V11H4zM8 6.5V11M10 11v4.5M8 15.5V20",
    "M4 4v16h16V4M4 12h16M7 6v6M10 5v7M13 6v6M15.5 6.5 17.5 12M7 14v6M10 14.5V20M13 14v6M16.5 14v6",
    "M12 4a2.5 2.5 0 0 1 2.5 2.5v5a2.5 2.5 0 0 1-5 0v-5A2.5 2.5 0 0 1 12 4zM6.5 11.5a5.5 5.5 0 0 0 11 0M12 17v3",
    "M8.5 12A3.5 3.5 0 0 1 15.5 12A3.5 3.5 0 0 1 8.5 12zM12 4v2M12 18v2M4 12h2M18 12h2M6.3 6.3l1.4 1.4M16.3 16.3l1.4 1.4M17.7 6.3l-1.4 1.4M7.7 16.3l-1.4 1.4",
    "M3.5 17L7.5 7l4 10M5 13.5h5M20 11v6M20 14a2.8 3 0 1 1-5.6 0 2.8 3 0 0 1 5.6 0z",
    "M4 12A8 8 0 0 1 20 12A8 8 0 0 1 4 12zM12 7.5V12l3.2 2",
    "M6.5 15A5.5 5.5 0 0 1 17.5 15A5.5 5.5 0 0 1 6.5 15zM9 10L6 3.5M15 10l3 -6.5M12 13v4",
    "M7 14l5-5 5 5",
    "M4 10a12 12 0 0 1 16 0M7 13.5a7.5 7.5 0 0 1 10 0M10.5 17a2.5 2.5 0 0 1 3 0",
    "M4 10v4h4l5 4V6l-5 4zM17 9a4 4 0 0 1 0 6",
};
static_assert(std::size(paths) == static_cast<std::size_t>(Glyph::count));

void trace(const char* at, ID2D1GeometrySink* sink, bool full) {
    D2D1_POINT_2F p{}, first{};
    char command = 0;
    bool open = false;
    const auto number = [&] {
        while (*at == ' ' || *at == ',') ++at;
        char* end = nullptr;
        const auto value = std::strtof(at, &end);
        at = end;
        return value;
    };
    const auto close = [&](D2D1_FIGURE_END end) {
        if (open) sink->EndFigure(end);
        open = false;
    };
    while (*at) {
        while (*at == ' ') ++at;
        if (std::isalpha(static_cast<unsigned char>(*at))) command = *at++;
        const bool relative = std::islower(static_cast<unsigned char>(command)) != 0;
        const D2D1_POINT_2F from = relative ? p : D2D1_POINT_2F{};
        switch (std::toupper(static_cast<unsigned char>(command))) {
        case 'M':
            close(D2D1_FIGURE_END_OPEN);
            p.x = from.x + number();
            p.y = from.y + number();
            sink->BeginFigure(first = p, full ? D2D1_FIGURE_BEGIN_FILLED : D2D1_FIGURE_BEGIN_HOLLOW);
            open = true;
            // Outro par de números depois do primeiro ponto é uma reta.
            command = relative ? 'l' : 'L';
            break;
        case 'L': p.x = from.x + number(); p.y = from.y + number(); sink->AddLine(p); break;
        case 'H': p.x = from.x + number(); sink->AddLine(p); break;
        case 'V': p.y = from.y + number(); sink->AddLine(p); break;
        case 'C': {
            D2D1_BEZIER_SEGMENT curve{};
            for (auto* q : {&curve.point1, &curve.point2, &curve.point3}) { q->x = from.x + number(); q->y = from.y + number(); }
            p = curve.point3;
            sink->AddBezier(curve);
            break;
        }
        case 'A': {
            D2D1_ARC_SEGMENT arc{};
            arc.size = {number(), 0};
            arc.size.height = number();
            arc.rotationAngle = number();
            arc.arcSize = number() ? D2D1_ARC_SIZE_LARGE : D2D1_ARC_SIZE_SMALL;
            arc.sweepDirection = number() ? D2D1_SWEEP_DIRECTION_CLOCKWISE : D2D1_SWEEP_DIRECTION_COUNTER_CLOCKWISE;
            p.x = from.x + number();
            p.y = from.y + number();
            arc.point = p;
            sink->AddArc(arc);
            break;
        }
        default: close(D2D1_FIGURE_END_CLOSED); p = first; break;
        }
    }
    close(D2D1_FIGURE_END_OPEN);
}

bool make_device(ID2D1Factory1* factory, bool software, ComPtr<IDXGIDevice>& dxgi, ComPtr<ID2D1Device>& device) {
    ComPtr<ID3D11Device> d3d;
    const auto make = [&](D3D_DRIVER_TYPE type) {
        return SUCCEEDED(D3D11CreateDevice(nullptr, type, nullptr, D3D11_CREATE_DEVICE_BGRA_SUPPORT,
                                           nullptr, 0, D3D11_SDK_VERSION, &d3d, nullptr, nullptr));
    };
    return ((!software && make(D3D_DRIVER_TYPE_HARDWARE)) || make(D3D_DRIVER_TYPE_WARP)) && SUCCEEDED(d3d.As(&dxgi)) &&
        SUCCEEDED(factory->CreateDevice(dxgi.Get(), &device));
}
bool make_context(ID2D1Device* device, ComPtr<ID2D1DeviceContext>& context) {
    return device && SUCCEEDED(device->CreateDeviceContext(D2D1_DEVICE_CONTEXT_OPTIONS_NONE, &context));
}
D2D1_BITMAP_PROPERTIES1 pixels(D2D1_BITMAP_OPTIONS options) {
    return {{DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED}, 96, 96, options, nullptr};
}
} // namespace

Palette light_palette() {
    return {RGB(255, 255, 255), RGB(0x15, 0x17, 0x1b), RGB(0x5c, 0x63, 0x6e), RGB(0xdf, 0xe2, 0xe7), RGB(0xf0, 0xf2, 0xf5),
            RGB(0xe0, 0x36, 0x1f), RGB(0x0b, 0x63, 0xd8), RGB(0xbe, 0x41, 0x00), RGB(0xcf, 0xe1, 0xfb), RGB(0x15, 0x17, 0x1b),
            RGB(0xff, 0xd9, 0xd2), RGB(0x15, 0x17, 0x1b), RGB(255, 255, 255), RGB(255, 255, 255), RGB(0xc2, 0x18, 0x2b), RGB(0xff, 0x9d, 0x52), .93f, false};
}
static double shine(const std::array<double, 3>& parts) {
    const auto one = [](double v) { v /= 255; return v <= .04045 ? v / 12.92 : std::pow((v + .055) / 1.055, 2.4); };
    return .2126 * one(parts[0]) + .7152 * one(parts[1]) + .0722 * one(parts[2]);
}
Palette veil(Palette palette, int opacity) {
    if (palette.contrast) return palette;
    palette.opacity = opacity / 100.f;
    const bool night = GetRValue(palette.back) < 128;
    // O desfoque do Windows clareia o que está atrás da janela clara e escurece o que está atrás da escura.
    // Estes são os piores tons, medidos com preto e com branco atrás e com uma folga.
    const double behind = night ? 165 : 130, cover = opacity / 100.;
    const auto parts = [](COLORREF c) { return std::array<double, 3>{double(GetRValue(c)), double(GetGValue(c)), double(GetBValue(c))}; };
    auto under = parts(palette.back);
    for (auto& part : under) part = part * cover + behind * (1 - cover);
    const double back = shine(under) + .05;
    for (COLORREF* text : {&palette.ink, &palette.dim, &palette.blue, &palette.attention, &palette.recording}) {
        const auto from = parts(*text);
        for (int step = 0; step <= 50; ++step) {
            auto to = from;
            for (auto& part : to) part = std::round(part + ((night ? 255 : 0) - part) * step / 50.);
            const double own = shine(to) + .05;
            // A folga cobre o arredondamento da cor de fundo.
            if (std::max(own, back) / std::min(own, back) < 4.55 && step < 50) continue;
            *text = RGB(static_cast<BYTE>(to[0]), static_cast<BYTE>(to[1]), static_cast<BYTE>(to[2]));
            break;
        }
    }
    return palette;
}
Palette dark_palette() {
    return {RGB(0x14, 0x15, 0x17), RGB(0xf3, 0xf3, 0xf1), RGB(0xa8, 0xac, 0xb3), RGB(0x34, 0x37, 0x3c), RGB(0x2a, 0x2d, 0x31),
            RGB(0xff, 0x6a, 0x52), RGB(0x78, 0xb0, 0xff), RGB(0xff, 0x9d, 0x52), RGB(0x1f, 0x44, 0x7a), RGB(0xf3, 0xf3, 0xf1),
            RGB(0x6a, 0x2a, 0x20), RGB(0xf3, 0xf3, 0xf1), RGB(0x15, 0x17, 0x1b), RGB(0x1f, 0x21, 0x24), RGB(0xff, 0x6a, 0x52), RGB(0xbe, 0x41, 0x00), .92f, false};
}
Palette contrast_palette() {
    const auto back = GetSysColor(COLOR_WINDOW), ink = GetSysColor(COLOR_WINDOWTEXT);
    const auto chosen = GetSysColor(COLOR_HIGHLIGHT), over = GetSysColor(COLOR_HIGHLIGHTTEXT);
    return {back, ink, ink, ink, back, ink, GetSysColor(COLOR_HOTLIGHT), ink, chosen, over, back, chosen, over, back, ink, over, 1, true};
}
bool windows_dark() { return !personalize(L"AppsUseLightTheme", 1); }
bool windows_transparency() { return personalize(L"EnableTransparency", 1) != 0; }
bool windows_contrast() {
    HIGHCONTRASTW state{sizeof(state), 0, nullptr};
    return SystemParametersInfoW(SPI_GETHIGHCONTRAST, sizeof(state), &state, 0) && (state.dwFlags & HCF_HIGHCONTRASTON);
}
bool windows_motion() {
    BOOL moving = TRUE;
    SystemParametersInfoW(SPI_GETCLIENTAREAANIMATION, 0, &moving, 0);
    return moving != FALSE;
}
Palette choose_palette(Theme theme) {
    if (windows_contrast()) return contrast_palette();
    return theme == Theme::dark || (theme == Theme::system && windows_dark()) ? dark_palette() : light_palette();
}

D2D1_COLOR_F tint(COLORREF value, float opacity) {
    return {GetRValue(value) / 255.f, GetGValue(value) / 255.f, GetBValue(value) / 255.f, opacity};
}
D2D1_COLOR_F blend(COLORREF from, COLORREF to, float amount, float opacity) {
    const auto a = tint(from), b = tint(to);
    return {a.r + (b.r - a.r) * amount, a.g + (b.g - a.g) * amount, a.b + (b.b - a.b) * amount, opacity};
}

bool Kit::create() {
    const D2D1_STROKE_STYLE_PROPERTIES style{D2D1_CAP_STYLE_ROUND, D2D1_CAP_STYLE_ROUND, D2D1_CAP_STYLE_ROUND, D2D1_LINE_JOIN_ROUND, 10,
                                             D2D1_DASH_STYLE_SOLID, 0};
    ComPtr<ID2D1Factory> base;
    return SUCCEEDED(D2D1CreateFactory(D2D1_FACTORY_TYPE_SINGLE_THREADED, IID_PPV_ARGS(&drawing_))) &&
        SUCCEEDED(drawing_.As(&base)) && SUCCEEDED(base->CreateStrokeStyle(style, nullptr, 0, &round_)) &&
        SUCCEEDED(DWriteCreateFactory(DWRITE_FACTORY_TYPE_SHARED, __uuidof(IDWriteFactory), &writing_));
}
ID2D1Device* Kit::screen(ID2D1Device* spent) {
    ComPtr<ID3D11Device> d3d;
    const bool lost = screen_ && (screen_.Get() == spent || FAILED(dxgi_.As(&d3d)) || FAILED(d3d->GetDeviceRemovedReason()));
    if (screen_ && !lost) return screen_.Get();
    dxgi_.Reset();
    screen_.Reset();
    if (!make_device(drawing(), false, dxgi_, screen_)) {
        dxgi_.Reset();
        screen_.Reset();
        return nullptr;
    }
    ++screens;
    return screen_.Get();
}
ID2D1Geometry* Kit::glyph(Glyph glyph) {
    const auto index = static_cast<std::size_t>(glyph);
    auto& path = glyphs_[index];
    if (!path) {
        ComPtr<ID2D1GeometrySink> sink;
        if (FAILED(drawing_->CreatePathGeometry(&path)) || FAILED(path->Open(&sink))) return nullptr;
        trace(paths[index], sink.Get(), glyph == Glyph::gleam);
        sink->Close();
    }
    return path.Get();
}
ComPtr<IDWriteTextLayout> Kit::layout(const std::wstring& text, Type type, float width, bool wrap) {
    ComPtr<IDWriteTextFormat> format;
    ComPtr<IDWriteTextLayout> made;
    if (FAILED(writing_->CreateTextFormat(type.face == Face::keys ? L"Segoe UI" : L"Segoe UI Variable Text", nullptr,
            type.face == Face::strong ? DWRITE_FONT_WEIGHT_SEMI_BOLD : type.face == Face::bold ? DWRITE_FONT_WEIGHT_BOLD : DWRITE_FONT_WEIGHT_NORMAL, DWRITE_FONT_STYLE_NORMAL,
            DWRITE_FONT_STRETCH_NORMAL, type.size, L"pt-BR", &format))) return made;
    format->SetWordWrapping(wrap ? DWRITE_WORD_WRAPPING_WRAP : DWRITE_WORD_WRAPPING_NO_WRAP);
    // A caixa da fonte fica no meio da entrelinha, como no protótipo.
    if (type.line) format->SetLineSpacing(DWRITE_LINE_SPACING_METHOD_UNIFORM, type.line, (type.line - type.size * 1.33f) / 2 + type.size * 1.079f);
    writing_->CreateTextLayout(text.c_str(), static_cast<UINT32>(text.size()), format.Get(), width > 0 ? width : 10000, 10000, &made);
    ComPtr<IDWriteTypography> digits;
    if (type.even && made && SUCCEEDED(writing_->CreateTypography(&digits)) && SUCCEEDED(digits->AddFontFeature({DWRITE_FONT_FEATURE_TAG_TABULAR_FIGURES, 1})))
        made->SetTypography(digits.Get(), {0, static_cast<UINT32>(text.size())});
    return made;
}
float Kit::width(const std::wstring& text, Type type) {
    DWRITE_TEXT_METRICS metrics{};
    const auto made = layout(text, type);
    return made && SUCCEEDED(made->GetMetrics(&metrics)) ? metrics.widthIncludingTrailingWhitespace : 0;
}
float Kit::height(const std::wstring& text, Type type, float width) {
    DWRITE_TEXT_METRICS metrics{};
    const auto made = layout(text, type, width, true);
    return made && SUCCEEDED(made->GetMetrics(&metrics)) ? metrics.height : 0;
}
float Kit::widest(const std::wstring& text, Type type, float width) {
    DWRITE_TEXT_METRICS metrics{};
    const auto made = layout(text, type, width, true);
    return made && SUCCEEDED(made->GetMetrics(&metrics)) ? metrics.width : 0;
}

ComPtr<ID2D1SolidColorBrush> Pen::brush(const D2D1_COLOR_F& color) {
    ComPtr<ID2D1SolidColorBrush> made;
    target_->CreateSolidColorBrush(color, &made);
    return made;
}
void Pen::fill(const Box& box, const D2D1_COLOR_F& color, float radius) {
    const auto paint = brush(color);
    if (radius) target_->FillRoundedRectangle({box.rect(), radius, radius}, paint.Get());
    else target_->FillRectangle(box.rect(), paint.Get());
}
void Pen::shadow(const Box& box, float radius, float dx, float dy, float blur, const D2D1_COLOR_F& color) {
    D2D1_MATRIX_3X2_F now{};
    target_->GetTransform(&now);
    ComPtr<ID2D1DeviceContext> context;
    ComPtr<ID2D1BitmapRenderTarget> shape;
    ComPtr<ID2D1Bitmap> bitmap;
    ComPtr<ID2D1Effect> effect;
    const float s = now._11;
    if (FAILED(target_->QueryInterface(IID_PPV_ARGS(&context))) ||
        FAILED(target_->CreateCompatibleRenderTarget({box.w * s, box.h * s}, &shape))) return;
    shape->BeginDraw();
    shape->Clear(D2D1_COLOR_F{});
    ComPtr<ID2D1SolidColorBrush> solid;
    shape->CreateSolidColorBrush(tint(0), &solid);
    shape->FillRoundedRectangle({{0, 0, box.w * s, box.h * s}, radius * s, radius * s}, solid.Get());
    if (FAILED(shape->EndDraw()) || FAILED(shape->GetBitmap(&bitmap)) || FAILED(context->CreateEffect(CLSID_D2D1Shadow, &effect))) return;
    effect->SetInput(0, bitmap.Get());
    effect->SetValue(D2D1_SHADOW_PROP_BLUR_STANDARD_DEVIATION, blur / 2 * s);
    effect->SetValue(D2D1_SHADOW_PROP_COLOR, D2D1_VECTOR_4F{color.r, color.g, color.b, color.a});
    context->SetTransform(D2D1::Matrix3x2F::Identity());
    context->DrawImage(effect.Get(), D2D1_POINT_2F{now._31 + (box.x + dx) * s, now._32 + (box.y + dy) * s});
    context->SetTransform(now);
}
void Pen::fade(const Box& box, float opacity) {
    target_->PushLayer(D2D1::LayerParameters(box.rect(), nullptr, D2D1_ANTIALIAS_MODE_PER_PRIMITIVE, D2D1::IdentityMatrix(), opacity), nullptr);
}
void Pen::solid() { target_->PopLayer(); }
void Pen::line(float x1, float y1, float x2, float y2, const D2D1_COLOR_F& color, float width) {
    target_->DrawLine({x1, y1}, {x2, y2}, brush(color).Get(), width, kit_.round());
}
void Pen::icon(Glyph glyph, float x, float y, float size, const D2D1_COLOR_F& color) {
    auto* path = kit_.glyph(glyph);
    if (!path) return;
    D2D1_MATRIX_3X2_F before{};
    target_->GetTransform(&before);
    const float s = size / 24;
    target_->SetTransform(D2D1::Matrix3x2F(s, 0, 0, s, x, y) * *D2D1::Matrix3x2F::ReinterpretBaseType(&before));
    if (glyph == Glyph::gleam) target_->FillGeometry(path, brush(color).Get());
    else target_->DrawGeometry(path, brush(color).Get(), 1.8f, kit_.round());
    target_->SetTransform(before);
}
float Pen::text(const std::wstring& text, const Box& box, Type type, const D2D1_COLOR_F& color, bool centered) {
    const auto made = kit_.layout(text, type, std::max(1.f, box.w));
    if (!made) return 0;
    ComPtr<IDWriteInlineObject> dots;
    kit_.writing()->CreateEllipsisTrimmingSign(made.Get(), &dots);
    const DWRITE_TRIMMING trimming{DWRITE_TRIMMING_GRANULARITY_CHARACTER, 0, 0};
    made->SetTrimming(&trimming, dots.Get());
    made->SetMaxHeight(box.h);
    made->SetParagraphAlignment(DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
    if (centered) made->SetTextAlignment(DWRITE_TEXT_ALIGNMENT_CENTER);
    target_->DrawTextLayout({box.x, box.y}, made.Get(), brush(color).Get(), D2D1_DRAW_TEXT_OPTIONS_NONE);
    DWRITE_TEXT_METRICS metrics{};
    made->GetMetrics(&metrics);
    return metrics.width;
}
void Pen::paragraph(const std::wstring& text, const Box& box, Type type, const D2D1_COLOR_F& color, bool strike) {
    const auto made = kit_.layout(text, type, box.w, true);
    if (!made) return;
    if (strike) made->SetStrikethrough(TRUE, {0, static_cast<UINT32>(text.size())});
    target_->DrawTextLayout({box.x, box.y}, made.Get(), brush(color).Get(), D2D1_DRAW_TEXT_OPTIONS_NONE);
}

void Surface::drop() {
    group_.Reset();
    visual_.Reset();
    target_.Reset();
    composition_.Reset();
    canvas_.Reset();
    chain_.Reset();
    context_.Reset();
}
bool Surface::create(HWND window) {
    drop();
    device_ = kit_.screen(device_.Get());
    ComPtr<IDXGIFactory2> maker;
    width_ = height_ = 64;
    DXGI_SWAP_CHAIN_DESC1 desc{};
    desc.Width = width_;
    desc.Height = height_;
    desc.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
    desc.SampleDesc.Count = 1;
    desc.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
    // Com dois quadros, a entrega esperava a atualização da tela.
    desc.BufferCount = 3;
    desc.SwapEffect = DXGI_SWAP_EFFECT_FLIP_DISCARD;
    desc.AlphaMode = DXGI_ALPHA_MODE_PREMULTIPLIED;
    return make_context(device_.Get(), context_) && SUCCEEDED(CreateDXGIFactory2(0, IID_PPV_ARGS(&maker))) &&
        SUCCEEDED(maker->CreateSwapChainForComposition(kit_.dxgi(), &desc, nullptr, &chain_)) &&
        SUCCEEDED(DCompositionCreateDevice(kit_.dxgi(), IID_PPV_ARGS(&composition_))) &&
        SUCCEEDED(composition_->CreateTargetForHwnd(window, TRUE, &target_)) &&
        SUCCEEDED(composition_->CreateVisual(&visual_)) && SUCCEEDED(visual_->SetContent(chain_.Get())) &&
        SUCCEEDED(target_->SetRoot(visual_.Get())) && SUCCEEDED(composition_->Commit());
}
void Surface::veil(float opacity, float rise) {
    if (!visual_ || (!group_ && FAILED(composition_->CreateEffectGroup(&group_)))) return;
    group_->SetOpacity(opacity);
    visual_->SetEffect(group_.Get());
    visual_->SetOffsetY(rise);
    composition_->Commit();
}
bool Surface::begin(UINT width, UINT height) {
    if (!context_) return false;
    if (width > width_ || height > height_) {
        width_ = std::max(width_, (width + 127) / 128 * 128);
        height_ = std::max(height_, (height + 127) / 128 * 128);
        context_->SetTarget(nullptr);
        if (FAILED(chain_->ResizeBuffers(0, width_, height_, DXGI_FORMAT_UNKNOWN, 0))) return false;
    }
    ComPtr<IDXGISurface> buffer;
    ComPtr<ID2D1Bitmap1> bitmap;
    const auto options = pixels(D2D1_BITMAP_OPTIONS_TARGET | D2D1_BITMAP_OPTIONS_CANNOT_DRAW);
    if (FAILED(chain_->GetBuffer(0, IID_PPV_ARGS(&buffer))) ||
        FAILED(context_->CreateBitmapFromDxgiSurface(buffer.Get(), &options, &bitmap))) return false;
    context_->SetTarget(bitmap.Get());
    context_->BeginDraw();
    return true;
}
bool Surface::drawn() {
    context_->SetTransform(D2D1::Matrix3x2F::Identity());
    const auto done = context_->EndDraw();
    context_->SetTarget(nullptr);
    return SUCCEEDED(done);
}
bool Surface::finish() { return SUCCEEDED(chain_->Present(0, 0)); }
bool Surface::sketch(UINT width, UINT height) {
    ComPtr<IDXGIDevice> dxgi;
    ComPtr<ID2D1Device> device;
    if (!offline_ && (!make_device(kit_.drawing(), true, dxgi, device) || !make_context(device.Get(), offline_))) return false;
    if (FAILED(offline_->CreateBitmap({width, height}, nullptr, 0, pixels(D2D1_BITMAP_OPTIONS_TARGET), &canvas_))) return false;
    offline_->SetTarget(canvas_.Get());
    offline_->BeginDraw();
    return true;
}
bool Surface::keep(Image& image) {
    offline_->SetTransform(D2D1::Matrix3x2F::Identity());
    const auto drawn = offline_->EndDraw();
    offline_->SetTarget(nullptr);
    const auto size = canvas_->GetPixelSize();
    ComPtr<ID2D1Bitmap1> copy;
    D2D1_MAPPED_RECT map{};
    if (FAILED(drawn) || FAILED(offline_->CreateBitmap(size, nullptr, 0, pixels(D2D1_BITMAP_OPTIONS_CPU_READ | D2D1_BITMAP_OPTIONS_CANNOT_DRAW), &copy)) ||
        FAILED(copy->CopyFromBitmap(nullptr, canvas_.Get(), nullptr)) || FAILED(copy->Map(D2D1_MAP_OPTIONS_READ, &map))) return false;
    image.width = size.width;
    image.height = size.height;
    image.data.resize(std::size_t(size.width) * size.height * 4);
    for (UINT y = 0; y < size.height; ++y) memcpy(&image.data[std::size_t(y) * size.width * 4], map.bits + std::size_t(y) * map.pitch, size.width * 4);
    copy->Unmap();
    return true;
}
} // namespace enuncy
