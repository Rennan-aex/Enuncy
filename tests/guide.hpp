#pragma once
// O que os roteiros na tela em uso dividem: o cartaz com o que a pessoa faz agora, e a foto de uma parte da tela.
#include <windows.h>

#include <algorithm>
#include <atomic>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <functional>
#include <string>
#include <thread>
#include <vector>

// O que a pessoa precisa fazer agora, por cima de tudo e sem tirar o foco de ninguém.
class Guide {
public:
    // told recebe cada frase, para o ensaio saber o que fazer.
    explicit Guide(std::function<void(const std::wstring&)> told = {}) : told_(std::move(told)) {
        thread_ = std::thread([this] {
            WNDCLASSW type{};
            type.lpfnWndProc = [](HWND w, UINT m, WPARAM a, LPARAM b) -> LRESULT {
                if (m == WM_COMMAND) { reinterpret_cast<Guide*>(GetWindowLongPtrW(w, GWLP_USERDATA))->ended_ = true; return 0; }
                if (m != WM_PAINT) return DefWindowProcW(w, m, a, b);
                PAINTSTRUCT paint;
                const auto dc = BeginPaint(w, &paint);
                RECT r;
                GetClientRect(w, &r);
                FillRect(dc, &r, static_cast<HBRUSH>(GetStockObject(BLACK_BRUSH)));
                InflateRect(&r, -24, -16);
                static const auto font = CreateFontW(-MulDiv(21, GetDpiForSystem(), 96), 0, 0, 0, FW_SEMIBOLD, 0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, L"Segoe UI");
                SelectObject(dc, font);
                SetBkMode(dc, TRANSPARENT);
                SetTextColor(dc, RGB(255, 255, 255));
                wchar_t text[1024]{};
                GetWindowTextW(w, text, 1024);
                DrawTextW(dc, text, -1, &r, DT_WORDBREAK | DT_NOPREFIX);
                EndPaint(w, &paint);
                return 0;
            };
            type.hInstance = GetModuleHandleW(nullptr);
            type.lpszClassName = L"Enuncy.Roteiro";
            RegisterClassW(&type);
            // Embaixo, à esquerda, longe de onde a janela do ditado abre.
            const int dpi = GetDpiForSystem();
            RECT area{};
            SystemParametersInfoW(SPI_GETWORKAREA, 0, &area, 0);
            window_ = CreateWindowExW(WS_EX_TOPMOST | WS_EX_NOACTIVATE | WS_EX_TOOLWINDOW, type.lpszClassName, L"", WS_POPUP, area.left + 24, area.bottom - 24 - MulDiv(250, dpi, 96), MulDiv(760, dpi, 96), MulDiv(250, dpi, 96), nullptr, nullptr, type.hInstance, nullptr);
            SetWindowLongPtrW(window_, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(this));
            // Só aparece quando o roteiro o aceita.
            button_ = CreateWindowExW(WS_EX_NOACTIVATE, L"BUTTON", L"Encerrar", WS_CHILD, MulDiv(616, dpi, 96), MulDiv(202, dpi, 96), MulDiv(124, dpi, 96), MulDiv(34, dpi, 96), window_, nullptr, type.hInstance, nullptr);
            ShowWindow(window_, SW_SHOWNOACTIVATE);
            made_ = true;
            MSG message{};
            while (GetMessageW(&message, nullptr, 0, 0) > 0) DispatchMessageW(&message);
            DestroyWindow(window_);
        });
        while (!made_) Sleep(1);
    }
    ~Guide() { PostThreadMessageW(GetThreadId(thread_.native_handle()), WM_QUIT, 0, 0); thread_.join(); }
    // Oferece o botão Encerrar, e diz se a pessoa já o apertou.
    void closable() { ended_ = false; ShowWindow(button_, SW_SHOWNA); }
    bool ended() const { return ended_; }
    void say(const std::wstring& text) {
        if (told_) told_(text);
        SetWindowTextW(window_, text.c_str());
        InvalidateRect(window_, nullptr, TRUE);
        SetWindowPos(window_, HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
        std::string line(text.size() * 3 + 1, 0);
        line.resize(WideCharToMultiByte(CP_UTF8, 0, text.data(), static_cast<int>(text.size()), line.data(), static_cast<int>(line.size()), nullptr, nullptr));
        std::ranges::replace(line, '\n', ' ');
        std::printf("# %s\n", line.c_str());
    }
private:
    std::function<void(const std::wstring&)> told_;
    std::thread thread_;
    HWND window_{}, button_{};
    std::atomic<bool> ended_ = false;
    std::atomic<bool> made_ = false;
};

// Só das janelas do teste. As fotos ficam na bancada, fora do Git.
struct Picture { int width = 0, height = 0; std::vector<BYTE> bits; };
inline Picture shot(const RECT& r) {
    Picture made{r.right - r.left, r.bottom - r.top, {}};
    made.bits.resize(static_cast<std::size_t>(made.width) * made.height * 4);
    const auto screen = GetDC(nullptr), dc = CreateCompatibleDC(screen);
    const auto bitmap = CreateCompatibleBitmap(screen, made.width, made.height);
    const auto old = SelectObject(dc, bitmap);
    BitBlt(dc, 0, 0, made.width, made.height, screen, r.left, r.top, SRCCOPY | CAPTUREBLT);
    SelectObject(dc, old);
    BITMAPINFO layout{};
    layout.bmiHeader = {sizeof(layout.bmiHeader), made.width, -made.height, 1, 32, BI_RGB, 0, 0, 0, 0, 0};
    GetDIBits(dc, bitmap, 0, made.height, made.bits.data(), &layout, DIB_RGB_COLORS);
    DeleteObject(bitmap);
    DeleteDC(dc);
    ReleaseDC(nullptr, screen);
    return made;
}
inline void store(const std::filesystem::path& out, const Picture& p, const std::string& name) {
    std::ofstream file(out / (name + ".bgra"), std::ios::binary);
    file.write(reinterpret_cast<const char*>(&p.width), 4).write(reinterpret_cast<const char*>(&p.height), 4).write(reinterpret_cast<const char*>(p.bits.data()), static_cast<std::streamsize>(p.bits.size()));
}
