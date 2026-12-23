#pragma once
// Janela do editor com o visual Fio aprovado. Mostra uma cena e nunca decide sobre o ditado.
#include "surface.hpp"
#include "text_box.hpp"

#include <atomic>
#include <chrono>
#include <functional>
#include <memory>

namespace enuncy {
class EditorRoot;

class EditorWindow {
public:
    struct Options {
        // Falso não liga a janela à placa de vídeo. As imagens saem de um desenho por software.
        bool screen = true;
        // Aceita teclado, para medir em bancada. A edição do produto chega em D5.
        bool typing = false;
        // Escala simulada. Zero usa a do monitor.
        UINT dpi = 0;
    };
    struct Shot { Image image; POINT at{}; };

    EditorWindow();
    ~EditorWindow();
    EditorWindow(const EditorWindow&) = delete;
    EditorWindow& operator=(const EditorWindow&) = delete;

    // Cria tudo escondido, antes de qualquer ditado.
    bool create(const Look& look, Options options);
    bool create(const Look& look) { return create(look, Options{}); }
    HWND window() const { return window_; }
    const Look& look() const { return look_; }
    // Pedido de um botão, com a geração da cena mostrada.
    std::function<void(Command, unsigned)> ask;
    // A pessoa mudou posição, tamanho ou modo.
    std::function<void(const Look&)> keep;
    // Falso se a pessoa pode não estar vendo a janela.
    bool show(const Scene& scene);
    // Esconde e apaga o texto da tela e da memória da janela.
    void hide();
    void theme(Theme value);

    // Só para testes e bancada.
    std::vector<Shot> still(const Scene& scene, std::vector<float> history, double time);
    TextBox& text() { return box_; }
    POINT middle(Command command) const;
    void scale(UINT dpi);
    std::atomic<int> activations = 0, frames = 0;
    std::atomic<std::chrono::steady_clock::time_point> received{}, shown{};
    std::atomic<int> painted = 0;
    // Vezes em que a camada do texto foi refeita.
    int layers = 0;

private:
    using Clock = std::chrono::steady_clock;
    enum class Part { none, main, confirm, mini, card, alert, tool };
    struct Hit { Box box; Part part; bool enabled; int index; };
    struct Layout {
        float width = 0, height = 0;
        Box status, scroll, corrections, card, card_button, wave, bottom, hint, main, confirm, expand, alert, count, note, panel;
        std::array<Box, 7> tools{};
        std::vector<Hit> hits;
        float rest = 0;
        bool keys = true;
    };
    struct Arrival { LONG begin, end; double start; };
    struct Spot { LONG begin = 0, end = 0; float at = 0, length = 0; };
    struct Bubble;

    static LRESULT CALLBACK route(HWND window, UINT message, WPARAM w, LPARAM l);
    LRESULT handle(UINT message, WPARAM w, LPARAM l);
    double now() const;
    float unit() const { return dpi_ / 96.f; }
    bool compact() const { return look_.compact; }
    bool live() const { return scene_.mood == Mood::recording || scene_.mood == Mood::opening; }

    void adopt(const Scene& scene, bool moving);
    void backdrop();
    void recolor();
    RECT work() const;
    // Refaz as medidas e leva a janela ao lugar certo, com ou sem movimento.
    void arrange(bool moving);
    void measure();
    RECT destined() const;
    void place(const RECT& rect);
    void slide(double time);
    void refresh();
    void tick();
    void animate();
    bool restless() const;
    bool present();

    void paint(ID2D1DeviceContext* target, double time);
    void paint_text(ID2D1DeviceContext* target, double time);
    void paint_layer(ID2D1DeviceContext* target, double time);
    void paint_arrival(ID2D1RenderTarget* layer, const Arrival& arrival, double time, int& letters);
    void paint_marks(ID2D1RenderTarget* layer);
    void paint_top(Pen& pen);
    void paint_card(Pen& pen);
    void paint_wave(Pen& pen, double time);
    void paint_bottom(Pen& pen);
    void paint_drafts(Pen& pen);
    void paint_compact(Pen& pen);
    void bubbles(bool visible);

    const Hit* hit(POINT point) const;
    void hover(POINT point, bool inside);
    std::optional<Spot> word(float ratio) const;
    void press(const Hit& hit);
    void pull(int x, int y);
    void toggle();

    Options options_;
    Kit kit_;
    Surface surface_{kit_};
    TextBox box_;
    HWND window_{};
    EditorRoot* root_ = nullptr;
    UINT dpi_ = 96;
    Palette palette_{};
    Look look_;
    Scene scene_;
    std::optional<Scene> dismissed_;
    Layout layout_;
    bool translucent_ = false, broken_ = false, motion_ = true, timer_ = false, frozen_ = false;
    std::optional<double> leave_;
    std::wstring words_;

    // Linha do tempo do ditado em curso, um valor a cada 50 ms de fala.
    std::vector<float> history_;
    double sampled_ = 0, ticked_ = 0;
    float level_ = 0, settle_ = 0, swing_ = 0, warm_ = 0, stroke_ = 0, lift_ = 0;
    std::vector<Arrival> arrivals_;

    RECT from_{}, to_{};
    std::optional<double> sliding_;
    double pace_ = .5;
    LONG shift_ = 0;

    bool inside_ = false;
    std::optional<Hit> over_, down_;
    std::optional<Spot> spot_;
    bool tip_ = false;
    WPARAM grip_ = 0;
    POINT grab_{};
    RECT start_{};
    Look before_;
    float view_ = 72;

    ComPtr<ID2D1BitmapRenderTarget> layer_;
    ID2D1DeviceContext* owner_ = nullptr;
    bool stale_ = true;
    std::unique_ptr<Bubble> note_, consult_;
};
} // namespace enuncy
