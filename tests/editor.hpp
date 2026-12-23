// Prova técnica de D2. Fora do produto e sempre com texto fictício.
// O Rich Edit do Windows roda sem janela própria e desenha por Direct2D, para aceitar fundo translúcido.
#pragma once
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <windowsx.h>
#include <d2d1_1.h>
#include <d3d11.h>
#include <dcomp.h>
#include <dwmapi.h>
#include <dwrite.h>
#include <dxgi1_3.h>
#include <imm.h>
#include <richedit.h>
#include <textserv.h>
#include <tom.h>
#include <uiautomation.h>
#include <wincodec.h>
#include <wrl/client.h>

#include <atomic>
#include <chrono>
#include <string>
#include <vector>

namespace proof {
using Microsoft::WRL::ComPtr;

struct Palette {
    COLORREF back, ink, dim, blue, orange, selection, selected, caret;
    float opacity;
    bool contrast;
};
Palette light();
Palette dark();
Palette system_contrast();

struct Image {
    std::vector<BYTE> data;
    UINT width = 0, height = 0;
};

enum class Mark { rewrite, attention };
enum class Zone { text, drag, resize };

struct Options {
    bool native_drag = false; // O laço modal do Windows, para comparação.
    bool acrylic = true;
    bool keep_active = true; // Mantém o fundo translúcido com a janela inativa.
    Palette palette = light();
};

bool write_png(const Image& image, const std::wstring& path);
bool put_clipboard(UINT format, const void* data, std::size_t size);

// O elemento raiz da janela para leitores de tela. O filho é o provedor do próprio Rich Edit.
class Root;

class Editor : public ITextHost2 {
public:
    explicit Editor(Options options) : options_(options) {}
    ~Editor();
    bool create(int x, int y, int width, int height, bool screen);
    HWND window() const { return window_; }
    Options& options() { return options_; }
    ITextServices2* services() { return services_.Get(); }
    ITextDocument2* document() { return document_.Get(); }
    LRESULT send(UINT message, WPARAM w = 0, LPARAM l = 0);
    void text(const std::wstring& value);
    std::wstring text();
    CHARRANGE selection();
    void select(LONG begin, LONG end);
    void mark(LONG begin, LONG end, Mark kind);
    // O sublinhado do próprio Rich Edit, para comparação.
    bool native_underline(LONG begin, LONG end, Mark kind);
    bool copy(bool cut);
    void paste();
    void palette(const Palette& value);
    void scale(UINT dpi);
    UINT dpi() const { return dpi_; }
    float unit() const { return dpi_ / 96.f; }
    RECT area() const;
    RECT caret() const { return caret_; }
    POINT place(LONG position);
    void paint(ID2D1RenderTarget* target);
    void present();
    Zone zone(POINT client) const;
    bool picture(Image& image);
    bool save(const std::wstring& path);
    void refresh();

    // Contadores para o roteiro.
    std::atomic<int> activations = 0, focuses = 0, frames = 0, moves = 0, sizes = 0, changes = 0, scales = 0, contrasts = 0, emojis = 0;
    // Edições já entregues ao Windows para exibição, e o instante da última entrega.
    std::atomic<int> painted = 0;
    std::atomic<std::chrono::steady_clock::time_point> shown{}, received{};
    // Tempo somado de desenho e de entrega, só na thread da janela.
    std::chrono::steady_clock::duration draw_time{}, present_time{};
    bool device = false;
    bool translucent = false;

    // ITextHost2
    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID id, void** out) override;
    ULONG STDMETHODCALLTYPE AddRef() override { return 1; }
    ULONG STDMETHODCALLTYPE Release() override { return 1; }
    HDC TxGetDC() override { return GetDC(window_); }
    INT TxReleaseDC(HDC dc) override { return ReleaseDC(window_, dc); }
    BOOL TxShowScrollBar(INT, BOOL) override { return TRUE; }
    BOOL TxEnableScrollBar(INT, INT) override { return TRUE; }
    BOOL TxSetScrollRange(INT, LONG, INT, BOOL) override { return TRUE; }
    BOOL TxSetScrollPos(INT, INT, BOOL) override { return TRUE; }
    void TxInvalidateRect(LPCRECT, BOOL) override { InvalidateRect(window_, nullptr, FALSE); }
    void TxViewChange(BOOL) override { InvalidateRect(window_, nullptr, FALSE); }
    BOOL TxCreateCaret(HBITMAP, INT width, INT height) override;
    BOOL TxShowCaret(BOOL show) override;
    BOOL TxSetCaretPos(INT x, INT y) override;
    BOOL TxSetTimer(UINT id, UINT time) override { return SetTimer(window_, id, time, nullptr) != 0; }
    void TxKillTimer(UINT id) override { KillTimer(window_, id); }
    void TxScrollWindowEx(INT, INT, LPCRECT, LPCRECT, HRGN, LPRECT, UINT) override { InvalidateRect(window_, nullptr, FALSE); }
    void TxSetCapture(BOOL capture) override { if (capture) SetCapture(window_); else ReleaseCapture(); }
    void TxSetFocus() override { SetFocus(window_); }
    void TxSetCursor(HCURSOR cursor, BOOL) override { SetCursor(cursor); }
    BOOL TxScreenToClient(LPPOINT point) override { return ScreenToClient(window_, point); }
    BOOL TxClientToScreen(LPPOINT point) override { return ClientToScreen(window_, point); }
    HRESULT TxActivate(LONG* state) override { *state = 0; return S_OK; }
    HRESULT TxDeactivate(LONG) override { return S_OK; }
    HRESULT TxGetClientRect(LPRECT rect) override { *rect = area(); return S_OK; }
    HRESULT TxGetViewInset(LPRECT rect) override { *rect = {}; return S_OK; }
    HRESULT TxGetCharFormat(const CHARFORMATW** format) override { *format = reinterpret_cast<const CHARFORMATW*>(&character_); return S_OK; }
    HRESULT TxGetParaFormat(const PARAFORMAT** format) override { *format = reinterpret_cast<const PARAFORMAT*>(&paragraph_); return S_OK; }
    COLORREF TxGetSysColor(int index) override;
    HRESULT TxGetBackStyle(TXTBACKSTYLE* style) override { *style = TXTBACK_TRANSPARENT; return S_OK; }
    HRESULT TxGetMaxLength(DWORD* length) override { *length = 0x7ffffffe; return S_OK; }
    HRESULT TxGetScrollBars(DWORD* bars) override { *bars = WS_VSCROLL | ES_AUTOVSCROLL; return S_OK; }
    HRESULT TxGetPasswordChar(TCHAR*) override { return S_FALSE; }
    HRESULT TxGetAcceleratorPos(LONG* position) override { *position = -1; return S_OK; }
    HRESULT TxGetExtent(LPSIZEL extent) override;
    HRESULT OnTxCharFormatChange(const CHARFORMATW*) override { return S_OK; }
    HRESULT OnTxParaFormatChange(const PARAFORMAT*) override { return S_OK; }
    HRESULT TxGetPropertyBits(DWORD mask, DWORD* bits) override;
    HRESULT TxNotify(DWORD code, void*) override { if (code == EN_CHANGE) ++changes; return S_OK; }
    HIMC TxImmGetContext() override { return ImmGetContext(window_); }
    void TxImmReleaseContext(HIMC context) override { ImmReleaseContext(window_, context); }
    HRESULT TxGetSelectionBarWidth(LONG* width) override { *width = 0; return S_OK; }
    BOOL TxIsDoubleClickPending() override { return FALSE; }
    HRESULT TxGetWindow(HWND* window) override { *window = window_; return S_OK; }
    HRESULT TxSetForegroundWindow() override { return SetForegroundWindow(window_) ? S_OK : E_FAIL; }
    HPALETTE TxGetPalette() override { return nullptr; }
    HRESULT TxGetEastAsianFlags(LONG* flags) override { *flags = 0; return S_OK; }
    HCURSOR TxSetCursor2(HCURSOR cursor, BOOL) override { return SetCursor(cursor); }
    void TxFreeTextServicesNotification() override {}
    HRESULT TxGetEditStyle(DWORD, DWORD* style) override { *style = 0; return S_OK; }
    HRESULT TxGetWindowStyles(DWORD* style, DWORD* extended) override { *style = ES_MULTILINE | WS_VSCROLL; *extended = 0; return S_OK; }
    HRESULT TxShowDropCaret(BOOL, HDC, LPCRECT) override { return S_OK; }
    HRESULT TxDestroyCaret() override { DestroyCaret(); return S_OK; }
    HRESULT TxGetHorzExtent(LONG* extent) override { *extent = 0; return S_OK; }

private:
    struct Span { ComPtr<ITextRange> range; Mark kind; };
    struct Piece { float left, right, base; };
    std::vector<Piece> pieces(LONG begin, LONG end);
    static LRESULT CALLBACK route(HWND window, UINT message, WPARAM w, LPARAM l);
    LRESULT handle(UINT message, WPARAM w, LPARAM l);
    void underline(ID2D1RenderTarget* target);
    void emoji(ID2D1RenderTarget* target);
    bool graphics();
    void backdrop();
    void pull(int x, int y);
    void follow();
    void formats();

    Options options_;
    HWND window_{};
    UINT dpi_ = 96;
    HMODULE library_{};
    ComPtr<ITextServices2> services_;
    ComPtr<ITextDocument2> document_;
    ComPtr<IRawElementProviderSimple> provider_;
    Root* root_ = nullptr;
    CHARFORMAT2W character_{};
    PARAFORMAT2 paragraph_{};
    std::vector<Span> marks_;
    CHARRANGE visible_{};
    RECT caret_{};
    bool caret_visible_ = false, screen_ = false;
    POINT grab_{};
    RECT start_{};
    WPARAM grip_ = 0;

    ComPtr<ID2D1Factory1> factory_;
    ComPtr<IDWriteFactory> writing_;
    ComPtr<ID2D1DeviceContext> context_, offline_;
    ComPtr<IDXGISwapChain1> chain_;
    ComPtr<IDCompositionDevice> composition_;
    ComPtr<IDCompositionTarget> target_;
    ComPtr<IDCompositionVisual> visual_;
};
} // namespace proof
