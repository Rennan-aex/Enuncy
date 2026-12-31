#pragma once
// Menu e ícone da bandeja. O conteúdo do menu não depende do Windows, e o desenho usa o mesmo conjunto das janelas.
#include "surface.hpp"

#include <deque>
#include <optional>
#include <string>
#include <vector>
#include <oleacc.h>

namespace enuncy {
enum class TrayIcon { idle, recording, suspended };
constexpr int tray_icons = 3;
// Tamanhos do ícone a 100%, 125%, 150% e 200%.
constexpr int tray_sizes[]{16, 20, 24, 32};
// Ícone na cor da barra de tarefas. Quem recebe libera com DestroyIcon. Nulo se não deu para desenhar.
HICON make_tray_icon(Kit& kit, TrayIcon icon, int size, bool dark);
// O mesmo desenho do ícone em repouso, em uma tela de 16, para outra janela mostrar.
void draw_tray_idle(Kit& kit, ID2D1RenderTarget* target, const D2D1_COLOR_F& ink);
// Falso quando a barra de tarefas é clara.
bool dark_taskbar();

// Itens do menu. Os números de antes continuam.
namespace tray {
enum : UINT { separator = 0, toggle = 1, quit = 2, startup = 3, pause = 4, unload = 5, discard = 6, recover = 7, preview = 8, reopen = 12, erase = 13, drafts = 14, withdraw = 15,
    begin = 16, blank = 17, panels = 18, load = 19, unlearn = 20, always = 21, never = 22, resume = 23 };
}

struct TrayFacts {
    // Um ditado aberto, e se ele grava agora.
    bool active = false, recording = false;
    // Tempo e destino da gravação.
    std::wstring clock{}, place{};
    // Os atalhos foram suspensos, e se eles valem agora.
    bool suspended = false, enabled = true;
    // Por que o motor não serve agora. Conferindo não é um problema, só uma espera.
    std::optional<Card> engine{};
    bool checking = false;
    // Um trecho ficou sem texto, e se dá para transcrever sem o detector de fala.
    bool stuck = false, recoverable = false;
    bool conflicted = false;
    std::size_t drafts = 0;
    bool closed = false, undoable = false;
    // O último aviso do dicionário que ainda pode ser respondido. A palavra que entrou, o par da pergunta e a palavra que deixou de ser trocada.
    std::wstring learned{}, asked{}, paused{};
    // Há modelos na memória, e se dá para carregar agora.
    bool loaded = false, loadable = false;
    // O que vale na próxima fala.
    Reviewing review = Reviewing::direct;
    // Tecla de iniciar, como a pessoa a vê.
    std::wstring key{};
    bool failed = false, unread = false;
};
struct TrayItem {
    UINT id = tray::separator;
    std::wstring text{};
    // Letra que escolhe o item. Está no texto.
    wchar_t letter = 0;
    Glyph glyph = Glyph::none;
    std::wstring key{};
    bool operator==(const TrayItem&) const = default;
};
struct TrayContent {
    TrayIcon icon = TrayIcon::idle;
    std::wstring title{}, detail{};
    // Título em cor de atenção, com o triângulo no lugar do ícone.
    bool alarm = false;
    std::vector<TrayItem> items{};
    // O que o Windows mostra ao apontar o ícone.
    std::wstring tip{};
};
// Cada item só aparece quando pode ser usado.
TrayContent compose_tray(const TrayFacts& facts);

// Menu do Windows com o desenho do programa. Vive enquanto o menu estiver aberto.
class TrayMenu {
public:
    TrayMenu(Kit& kit, TrayContent content, const Palette& palette, UINT dpi);
    ~TrayMenu();
    TrayMenu(const TrayMenu&) = delete;
    TrayMenu& operator=(const TrayMenu&) = delete;
    // Nulo se o Windows não criou o menu.
    HMENU handle() const { return menu_; }
    const TrayContent& content() const { return content_; }
    // As mensagens da janela dona do menu.
    bool measure(MEASUREITEMSTRUCT& item);
    bool draw(const DRAWITEMSTRUCT& item);
    std::optional<LRESULT> letter(wchar_t typed, HMENU menu) const;
    // O menu inteiro em uma imagem, com um item apontado. Só para testes e bancada.
    bool still(Image& image, UINT hot = 0);

private:
    // O Windows entrega isto ao leitor de tela, então vem primeiro.
    struct Entry { MSAAMENUINFO said{}; const TrayItem* item = nullptr; std::wstring name{}; };
    bool fill(HMENU menu, const std::vector<TrayItem>& items);
    bool append(HMENU menu, const TrayItem* item);
    SIZE size(const Entry& entry) const;
    void paint(Pen& pen, const Entry& entry, float width, float height, bool hot, bool lined);

    Kit& kit_;
    TrayContent content_;
    Palette palette_;
    float unit_;
    HMENU menu_{};
    HBRUSH back_{};
    // Os endereços não podem mudar.
    std::deque<Entry> entries_;
    ComPtr<ID2D1DCRenderTarget> target_;
};
} // namespace enuncy
