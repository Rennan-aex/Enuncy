#pragma once
// Janela dos painéis, no visual aprovado em F1 e provado em F2. Mostra os fatos que recebe e pede as ações ao host.
// Cada página é uma lista de blocos. Uma página nova só acrescenta blocos.
#include "capture.hpp"
#include "chord.hpp"
#include "resources.hpp"
#include "sound.hpp"
#include "surface.hpp"

#include <functional>
#include <optional>
#include <string>
#include <vector>

namespace enuncy {
// Só as páginas que já existem.
enum class PanelPage { general, review, audio, look, power };
constexpr int panel_pages = 5;
const wchar_t* page_name(PanelPage page);

// O que a pessoa pede. É também o número do controle, o mesmo para o clique, o teclado e o leitor de tela.
enum class PanelAct : unsigned { none, direct, rules, model, startup, suspend, preview, require_pause,
    engine_stop, engine_check, engine_choose, reviewer_stop, reviewer_check, reviewer_choose,
    // Mostra a janela do editor, e religa a revisão que a estrela suspendeu.
    see_star, resume_review,
    // A pasta de settings.json, ler o arquivo de novo e tentar guardar outra vez.
    open_folder, read_again, save_again,
    // Áudio e atalhos. Voltar ao microfone padrão do Windows, e abrir e fechar o teste de nível.
    usual, test, test_stop,
    // Trocar uma das quatro teclas, na ordem de Action, e desistir.
    key_start, key_pause, key_confirm, key_cancel, give_up,
    tap, hold, twice, default_keys, undo_keys,
    // Aparência e sons.
    theme_system, theme_light, theme_dark, narrow_width, usual_width, wide_width, place_fixed, place_field, place_pointer, follow_motion, no_motion, notes,
    // A chave geral dos sons, a de cada grupo, na ordem de CueGroup, e um exemplo de cada som, na ordem de Cue.
    sounds, sound_dictation, sound_window, sound_warnings, sound_panels, hear, hear_last = hear + offered_cues - 1,
    // Desempenho, com os perfis na ordem de Power.
    power_economy, power_balanced, power_custom, preload, keep_reviewer, load, release };

// Uma pasta de motor, como a pessoa precisa saber dela.
struct FolderFacts {
    // given é a pedida por argumento, que não muda aqui.
    enum class Stand { none, foreign, waiting, checking, ready, absent, lacking, other, changed, stopped, given } stand = Stand::none;
    std::wstring path{};
    unsigned percent = 0;
    // Hora da conferência feita nesta execução, já escrita.
    std::wstring when{};
    bool operator==(const FolderFacts&) const = default;
};
struct AudioFacts {
    // Falso até o Windows responder quais microfones existem.
    bool known = false;
    Microphones microphones{};
    // Vazio segue o padrão do Windows.
    std::string chosen{};
    std::array<std::string, 4> keys{Settings{}.shortcuts};
    Starting starting = Starting::tap;
    // Qual das quatro teclas a pessoa está trocando, e por que a última que ela apertou não serviu.
    int capturing = -1;
    std::wstring refused{};
    // Qual das quatro está com outro programa, e por isso os atalhos não funcionam.
    int clash = -1;
    // O teste de nível, com os segundos que faltam, ou por que ele não abriu.
    bool testing = false;
    int left = 0;
    CaptureError trouble = CaptureError::none;
    bool missing() const { return known && !chosen.empty() && std::ranges::find(microphones.list, chosen, &InputDevice::id) == microphones.list.end(); }
    bool operator==(const AudioFacts&) const = default;
};
struct LookFacts {
    // editor.json não foi entendido.
    bool locked = false;
    Look look{};
    // Um microfone está aberto, e nenhum exemplo de som pode tocar.
    bool listening = false;
    bool operator==(const LookFacts&) const = default;
};
struct PowerFacts {
    Power power = Power::balanced;
    bool preload = false, keep_reviewer = true;
    int idle_seconds = 300;
    // Algum modelo está na memória, ou pode ser carregado agora.
    bool loaded = false, loadable = false;
    Burden memory{};
    bool operator==(const PowerFacts&) const = default;
};
struct PanelFacts {
    bool startup = false, suspended = false, preview = true, require_pause = false;
    Reviewing review = Reviewing::direct;
    // A estrela suspendeu o modo escolhido.
    bool resting = false;
    FolderFacts engine{}, reviewer{};
    // O revisor trabalha agora, ou a última revisão não coube na memória.
    bool reviewing = false, cramped = false;
    // A janela do editor pode abrir agora.
    bool visible = true;
    // settings.json não foi entendido, a última gravação falhou, ou há um ditado aberto.
    bool locked = false, failed = false, dictating = false;
    AudioFacts audio{};
    LookFacts look{};
    PowerFacts power{};
    bool operator==(const PanelFacts&) const = default;
};

struct PanelButton {
    PanelAct act = PanelAct::none;
    std::wstring text{};
    enum class Look { normal, primary, link, key, live } look = Look::normal;
    Glyph glyph = Glyph::none;
    bool enabled = true;
    // Para o leitor de tela, quando text não basta.
    std::wstring name{};
    bool operator==(const PanelButton&) const = default;
};
// Uma escolha entre poucas opções curtas, lado a lado.
struct PanelSegment {
    PanelAct act = PanelAct::none;
    std::wstring text{};
    bool on = false;
    bool operator==(const PanelSegment&) const = default;
};
struct PanelBlock {
    // row tem o controle à direita. column tem os botões embaixo. actions são só os botões.
    // example é a janela do ditado sobre um programa, e memory, as barras da memória.
    enum class Kind { heading, paragraph, option, toggle, row, column, actions, banner, example, memory } kind = Kind::paragraph;
    PanelAct act = PanelAct::none;
    std::wstring title{}, detail{};
    std::vector<PanelButton> buttons{};
    bool on = false;
    std::wstring tag{};
    // Parte de detail em destaque.
    Range strong{};
    // Aviso com ícone, em cor de atenção ou não.
    std::wstring note{};
    bool alarm = false;
    std::optional<unsigned> percent{};
    // A explicação vem antes do título, e a linha de cima não aparece.
    bool swapped = false, bare = false;
    // Ícone do aviso do topo.
    Glyph glyph = Glyph::none;
    // O que a lista mostra fechada, e qual lista é.
    std::wstring select{};
    int list = 0;
    // Opções lado a lado, com o número do grupo.
    std::vector<PanelSegment> segments{};
    int group = 0;
    // De 50 a 100.
    std::optional<int> percentage{};
    // O desenho de um som e a chave do grupo, que é act. Os botões ficam embaixo, um para cada som.
    std::optional<Cue> cue{};
    // O que example e memory mostram.
    Look look{};
    Burden memory{};
    // Em janela estreita, o controle passa para baixo do texto.
    bool folding = false;
    // O nível do microfone entre o texto e os botões, e o aviso depois deles.
    bool level = false, after = false;
    bool enabled = true;
    bool operator==(const PanelBlock&) const = default;
};
// O conteúdo de uma página. Não depende da janela.
std::vector<PanelBlock> compose_page(PanelPage page, const PanelFacts& facts);

class PanelRoot;
class PanelWindow {
public:
    struct Options {
        // Falso não liga a janela à placa de vídeo nem a mostra. As imagens saem de um desenho por software.
        bool screen = true;
        // Escala simulada. Zero usa a do monitor.
        UINT dpi = 0;
        decltype(&windows_motion) motion = windows_motion;
        decltype(&SetForegroundWindow) raise = SetForegroundWindow;
        // Cores no lugar das do Windows, para ver o alto contraste sem mudar o computador.
        std::optional<Palette> colors{};
        SIZE size{960, 680};
    };
    enum class Kind { none, tabs, tab, heading, text, pages, choice, group, radio, toggle, button, progress, image, slider };
    struct Node {
        int id = 0;
        Kind kind = Kind::none;
        // Em pixels a 100%. O que rola guarda a posição dentro da página.
        Box box{};
        bool flow = false;
        std::wstring name{}, help{};
        bool on = false, enabled = true;
        int parent = 0;
        // O que está escrito, quando o nome diz mais.
        std::wstring shown{};
        PanelButton::Look look = PanelButton::Look::normal;
        Glyph glyph = Glyph::none;
        unsigned percent = 0;
        // Dentro de um aviso, que não esmaece com a página.
        bool inside = false;
        // Uma opção ao lado das outras, ou o fundo delas.
        bool beside = false;
    };
    // Cada texto desenhado: o espaço que pedia e o que recebeu.
    struct Said { std::wstring text; Box box; float width, height; bool wrapped, flow; };
    enum : int { nothing = 0, tabs = 100, title, pages, group, engine_progress, reviewer_progress, microphone, level_meter,
        theme_group, width_group, place_group, motion_group, opacity, idle, example, ram_bar, video_bar, tab0 = 200, choice0 = 300, text0 = 1000 };

    explicit PanelWindow(Kit& kit) : kit_(kit), surface_(kit) {}
    ~PanelWindow() { close(); }
    PanelWindow(const PanelWindow&) = delete;
    PanelWindow& operator=(const PanelWindow&) = delete;

    std::function<void(PanelAct)> ask;
    // A janela fechou, por qualquer caminho.
    std::function<void()> closed;
    // A pessoa escolheu um microfone. Vazio é o padrão do Windows.
    std::function<void(const std::string&)> pick;
    // Um valor escolhido em opacity, em por cento, ou em idle, em segundos. Falso em settled enquanto a pessoa ainda arrasta.
    std::function<void(int id, int value, bool settled)> set;
    // A combinação apertada enquanto uma tecla é trocada.
    std::function<void(const Chord&)> pressed;
    // A pessoa foi para outra página.
    std::function<void()> turned;

    // Aberta, traz a mesma janela para a frente, na página pedida.
    bool open(PanelPage page, const PanelFacts& facts, Theme theme, const Options& options);
    bool open(PanelPage page, const PanelFacts& facts, Theme theme) { return open(page, facts, theme, Options{}); }
    void close();
    HWND window() const { return window_; }
    PanelPage page() const { return static_cast<PanelPage>(page_); }
    void show(const PanelFacts& facts);
    void theme(Theme value);
    void go(PanelPage page) { go(static_cast<int>(page)); }
    // O vermelho passa pelo fio e "Guardado" aparece.
    void saved();
    void tell(const std::wstring& text);
    // Um aviso no pé da janela, por sete segundos, com Desfazer.
    void toast(const std::wstring& text, PanelAct undo);
    void untoast();
    // O nível do teste, de 0 a 1. Só muda o desenho.
    void level(float value);
    // Um exemplo de som começou, e o desenho dele acompanha.
    void sounding(Cue cue);
    // Um segundo depois de fechar, devolve a folga que o driver e a memória do processo guardam para o próximo desenho.
    static void spare(Kit& kit);

    // Só para testes e bancada.
    const std::vector<Node>& nodes() const { return nodes_; }
    const PanelFacts& facts() const { return facts_; }
    int focused() const;
    int expanded() const { return open_; }
    Box view(int id) const;
    Box viewport() const;
    float unit() const { return dpi_ / 96.f; }
    float offset() const { return offset_; }
    float length() const { return length_; }
    void scroll(float y);
    bool celebrating() const { return now() - saved_ < 1.6; }
    bool moving() const { return moving_; }
    bool still(Image& image, std::vector<Said>* said = nullptr);
    int frames = 0, failures = 0;

private:
    friend class PanelRoot;
    friend class PanelElement;
    // Um desenho fixo da página, que não recebe clique.
    struct Mark {
        enum class What { text, glyph, rule, sheet, tag, cue, square } what = What::text;
        Box box{};
        std::wstring text{};
        Type type{};
        COLORREF Palette::* color = &Palette::ink;
        Glyph glyph = Glyph::none;
        Range strong{};
        bool wrapped = false, inside = false;
        Cue cue = Cue::ready;
    };
    static LRESULT CALLBACK route(HWND window, UINT message, WPARAM w, LPARAM l);
    LRESULT handle(UINT message, WPARAM w, LPARAM l);
    void recolor();
    void arrange();
    void lay(const PanelBlock& block, float left, float wide, float& y, float& pending, bool first, bool ruled);
    float lay_buttons(const std::vector<PanelButton>& buttons, float left, float top, float wide, bool inside);
    float lay_text(const std::wstring& text, Box box, Type type, COLORREF Palette::* color, Range strong = {}, bool inside = false);
    bool present();
    void paint(ID2D1DeviceContext* target);
    void paint_page(Pen& pen, bool inside);
    void paint_node(Pen& pen, const Node& node);
    void paint_select(Pen& pen, int id, const std::wstring& text);
    void paint_toast(Pen& pen);
    void paint_level(Pen& pen, const Box& box);
    void paint_menu(Pen& pen);
    void paint_segment(Pen& pen, const Node& node);
    void paint_slider(Pen& pen, const Node& node);
    void paint_cue(Pen& pen, const Box& box, Cue cue);
    void paint_example(Pen& pen, const Box& box, const Look& look);
    void paint_memory(Pen& pen, const Box& box, const Burden::Part& part);
    enum Style : unsigned { plain = 0, right = 1, centered = 2, wrapped = 4, flowing = 8 };
    void write(Pen& pen, const std::wstring& text, const Box& box, Type type, COLORREF color, unsigned style = plain, float opacity = 1, Range strong = {});
    void ring(Pen& pen, const Box& box, float radius, float gap = 2);

    const Node* node(int id) const;
    std::wstring name(int id) const;
    std::vector<int> children(int parent) const;
    // As opções da lista aberta, ou de outra.
    struct Item { std::wstring text, value; bool on = false; };
    std::vector<Item> items(int list) const;
    void choose(int index);
    void take(int list, const Item& chosen);
    Box choice_box(int index) const;
    bool capture(UINT message, WPARAM key, LPARAM detail);
    int hit(float x, float y) const;
    std::vector<int> stops() const;
    void step(bool back);
    void focus(int id, bool keyed = true);
    void refocus();
    void reveal(const Box& box);
    void go(int page);
    void drift(float y);
    void unfold(int list);
    float button_width(const PanelButton& button) const;
    void fold();
    void point(int index);
    void act(int id);
    bool command(WPARAM key);
    void drag(float y);
    void slide(float x);
    void settle(int value, bool settled = true);
    // O arquivo desta página não foi entendido.
    bool locked() const { return page() == PanelPage::look ? facts_.look.locked : facts_.locked; }
    bool lists(int id) const { return id == pages || id == microphone || id == idle; }
    void moved(int id);
    void animate();
    double now() const;
    float progress(double start, double length) const;
    bool ours() const { return !options_.screen || GetFocus() == window_; }

    Kit& kit_;
    Surface surface_;
    Options options_;
    HWND window_{};
    PanelRoot* root_ = nullptr;
    UINT dpi_ = 96;
    Theme theme_ = Theme::system;
    Palette palette_{};
    COLORREF edge_ = 0, side_ = 0;
    bool motion_ = true;

    PanelFacts facts_;
    std::vector<PanelBlock> blocks_;
    std::vector<Node> nodes_;
    std::vector<Mark> marks_;
    float width_ = 0, height_ = 0, offset_ = 0, length_ = 0, drift_ = 0;
    bool narrow_ = false;

    int page_ = 0, at_ = tabs;
    bool keyed_ = false;
    int open_ = nothing, pick_ = 0;
    // A primeira opção à vista em uma lista longa.
    int roll_ = 0;
    int over_ = nothing, pressed_ = nothing, caption_ = 0;
    std::optional<float> grab_;

    bool moving_ = false;
    int switched_id_ = nothing;
    double saved_ = -1e9, switched_ = -1e9, paged_ = -1e9, unfolded_ = -1e9;
    float mark_from_ = 0;
    struct Toast { std::wstring text; PanelAct undo; };
    std::optional<Toast> toast_;
    Box toast_box_{};
    float level_ = 0, swing_ = 0;
    // A opacidade está sendo arrastada.
    bool sliding_ = false;
    std::optional<Cue> cue_;
    double cued_ = -1e9;
    // Trocando uma tecla: os modificadores já apertados, e a tecla que chegou.
    UINT mods_ = 0;
    WPARAM last_down_ = 0;
    // O botão da tecla que está sendo trocada, para o foco voltar a ele.
    int left_key_ = nothing;
    std::vector<Said>* said_ = nullptr;
};
} // namespace enuncy
