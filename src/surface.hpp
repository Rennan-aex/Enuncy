#pragma once
// Desenho da janela do editor: cores do Fio, ícones, texto curto e a superfície transparente.
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include "scene.hpp"
#include <windows.h>
#include <d2d1_1.h>
#include <d3d11.h>
#include <dcomp.h>
#include <dwrite.h>
#include <dxgi1_3.h>
#include <wrl/client.h>

#include <array>
#include <string>
#include <vector>

namespace enuncy {
using Microsoft::WRL::ComPtr;

struct Palette {
    COLORREF back, ink, dim, line, button, live, blue, attention, selection, selected, voice, inverse, inverted, solid;
    // Só a palavra Gravando. No claro, a cor do fio não tem contraste para texto.
    COLORREF recording;
    // Atenção sobre o fundo dos avisos.
    COLORREF alert;
    float opacity;
    bool contrast;
};
Palette light_palette();
// As cores da janela com uma opacidade de 50 a 100. Os textos escurecem no claro e clareiam no escuro só o que falta para 4,5:1.
Palette veil(Palette palette, int opacity);
Palette dark_palette();
Palette contrast_palette();
// Seguir o Windows consulta o modo dos aplicativos. O alto contraste vence qualquer escolha.
Palette choose_palette(Theme theme);
bool windows_dark();
bool windows_contrast();
bool windows_transparency();
bool windows_motion();

D2D1_COLOR_F tint(COLORREF value, float opacity = 1);
D2D1_COLOR_F blend(COLORREF from, COLORREF to, float amount, float opacity = 1);

struct Box {
    float x = 0, y = 0, w = 0, h = 0;
    bool contains(float px, float py) const { return px >= x && py >= y && px < x + w && py < y + h; }
    D2D1_RECT_F rect() const { return {x, y, x + w, y + h}; }
    explicit operator bool() const { return w > 0 && h > 0; }
};

enum class Face { text, strong, bold, keys };
struct Type { Face face = Face::text; float size = 14; float line = 0;
    // Todos os algarismos com a mesma largura, para as horas ficarem alinhadas.
    bool even = false; };

// Fábricas e formatos, compartilhados pelas superfícies da mesma thread.
class Kit {
public:
    bool create();
    ID2D1Factory1* drawing() const { return drawing_.Get(); }
    IDWriteFactory* writing() const { return writing_.Get(); }
    ComPtr<IDWriteTextLayout> layout(const std::wstring& text, Type type, float width = 0, bool wrap = false);
    float width(const std::wstring& text, Type type);
    // Altura com a entrelinha pedida.
    float height(const std::wstring& text, Type type, float width);
    // A linha mais larga, depois de quebrar.
    float widest(const std::wstring& text, Type type, float width);
    ID2D1Geometry* glyph(Glyph glyph);
    ID2D1StrokeStyle* round() const { return round_.Get(); }
    // Um dispositivo só para todas as janelas. Criar outro espera threads do driver, que com o processador cheio podem
    // demorar segundos, e a thread da janela pararia junto. Refaz se a placa se perdeu ou se spent ainda for o atual.
    ID2D1Device* screen(ID2D1Device* spent = nullptr);
    IDXGIDevice* dxgi() const { return dxgi_.Get(); }
    int screens = 0; // Dispositivos já criados, só para medir.

private:
    ComPtr<ID2D1Factory1> drawing_;
    ComPtr<IDWriteFactory> writing_;
    ComPtr<ID2D1StrokeStyle> round_;
    ComPtr<IDXGIDevice> dxgi_;
    ComPtr<ID2D1Device> screen_;
    std::array<ComPtr<ID2D1PathGeometry>, static_cast<std::size_t>(Glyph::count)> glyphs_;
};

// Desenha em pixels a 100%. O alvo já vem com a escala da tela.
class Pen {
public:
    Pen(Kit& kit, ID2D1RenderTarget* target) : kit_(kit), target_(target) {}
    void fill(const Box& box, const D2D1_COLOR_F& color, float radius = 0);
    void shadow(const Box& box, float radius, float dx, float dy, float blur, const D2D1_COLOR_F& color);
    // Botão desligado: esmaece por inteiro, sem deixar ver uma parte sob a outra.
    void fade(const Box& box, float opacity);
    void solid();
    void line(float x1, float y1, float x2, float y2, const D2D1_COLOR_F& color, float width = 1);
    void icon(Glyph glyph, float x, float y, float size, const D2D1_COLOR_F& color);
    // Uma linha centrada na altura da caixa, com reticências se não couber. Devolve a largura usada.
    float text(const std::wstring& text, const Box& box, Type type, const D2D1_COLOR_F& color, bool centered = false);
    void paragraph(const std::wstring& text, const Box& box, Type type, const D2D1_COLOR_F& color, bool strike = false);
    ComPtr<ID2D1SolidColorBrush> brush(const D2D1_COLOR_F& color);
    ID2D1RenderTarget* target() const { return target_; }

private:
    Kit& kit_;
    ID2D1RenderTarget* target_;
};

struct Image { UINT width = 0, height = 0; std::vector<BYTE> data; };

// Quadros com transparência ligados a uma janela. O desenho recebe pixels reais.
class Surface {
public:
    explicit Surface(Kit& kit) : kit_(kit) {}
    bool create(HWND window);
    void drop();
    // O quadro só cresce. Encolher a janela não refaz os quadros a cada passo da animação.
    // ready roda com o desenho já feito, logo antes de ele ir para a tela.
    template<class Paint, class Ready> bool present(UINT width, UINT height, Paint paint, Ready ready) {
        if (!begin(width, height)) return false;
        paint(context_.Get());
        if (!drawn()) return false;
        ready();
        return finish();
    }
    template<class Paint> bool present(UINT width, UINT height, Paint paint) { return present(width, height, paint, [] {}); }
    // Opacidade e altura do que já está desenhado, sem desenhar de novo. Vale até a próxima chamada.
    void veil(float opacity, float rise = 0);
    template<class Paint> bool picture(UINT width, UINT height, Image& image, Paint paint) {
        if (!sketch(width, height)) return false;
        paint(offline_.Get());
        return keep(image);
    }

private:
    bool begin(UINT width, UINT height);
    bool drawn();
    bool finish();
    bool sketch(UINT width, UINT height);
    bool keep(Image& image);

    Kit& kit_;
    UINT width_ = 0, height_ = 0;
    // Fica depois de drop, para saber qual dispositivo falhou.
    ComPtr<ID2D1Device> device_;
    ComPtr<ID2D1DeviceContext> context_, offline_;
    ComPtr<ID2D1Bitmap1> canvas_;
    ComPtr<IDXGISwapChain1> chain_;
    ComPtr<IDCompositionDevice> composition_;
    ComPtr<IDCompositionTarget> target_;
    ComPtr<IDCompositionVisual> visual_;
    ComPtr<IDCompositionEffectGroup> group_;
};
} // namespace enuncy
