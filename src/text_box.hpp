#pragma once
// Rich Edit do Windows sem janela própria, desenhado por Direct2D. Aprovado na prova de D2.
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <d2d1_1.h>
#include <dwrite.h>
#include <imm.h>
#include <richedit.h>
#include <textserv.h>
#include <tom.h>
#include <uiautomation.h>
#include <wrl/client.h>

#include <optional>
#include <string>
#include <vector>

namespace enuncy {
using Microsoft::WRL::ComPtr;

struct TextColors { COLORREF back = 0, ink = 0, dim = 0, selection = 0, selected = 0, caret = 0; };

class TextBox : public ITextHost2 {
public:
    TextBox() = default;
    ~TextBox();
    TextBox(const TextBox&) = delete;
    TextBox& operator=(const TextBox&) = delete;
    // synced é a mensagem enviada à janela quando o texto muda fora de route, como pelo painel de emoji.
    bool create(HWND window, IDWriteFactory* writing, UINT synced);
    void colors(const TextColors& value);
    void scale(UINT dpi);
    // Área em pixels da janela.
    void area(const RECT& value);
    const RECT& area() const { return area_; }
    // Troca só o trecho diferente. Devolve o que entrou, em posições do texto novo.
    CHARRANGE text(const std::wstring& value);
    const std::wstring& text() const { return text_; }
    // O que a pessoa mudou desde a última troca, no intervalo do texto anterior. text() passa a incluir a mudança.
    struct Edit { LONG begin = 0, end = 0; std::wstring text; };
    std::optional<Edit> take();
    CHARRANGE selection();
    // Com reveal, rola até o cursor aparecer.
    void select(LONG begin, LONG end, bool reveal);
    // Trechos em cor secundária. O restante volta à cor comum.
    void dim(const std::vector<CHARRANGE>& ranges);
    LONG content_height();
    LONG scroll();
    void scroll(LONG y);
    LRESULT send(UINT message, WPARAM w = 0, LPARAM l = 0);
    bool route(UINT message, WPARAM w, LPARAM l, LRESULT& result);
    // Um retângulo por linha visível, com a linha de base do texto.
    struct Piece { float left, right, base; };
    std::vector<Piece> pieces(LONG begin, LONG end);
    LONG character(POINT point);
    // look() antes de pieces() e de draw(). O alvo é uma camada transparente.
    void look();
    void draw(ID2D1RenderTarget* target);
    void focus(bool on);
    IRawElementProviderSimple* provider(IRawElementProviderWindowlessSite* site);
    // Repintura pedida pelo controle, e edições vindas do teclado.
    bool dirty = false;
    int changes = 0;

    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID id, void** out) override;
    ULONG STDMETHODCALLTYPE AddRef() override { return 1; }
    ULONG STDMETHODCALLTYPE Release() override { return 1; }
    HDC TxGetDC() override { return GetDC(window_); }
    INT TxReleaseDC(HDC dc) override { return ReleaseDC(window_, dc); }
    BOOL TxShowScrollBar(INT, BOOL) override { return TRUE; }
    BOOL TxEnableScrollBar(INT, INT) override { return TRUE; }
    BOOL TxSetScrollRange(INT, LONG, INT, BOOL) override { return TRUE; }
    BOOL TxSetScrollPos(INT, INT, BOOL) override { return TRUE; }
    void TxInvalidateRect(LPCRECT, BOOL) override { dirty = true; }
    void TxViewChange(BOOL) override { dirty = true; }
    BOOL TxCreateCaret(HBITMAP, INT width, INT height) override;
    BOOL TxShowCaret(BOOL show) override;
    BOOL TxSetCaretPos(INT x, INT y) override;
    BOOL TxSetTimer(UINT id, UINT time) override { return SetTimer(window_, id, time, nullptr) != 0; }
    void TxKillTimer(UINT id) override { KillTimer(window_, id); }
    void TxScrollWindowEx(INT, INT, LPCRECT, LPCRECT, HRGN, LPRECT, UINT) override { dirty = true; }
    void TxSetCapture(BOOL capture) override { if (capture) SetCapture(window_); else ReleaseCapture(); }
    void TxSetFocus() override { SetFocus(window_); }
    void TxSetCursor(HCURSOR cursor, BOOL) override { SetCursor(cursor); }
    BOOL TxScreenToClient(LPPOINT point) override { return ScreenToClient(window_, point); }
    BOOL TxClientToScreen(LPPOINT point) override { return ClientToScreen(window_, point); }
    HRESULT TxActivate(LONG* state) override { *state = 0; return S_OK; }
    HRESULT TxDeactivate(LONG) override { return S_OK; }
    HRESULT TxGetClientRect(LPRECT rect) override { *rect = area_; return S_OK; }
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
    HRESULT TxNotify(DWORD code, void*) override;
    HIMC TxImmGetContext() override { return ImmGetContext(window_); }
    void TxImmReleaseContext(HIMC context) override { ImmReleaseContext(window_, context); }
    HRESULT TxGetSelectionBarWidth(LONG* width) override { *width = 0; return S_OK; }
    BOOL TxIsDoubleClickPending() override { return FALSE; }
    HRESULT TxGetWindow(HWND* window) override { *window = window_; return S_OK; }
    // Só um clique da pessoa no texto pode ativar, e isso não passa por aqui.
    HRESULT TxSetForegroundWindow() override { return E_FAIL; }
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
    void formats();
    void emoji(ID2D1RenderTarget* target);
    float unit() const { return dpi_ / 96.f; }

    HWND window_{};
    UINT dpi_ = 96;
    UINT synced_ = 0;
    bool focused_ = false, caret_visible_ = false, routing_ = false, writing_text_ = false, edited_ = false;
    TextColors colors_;
    RECT area_{0, 0, 1, 1}, caret_{};
    std::wstring text_;
    CHARFORMAT2W character_{};
    PARAFORMAT2 paragraph_{};
    CHARRANGE visible_{};
    ComPtr<IDWriteFactory> writing_;
    ComPtr<ITextServices2> services_;
    ComPtr<ITextDocument2> document_;
    ComPtr<IRawElementProviderSimple> provider_;
};
} // namespace enuncy
