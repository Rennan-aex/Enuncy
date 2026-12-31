#pragma once
// A janela de boas-vindas, que só aparece na primeira abertura. Desenho e movimento de docs/ux/boas-vindas.html.
#include "motion.hpp"

#include <array>
#include <functional>
#include <optional>
#include <string>
#include <vector>

namespace enuncy {
class WelcomeRoot;
class WelcomeWindow {
public:
    struct Options {
        // Falso não liga a janela à placa de vídeo nem a mostra. As imagens saem de um desenho por software.
        bool screen = true;
        // Escala simulada. Zero usa a do monitor.
        UINT dpi = 0;
        decltype(&windows_motion) motion = windows_motion;
        decltype(&SetForegroundWindow) raise = SetForegroundWindow;
        std::optional<Palette> colors{};
        // A área livre da tela, em pixels reais, no lugar da do monitor. Só nas imagens.
        std::optional<SIZE> room{};
        // O relógio das animações, em segundos.
        double (*time)() = nullptr;
    };
    // O que a pessoa pode ligar, na ordem da janela.
    enum Gift : unsigned { history, statistics, prizes, drafts, learning, startup, gifts };
    enum : int { nothing, back, panels, next, cross, gift0 = 10 };
    enum class Kind { none, heading, text, image, toggle, button };
    struct Node {
        int id = 0;
        Kind kind = Kind::none;
        // Em pixels a 100%. Dentro da página, a posição não conta a rolagem.
        Box box{}, area{};
        std::wstring name{}, help{};
        bool flow = false, enabled = true;
    };
    static constexpr const wchar_t* window_class = L"Enuncy.BoasVindas";

    explicit WelcomeWindow(Kit& kit) : kit_(kit), surface_(kit) {}
    ~WelcomeWindow() { closed = {}; destroy(); }
    WelcomeWindow(const WelcomeWindow&) = delete;
    WelcomeWindow& operator=(const WelcomeWindow&) = delete;

    bool open(Theme theme, bool still, const Options& options);
    bool open(Theme theme, bool still) { return open(theme, still, Options{}); }
    // De volta para a frente.
    void raise();
    HWND window() const { return window_; }
    // Falso enquanto ela sai da tela.
    bool present_to_person() const { return window_ && !leaving_; }

    // A pessoa terminou. chosen tem um bit por Gift. Fechar antes do fim não chama.
    std::function<void(unsigned chosen, bool panels)> done{};
    std::function<void()> closed{};
    // O meio do ícone na bandeja, para onde a janela vai ao concluir.
    std::function<std::optional<POINT>()> home{};

    // O quadro deste instante, sem a tela.
    bool still(Image& image);
    // Há movimento agora.
    bool moving() const;
    int step() const { return step_; }
    int focused() const { return at_; }
    float unit() const { return dpi_ / 96.f; }
    const std::vector<Node>& nodes() const { return nodes_; }
    const Node* node(int id) const;
    // Onde o controle está na janela, já com a rolagem.
    Box view(const Node& node) const;
    Box viewport() const;
    float length() const { return length_; }
    bool toggled(int id) const;
    int hit(float x, float y) const;
    void act(int id);
    void focus(int id, bool keyed);
    bool key(WPARAM key);
    bool failed() const { return failures_ > 0; }
    // Mostra o controle, se ele está fora da parte à vista.
    void reveal(int id);

private:
    struct Rich;
    // Uma peça que entra e sai por inteiro. heat é quanto da cor da voz ainda resta no texto.
    using Piece = std::function<void(Pen&, float heat)>;
    enum class Exit { fade, tray };
    static LRESULT CALLBACK route(HWND window, UINT message, WPARAM w, LPARAM l);
    LRESULT handle(UINT message, WPARAM w, LPARAM l);
    void destroy();
    void recolor();
    SIZE fit(const RECT& work) const;
    double now() const;
    void arrange();
    void go(int step);
    bool skip();
    void leave(Exit exit);
    void finish(bool panels);
    void scroll(float to);
    void animate();
    bool present();
    // A janela na tela neste instante.
    RECT frame(double time) const;
    float grown(double time) const;
    bool closed_in(double time) const { return time < opened_ + 1.25; }
    void paint(ID2D1DeviceContext* target, double time);
    void paint_page(Pen& pen, double time);
    void paint_title(Pen& pen, double time);
    void paint_letters(Pen& pen, double age);
    void paint_foot(Pen& pen);
    void paint_switch(Pen& pen, const Box& box, int id);
    void paint_tray(Pen& pen, const Box& box, float heat);
    void ring(Pen& pen, const Box& box, float radius);
    Rich rich(const std::wstring& marked, Type type, float width = 0);
    void write(Pen& pen, const Rich& text, float x, float y, COLORREF color, float heat, float opacity = 1);
    D2D1_COLOR_F warm(COLORREF color, float heat, float opacity = 1) const { return blend(color, heat > 0 ? palette_.live : color, heat, opacity); }
    float row(int gift, const wchar_t* title, const wchar_t* detail, float y, bool last);
    void say(const std::wstring& text, const Box& box, Kind kind = Kind::text);
    float side() const { return width_ < 560 ? 20.f : 32.f; }
    float top() const { return width_ < 560 ? 20.f : 24.f; }

    Kit& kit_;
    Surface surface_;
    HWND window_ = nullptr;
    WelcomeRoot* root_ = nullptr;
    Options options_;
    Palette palette_{};
    COLORREF edge_ = 0, bar_ = 0;
    Theme theme_ = Theme::system;
    UINT dpi_ = 96;
    float width_ = 0, height_ = 0, length_ = 0, offset_ = 0;
    // O lugar dela na tela quando nada se move.
    RECT full_{};
    bool motion_ = true, still_ = false, keyed_ = false, moving_ = false, leaving_ = false, drawing_ = false;
    Exit exit_ = Exit::fade;
    POINT goal_{};
    int step_ = 1, at_ = nothing, over_ = nothing, pressed_ = nothing, failures_ = 0;
    std::array<bool, gifts> on_{};
    std::vector<Node> nodes_;
    std::vector<Piece> pieces_, gone_;
    std::wstring title_, gone_title_;
    float gone_offset_ = 0;
    // Quando cada movimento começou, em segundos.
    double opened_ = -1e9, landed_ = -1e9, spelt_ = -1e9, turned_ = -1e9, left_ = -1e9;
    float from_x_ = 0, from_y_ = 0, side_ = 1;
    Glide thread_;
    std::array<Glide, gifts> knobs_{};
    Glide dim_{.5f};
    std::optional<float> grab_;
    friend class WelcomeRoot;
};
} // namespace enuncy
