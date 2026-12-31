#pragma once
// Janela do editor com o visual Fio aprovado. Mostra uma cena, pede as edições e nunca decide sobre o ditado.
#include "motion.hpp"
#include "surface.hpp"
#include "text_box.hpp"

#include <atomic>
#include <chrono>
#include <deque>
#include <functional>
#include <map>
#include <memory>
#include <optional>

namespace enuncy {
// Onde a janela fica ao lado de um campo, em pixels. Escolhido ao abrir, e vale até ela sair.
struct Berth {
    // Ao crescer, a janela sobe se está acima do campo, e desce nos outros casos. O lado do campo não se move.
    enum class Side { above, below, beside } side = Side::above;
    // x é a esquerda da janela. edge é a base dela quando está acima, e o topo nos outros casos.
    LONG x = 0, edge = 0;
    // Até onde ela pode crescer.
    LONG room = 0;
    RECT work{};
    bool operator==(const Berth&) const = default;
};
// Ao lado do campo ou, com pointer, do ponteiro do mouse. O campo vem vazio se ninguém sabe onde ele está.
// wanted é o maior tamanho que a janela teria, e least, a menor altura que serve. Vazio quer dizer posição fixa.
std::optional<Berth> find_berth(const RECT& work, const RECT& field, std::optional<POINT> pointer, SIZE wanted, LONG least, LONG gap);
// O mesmo lugar em outro monitor, na mesma proporção.
std::array<int, 2> transposed(const std::array<int, 2>& at, const RECT& from, const RECT& to);

class EditorRoot;
class Herald;

class EditorWindow {
public:
    struct Options {
        // Falso não liga a janela à placa de vídeo. As imagens saem de um desenho por software.
        bool screen = true;
        // Escala simulada. Zero usa a do monitor.
        UINT dpi = 0;
        // Trocados nos testes, que rodam em uma área sem janela da frente.
        decltype(&GetForegroundWindow) front = GetForegroundWindow;
        decltype(&SetForegroundWindow) raise = SetForegroundWindow;
        // A pessoa pode desligar as animações do Windows. Aí o aviso vem na hora.
        decltype(&windows_motion) motion = windows_motion;
        // O alto contraste é do Windows inteiro, e um teste não pode ligá-lo.
        decltype(&choose_palette) colors = choose_palette;
        decltype(&GetCursorPos) pointer = GetCursorPos;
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
    // Pedido sobre um rascunho ou um destaque, com o ID dele, ou sobre o ditado encerrado, com o número dele.
    std::function<void(Command, Id, unsigned)> manage;
    // Edição da pessoa, em posições do rascunho. Quem atende mostra a cena nova antes de voltar.
    // Falso desfaz a mudança na tela.
    std::function<bool(Range, std::wstring_view, bool typed)> edit;
    // Cursor ou seleção, em posições do rascunho.
    std::function<void(Range)> pick;
    // A pessoa escolheu o que confirmar faz no site ou no programa à vista.
    std::function<void(const Aim& aim, Wish)> choose;
    // A pessoa mudou posição, tamanho ou modo.
    std::function<void(const Look&)> keep;
    // Onde está o campo do destino, perguntado quando a janela vai abrir perto dele ou do mouse.
    std::function<std::optional<RECT>()> locate;
    // Falso se a pessoa pode não estar vendo a janela.
    bool show(const Scene& scene);
    // Esconde e apaga o texto da tela e da memória da janela.
    void hide();
    // Muda a aparência na hora, também com a janela aberta. O lugar escolhido vale na próxima vez.
    void restyle(const Look& next);
    void theme(Theme value) { auto next = look_; next.theme = value; restyle(next); }
    // Lembra se as regras locais estão ligadas. Quem liga é o host.
    void review(bool value) { look_.review = value; }
    // O mesmo para os comandos de voz.
    void voice(bool value) { look_.voice = value; }
    // Leva o foco ao texto, por pedido explícito, e lembra a janela que estava na frente.
    void enter();
    // Devolve o foco à janela lembrada, se ela ainda existir e o editor estiver na frente.
    void leave();
    HWND origin() const { return origin_; }
    // O tamanho à vista, e quantas vezes ele mudou sem a pessoa pedir. O escolhido à mão fica em look().compact.
    bool little() const { return small_; }
    unsigned alone() const { return alone_; }
    // Falta um minuto para a gravação parar, e a janela já o diz.
    bool ending() const { return scene_.soon; }
    // Fecha a escolha da ação, a consulta aberta ou a lista de rascunhos. Falso se não havia nenhuma.
    bool dismiss();
    // Aviso curto embaixo da janela.
    void tell(const std::wstring& text);
    // Nota embaixo da janela, também da pequena, que sai sozinha. O fio continua.
    // Com um botão, ele também fica ao alcance do Tab e pede note.command.
    void notice(const Note& note);
    // Nota que vem depois do resultado da entrega, com a janela já fora da tela, também no modo pequeno. id volta com o pedido do botão.
    void after(const Note& note, Id id);
    // Perguntado logo antes de uma nota dessas aparecer. Falso a descarta.
    std::function<bool(Id)> welcome;
    // Uma nota dessas apareceu.
    std::function<void(Id)> appeared;
    // Tira da fila e da tela o que já foi respondido em outro lugar.
    void answered(Id id);

    // Só para testes e bancada.
    std::vector<Shot> still(const Scene& scene, std::vector<float> history, double time);
    // Como a janela fica depois de tantos segundos do movimento em curso, e as peças dela. Vazio se nada se move.
    std::optional<Shot> passing(double seconds);
    std::optional<Pose> posed(double seconds) const;
    const Pose& pose() const { return pose_; }
    // Nenhum movimento em curso, nem relógio.
    bool resting() const { return !timer_ && !ghosting_ && !moving(now()); }
    // O balão de Falta 1 minuto. Nulo quando não está à vista.
    HWND warned() const;
    TextBox& text() { return box_; }
    POINT middle(Command command) const;
    // Botão de um rascunho na lista, ou de um traço na lateral.
    POINT middle(Command command, std::size_t draft) const;
    // Escolha da ação para o destino do ditado. O balão dela, e uma linha ou uma tecla em posições do balão.
    bool choosing() const { return selectable() && (scene_.choosing || menu_open_); }
    HWND selection(Act act, POINT* point = nullptr, std::optional<SendKey> key = {}) const;
    // O botão do destino, que abre a escolha.
    POINT destination() const;
    bool listing() const { return !compact() && (scene_.panel || panel_); }
    // O destaque em consulta e o balão dele, com o botão de restaurar em posições do balão.
    std::optional<Id> consulting() const { return asked_; }
    HWND consultation(POINT* button = nullptr) const;
    // Um ponto do destaque, em posições da janela.
    POINT middle(std::size_t mark);
    POINT counter() const;
    // A palavra acesa na linha do tempo e um ponto da linha, de 0 a 1.
    std::optional<Range> lit() const { return spot_ ? std::optional(Range{static_cast<std::size_t>(spot_->begin), static_cast<std::size_t>(spot_->end)}) : std::nullopt; }
    POINT timeline(float ratio) const;
    // O estado escrito na janela.
    std::wstring status() const;
    // O último aviso curto, mesmo com a janela escondida.
    const std::wstring& told() const { return said_; }
    // A última nota sem botão, até ela sair. O balão dela é nulo quando não está à vista.
    const std::optional<Note>& remark() const { return remark_; }
    HWND remarked(POINT* button = nullptr) const;
    // As fábricas e o dispositivo de vídeo, para as outras janelas do programa não criarem os delas.
    Kit& kit() { return kit_; }
    // Aviso com Reabrir. Nulo quando não está à vista.
    HWND farewell() const;
    // As notas do dicionário à vista, na ordem dos lugares.
    std::vector<HWND> beside() const;
    // Um desses avisos, desenhado em memória.
    std::optional<Shot> aside_still(HWND window);
    const std::vector<float>& history() const { return history_; }

    void scale(UINT dpi);
    std::atomic<int> activations = 0, frames = 0;
    std::atomic<std::chrono::steady_clock::time_point> received{}, shown{};
    std::atomic<int> painted = 0;
    // Vezes em que a camada do texto foi refeita.
    int layers = 0;

private:
    using Clock = std::chrono::steady_clock;
    friend class EditorRoot;
    friend class EditorButton;
    enum class Part { none, main, confirm, mini, card, alert, tool, open, drop, next, restore, move, aim, choice, guide, note };
    struct Hit { Box box; Part part; bool enabled; int index; int key() const { return static_cast<int>(part) * 16 + index; } };
    // Na ordem da tela, os botões do topo e os rascunhos vêm antes do texto.
    static bool above(Part part) { return part == Part::tool || part == Part::mini || part == Part::open || part == Part::drop; }
    struct Layout {
        float width = 0, height = 0;
        Box status, scroll, corrections, card, card_button, wave, bottom, hint, move, aim, main, confirm, expand, alert, count, note, panel;
        std::array<Box, 8> tools{};
        std::vector<Hit> hits;
        float rest = 0;
        bool keys = true, narrow = false;
    };
    struct Arrival { LONG begin, end; double start; };
    struct Spot { LONG begin = 0, end = 0; float at = 0, length = 0; };
    struct Bubble;

    static LRESULT CALLBACK route(HWND window, UINT message, WPARAM w, LPARAM l);
    LRESULT handle(UINT message, WPARAM w, LPARAM l);
    double now() const;
    float unit() const { return dpi_ / 96.f; }
    // Os ícones do topo acendem com o mouse ou com o foco do teclado.
    bool awake() const { return inside_ || GetFocus() == window_; }
    bool compact() const { return small_; }
    // Muda o tamanho à vista. Quem chama refaz as medidas em seguida.
    void resize(bool little);
    // O tamanho que esta cena pede, sem a pessoa escolher.
    void suit(const Scene& scene, bool visible);
    // Algo além da janela se move: frases, ícones, cartões, balões.
    bool moving(double time) const;
    Pose drawn(const Layout& layout) const;
    // Onde está um botão agora, em posições da janela.
    Box now_at(const Hit& hit) const;
    // Quanto do que só existe na grande está à vista, e na pequena.
    float seen_large(double time) const { return (small_ ? going_ : coming_).at(time); }
    float seen_small(double time) const { return (small_ ? coming_ : going_).at(time); }
    void trail();
    void warn(double time);
    void beat();
    void await_frame();
    void frame_in();
    // Sai de cena recolhendo. A janela já está escondida quando isto se vê.
    void depart();
    void tick_ghost(bool over = false);
    bool lit_tool(int index) const;
    std::optional<Berth> moor();
    std::optional<std::array<int, 2>> nearby() const;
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
    // Desenha com as medidas de um dos tamanhos, também quando ele já é o que some.
    template<class Paint> void sized(bool little, Paint paint);
    void fade_bubbles(double time);
    void drop_bubble(Bubble& bubble, bool slowly);
    void paint_text(ID2D1DeviceContext* target, double time, float seen);
    void paint_words(ID2D1DeviceContext* target, double time, float seen, ID2D1Bitmap* bitmap);
    void paint_layer(ID2D1DeviceContext* target, double time);
    void paint_arrival(ID2D1RenderTarget* layer, const Arrival& arrival, double time, int& letters);
    void paint_marks(ID2D1RenderTarget* layer);
    void paint_top(Pen& pen, double time);
    void paint_card(Pen& pen, const Card& card, const Box& box, const Box& button);
    void paint_wave(Pen& pen, double time);
    void paint_hint(Pen& pen, double time);
    void paint_button(Pen& pen, Part part, double time);
    void paint_mini(Pen& pen);
    void paint_drafts(Pen& pen, double time);
    // De 0 a 1, quanto da lista já se abriu.
    float unfolded(double time) const;
    void fold(bool open);
    // Abre ou fecha a escolha da ação. Com o foco na janela, ele vai para a ação em uso e depois volta.
    void unfurl(bool open);
    bool selectable() const { return !compact() && !scene_.aim.program.empty() && scene_.mood != Mood::delivering && scene_.mood != Mood::done && !scene_.fleeting; }
    const std::wstring& place_name() const { return place_of(scene_.aim); }
    // As teclas só aparecem com o envio escolhido e possível ali.
    bool keyed() const { return scene_.aim.kept.act == Act::send && !unsendable(scene_.aim); }
    bool offered(int choice) const;
    float menu_height() const;
    void paint_menu(Pen& pen, float seen);
    void point_menu(UINT message, POINT point);
    void choose_row(int row);
    // Aviso de ditado encerrado ou de entrega. Fica fora da janela e continua depois que ela sai.
    void offer(const Scene& scene);
    void raise_offer();
    void end_offer();
    void follow_on();
    // Uma nota do dicionário, em janela própria, ao lado do resultado da entrega. Livre quando não há nota.
    struct Aside;
    bool raise_aside(Aside& at, Note note, Id id);
    void paint_aside(Aside& at);
    void end_aside(Aside& at);
    // Um ditado novo as tira da tela. O que ainda pede resposta volta depois do próximo resultado.
    void shelve_asides();
    void tick_asides();
    LONG aside_top(LONG height) const;
    float note_room(const Note& note);
    void shape_note(Bubble& bubble, const Note& note, float room, LONG x, LONG y);
    // Quanto do fio a entrega já levou, de 0 a 1, e quando o aviso dela pode aparecer.
    double eaten(double time) const;
    double parting() const;
    double eating() const;
    // Depois de enviar, as ondas descem, viram uma linha e ela sai.
    void paint_leave(Pen& pen, double age);
    void paint_word(Pen& pen, double time);
    void paint_offer();
    double staying() const;
    void paint_note(Pen& pen, const Note& note, float width, float drawn);
    void paint_compact(Pen& pen, double time);
    void bubbles(bool visible);

    const Hit* hit(POINT point) const;
    // Consulta do original. Só mostra. Aberta pelo teclado, fica até uma tecla, e aberta pelo mouse, até ele sair.
    void consult(std::optional<Id> id, bool keys = false);
    void answer(Scene& scene);
    std::optional<Id> marked(POINT point);
    void next(bool back);
    // Pede a volta ao original em consulta.
    void restore();
    void linger(bool on);
    void hover(POINT point, bool inside);
    std::optional<Spot> word(float ratio) const;
    std::vector<LONG> voiced() const;
    Spot word(const std::vector<LONG>& heard, LONG at) const;
    void press(Hit hit);
    void pull(int x, int y);
    void toggle();

    // Leva ao rascunho o que mudou no controle.
    void settle();
    // Foco no botão com a chave, ou no texto quando ela falta.
    void focus(std::optional<int> key);
    bool put(std::wstring_view value, bool typed);
    bool copy(Range part);
    // Verdadeiro se a tecla era da janela, e o controle não deve recebê-la.
    bool command(WPARAM key);
    // Próximo botão na ordem do Tab. O texto fica entre os botões do topo e o cartão.
    void step(bool back);
    const Hit* chosen() const;
    std::wstring name(const Hit& hit) const;
    // Botões na ordem da tela, sem o texto.
    std::vector<const Hit*> stops(bool all) const;
    void announce();

    Options options_;
    Kit kit_;
    Surface surface_{kit_};
    TextBox box_;
    HWND window_{};
    EditorRoot* root_ = nullptr;
    Herald* herald_ = nullptr;
    UINT dpi_ = 96;
    Palette palette_{};
    Look look_;
    Scene scene_;
    std::optional<Scene> dismissed_;
    // O botão do modo pequeno vem depois das ferramentas da cena.
    static constexpr int mini_tool = 7;
    Layout layout_;
    bool translucent_ = false, broken_ = false, motion_ = true, timer_ = false, frozen_ = false;
    std::optional<double> leave_;
    std::wstring words_;

    // Linha do tempo do ditado em curso, um valor a cada 50 ms de fala. As dos outros rascunhos esperam em histories_.
    std::vector<float> history_;
    std::map<std::uint64_t, std::vector<float>> histories_;
    std::uint64_t timeline_ = 0;
    bool panel_ = false;
    double folded_ = -1e9;
    // Troca de rascunho: de que lado o texto chega e desde quando.
    struct Turn { double start = 0; float from = 0; };
    std::optional<Turn> turn_;
    std::unique_ptr<Bubble> offer_;
    Id offered_ = 0;
    std::optional<Note> notice_;
    // As notas que esperam a vez, as que estão à vista, e a partir de quando a próxima pode entrar.
    std::deque<std::pair<Note, Id>> after_;
    std::array<std::unique_ptr<Aside>, 2> asides_;
    double after_at_ = 0;
    // A área útil do monitor do último ditado, que continua valendo depois que a janela sai.
    RECT yard_{};
    // Início da animação da entrega, e a cena que espera por ela.
    double put_ = 0, answered_ = -1, replied_ = -1;
    // Quando a saída de um envio começa. Só existe depois de a tecla ter saído.
    std::optional<double> away_;
    std::optional<Scene> later_;
    // O modo pequeno mostra o resultado no lugar do fio.
    Id parked_ = 0;
    std::optional<double> offered_at_;
    // O desenho já chegou ao estado final. Sem isto, um atraso no meio da animação a deixaria pela metade.
    bool offer_settled_ = false;
    std::wstring farewell_, said_;
    float room_ = 0;
    bool pressed_ = false, second_ = false;
    double sampled_ = 0, ticked_ = 0;
    float level_ = 0, settle_ = 0, swing_ = 0, warm_ = 0, stroke_ = 0, lift_ = 0;
    std::vector<Arrival> arrivals_;

    RECT from_{}, to_{};
    std::optional<Berth> berth_;
    // Ela abriu acima do campo. Vale também para o aviso que fica depois que ela sai.
    bool raised_ = false;
    // Para onde a pessoa arrastou a janela que abriu perto do campo. Vale só até ela sair.
    std::optional<std::array<int, 2>> here_;
    std::optional<double> sliding_;
    double pace_ = .5;
    LONG shift_ = 0;

    // O tamanho à vista. Expandir sozinha não muda o que a pessoa escolheu.
    bool small_ = false;
    unsigned alone_ = 0;
    // O ditado em que a pessoa encolheu a janela, e se o limite dele já foi mostrado.
    std::optional<std::uint64_t> shrunk_;
    bool limited_ = false;
    // As medidas do outro tamanho, enquanto ele some, e o topo que a janela tinha nele.
    Layout past_;
    LONG past_top_ = 0;
    Pose pose_, pose_from_, goal_;
    Glide coming_{1}, going_{0};
    Phrase state_, action_, consent_, hint_;
    Glyph action_glyph_ = Glyph::none, action_past_ = Glyph::none, consent_glyph_ = Glyph::none, consent_past_ = Glyph::none;
    Glide action_turn_{1}, consent_turn_{1}, star_, mute_, extra_{1}, card_in_{1}, card_out_{0};
    int extra_kind_ = 0;
    // O cartão à vista. O de falta um minuto é da janela, e não tem botão.
    std::optional<Card> card_, card_past_;
    Box card_box_, card_press_;
    // Onde cada linha da lista de rascunhos está, para as de baixo subirem quando uma sai.
    std::map<Id, Glide> rows_seen_;
    std::array<float, 8> glow_{};
    Glide warning_;
    bool warning_under_ = true;
    double warned_ = 0;
    // Durante a troca de tamanho, a moldura espera o desenho, para os dois chegarem à tela no mesmo quadro.
    bool holding_ = false, hurried_ = false;
    std::optional<RECT> bound_;
    std::unique_ptr<Bubble> warn_, ghost_;
    bool ghosting_ = false;
    double ghosted_ = 0;
    // A caixa do botão quando ele foi apertado. Ele pode andar antes de a pessoa soltar.
    Box down_box_;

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
    std::unique_ptr<Bubble> note_, consult_, toast_, menu_, heard_;

    bool menu_open_ = false;
    double unfurled_ = -1e9;
    // Onde o foco estava antes da escolha.
    std::optional<int> back_;
    // Linha com o mouse em cima, e a que recebeu o apertar.
    std::optional<int> row_, row_down_;
    // Linhas em pixels do balão.
    std::array<RECT, 6> rows_{};

    HWND origin_{};
    DWORD owner_process_ = 0;
    // Chave do botão com o foco do teclado. Sem valor, o foco está no texto.
    std::optional<int> at_;
    bool selecting_ = false, settling_ = false;
    // Primeira metade de um emoji digitado.
    wchar_t half_ = 0;
    std::optional<Consult> closed_;
    std::optional<Id> asked_, returning_, hovered_;
    POINT pointed_{-1, -1};
    bool keyed_ = false, lingering_ = false, held_ = false;
    std::vector<CHARRANGE> dimmed_;
    std::optional<double> copied_;
    std::optional<Note> remark_;
    double noted_ = 0;
    // A nota acabou, por tempo ou porque o botão dela foi usado.
    void unremark();
    // Último aviso de comandos já mostrado.
    Id echo_ = 0;
    std::vector<std::pair<int, std::wstring>> told_;
    // Alguma janela do Enuncy está na frente.
    bool ahead() const;
    void report(const std::wstring& text, bool parting = false);
    std::wstring reported_;
    std::optional<Card> blocked_;
    bool listening_ = false;
};
} // namespace enuncy
