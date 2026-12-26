#pragma once
// Prova técnica da janela dos painéis em F2, fora do produto. Desenho próprio no visual aprovado em F1, só com termos fictícios.
// Uma página reúne os seis tipos de controle: lista de 5.000 termos, texto, chave, lista de opções, deslizante e captura de tecla.
#include "surface.hpp"
#include "text_box.hpp"

#include <atomic>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <vector>

namespace panel {
using namespace enuncy;

struct Term { std::wstring name, variants, key; int uses = 0; };
// Os mesmos nomes inventados a cada execução.
std::vector<Term> invent(std::size_t count);
// Sem acento e em minúsculas, para a busca.
std::wstring fold(std::wstring_view text);

// Um número por controle. É o mesmo para o clique, o teclado e o leitor de tela.
enum : int { nothing, tabs, pages, title, search, order, add, word, scope, learn, opacity, shortcut, reason, list, empty, tab0 = 100, option0 = 200, row0 = 10000 };
enum class Kind { none, tabs, tab, heading, note, text, choice, option, button, toggle, slider, keys, list, row };
Kind kind(int id);

// Campo de uma linha com o Rich Edit do produto, sem mudar o produto.
class Line : public TextBox {
public:
    bool start(HWND window, IDWriteFactory* writing, UINT synced, const wchar_t* name, int limit, std::set<UINT>* timers);
    void paint(const TextColors& value);
    HRESULT TxGetPropertyBits(DWORD mask, DWORD* bits) override;
    HRESULT TxGetScrollBars(DWORD* bars) override { *bars = ES_AUTOHSCROLL; return S_OK; }
    HRESULT TxGetWindowStyles(DWORD* style, DWORD* extended) override { *style = ES_AUTOHSCROLL; *extended = 0; return S_OK; }
    HRESULT TxGetMaxLength(DWORD* length) override { *length = limit_; return S_OK; }
    HRESULT TxGetCharFormat(const CHARFORMATW** format) override { *format = reinterpret_cast<const CHARFORMATW*>(&letters_); return S_OK; }
    HRESULT TxGetParaFormat(const PARAFORMAT** format) override { *format = reinterpret_cast<const PARAFORMAT*>(&block_); return S_OK; }
    HRESULT TxGetViewInset(LPRECT rect) override;
    // O leitor de tela pede o foco ao campo, e o Rich Edit só conhece a janela. A página precisa saber qual campo foi.
    void TxSetFocus() override;
    BOOL TxSetTimer(UINT id, UINT time) override { timers_->insert(id); return TextBox::TxSetTimer(id, time); }
    void TxKillTimer(UINT id) override { timers_->erase(id); TextBox::TxKillTimer(id); }

private:
    CHARFORMAT2W letters_{};
    PARAFORMAT2 block_{};
    DWORD limit_ = 64;
    std::set<UINT>* timers_ = nullptr;
};

class Root;
class Panel {
public:
    struct Options {
        // Falso não liga a janela à placa de vídeo. As imagens saem de um desenho por software.
        bool screen = true;
        UINT dpi = 0;
        bool motion = true;
        Theme theme = Theme::system;
        // Cores no lugar das do Windows, para provar o alto contraste sem mudar o computador.
        std::optional<Palette> colors;
        SIZE size{960, 680};
        std::size_t terms = 5000;
    };
    struct Node { int id; Box box; bool flow; std::wstring name, help; };
    // Cada texto desenhado: o espaço que pedia e o que recebeu.
    struct Said { std::wstring text; Box box; float width, height; bool shortened, flow; };

    explicit Panel(Kit& kit) : kit_(kit), surface_(kit) {}
    ~Panel() { close(); }
    Panel(const Panel&) = delete;
    Panel& operator=(const Panel&) = delete;
    bool open(const Options& options);
    void close();
    // Um segundo depois de fechar, devolve a folga que o driver e a memória do processo guardam para o próximo desenho.
    static void spare(Kit& kit);
    HWND window() const { return window_; }

    // O que os testes consultam.
    int focused() const;
    int at() const { return at_; }
    int page() const { return page_; }
    int expanded() const { return open_; }
    bool capturing() const { return capturing_; }
    bool learning() const { return learn_; }
    int level() const { return level_; }
    int chosen(int id) const { return id == order ? order_ : id == scope ? scope_ : page_; }
    const std::wstring& key() const { return key_; }
    const std::wstring& refusal() const { return refusal_; }
    std::size_t found() const { return shown_.size(); }
    const Term& term(std::size_t place) const { return terms_[shown_[place]]; }
    const std::wstring& typed(int id) const { return (id == search ? search_ : word_)->text(); }
    const std::vector<Node>& nodes() const { return nodes_; }
    // Posição na janela em pixels a 100%, já com a rolagem.
    Box view(int id) const;
    Box viewport() const;
    float unit() const { return dpi_ / 96.f; }
    float offset() const { return offset_; }
    std::size_t timers() const { return timers_.size() + (moving_ ? 1 : 0); }
    void focus(int id, bool keyed = true);
    void scroll(float y);
    bool still(Image& image, std::vector<Said>* said = nullptr);
    std::atomic<int> frames = 0;
    // Erros de desenho. Precisa continuar em zero.
    int failures = 0;

private:
    friend class Root;
    friend class Element;
    static LRESULT CALLBACK route(HWND window, UINT message, WPARAM w, LPARAM l);
    LRESULT handle(UINT message, WPARAM w, LPARAM l);
    void recolor();
    void arrange();
    void place_boxes();
    void filter(bool tell);
    bool present();
    void paint(ID2D1DeviceContext* target);
    void paint_page(Pen& pen, ID2D1DeviceContext* target);
    void paint_list(Pen& pen);
    void paint_menu(Pen& pen);
    void paint_text(ID2D1DeviceContext* target, Line& line, const Box& box, const wchar_t* hint, Pen& pen);
    void paint_choice(Pen& pen, int id);
    void paint_button(Pen& pen, const Box& box, const std::wstring& text, bool primary, Glyph glyph);
    enum Style : unsigned { plain = 0, right = 1, centered = 2, wrapped = 4, shortened = 8, flowing = 16 };
    void write(Pen& pen, const std::wstring& text, const Box& box, Type type, COLORREF color, unsigned style = plain, float opacity = 1);
    void ring(Pen& pen, const Box& box, float radius, float gap = 2);

    const Node* node(int id) const;
    std::wstring name(int id) const;
    std::vector<std::wstring> options(int id) const;
    Box option_box(int index) const;
    int hit(float x, float y) const;
    std::vector<int> stops() const;
    // O que o leitor de tela encontra, na ordem da página.
    std::vector<int> order_of_reading() const;
    void step(bool back);
    void reveal(const Box& box);
    void go(int page);
    void drift(float y);
    void unfold(int id);
    void fold_menu();
    void choose(int index);
    void hover_option(int index);
    void toggle();
    void level(int value);
    void capture(bool on);
    void capture(WPARAM key, bool mouse);
    void row(std::ptrdiff_t place);
    void act(int id);
    void insert();
    void saved();
    void moved(int id);
    void settle();
    bool command(WPARAM key);
    void drag(float x, float y);
    void animate();
    double now() const;
    float progress(double start, double length) const;
    Line* line(int id) const { return id == search ? search_.get() : id == word ? word_.get() : nullptr; }

    Kit& kit_;
    Surface surface_;
    Options options_;
    HWND window_{};
    Root* root_ = nullptr;
    UINT dpi_ = 96;
    Palette palette_{};
    COLORREF edge_ = 0, side_ = 0;
    std::unique_ptr<Line> search_, word_;
    std::set<UINT> timers_;

    std::vector<Term> terms_;
    // Ordem alfabética pronta, os termos à vista e o lugar de cada um, ou -1.
    std::vector<int> sorted_, shown_, where_;
    std::vector<Node> nodes_;
    float width_ = 0, height_ = 0, offset_ = 0, length_ = 0;
    bool narrow_ = false, stacked_ = false;

    int page_ = 6, at_ = search, order_ = 0, scope_ = 0, level_ = 93;
    int row_ = 0;
    bool learn_ = false, capturing_ = false, keyed_ = false;
    std::wstring key_ = L"Ctrl + Mouse 4", refusal_, note_;
    int open_ = nothing, pick_ = 0;
    float slide_ = 0, drift_ = 0;
    int over_ = nothing, pressed_ = nothing, caption_ = 0;
    std::optional<float> grab_;

    bool moving_ = false;
    double saved_ = -1e9, switched_ = -1e9, paged_ = -1e9, unfolded_ = -1e9;
    float mark_from_ = 0;
    std::vector<Said>* said_ = nullptr;
};
} // namespace panel
