#pragma once
// Janela dos painéis, no visual aprovado em F1 e provado em F2. Mostra os fatos que recebe e pede as ações ao host.
// Cada página é uma lista de blocos. Uma página nova só acrescenta blocos.
#include "capture.hpp"
#include "chord.hpp"
#include "resources.hpp"
#include "sound.hpp"
#include "motion.hpp"
#include "surface.hpp"
#include "tally.hpp"
#include "typing.hpp"
#include "vault.hpp"
#include "voice.hpp"
#include "words.hpp"

#include <array>
#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace enuncy {
enum class PanelPage { general, review, audio, look, power, voice, words, places, history, figures, privacy, transfer };
constexpr int panel_pages = 12;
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
    // Com que tamanho a janela do ditado abre.
    small_first, as_left,
    // A chave geral dos sons, a de cada grupo, na ordem de CueGroup, e um exemplo de cada som, na ordem de Cue.
    sounds, sound_dictation, sound_window, sound_warnings, sound_panels, hear, hear_last = hear + cue_count - 1,
    // Desempenho, com os perfis na ordem de Power.
    power_economy, power_balanced, power_custom, preload, keep_reviewer, load, release,
    // Comandos de voz. Uma frase nova para cada ação, na ordem de Say.
    voice, add_phrase, add_last = add_phrase + say_count - 1, default_phrases,
    // Volta a última frase ou o último destino que saiu.
    undo_change, undo_wipe,
    // Histórico. A busca volta ao começo, e a lista mostra mais.
    history_on, see_privacy, clear_search, see_more,
    // Privacidade, na ordem de Keep. As chaves, a pasta, o pedido de apagar, que ainda pergunta, apagar de uma vez, e manter o que existe.
    keep_history, keep_drafts, keep_recovery, keep_learning, keep_statistics, folder_history, folder_drafts, folder_recovery, folder_learning, folder_statistics, ask_history, ask_drafts, ask_recovery, ask_learning, ask_statistics,
    wipe_history, wipe_drafts, wipe_recovery, wipe_learning, wipe_statistics, leave_history, leave_drafts, leave_recovery, leave_learning, leave_statistics,
    ask_all, wipe_all, wipe_again, keep_again,
    // Um prazo menor, que deixa ditados de fora.
    shorten,
    // Dicionário. Abre o termo novo, o põe na lista ou desiste dele, e age no termo aberto ou em todos.
    add_word, create_word, cancel_word, pause_word, remove_word, clear_words,
    // Vai à chave do aprendizado, em Privacidade.
    see_learning,
    // O histórico em um arquivo de texto. O primeiro ainda pergunta.
    ask_history_text, save_history_text,
    // Vai a esse botão, em Histórico.
    see_history,
    // Importar e exportar. O que vai no arquivo, na ordem de Cargo, salvar, escolher um arquivo, como importar, confirmar, e desistir ou fechar o aviso.
    pack_preferences, pack_commands, pack_places, pack_dictionary, save_transfer, open_transfer, join_items, replace_items, import_items, leave_import,
    // Estatísticas. Ligar, ir à chave em Privacidade, o período à vista, e apagar o arquivo que não se entende, que ainda pergunta.
    // tell_prizes é a chave dos avisos de conquista, e see_notes vai à dos avisos de sucesso, em Aparência e sons.
    figures_on, tell_prizes, see_notes, see_keeping, period_today, period_week, period_total, ask_restart,
    // A tela de conquistas, e a volta dela.
    see_prizes, leave_prizes,
    // O teste de digitação: começar, desistir e voltar do resultado.
    start_typing, cancel_typing, leave_typing,
    // Os dois botões da pergunta aberta sobre a página.
    refuse, accept, count };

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
struct VoiceFacts {
    // commands.json não foi entendido.
    bool locked = false;
    bool on = false;
    std::vector<Phrases::Written> phrases = Phrases::standard().written();
    // A ação que ganha uma frase agora, na ordem de Say, e por que a última que a pessoa escreveu não serviu.
    int adding = -1;
    std::wstring refused{};
    bool operator==(const VoiceFacts&) const = default;
};
// Um programa ou site com ação escolhida.
struct PlaceFacts {
    std::wstring name{};
    bool site = false;
    Wish wish{};
    // Por que enviar não pode ser escolhido. Vazio se pode.
    std::wstring unsendable{};
    bool operator==(const PlaceFacts&) const = default;
};
struct PlacesFacts {
    // profiles.json não foi entendido.
    bool locked = false;
    std::vector<PlaceFacts> list{};
    bool operator==(const PlacesFacts&) const = default;
};
struct WordsFacts {
    // dictionary.json não foi entendido.
    bool locked = false;
    std::shared_ptr<const Words> list{};
    // Onde um termo pode valer, além de todos.
    std::vector<std::wstring> programs{};
    // As correções ensinam o dicionário.
    bool learning = false;
    int today = 0;
    bool operator==(const WordsFacts&) const = default;
};
struct HistoryFacts {
    bool on = false;
    int days = 30;
    // Do mais novo para o mais antigo. Nulo até o disco responder.
    std::shared_ptr<const History> list{};
    int today = 0;
    bool operator==(const HistoryFacts&) const = default;
};
struct FiguresFacts {
    bool on = false;
    // Nulo com a chave desligada, ou se statistics.json não se entende.
    std::shared_ptr<const Figures> numbers{};
    int today = 0;
    // Com a chave desligada: o disco já respondeu, há números guardados, e eles não se entendem.
    bool known = false, stored = false, shut = false;
    // O disco recusou a última gravação.
    bool unsaved = false;
    // Avisar conquistas.
    bool telling = true;
    bool operator==(const FiguresFacts&) const = default;
};
struct PrivacyFacts {
    // Na ordem de Keep. asking é a chave que acabou de ser desligada com algo guardado.
    std::array<bool, keep_count> on{}, asking{};
    std::array<Stock, keep_count> stock{};
    int days = 30, weeks = 0;
    // Quantos termos o dicionário tem.
    std::size_t terms = 0;
    std::map<Store, std::uint64_t> sizes{};
    // Os arquivos que a pessoa mandou apagar e estavam em uso.
    std::vector<std::wstring> busy{};
    // O texto não ficou no disco, ou os números das estatísticas.
    bool failed = false, unsaved = false;
    bool operator==(const PrivacyFacts&) const = default;
};
struct TransferFacts {
    // O que vai no arquivo, e o que não pode ir porque não foi entendido, na ordem de Cargo.
    std::array<bool, 4> chosen{true, true, true, true}, broken{};
    std::size_t terms = 0, places = 0;
    // Onde o arquivo ficou, ou por que não ficou.
    std::wstring saved{};
    bool unsaved = false;
    enum class Stage { start, refused, preview, done } stage = Stage::start;
    // O arquivo escolhido. Em refused e done, o título e o texto do aviso.
    std::wstring name{}, title{}, told{};
    bool replace = false;
    // O que acontece com cada item, na ordem de Cargo. empty diz que nada mudaria.
    std::array<std::wstring, 4> rows{};
    bool empty = false;
    bool operator==(const TransferFacts&) const = default;
};
struct PanelFacts {
    bool startup = false, suspended = false, preview = true, require_pause = false;
    Reviewing review = Reviewing::direct;
    // A estrela suspendeu o modo escolhido.
    bool resting = false;
    FolderFacts engine{}, reviewer{};
    // Por que o motor nunca vai funcionar neste computador.
    std::optional<Card> unfit{};
    // O revisor trabalha agora, ou a última revisão não coube na memória.
    bool reviewing = false, cramped = false;
    // A janela do editor pode abrir agora.
    bool visible = true;
    // settings.json não foi entendido, a última gravação falhou, ou há um ditado aberto.
    bool locked = false, failed = false, dictating = false;
    AudioFacts audio{};
    LookFacts look{};
    PowerFacts power{};
    VoiceFacts voice{};
    WordsFacts words{};
    PlacesFacts places{};
    HistoryFacts history{};
    FiguresFacts figures{};
    PrivacyFacts privacy{};
    TransferFacts transfer{};
    bool operator==(const PanelFacts&) const = default;
};

struct PanelButton {
    PanelAct act = PanelAct::none;
    std::wstring text{};
    // cross é o X de uma frase, e bare, o de uma linha. harsh apaga sem volta.
    enum class Look { normal, primary, link, key, live, cross, bare, harsh } look = Look::normal;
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
// Uma barra do desenho das estatísticas: o período, as palavras dele, e o que a distingue das outras enquanto a página muda.
struct PanelBar {
    std::wstring when{}, key{};
    std::uint64_t words = 0;
    bool operator==(const PanelBar&) const = default;
};
// Uma conquista: o desenho, o nome, o que ela é e quando veio, ou quanto falta.
struct PanelPrize {
    enum class State { later, next, got };
    Glyph glyph = Glyph::none;
    std::wstring title{}, detail{}, note{};
    State state = State::later;
    // Quanto do caminho, no próximo marco.
    unsigned percent = 0;
    bool operator==(const PanelPrize&) const = default;
};
struct PanelBlock {
    // row tem o controle à direita. column tem os botões embaixo. actions são só os botões.
    // example é a janela do ditado sobre um programa, e memory, as barras da memória.
    // phrases são as frases de uma ação, place é um destino, table são pares de frases, e empty, uma lista sem nada.
    enum class Kind { heading, paragraph, option, toggle, row, column, actions, banner, example, memory, phrases, place, table, empty,
        // O campo de busca, um dia e um ditado do histórico, e o que pode ficar no disco.
        search, day, entry, keep,
        // A busca do dicionário com a ordem e o botão de adicionar, um termo, e os campos do que está aberto.
        word_tools, word, word_edit,
        // Das estatísticas: o período, o número grande, o desenho, os números menores, uma tabela sem títulos e o próximo marco.
        period, big, chart, metrics, records,
        // Os anos do Total, o último marco com o próximo, o alto da tela de conquistas e as conquistas.
        years, marks, prizes_top, prizes,
        // Sem tempo poupado, e o teste de digitação: o tempo que falta, o texto para copiar e o campo.
        no_gain, clock, passage, copy } kind = Kind::paragraph;
    PanelAct act = PanelAct::none;
    std::wstring title{}, detail{};
    std::vector<PanelButton> buttons{};
    bool on = false;
    std::wstring tag{};
    // Parte de detail em destaque.
    Range strong{};
    // Aviso com ícone, em cor de atenção ou não, e o que nele aparece em destaque.
    std::wstring note{};
    Range marked{};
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
    // As frases de uma ação, e a razão de a nova não servir. note é o aviso de que não sobrou nenhuma.
    std::vector<std::wstring> phrases{};
    std::wstring refused{};
    PlaceFacts place{};
    // Por que o programa ou a volta de um termo não serviu. refused é da grafia dele, e note, da variante.
    std::wstring misplaced{}, contested{};
    // A primeira é o título das colunas. O que está entre ** aparece em negrito.
    std::vector<std::array<std::wstring, 2>> pairs{};
    // O mesmo com três colunas, a última à direita.
    std::vector<std::array<std::wstring, 3>> rows{};
    // Um ditado do histórico: qual é, a hora, e onde a busca achou o texto e o programa. sure mostra as duas respostas, no dia.
    Id entry = 0;
    int day = 0;
    std::wstring hour{};
    Range found{}, found_title{};
    bool sure = false;
    // Em janela estreita, o controle passa para baixo do texto.
    bool folding = false;
    // O nível do microfone entre o texto e os botões, e o aviso depois deles.
    bool level = false, after = false;
    // Os botões do aviso ficam embaixo do texto, e o bloco fica no meio, mais estreito.
    bool below = false, slim = false;
    // Quanto da largura é da primeira coluna de pairs, em por cento. Zero segue os textos.
    int share = 0;
    // O desenho: as barras, quantas caberiam nele, e o que está escrito embaixo de cada uma. Com spans, em que barra cada
    // marca começa, com um traço, mesmo sem nome.
    std::vector<PanelBar> bars{};
    int places = 0;
    std::vector<std::pair<int, std::wstring>> ticks{};
    bool spans = false;
    // Os anos que podem ser abertos sozinhos, com o aberto em day. Zero é todos.
    std::vector<int> years{};
    std::vector<PanelPrize> prizes{};
    // Quanto do minuto já passou, de 0 a 1. No texto para copiar, o que já saiu certo e o que não. found é a palavra de agora.
    float along = 0;
    std::vector<Range> faint{}, marred{};
    bool enabled = true;
    bool operator==(const PanelBlock&) const = default;
};
// O arquivo desta página não foi entendido, e ela fica bloqueada.
bool locked_page(PanelPage page, const PanelFacts& facts);
// O que a pessoa procura no histórico, e o que ela já mandou apagar uma vez.
struct PastView {
    std::wstring query{};
    std::size_t most = 100;
    std::optional<int> sure_day{};
};
// O que a pessoa procura no dicionário, o termo aberto e por que a última mudança dele não serviu.
struct WordsView {
    std::wstring query{};
    bool by_name = false;
    std::size_t most = 100;
    // Pela grafia certa. Com fresh, os campos são de um termo que ainda não existe.
    std::wstring open{};
    bool fresh = false;
    std::wstring misspelled{}, misheard{}, misplaced{}, contested{};
    // Os termos achados, em ordem, refeitos só quando algo muda.
    struct Found { std::shared_ptr<const Words> list; bool by_name = false; std::wstring query; std::vector<std::size_t> order; };
    mutable Found found{};
};
// O que Estatísticas mostra.
enum class Period { today, week, total };
struct FiguresView {
    Period period = Period::today;
    // Um ano sozinho, no Total. Zero é todos.
    int year = 0;
    // A tela de conquistas no lugar da página.
    bool prizes = false;
    // O teste de digitação. O que a pessoa digita não passa por aqui.
    Trial trial{};
};
// Sem maiúsculas e acentos, com o mesmo número de letras.
std::wstring fold_text(std::wstring_view text);
// O conteúdo de uma página. Não depende da janela.
std::vector<PanelBlock> compose_page(PanelPage page, const PanelFacts& facts, const PastView& view = {}, const WordsView& words = {}, const FiguresView& figures = {});
// A nota de uma conquista, com as palavras do ditado e as do dia.
Note prize_note(const Prize& prize, std::uint64_t words, std::uint64_t today);
// "6 KB", ou "1,2 MB".
std::wstring size_text(std::uint64_t bytes);
// Uma pergunta sobre a página, que espera a resposta.
struct PanelQuestion {
    std::wstring title{};
    // item é uma linha de lista.
    struct Line { std::wstring text{}; bool item = false; };
    std::vector<Line> lines{};
    std::wstring button{};
    PanelAct act = PanelAct::none;
};
// O que perguntar antes de apagar. act é um dos ask_.
PanelQuestion wipe_question(PanelAct act, const PrivacyFacts& facts);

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
        // O relógio do teste de digitação, em segundos. Nulo é o de verdade.
        double (*clock)() = nullptr;
        // O relógio das animações, também em segundos. Os testes param nele no meio do caminho.
        double (*time)() = nullptr;
    };
    // press é um botão que fica apertado, field, o campo de uma linha, e drawer, uma linha que abre embaixo dela.
    // bar é uma barra do desenho, que só mostra o número dela.
    enum class Kind { none, tabs, tab, heading, text, pages, choice, group, radio, toggle, button, progress, image, slider, press, field, drawer, bar };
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
        // Da pergunta aberta, que fica sobre tudo.
        bool above = false;
        // As variantes e o uso de um termo. Pausado, ele fica riscado.
        std::wstring more{}, side{};
        bool struck = false;
        // Onde fica a nota de uma barra.
        Box tip{};
    };
    // Cada texto desenhado: o espaço que pedia e o que recebeu.
    struct Said { std::wstring text; Box box; float width, height; bool wrapped, flow; };
    enum : int { nothing = 0, tabs = 170, title, pages, group, engine_progress, reviewer_progress, microphone, level_meter,
        theme_group, width_group, place_group, motion_group, opacity, idle, example, ram_bar, video_bar, phrase_field, search_field, term, question, word_spelling, word_heard, word_order, word_place, week_term, period_group, year_group, chart_group, next_mark, copy_field, tab0 = 220, choice0 = 300, text0 = 1000, slot0 = 100000 };
    static constexpr std::size_t longest_phrase = 40, longest_search = 100, longest_copy = 1000;
    static_assert(static_cast<int>(PanelAct::count) <= tabs);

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
    // Uma frase nova para a ação que está em voice.adding, como foi escrita, e uma frase que sai.
    std::function<void(const std::wstring&)> add_phrase, drop_phrase;
    // A ação de um destino. Vazia tira o destino da lista.
    std::function<void(const PlaceFacts&, std::optional<Wish>)> change_place;
    // Uma mudança no dicionário. word é o termo aberto. Vazio se foi feita, ou por que não foi.
    struct WordEdit { enum class What { add, spell, hear, unhear, place, pause, remove, clear } what; std::wstring word{}, text{}; };
    std::function<std::optional<std::wstring>(const WordEdit&)> change_word;
    // Um ditado do histórico, e todos os de um dia.
    enum class Past { copy, reopen, erase };
    std::function<void(const Entry&, Past)> past;
    std::function<void(int day)> drop_day;
    // Um teste de digitação acabou, com a velocidade em palavras por minuto. O que foi digitado já sumiu.
    std::function<void(std::uint64_t)> typed_speed;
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
    void saved(const std::wstring& text = L"Guardado", bool aloud = true);
    // Abre a pergunta. A resposta sim chega como o pedido dela.
    void confirm(const PanelQuestion& question);
    bool asking() const { return question_.has_value(); }
    void tell(const std::wstring& text);
    // Um aviso no pé da janela, por sete segundos, com Desfazer se undo disser o quê.
    void toast(const std::wstring& text, PanelAct undo = PanelAct::none);
    void untoast();
    // O aviso saiu sozinho, ou deu lugar a outro. Desfazer não vale mais.
    std::function<void()> lapsed;
    // O nível do teste, de 0 a 1. Só muda o desenho.
    void level(float value);
    // Um acontecimento desta janela que tem som.
    std::function<void(Cue)> chime;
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
    // O que está escrito no campo da página, com o cursor e a outra ponta da seleção.
    const std::wstring& typed() const { return typed_; }
    Range typing() const { return {(std::min)(caret_, anchor_), (std::max)(caret_, anchor_)}; }
    void type(const std::wstring& text);
    // No lugar de tudo o que estava escrito.
    void write(const std::wstring& text) { anchor_ = 0; caret_ = typed_.size(); type(text); }
    // O mesmo em um campo que pode não ser o que está em uso.
    void write(int id, const std::wstring& text) { use_field(id); write(text); }
    const std::wstring& written(int id) const;
    const Trial& trial() const { return shown_.trial; }
    void scroll(float y);
    bool celebrating() const { return now() - saved_ < 1.6; }
    bool moving() const { return moving_; }
    // Alguma peça ainda está a caminho.
    bool stirring(double time) const;
    // Onde um controle aparece agora, a caminho do lugar dele ou já parado.
    Box shown(int id) const { const auto* n = node(id); return n ? shown(*n) : Box{}; }
    // As barras do desenho como estão agora: o meio e a altura de cada uma, da esquerda para a direita.
    std::vector<std::pair<float, float>> drawn_bars() const;
    // Os nomes que andam com as barras enquanto o ano se abre ou se fecha.
    std::vector<std::wstring> moving_names() const;
    bool still(Image& image, std::vector<Said>* said = nullptr);
    int frames = 0, failures = 0;

private:
    friend class PanelRoot;
    friend class PanelElement;
    // Um desenho fixo da página, que não recebe clique.
    struct Mark {
        enum class What { text, glyph, rule, sheet, tag, cue, square, chip, cord, dot,
            // O fundo de uma conquista, cheio ou só o contorno, e o selo dela, com percent no anel do próximo marco.
            card, seal,
            // O fio do minuto, com along, e o texto para copiar.
            gauge, passage } what = What::text;
        Box box{};
        std::wstring text{};
        Type type{};
        COLORREF Palette::* color = &Palette::ink;
        Glyph glyph = Glyph::none;
        Range strong{};
        std::vector<Range> bold{};
        bool wrapped = false, inside = false, centered = false;
        Cue cue = Cue::ready;
        // O que a busca achou.
        Range found{};
        // Da pergunta aberta, que fica sobre tudo.
        bool above = false;
        PanelPrize::State state = PanelPrize::State::got;
        unsigned percent = 0;
        // Um texto que leva o mouse a este controle, como o ano embaixo do desenho.
        int link = nothing;
        float along = 0;
        std::vector<Range> faint{}, marred{};
    };
    static LRESULT CALLBACK route(HWND window, UINT message, WPARAM w, LPARAM l);
    LRESULT handle(UINT message, WPARAM w, LPARAM l);
    void recolor();
    // direct é o estado final na hora. flow leva cada peça de onde está até o lugar novo. entry é outra página.
    enum class Way { direct, flow, entry };
    void arrange(Way way = Way::flow);
    void lay(const PanelBlock& block, float left, float wide, float& y, float& pending, bool first, bool ruled);
    void lay_phrases(const PanelBlock& block, float left, float wide, float& y);
    void lay_place(const PanelBlock& block, float left, float wide, float& y);
    void lay_table(const PanelBlock& block, float left, float wide, float& y);
    void lay_rows(const PanelBlock& block, float left, float wide, float& y);
    void lay_word_tools(const PanelBlock& block, float left, float wide, float& y);
    void lay_word(const PanelBlock& block, float left, float wide, float& y);
    void lay_word_edit(const PanelBlock& block, float left, float wide, float& y);
    void lay_segments(const PanelBlock& block, float left, float top);
    float segment_width(const PanelSegment& segment) const { return kit_.width(segment.text, segment.on ? Type{Face::strong, 14} : Type{Face::text, 14}) + 28; }
    void lay_chart(const PanelBlock& block, float left, float wide, float& y);
    void lay_years(const PanelBlock& block, float left, float wide, float& y);
    void lay_seal(const PanelPrize& prize, PanelPrize::State state, float x, float y);
    void lay_marks(const PanelBlock& block, float left, float wide, float& y);
    void lay_prizes(const PanelBlock& block, float left, float wide, float& y);
    void paint_seal(Pen& pen, const Mark& mark, const Box& box);
    void show_prizes(bool shown);
    const wchar_t* heading_name() const;
    void lay_metrics(const PanelBlock& block, float left, float wide, float& y);
    void lay_records(const PanelBlock& block, float left, float wide, float& y);
    void lay_entry(const PanelBlock& block, float left, float wide, float& y);
    void lay_keep(const PanelBlock& block, float left, float wide, float& y);
    void lay_question();
    void lay_clock(const PanelBlock& block, float left, float wide, float& y);
    float lay_warning(const std::wstring& note, bool alarm, float left, float top, float wide, Range strong = {});
    // Largura e altura de um texto com trechos em negrito.
    std::pair<float, float> measure(const std::wstring& text, Type type, float wide, const std::vector<Range>& bold);
    // O texto que cabe, com reticências.
    std::wstring clip(const std::wstring& text, Type type, float wide) const;
    float lay_buttons(const std::vector<PanelButton>& buttons, float left, float top, float wide, bool inside);
    float lay_text(const std::wstring& text, Box box, Type type, COLORREF Palette::* color, Range strong = {}, bool inside = false);
    bool present();
    void paint(ID2D1DeviceContext* target);
    void paint_page(Pen& pen, bool inside);
    void paint_node(Pen& pen, const Node& node);
    void paint_select(Pen& pen, int id, const std::wstring& text);
    void paint_toast(Pen& pen);
    void paint_question(Pen& pen);
    void paint_mark(Pen& pen, const Mark& mark, const Box& box);
    void paint_level(Pen& pen, const Box& box);
    void paint_menu(Pen& pen);
    void paint_segment(Pen& pen, const Node& node);
    void paint_slider(Pen& pen, const Node& node);
    void paint_cue(Pen& pen, const Box& box, Cue cue);
    void paint_example(Pen& pen, const Box& box, const Look& look);
    void paint_memory(Pen& pen, const Box& box, const Burden::Part& part);
    void paint_cord(Pen& pen, const Box& box, float swing, double t, COLORREF color);
    void paint_field(Pen& pen, const Node& node);
    void paint_passage(Pen& pen, const Mark& mark, const Box& box);
    void paint_copy(Pen& pen, const Node& node);
    void paint_word(Pen& pen, const Node& node);
    void paint_bar(Pen& pen, const Node& node);
    void paint_tip(Pen& pen, const Node& node);
    // O mouse ou o teclado está nesta barra.
    bool lit(const Node& node) const { return over_ == node.id || (at_ == node.id && keyed_ && ours()); }
    enum Style : unsigned { plain = 0, right = 1, centered = 2, wrapped = 4, flowing = 8, struck = 16 };
    void write(Pen& pen, const std::wstring& text, const Box& box, Type type, COLORREF color, unsigned style = plain, float opacity = 1, Range strong = {}, const std::vector<Range>& bold = {});
    void ring(Pen& pen, const Box& box, float radius, float gap = 2);

    const Node* node(int id) const;
    std::wstring name(int id) const;
    std::vector<int> children(int parent) const;
    // As opções da lista aberta, ou de outra.
    struct Item { std::wstring text, value; bool on = false, enabled = true; };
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
    void turn_page() { paged_ = now(); entered_ = true; }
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
    bool locked() const { return locked_page(page(), facts_); }
    bool lists(int id) const { return id == pages || id == microphone || id == idle || id == term || id == week_term || id == word_order || id == word_place || (slot(id) && slot(id)->what == Slot::What::list); }
    // Controles que dependem do que está na lista. Cada um fica com o mesmo número enquanto a janela existe, para um
    // pedido atrasado não acertar o vizinho que ficou no lugar.
    struct Slot {
        enum class What { phrase, list, ctrl, alt, shift, remove, copy, reopen, erase, day, yes, no, term, variant, bar, year } what;
        std::wstring name;
        bool site = false;
        auto operator<=>(const Slot&) const = default;
    };
    int slot_id(const Slot& slot);
    const Slot* slot(int id) const { return id >= slot0 && id - slot0 < static_cast<int>(slots_.size()) ? &slots_[id - slot0] : nullptr; }
    // O destino desta linha, como está agora. Nulo se ele saiu da lista.
    const PlaceFacts* row(const Slot& slot) const;
    // O ditado deste controle. Nulo se ele saiu da lista.
    const Entry* found(const Slot& slot) const;
    // O histórico mudou de aparência sem os fatos mudarem.
    void sift(Way way = Way::flow);
    void answer(bool yes);
    // O campo em uso nesta página, e quanto cabe em um campo.
    int field() const { return page() == PanelPage::words ? field_ : page() == PanelPage::history ? search_field : page() == PanelPage::figures ? copy_field : phrase_field; }
    static std::size_t longest(int id) { return id == search_field ? longest_search : id == phrase_field ? longest_phrase : id == copy_field ? longest_copy : term_letters; }
    // O Dicionário tem três campos. O que está escrito nos outros dois espera em parked_.
    void use_field(int id);
    void fill_field(int id, const std::wstring& text);
    // Pede uma mudança. A página só se refaz depois da resposta, com o termo aberto no lugar certo.
    bool amend(WordEdit::What what, const std::wstring& text, std::wstring WordsView::* reason);
    void open_word(const std::wstring& spelling);
    void create_word();
    void respell_word();
    void hear_word();
    // Guarda a grafia que ficou escrita no campo, sem insistir em uma que já foi recusada.
    void leave_word();
    // A lista mudou. O termo aberto pode ter saído dela.
    void follow_word();
    bool act_word(int id);
    void empty_field();
    // O teste de digitação. O que foi digitado some da memória quando ele acaba, por qualquer motivo.
    void start_typing();
    void stop_typing(Trial::Stopped why);
    void end_typing();
    void leave_typing();
    void wipe_typing();
    // Refaz a página sem dizer ao leitor de tela que ela é outra.
    void redraw_typing();
    void tick_typing();
    void refuse_paste();
    std::uint64_t typing_now() const { return static_cast<std::uint64_t>((options_.clock ? options_.clock() : now()) * 1000); }
    bool edit_copy(WPARAM key, bool ctrl, bool shift);
    ComPtr<IDWriteTextLayout> copy_layout() const;
    // O cursor dentro do texto do campo, sem a rolagem dele, e a letra mais perto de um ponto.
    Box copy_caret() const;
    std::size_t copy_at(float x, float y) const;
    bool edit(WPARAM key, bool ctrl, bool alt, bool shift);
    void place_caret(std::size_t at, bool keep);
    std::size_t caret_at(float x) const;
    void blink();
    void moved(int id);
    void animate();
    double now() const;

    // ---------- movimento ----------
    // Quanto uma peça da página ainda está longe do lugar dela, e quanto dela já se vê.
    struct Move { Glide y{0}, seen{1}; };
    // O que saiu da página e ainda some. A posição é a da página, como nas outras peças.
    struct Ghost { std::wstring name; std::optional<Mark> mark; std::optional<Node> node; Glide seen{1}; bool chart = false; };
    // top é onde a peça estava na tela, e base, onde estaria parada.
    struct Piece { Ghost ghost; Move move; float top = 0, base = 0; bool leaving = false; };
    struct Snapshot { std::map<std::wstring, Piece> pieces; std::map<int, bool> on; };
    // As peças da página que são desenhadas, cada uma com um nome que não muda quando ela anda.
    template<class Each> void pieces(Each each) const;
    // A página como está desenhada agora, com o deslocamento da rolagem já descontado.
    Snapshot snapshot(double time) const;
    void flow(const Snapshot& was, double time);
    // O desenho de Estatísticas: de um ano para todos, e de um período para outro.
    struct Plot { bool there = false, weeks = false; Period period = Period::today; int year = 0; };
    struct Names { std::vector<std::pair<float, std::wstring>> words; std::vector<float> lines; Glide seen{0}; };
    struct Zoom {
        // Semanas a partir da primeira do Total, com as palavras de cada uma e as de cada grupo.
        // before é quantas semanas do primeiro ano vêm antes da primeira do Total.
        int group = 1, before = 0;
        std::vector<double> single, joined;
        Glide from, to, apart, most;
        std::vector<Names> names;
        bool resting(double time) const { return from.resting(time) && to.resting(time); }
    };
    struct View { float from, to, most; };
    // As palavras por semana desde a primeira do Total, e quantas semanas cada barra dele soma.
    std::pair<std::vector<double>, int> weeks() const;
    struct Drawn { float x, w, h, seen; };
    std::vector<Drawn> zoomed(float wide, double time) const;
    bool charted(std::size_t owner) const;
    bool zooms(std::size_t mark) const;
    float tall_of(const Node& n) const;
    // O anel do próximo marco enche uma vez, ao entrar na página.
    float filled() const;
    // A hora do desenho. Nas imagens, tudo já chegou.
    double moment() const { return whole_ ? 1e18 : now(); }
    View view_of(int year) const;
    Names names_of(const View& view) const;
    void zoom(const Plot& was, Names left, double time);
    void paint_zoom(Pen& pen, const Box& box, double time);
    Box shown(const Node& n) const;
    float drawn_offset() const { return offset_ + lag_.at(moment()); }
    // Rola até ali deslizando, quando a pessoa usa as teclas.
    void glide(float y);
    float warmth(int id) const;
    void warm(int id);
    // De 0 a 1, quanto de um controle já está ligado.
    float turned_on(const Node& n) const;
    // O que está por cima da página e some depois de fechado: o último desenho dele.
    struct Fading { ComPtr<ID2D1CommandList> image; Glide seen{0}; bool fading(double time) const { return image && !seen.resting(time); } };
    void overlay(Pen& pen, Fading& last, bool there, const std::function<void()>& paint);
    void vanish(Fading& last, double length);
    void tone(const Palette& palette, COLORREF edge, COLORREF side);
    struct Veil { ComPtr<ID2D1CommandList> image; float seen; };
    std::vector<Veil> veils(ID2D1DeviceContext* target);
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
    std::vector<Slot> slots_;
    std::map<Slot, int> numbers_;
    float width_ = 0, height_ = 0, offset_ = 0, length_ = 0, drift_ = 0;
    bool narrow_ = false;

    int page_ = 0, at_ = tabs;
    bool keyed_ = false;
    // Ver Histórico foi apertado, e a lista ainda não chegou do disco. Mexer em outra coisa desiste.
    bool leaving_ = false;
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
    // Quando as duas respostas do dia apareceram. Um clique duplo não responde.
    double sure_at_ = -1e9;
    Box toast_box_{};
    float level_ = 0, swing_ = 0;
    // A opacidade está sendo arrastada.
    bool sliding_ = false;
    std::optional<Cue> cue_;
    double cued_ = -1e9;
    PastView past_;
    WordsView words_;
    FiguresView shown_{};
    // A última barra com o foco, para a tecla Tab voltar a ela.
    int bar_ = nothing;
    int field_ = search_field;
    std::map<int, std::wstring> parked_;
    std::wstring tried_;
    bool amending_ = false;
    std::optional<PanelQuestion> question_;
    Box question_box_{};
    // De onde a pergunta saiu, para o foco voltar.
    int asked_from_ = nothing;
    double asked_ = -1e9;
    std::wstring praise_ = L"Guardado";
    // O campo da frase nova ou o da busca. dark_ é a metade do piscar em que o cursor some.
    std::wstring typed_;
    std::size_t caret_ = 0, anchor_ = 0;
    float shift_ = 0;
    // O campo do teste de digitação: quanto ele rolou, quando recusou um texto colado, e a última tecla.
    float climb_ = 0;
    double refused_ = -1e9, last_key_ = -1e9;
    bool warned_ = false;
    bool dragging_ = false, dark_ = false;
    // Onde estava na lista o que acabou de sair, para o foco ficar perto.
    int left_row_ = 0;
    int left_say_ = 0;
    // Trocando uma tecla: os modificadores já apertados, e a tecla que chegou.
    UINT mods_ = 0;
    WPARAM last_down_ = 0;
    // O botão da tecla que está sendo trocada, para o foco voltar a ele.
    int left_key_ = nothing;
    std::vector<Said>* said_ = nullptr;

    // De qual bloco é cada desenho e cada controle, e o nome de cada bloco.
    std::vector<std::size_t> mark_owner_, node_owner_;
    std::vector<std::wstring> owners_;
    std::vector<Move> mark_moves_, node_moves_;
    std::vector<Ghost> ghosts_;
    // A opção marcada de cada grupo, em posições do grupo, e a que estava antes.
    struct Slide { Glide x, y, w, h, ink{1}; int on = nothing, was = nothing; };
    std::map<int, Slide> slides_;
    std::map<int, Glide> tall_, warm_, turns_;
    Plot plot_;
    std::optional<Zoom> zoom_;
    Glide lag_{0}, toasting_{1};
    Phrase heading_;
    Fading last_menu_, last_toast_, last_question_;
    // entered_ é uma página nova ainda não arrumada. whole_ desenha tudo já no fim.
    bool entered_ = false, whole_ = false;
    Palette tone_from_{}, tone_to_{};
    COLORREF edge_from_ = 0, edge_to_ = 0, side_from_ = 0, side_to_ = 0;
    double toned_ = -1e9;
};
} // namespace enuncy
