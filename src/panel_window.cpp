#include "panel_window.hpp"
#include "scene.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cwctype>
#include <dwmapi.h>
#include <dwrite_1.h>
#include <format>
#include <map>
#include <numeric>
#include <set>
#include <shellscalingapi.h>
#include <sstream>
#include <uiautomation.h>
#include <utility>
#include <windowsx.h>

namespace enuncy {
namespace {
constexpr wchar_t window_class[] = L"Enuncy.Paineis";
constexpr UINT_PTR frame_timer = 0xF401, toast_timer = 0xF402, blink_timer = 0xF403, typing_timer = 0xF404;
constexpr UINT invoked = WM_APP + 2, slid = WM_APP + 3;
// Opções à vista de uma lista aberta.
constexpr int longest_list = 8;
constexpr float bar = 40, side = 236, body_top = 112, item = 36;
constexpr Type nav_type{Face::text, 15}, nav_strong{Face::strong, 15}, title_type{Face::strong, 24}, heading_type{Face::strong, 15, 22.5f}, label_type{Face::text, 15, 21},
    help_type{Face::text, 13, 18.85f}, body_type{Face::text, 14, 21}, control_type{Face::text, 14}, button_type{Face::strong, 14}, tag_type{Face::strong, 12},
    count_type{Face::text, 13}, small_type{Face::text, 11, 16.5f};
constexpr float slider_width = 220, output_width = 44, cue_width = 92;
constexpr int opacity_least = 50, opacity_most = 100;
// Largura da janela em cada opção, e quanto o exemplo mostra dela.
constexpr std::array<int, 3> widths{380, 660, 900};
// O texto do teste de digitação e o campo dele, com as margens do campo.
constexpr Type passage_type{Face::text, 18, 30.6f}, copy_type{Face::text, 18, 28.8f};
constexpr float copy_side = 14, copy_top = 10, copy_height = 106.4f;
// Quem ainda digita quando o teste acaba não aperta o botão do resultado sem querer.
constexpr double calm = .8;
constexpr Type past_type{Face::text, 15, 22.5f}, question_type{Face::strong, 19, 28.5f};
constexpr std::array<int, 6> idles{0, 60, 300, 900, 3600, -1};
// Cada grupo de páginas começa um pouco abaixo do anterior.
constexpr float tab_top(int index) { return bar + 8 + 38.f * index + (index > 4 ? 12.f : 0.f) + (index > 7 ? 12.f : 0.f) + (index > 9 ? 12.f : 0.f); }

double curve(double x) {
    // A mola do protótipo, cubic-bezier(.2, 1, .3, 1), por bisseção.
    if (x <= 0) return 0;
    if (x >= 1) return 1;
    const auto along = [](double t, double a, double b) { return 3 * (1 - t) * (1 - t) * t * a + 3 * (1 - t) * t * t * b + t * t * t; };
    double low = 0, high = 1;
    for (int i = 0; i < 24; ++i) {
        const double middle = (low + high) / 2;
        (along(middle, .2, .3) < x ? low : high) = middle;
    }
    return along(low, 1, 1);
}
COLORREF mixed(COLORREF from, COLORREF to, float part) {
    const auto mix = [part](int a, int b) { return static_cast<BYTE>(std::lround(a + (b - a) * std::clamp(part, 0.f, 1.f))); };
    return RGB(mix(GetRValue(from), GetRValue(to)), mix(GetGValue(from), GetGValue(to)), mix(GetBValue(from), GetBValue(to)));
}
Palette mixed(const Palette& from, const Palette& to, float part) {
    auto all = to;
    for (const auto one : {&Palette::back, &Palette::ink, &Palette::dim, &Palette::line, &Palette::button, &Palette::live, &Palette::blue, &Palette::attention, &Palette::selection, &Palette::selected,
             &Palette::voice, &Palette::inverse, &Palette::inverted, &Palette::solid, &Palette::recording, &Palette::alert}) all.*one = mixed(from.*one, to.*one, part);
    return all;
}
Box inset(const Box& b, float by) { return {b.x + by, b.y + by, b.w - 2 * by, b.h - 2 * by}; }
bool down(int key) { return GetKeyState(key) < 0; }
// O identificador de um microfone, que só tem letras e sinais simples.
std::string narrow_id(const std::wstring& id) {
    std::string plain;
    for (const auto c : id) plain += static_cast<char>(c);
    return plain;
}
void outline(Pen& pen, const Box& box, float radius, const D2D1_COLOR_F& color, float width = 1) {
    const auto r = inset(box, width / 2);
    pen.target()->DrawRoundedRectangle({r.rect(), radius, radius}, pen.brush(color).Get(), width);
}

using Block = PanelBlock;
using Button = PanelButton;
using Stand = FolderFacts::Stand;

Block heading(const wchar_t* text) { return {.kind = Block::Kind::heading, .title = text}; }
std::wstring idle_name(int seconds) {
    if (seconds < 0) return L"Nunca liberar";
    if (!seconds) return L"Liberar logo";
    // Um valor escrito à mão no arquivo aparece como está.
    const auto count = [](int n, const wchar_t* one, const wchar_t* many) { return std::to_wstring(n) + (n == 1 ? one : many); };
    return seconds % 3600 == 0 ? count(seconds / 3600, L" hora", L" horas") : seconds % 60 == 0 ? count(seconds / 60, L" minuto", L" minutos") : count(seconds, L" segundo", L" segundos");
}
// Em GB, com uma casa só quando ela diz algo.
std::wstring gigabytes(Id mib) {
    const auto tenths = (mib * 10 + 512) / 1024;
    return std::to_wstring(tenths / 10) + (tenths % 10 ? L"," + std::to_wstring(tenths % 10) : L"");
}
std::wstring whole_gigabytes(Id mib) { return std::to_wstring((mib + 512) / 1024); }
Block paragraph(const wchar_t* text) { return {.kind = Block::Kind::paragraph, .detail = text}; }
Block toggle(PanelAct act, const wchar_t* title, const std::wstring& detail, bool on) { return {.kind = Block::Kind::toggle, .act = act, .title = title, .detail = detail, .on = on}; }

struct FolderActs { PanelAct stop, check, choose; };
constexpr FolderActs engine_acts{PanelAct::engine_stop, PanelAct::engine_check, PanelAct::engine_choose};
constexpr FolderActs reviewer_acts{PanelAct::reviewer_stop, PanelAct::reviewer_check, PanelAct::reviewer_choose};

// O estado de uma pasta, com a consequência dela no fim da frase.
void explain(Block& block, const FolderFacts& folder, const FolderActs& acts, const wchar_t* waiting, const wchar_t* without, const wchar_t* fine) {
    const auto offer = [&](const wchar_t* check, const wchar_t* choose, bool first = false) {
        if (check) block.buttons.push_back({acts.check, check, first ? Button::Look::primary : Button::Look::normal});
        block.buttons.push_back({acts.choose, choose});
    };
    block.alarm = true;
    switch (folder.stand) {
    case Stand::none: break;
    case Stand::foreign:
        block.note = std::wstring(L"Use uma pasta deste computador, com o caminho completo. ") + without;
        offer(nullptr, L"Escolher outra");
        break;
    case Stand::waiting: case Stand::checking:
        block.alarm = false;
        block.percent = folder.percent;
        block.detail = L"Conferindo os arquivos, " + std::to_wstring(folder.percent) + L"%. " + waiting;
        block.buttons.push_back({acts.stop, L"Cancelar"});
        break;
    case Stand::ready:
        block.alarm = false;
        block.note = (folder.when.empty() ? std::wstring(L"Conferida antes. ") : L"Conferida " + folder.when + L". ") + fine;
        offer(L"Conferir de novo", L"Trocar pasta");
        break;
    case Stand::absent:
        block.note = std::wstring(L"Pasta não encontrada. O disco pode estar desconectado. ") + without;
        offer(L"Procurar de novo", L"Escolher outra");
        break;
    case Stand::lacking:
        block.note = std::wstring(L"Falta um arquivo nesta pasta, ou ele tem outro tamanho. ") + without;
        offer(L"Conferir de novo", L"Escolher outra");
        break;
    case Stand::other:
        block.note = std::wstring(L"Um arquivo desta pasta não é o esperado. ") + without;
        offer(L"Conferir de novo", L"Escolher outra");
        break;
    case Stand::changed:
        block.note = std::wstring(L"Um arquivo mudou desde a última conferência. ") + waiting;
        offer(L"Conferir agora", L"Trocar pasta", true);
        break;
    case Stand::stopped:
        block.note = std::wstring(L"A conferência parou no meio. ") + waiting;
        offer(L"Conferir agora", L"Trocar pasta", true);
        break;
    case Stand::given:
        block.alarm = false;
        block.note = L"Pedida ao abrir o programa. Vale só nesta execução.";
        break;
    }
}

void general(std::vector<Block>& page, const PanelFacts& facts) {
    if (facts.unfit) {
        page.push_back(heading(facts.unfit->title.c_str()));
        Block block{.kind = Block::Kind::column, .title = L"Este computador não serve para ditar"};
        block.note = facts.unfit->body + L" O microfone não abre.";
        block.alarm = true;
        page.push_back(std::move(block));
    }
    // Sem o computador certo, não adianta pedir a pasta.
    if (facts.engine.stand == Stand::none && !facts.unfit) {
        page.push_back(heading(L"Falta o motor de fala"));
        page.push_back(paragraph(L"O Enuncy não baixa nada. Mostre a pasta onde o motor e o modelo Turbo já estão. Os arquivos são conferidos antes do primeiro uso, e o microfone só abre depois."));
        page.push_back({.kind = Block::Kind::column, .buttons = {{PanelAct::engine_choose, L"Escolher a pasta", Button::Look::primary, Glyph::folder}}, .bare = true});
    } else if (facts.engine.stand != Stand::none) {
        page.push_back(heading(L"Motor de fala"));
        Block block{.kind = Block::Kind::column, .title = facts.engine.path};
        const bool running = facts.engine.stand == Stand::waiting || facts.engine.stand == Stand::checking;
        explain(block, facts.engine, engine_acts, running ? L"O microfone abre depois disso." : L"O microfone não abre até a pasta ser conferida.",
            L"O microfone não abre sem ela.", L"Os arquivos são os esperados.");
        page.push_back(std::move(block));
    }
    page.push_back(heading(L"No dia a dia"));
    page.push_back(toggle(PanelAct::startup, L"Iniciar com o Windows", L"Abre só o ícone na bandeja. O microfone continua fechado.", facts.startup));
    page.push_back(toggle(PanelAct::suspend, L"Suspender atalhos", L"Mouse e teclado voltam a funcionar como se o Enuncy não estivesse aberto.", facts.suspended));
}

void review(std::vector<Block>& page, const PanelFacts& facts) {
    page.push_back(heading(L"Revisão do texto"));
    page.push_back(paragraph(L"Vale para a próxima fala. O texto direto sempre aparece primeiro, e toda mudança pode ser restaurada."));
    const auto option = [&](PanelAct act, Reviewing mode, const wchar_t* detail, const wchar_t* tag = L"") {
        page.push_back({.kind = Block::Kind::option, .act = act, .title = mode_name(mode), .detail = detail, .on = facts.review == mode, .tag = tag});
    };
    option(PanelAct::direct, Reviewing::direct, L"O texto fica como o motor de fala devolveu.");
    option(PanelAct::rules, Reviewing::rules, L"Três ajustes pequenos, feitos sem modelo: troca de dia, “houveram” e espaço antes da vírgula.");
    option(PanelAct::model, Reviewing::model, L"O Qwen3-4B também sugere concordância, vírgulas, repetições e correções faladas. Pode errar. Confira os destaques.", L"Experimental");
    if (facts.review == Reviewing::model) {
        Block block{.kind = Block::Kind::column, .title = L"Pasta do revisor"};
        if (facts.reviewer.stand == Stand::none) {
            block.note = L"Nenhuma pasta escolhida. Até lá, valem as regras locais.";
            block.alarm = true;
            block.buttons.push_back({PanelAct::reviewer_choose, L"Escolher a pasta", Button::Look::primary, Glyph::folder});
        } else {
            explain(block, facts.reviewer, reviewer_acts, L"Até lá, valem as regras locais.", L"Sem ela, valem as regras locais.", L"Carrega quando houver o que revisar.");
            block.detail = facts.reviewer.path + (block.detail.empty() ? L"" : L"\n" + block.detail);
            const bool useful = facts.reviewer.stand == Stand::ready || facts.reviewer.stand == Stand::given;
            if (useful && facts.reviewing) block.note = L"Em uso. Revisando a última fala.";
            else if (useful && facts.cramped) {
                block.note = L"Sem memória livre na placa agora. O texto direto continua, e o revisor tenta de novo na próxima fala. Ele precisa de perto de 4,2 GB livres.";
                block.alarm = true;
            }
        }
        page.push_back(std::move(block));
    }
    page.push_back({.kind = Block::Kind::row, .title = facts.review == Reviewing::direct ? L"Na terça, não, na quinta. Houveram problemas com o vidro." : L"Na quinta. Houve problemas com o vidro.",
        .detail = L"Exemplo. Você fala: “na terça, não, na quinta, houveram problemas com o vidro”.", .swapped = true});
    Block star{.kind = Block::Kind::row, .title = L"A estrela da janela"};
    if (facts.review == Reviewing::direct) star.detail = L"Em Direto, ela fica riscada. Um clique avisa e traz até aqui.";
    else {
        const std::wstring name = mode_name(facts.review), before = facts.resting ? L"Suspendeu " : L"Suspende e religa ";
        star.detail = before + name + (facts.resting ? L". Vale o texto direto até você religar." : L", sem abrir os painéis.");
        star.strong = {before.size(), before.size() + name.size()};
    }
    star.buttons.push_back(facts.resting && facts.review != Reviewing::direct ? Button{PanelAct::resume_review, L"Religar", Button::Look::link} :
        Button{PanelAct::see_star, L"Ver na janela", Button::Look::link, Glyph::none, facts.visible});
    page.push_back(std::move(star));
    page.push_back(heading(L"Enquanto você fala"));
    page.push_back(toggle(PanelAct::preview, L"Mostrar prévia", L"O texto provisório aparece durante a gravação.", facts.preview));
    page.push_back(toggle(PanelAct::require_pause, L"Exigir pausa para confirmar", show_chord(facts.audio.keys[2]) + L" só confirma com o ditado pausado.", facts.require_pause));
    page.push_back(heading(L"Modelo em uso"));
    page.push_back({.kind = Block::Kind::row, .title = L"Whisper Large V3 Turbo", .detail = L"Português, na placa de vídeo. É a única combinação aprovada até agora."});
}

std::wstring usual_name(const AudioFacts& facts) {
    return !facts.known ? L"Padrão do Windows" : L"Padrão do Windows (" + (facts.microphones.usual.empty() ? L"nenhum microfone" : facts.microphones.usual) + L")";
}
std::wstring lost_name(const AudioFacts& facts) { return (facts.microphones.chosen.empty() ? L"Microfone escolhido" : facts.microphones.chosen) + L" (desconectado)"; }
std::wstring chosen_name(const AudioFacts& facts) {
    if (facts.chosen.empty()) return usual_name(facts);
    const auto at = std::ranges::find(facts.microphones.list, facts.chosen, &InputDevice::id);
    return at != facts.microphones.list.end() ? at->name : facts.known ? lost_name(facts) : L"Microfone escolhido";
}
const wchar_t* explain(CaptureError error) {
    switch (error) {
    case CaptureError::none: return L"";
    case CaptureError::denied: return L"O Windows não deixou abrir o microfone. Libere em Configurações, Privacidade e segurança.";
    case CaptureError::missing: return L"Nenhum microfone encontrado. Conecte um e tente de novo.";
    case CaptureError::unsupported: return L"O Enuncy não entende o formato deste microfone. Escolha outro.";
    case CaptureError::lost: return L"O microfone foi desconectado no meio do teste.";
    default: return L"O microfone não abriu. Tente de novo.";
    }
}

void audio(std::vector<Block>& page, const PanelFacts& all) {
    const auto& facts = all.audio;
    const bool missing = facts.missing();
    page.push_back(heading(L"Microfone"));
    Block device{.kind = Block::Kind::row, .title = L"Aparelho", .detail = L"Escolher não abre o microfone.", .select = chosen_name(facts), .list = PanelWindow::microphone, .folding = true};
    if (missing) {
        device.note = L"O aparelho escolhido sumiu. O Enuncy não troca sozinho, e o microfone não abre.";
        device.alarm = true;
    }
    page.push_back(std::move(device));
    if (missing) page.push_back({.kind = Block::Kind::column, .buttons = {{PanelAct::usual, L"Usar o padrão do Windows", Button::Look::primary}}, .bare = true});
    Block test{.kind = Block::Kind::column, .title = L"Testar o nível", .detail = L"Abre o microfone por até 10 segundos, só para ver o nível. Nada é guardado.", .after = true};
    if (facts.testing) {
        test.title = L"Microfone aberto";
        test.detail = L"Fale normalmente. Fecha sozinho em " + std::to_wstring(facts.left) + L" s.";
        test.level = true;
        test.buttons.push_back({PanelAct::test_stop, L"Parar o teste", Button::Look::primary, Glyph::pause});
    } else {
        test.buttons.push_back({PanelAct::test, L"Testar", Button::Look::normal, Glyph::mic, !missing && !all.dictating});
        test.alarm = true;
        test.note = all.dictating ? L"Há um ditado em curso, que já usa o microfone." : explain(facts.trouble);
    }
    page.push_back(std::move(test));
    page.push_back(heading(L"Teclas"));
    page.push_back(paragraph(L"Clique em uma tecla para trocar. Valem os botões laterais do mouse, F1 a F24, e letra ou número com dois modificadores."));
    constexpr const wchar_t* details[]{L"Fora de um ditado, só esta tecla é tratada.", L"Durante um ditado.", L"Insere, copia ou envia, conforme o destino.", L"O último ditado ainda pode ser reaberto."};
    for (int i = 0; i < 4; ++i) {
        const auto act = static_cast<PanelAct>(static_cast<int>(PanelAct::key_start) + i);
        const auto shown = show_chord(facts.keys[i]);
        const std::wstring title = key_titles[i];
        Block row{.kind = Block::Kind::row, .title = title, .detail = details[i], .alarm = true, .folding = true};
        if (facts.capturing == i) {
            row.buttons.push_back({act, L"Aperte a nova tecla", Button::Look::live, Glyph::none, true, title + L": aperte a nova tecla"});
            row.buttons.push_back({PanelAct::give_up, L"Desistir", Button::Look::link});
            row.note = facts.refused;
        } else {
            row.buttons.push_back({act, shown, Button::Look::key, Glyph::none, true, title + L": " + shown});
            if (facts.clash == i) row.note = L"Outro programa já usa " + shown + L". Os atalhos estão desligados até você trocar esta tecla.";
        }
        page.push_back(std::move(row));
    }
    page.push_back(heading(L"Como iniciar"));
    const auto first = read_chord(facts.keys[0]);
    const bool mouse = first && first->mouse();
    const auto option = [&](PanelAct act, Starting starting, const wchar_t* title, const wchar_t* detail, bool enabled = true) {
        page.push_back({.kind = Block::Kind::option, .act = act, .title = title, .detail = detail, .on = facts.starting == starting, .enabled = enabled});
    };
    option(PanelAct::tap, Starting::tap, L"Um toque", L"Um toque começa. Outro toque pausa, com a tecla de pausar.");
    option(PanelAct::hold, Starting::hold, L"Segurar para falar", L"Grava enquanto a tecla estiver presa. Um toque de menos de 0,3 s não grava nada.");
    option(PanelAct::twice, Starting::twice, L"Toque duplo", mouse ? L"Só com tecla do teclado. No botão do mouse, o primeiro toque já faria o navegador voltar de página." :
        L"Dois toques rápidos começam. Um toque sozinho não faz nada.", !mouse);
    page.push_back({.kind = Block::Kind::column, .buttons = {{PanelAct::default_keys, L"Restaurar teclas padrão"}}, .bare = true});
}

void looks(std::vector<Block>& page, const PanelFacts& all) {
    const auto& look = all.look.look;
    page.push_back({.kind = Block::Kind::example, .look = look});
    const auto choice = [&](const wchar_t* title, const wchar_t* detail, int group, std::vector<PanelSegment> segments) {
        page.push_back({.kind = Block::Kind::row, .title = title, .detail = detail, .segments = std::move(segments), .group = group, .folding = true});
    };
    page.push_back(heading(L"Janela do ditado"));
    page.push_back(paragraph(L"Ao começar a ditar"));
    page.push_back({.kind = Block::Kind::option, .act = PanelAct::small_first, .title = L"Pequena, e abre ao pausar", .detail = L"Quem insere direto só vê a pequena. O tamanho de antes não importa.", .on = !look.as_left});
    page.push_back({.kind = Block::Kind::option, .act = PanelAct::as_left, .title = L"Do jeito que ficou", .detail = L"Abre no último tamanho, e pausar não muda nada.", .on = look.as_left});
    choice(L"Tema", L"", PanelWindow::theme_group, {{PanelAct::theme_system, L"Do Windows", look.theme == Theme::system}, {PanelAct::theme_light, L"Claro", look.theme == Theme::light},
        {PanelAct::theme_dark, L"Escuro", look.theme == Theme::dark}});
    page.push_back({.kind = Block::Kind::row, .title = L"Opacidade", .detail = L"De 50% a 100%. O alto contraste do Windows vence esta escolha.", .percentage = look.opacity, .folding = true});
    choice(L"Largura da janela", L"Arrastar a borda da janela também muda, e fica guardado.", PanelWindow::width_group, {{PanelAct::narrow_width, L"Estreita", look.width == widths[0]},
        {PanelAct::usual_width, L"Padrão", look.width == widths[1]}, {PanelAct::wide_width, L"Larga", look.width == widths[2]}});
    choice(L"Posição ao abrir", look.placing == Placing::fixed ? L"Sempre no lugar onde você deixou a janela." : look.placing == Placing::field ?
        L"Ao lado do campo de texto, sem cobri-lo. Se ele não for encontrado, usa a posição fixa." : L"Ao lado do ponteiro do mouse, sem cobrir o campo de texto quando houver espaço.", PanelWindow::place_group,
        {{PanelAct::place_fixed, L"Fixa", look.placing == Placing::fixed}, {PanelAct::place_field, L"Perto do campo", look.placing == Placing::field}, {PanelAct::place_pointer, L"Perto do mouse", look.placing == Placing::pointer}});
    choice(L"Animações", L"Desligadas no Windows, continuam desligadas aqui.", PanelWindow::motion_group, {{PanelAct::follow_motion, L"Seguir o Windows", !look.still}, {PanelAct::no_motion, L"Desligadas", look.still}});
    page.push_back(toggle(PanelAct::notes, L"Avisos de sucesso", L"Inserido, copiado, palavra aprendida e conquista. Sem eles, desfazer fica no menu da bandeja. Avisos de problema aparecem sempre.", look.notes));
    page.push_back(heading(L"Sons"));
    page.push_back(paragraph(L"Curtos e baixos, no volume do Windows. Com o microfone aberto, só tocam o Pode falar e o Falta 1 minuto."));
    page.push_back(toggle(PanelAct::sounds, L"Tocar sons", L"A chave geral. Embaixo, escolha quais grupos tocam.", look.sounds));
    struct Example { const wchar_t* text; const wchar_t* name; };
    // Na ordem de Cue.
    static constexpr Example examples[]{{L"Pode falar", L"Ouvir Pode falar"}, {L"Pausar", L"Ouvir Pausar"}, {L"Revisão terminada", L"Ouvir Revisão terminada"}, {L"Texto entregue", L"Ouvir Texto entregue"}, {L"Desfazer", L"Ouvir Desfazer"},
        {L"Abrir", L"Ouvir Abrir a janela"}, {L"Fechar", L"Ouvir Fechar a janela"}, {L"Modo pequeno", L"Ouvir Modo pequeno"}, {L"Modo grande", L"Ouvir Modo grande"}, {L"Precisa de atenção", L"Ouvir Precisa de atenção"},
        {L"Abrir", L"Ouvir Abrir os painéis"}, {L"Fechar", L"Ouvir Fechar os painéis"}, {L"Ligar uma chave", L"Ouvir Ligar uma chave"}, {L"Desligar uma chave", L"Ouvir Desligar uma chave"}, {L"Palavra aprendida", L"Ouvir Palavra aprendida"}, {L"Conquista", L"Ouvir Conquista"},
        {L"Falta 1 minuto", L"Ouvir Falta 1 minuto para o limite"}, {L"Apagar", L"Ouvir Apagar um item"}, {L"Desfazer", L"Ouvir Desfazer nos painéis"}, {L"Não é possível", L"Ouvir Ação que não é possível"},
        {L"Fim do teste", L"Ouvir O teste de digitação terminou"}, {L"Algo demorado terminou", L"Ouvir Algo demorado terminou"}};
    static_assert(std::size(examples) == cue_count);
    constexpr const wchar_t* names[]{L"Ditado", L"Janela", L"Avisos", L"Painéis"};
    constexpr const wchar_t* details[]{L"Com caixa de som, o Pode falar pode entrar na gravação. Prefira fone.", L"Abrir, fechar e mudar o tamanho da janela do ditado.", L"Algo não saiu como pedido, uma palavra foi aprendida ou você alcançou uma conquista. Com caixa de som, o Falta 1 minuto pode entrar na gravação.", L"Esta janela e as chaves dela."};
    for (int i = 0; i < cue_groups; ++i) {
        Block block{.kind = Block::Kind::row, .act = static_cast<PanelAct>(static_cast<int>(PanelAct::sound_dictation) + i), .title = names[i], .detail = details[i], .on = look.groups[i], .folding = true, .enabled = look.sounds};
        for (int k = 0; k < cue_count; ++k) if (group_of(static_cast<Cue>(k)) == static_cast<CueGroup>(i)) {
            if (!block.cue) block.cue = static_cast<Cue>(k);
            block.buttons.push_back({static_cast<PanelAct>(static_cast<int>(PanelAct::hear) + k), examples[k].text, Button::Look::normal, Glyph::play, !all.look.listening, examples[k].name});
        }
        page.push_back(std::move(block));
    }
}

void power(std::vector<Block>& page, const PanelFacts& all) {
    const auto& facts = all.power;
    page.push_back(heading(L"Perfil"));
    const auto option = [&](PanelAct act, Power power, const wchar_t* title, const wchar_t* detail) {
        page.push_back({.kind = Block::Kind::option, .act = act, .title = title, .detail = detail, .on = facts.power == power});
    };
    option(PanelAct::power_economy, Power::economy, L"Econômico", L"Carrega só quando você fala e libera logo depois. Sem prévia.");
    option(PanelAct::power_balanced, Power::balanced, L"Equilibrado", L"Carrega na primeira fala e libera após 5 minutos parado. É o padrão.");
    option(PanelAct::power_custom, Power::custom, L"Personalizado", L"Como você ajustar abaixo.");
    page.push_back(heading(L"O que o perfil define"));
    auto rule = paragraph(L"Mudar um destes itens passa o perfil para Personalizado.");
    rule.strong = {rule.detail.size() - 14, rule.detail.size() - 1};
    page.push_back(std::move(rule));
    page.push_back(toggle(PanelAct::preload, L"Carregar ao abrir", L"O modelo já fica na memória, sem esperar a primeira fala.", facts.preload));
    page.push_back({.kind = Block::Kind::row, .title = L"Liberar após ficar parado", .detail = L"Nunca interrompe um ditado.", .select = idle_name(facts.idle_seconds), .list = PanelWindow::idle});
    page.push_back(toggle(PanelAct::preview, L"Mostrar prévia", L"A mesma chave de Transcrição e revisão.", all.preview));
    page.push_back(toggle(PanelAct::keep_reviewer, L"Manter o revisor carregado", L"Só se couber junto com o motor de fala.", facts.keep_reviewer));
    page.push_back(heading(L"Memória agora"));
    if (facts.memory.ram || facts.memory.vram) page.push_back({.kind = Block::Kind::memory, .memory = facts.memory});
    page.push_back(paragraph(L"O Enuncy só carrega um modelo se ainda sobrarem 2 GB de RAM e 1 GB de vídeo."));
    page.push_back({.kind = Block::Kind::actions, .buttons = {facts.loaded ? Button{PanelAct::release, L"Liberar agora"} :
        Button{PanelAct::load, L"Carregar modelos", Button::Look::normal, Glyph::none, facts.loadable}}});
}

void voice(std::vector<Block>& page, const PanelFacts& all) {
    const auto& facts = all.voice;
    auto key = toggle(PanelAct::voice, L"Comandos de voz", L"A mesma chave do botão com ondas, no topo da janela.", facts.on);
    key.tag = L"Experimental";
    key.bare = true;
    page.push_back(std::move(key));
    page.push_back(paragraph(L"Faça uma pausa antes e depois do comando. Ele nunca confirma, insere ou envia. Maiúsculas e acentos não fazem diferença."));
    page.push_back(heading(L"Frases"));
    // Na ordem de Say.
    constexpr const wchar_t* details[]{L"Uma quebra de linha", L"Duas quebras de linha", L"Aspas encostadas na próxima palavra", L"Aspas encostadas na palavra anterior", L"Uma linha que começa com hífen",
        L"Sai a frase antes do cursor. Só sozinho na fala", L"Volta o último passo. Só sozinho na fala", L"A próxima fala substitui o texto. Só sozinho na fala"};
    static_assert(std::size(details) == say_count);
    for (int i = 0; i < say_count; ++i) {
        const auto say = static_cast<Say>(i);
        Block block{.kind = Block::Kind::phrases, .act = static_cast<PanelAct>(static_cast<int>(PanelAct::add_phrase) + i), .title = say_name(say), .detail = details[i], .on = facts.adding == i};
        // Com o arquivo bloqueado, a página mostra as do programa.
        const auto usual = Phrases::standard();
        for (const auto& one : facts.locked ? usual.written() : facts.phrases) if (one.say == say) block.phrases.push_back(one.text);
        if (block.on) block.refused = facts.refused;
        if (block.phrases.empty()) block.note = L"Sem frase. Este comando não age.";
        page.push_back(std::move(block));
    }
    page.push_back({.kind = Block::Kind::column, .buttons = {{PanelAct::default_phrases, L"Restaurar frases padrão"}}, .bare = true});
    page.push_back(heading(L"Para escrever a frase em vez de executar"));
    auto how = paragraph(L"Diga literalmente logo antes.");
    how.strong = {5, 17};
    page.push_back(std::move(how));
    page.push_back({.kind = Block::Kind::table, .pairs = {{L"Você fala", L"Fica escrito"}, {L"O nome do capítulo é literalmente nova linha.", L"O nome do capítulo é nova linha."},
        {L"Foi literalmente um desastre.", L"Foi literalmente um desastre."}}});
}

void places(std::vector<Block>& page, const PanelFacts& all) {
    auto what = paragraph(L"O que o botão de confirmar faz em cada lugar. Quem não está na lista usa Inserir.");
    what.strong = {what.detail.size() - 8, what.detail.size() - 1};
    page.push_back(std::move(what));
    if (all.places.locked || all.places.list.empty()) {
        Block none{.kind = Block::Kind::empty, .title = L"Tudo usa Inserir", .detail = L"Para mudar um programa ou site, clique em Destino na janela do ditado. A escolha aparece aqui."};
        none.strong = {42, 49};
        page.push_back(std::move(none));
        return;
    }
    for (const auto& one : all.places.list) {
        const std::wstring kind = one.site ? L"Site" : L"Programa";
        page.push_back({.kind = Block::Kind::place, .title = one.name, .detail = one.wish.act == Act::send ? kind + L". Insere, confere e aperta " + key_name(one.wish.key) : kind,
            .note = one.unsendable.empty() ? L"" : one.unsendable + L". O envio fica desligado", .place = one});
    }
    page.push_back(paragraph(L"Escolher o envio aqui não pula nenhuma conferência. A ação ainda aparece no botão antes de você confirmar."));
}

// ---------- o que fica no disco ----------

std::wstring thousands(std::size_t n) {
    auto text = std::to_wstring(n);
    for (auto at = static_cast<int>(text.size()) - 3; at > 0; at -= 3) text.insert(at, L".");
    return text;
}
std::wstring many(std::size_t n, const wchar_t* one, const wchar_t* more) { return thousands(n) + (n == 1 ? one : more); }
std::wstring size_name(std::uint64_t bytes) {
    const auto kib = std::max<std::uint64_t>(1, (bytes + 512) / 1024);
    if (kib < 1000) return std::to_wstring(kib) + L" KB";
    const auto tenths = (bytes * 10 + (1u << 19)) >> 20;
    return thousands(tenths / 10) + (tenths % 10 ? L"," + std::to_wstring(tenths % 10) : L"") + L" MB";
}
std::wstring month_day(const Date& date) {
    constexpr const wchar_t* months[]{L"janeiro", L"fevereiro", L"março", L"abril", L"maio", L"junho", L"julho", L"agosto", L"setembro", L"outubro", L"novembro", L"dezembro"};
    return std::to_wstring(date.day) + L" de " + months[date.month - 1];
}
std::wstring day_name(int day, int today) {
    constexpr const wchar_t* week[]{L"Domingo", L"Segunda-feira", L"Terça-feira", L"Quarta-feira", L"Quinta-feira", L"Sexta-feira", L"Sábado"};
    const auto date = date_of(day);
    return (day == today ? L"Hoje" : day == today - 1 ? L"Ontem" : week[date.weekday]) + (L", " + month_day(date)) + (date.year == date_of(today).year ? L"" : L" de " + std::to_wstring(date.year));
}
std::wstring clock_name(int minute) {
    const auto two = [](int n) { return (n < 10 ? L"0" : L"") + std::to_wstring(n); };
    return two(minute / 60) + L":" + two(minute % 60);
}
std::wstring term_name(int days) { return days ? std::to_wstring(days) + L" dias" : L"Até eu apagar"; }
std::wstring week_term_name(int days) { return days ? L"12 meses" : L"Até eu apagar"; }
std::wstring items_name(Keep kind, std::size_t n) {
    // Pode haver só a contagem, sem nenhum termo ainda.
    if (kind == Keep::learning) return n ? many(n, L" termo aprendido", L" termos aprendidos") : L"Só a contagem das correções";
    if (kind == Keep::statistics) return many(n, L" palavra somada", L" palavras somadas");
    return kind == Keep::drafts ? many(n, L" rascunho", L" rascunhos") : many(n, L" ditado", L" ditados");
}
std::wstring amount(Keep kind, const Stock& stock) {
    // Um arquivo que não se entende é explicado embaixo.
    if (kind == Keep::statistics && stock.shut) return size_name(stock.bytes);
    return (stock.items || !stock.shut ? items_name(kind, stock.items) : many(stock.shut, L" arquivo que não abre", L" arquivos que não abrem")) + L", " + size_name(stock.bytes);
}
std::wstring closed_note(std::size_t n) {
    return n == 1 ? L"1 arquivo não abre nesta conta do Windows. Ele continua na pasta, sem mudança." : thousands(n) + L" arquivos não abrem nesta conta do Windows. Eles continuam na pasta, sem mudança.";
}
// O que estava em uso, como a pessoa o conhece.
std::wstring busy_name(const std::wstring& name) {
    const auto id = recognize(name);
    if (id == Store::drafts) return L"os rascunhos guardados";
    if (id == Store::recovery) return L"o ditado de recuperação";
    if (id == Store::lessons) return L"a contagem das correções";
    if (id == Store::statistics) return L"os números das estatísticas";
    int year = 0, month = 0, day = 0;
    if (id != Store::history || swscanf_s(name.c_str() + name.find(L'\\') + 1, L"%d-%d-%d", &year, &month, &day) != 3 || month < 1 || month > 12) return name;
    return L"o histórico de " + month_day({year, static_cast<unsigned>(month), static_cast<unsigned>(day), 0});
}
void left_behind(std::vector<Block>& page, const PrivacyFacts& facts) {
    if (facts.failed) page.push_back({.kind = Block::Kind::banner, .title = L"Não deu para guardar", .detail = L"O disco recusou a gravação. O texto continua na memória até o Enuncy fechar.",
        .buttons = {{PanelAct::keep_again, L"Tentar de novo"}}, .alarm = true, .glyph = Glyph::warn});
    if (facts.unsaved) page.push_back({.kind = Block::Kind::banner, .title = L"Não deu para guardar os números", .detail = L"O disco recusou a gravação. Eles valem até o Enuncy fechar.",
        .buttons = {{PanelAct::keep_again, L"Tentar de novo"}}, .alarm = true, .glyph = Glyph::warn});
    if (facts.busy.empty()) return;
    // Dois arquivos do mesmo dia têm o mesmo nome para a pessoa.
    std::vector<std::wstring> names;
    for (const auto& one : facts.busy) if (auto name = busy_name(one); std::ranges::find(names, name) == names.end()) names.push_back(std::move(name));
    const auto shown = std::min<std::size_t>(names.size(), 3);
    std::wstring all;
    for (std::size_t i = 0; i < shown; ++i) all += (i ? i + 1 == names.size() ? L" e " : L", " : L"") + names[i];
    if (names.size() > shown) all += L" e mais " + std::to_wstring(names.size() - shown);
    page.push_back({.kind = Block::Kind::banner, .title = facts.busy.size() == 1 ? L"Um arquivo não foi apagado" : thousands(facts.busy.size()) + L" arquivos não foram apagados",
        .detail = L"Outro programa está usando " + all + L". O resto foi apagado.", .buttons = {{PanelAct::wipe_again, L"Tentar de novo"}}, .alarm = true, .glyph = Glyph::warn});
}

// Uma letra por letra, para o lugar achado valer no texto original.
wchar_t fold_letter(wchar_t c) {
    static const auto table = [] {
        std::array<wchar_t, 0x2000> made{};
        for (unsigned i = 0; i < made.size(); ++i) {
            wchar_t plain[8]{}, from = static_cast<wchar_t>(i);
            // A forma decomposta começa pela letra sem o acento.
            if (i >= 0xC0 && (i < 0x250 || i >= 0x1E00) && NormalizeString(NormalizationD, &from, 1, plain, 8) > 0) from = plain[0];
            made[i] = iswspace(from) ? L' ' : static_cast<wchar_t>(towlower(from));
        }
        return made;
    }();
    return c < table.size() ? table[c] : static_cast<wchar_t>(towlower(c));
}
std::wstring wanted_text(std::wstring_view query) {
    std::wstring tidy;
    for (const auto c : fold_text(query)) if (c != L' ' || (!tidy.empty() && tidy.back() != L' ')) tidy += c;
    while (!tidy.empty() && tidy.back() == L' ') tidy.pop_back();
    return tidy;
}
Range place_of(std::wstring_view text, std::wstring_view wanted) {
    if (wanted.empty()) return {};
    const auto at = std::search(text.begin(), text.end(), wanted.begin(), wanted.end(), [](wchar_t a, wchar_t b) { return fold_letter(a) == b; });
    const auto begin = static_cast<std::size_t>(at - text.begin());
    return at == text.end() ? Range{} : Range{begin, begin + wanted.size()};
}
struct Match { const Entry* entry; Range text, program; };
std::vector<Match> matches(const HistoryFacts& facts, std::wstring_view query) {
    std::vector<Match> all;
    const auto wanted = wanted_text(query);
    if (facts.list) for (const auto& one : *facts.list) {
        const Match made{&one, place_of(one.text, wanted), place_of(one.program, wanted)};
        if (wanted.empty() || made.text.end || made.program.end) all.push_back(made);
    }
    return all;
}

// Levar as escolhas para outro computador e trazer de volta.
void transfer(std::vector<Block>& page, const PanelFacts& all) {
    const auto& facts = all.transfer;
    page.push_back(heading(L"Levar para outro computador"));
    auto open = paragraph(L"O arquivo não é cifrado. Quem o abrir lê os termos e os nomes de programas e sites.");
    open.strong = {10, 23};
    page.push_back(std::move(open));
    const std::wstring details[]{L"Atalhos, aparência, sons e desempenho", std::to_wstring(say_count) + L" ações e suas frases",
        facts.places ? many(facts.places, L" programa ou site", L" programas e sites") : L"Nenhum programa ou site escolhido", facts.terms ? many(facts.terms, L" termo e variantes", L" termos e variantes") : L"Nenhum termo ainda"};
    constexpr const wchar_t* names[]{L"Preferências", L"Comandos de voz", L"Destinos", L"Dicionário"};
    bool any = false;
    for (int i = 0; i < 4; ++i) {
        const bool on = facts.chosen[i] && !facts.broken[i];
        any |= on;
        auto line = toggle(static_cast<PanelAct>(static_cast<int>(PanelAct::pack_preferences) + i), names[i], facts.broken[i] ? L"O arquivo daqui não foi entendido, então não vai." : details[i], on);
        line.enabled = !facts.broken[i];
        page.push_back(std::move(line));
    }
    auto never = paragraph(L"Pastas dos motores e os números das estatísticas nunca vão no arquivo. O histórico tem saída própria, na página dele.");
    never.after = true;
    page.push_back(std::move(never));
    page.push_back({.kind = Block::Kind::actions, .buttons = {{PanelAct::save_transfer, L"Salvar arquivo", Button::Look::primary, Glyph::none, any}, {PanelAct::see_history, L"Ver Histórico"}}, .note = any ? facts.saved : L"Escolha ao menos um item.", .alarm = any && facts.unsaved});
    page.push_back(heading(L"Trazer de um arquivo"));
    using Stage = TransferFacts::Stage;
    if (facts.stage == Stage::refused || facts.stage == Stage::done) {
        const bool fine = facts.stage == Stage::done;
        page.push_back({.kind = Block::Kind::banner, .title = facts.title, .detail = facts.told, .buttons = {fine ? Button{PanelAct::leave_import, L"Certo"} : Button{PanelAct::open_transfer, L"Escolher outro"}}, .alarm = !fine, .glyph = fine ? Glyph::check : Glyph::warn});
        return;
    }
    if (facts.stage == Stage::start) {
        page.push_back(paragraph(L"Antes de mudar qualquer coisa, esta página mostra o que entra e o que conflita."));
        page.push_back({.kind = Block::Kind::actions, .buttons = {{PanelAct::open_transfer, L"Escolher arquivo"}}});
        return;
    }
    page.push_back(paragraph((facts.name + L". Nada muda até você confirmar.").c_str()));
    page.push_back({.kind = Block::Kind::option, .act = PanelAct::join_items, .title = L"Juntar", .detail = L"Mantém o que você já tem e soma o que falta.", .on = !facts.replace});
    page.push_back({.kind = Block::Kind::option, .act = PanelAct::replace_items, .title = L"Substituir", .detail = L"Os itens do arquivo ficam no lugar dos seus.", .on = facts.replace});
    page.push_back({.kind = Block::Kind::table, .pairs = {{L"Item", L"O que acontece"}, {names[3], facts.rows[3]}, {names[1], facts.rows[1]}, {names[2], facts.rows[2]}, {names[0], facts.rows[0]}}});
    page.push_back({.kind = Block::Kind::actions, .note = L"Nunca são ligados por um arquivo: envio automático, revisor, comandos de voz, histórico, rascunhos, recuperação, aprendizado, estatísticas e início com o Windows."});
    page.push_back({.kind = Block::Kind::actions, .buttons = {{PanelAct::import_items, facts.replace ? L"Substituir" : L"Juntar", Button::Look::primary, Glyph::none, !facts.empty}, {PanelAct::leave_import, L"Cancelar"}}, .after = true});
}

void past(std::vector<Block>& page, const PanelFacts& all, const PastView& view) {
    const auto& facts = all.history;
    if (all.locked) {
        page.push_back({.kind = Block::Kind::empty, .title = L"Histórico indisponível", .detail = L"Os arquivos continuam na pasta, sem mudança."});
        return;
    }
    left_behind(page, all.privacy);
    // O disco ainda não respondeu.
    if (!facts.list) return;
    const auto shut = all.privacy.stock[0].shut;
    if (facts.list->empty()) {
        if (facts.on) page.push_back({.kind = Block::Kind::empty, .title = L"Nenhum ditado guardado", .detail = L"Os próximos ditados confirmados aparecem aqui."});
        else page.push_back({.kind = Block::Kind::empty, .title = L"O histórico está desligado",
            .detail = L"Nenhum ditado vai para o disco. Ligado, o texto confirmado fica cifrado pela sua conta do Windows " + (facts.days ? L"por " + std::to_wstring(facts.days) + L" dias." : std::wstring(L"até você apagar.")),
            .buttons = {{PanelAct::history_on, L"Ligar o histórico", Button::Look::primary}, {PanelAct::see_privacy, L"Ver Privacidade"}}});
        if (shut) page.push_back(paragraph(closed_note(shut).c_str()));
        return;
    }
    if (!facts.on) page.push_back({.kind = Block::Kind::banner, .title = L"O histórico está desligado", .detail = L"Nada novo é guardado. Estes ditados ficam " + (facts.days ? L"até " + std::to_wstring(facts.days) + L" dias, ou até você apagar." : std::wstring(L"até você apagar.")),
        .buttons = {{PanelAct::history_on, L"Ligar o histórico"}}, .glyph = Glyph::info});
    page.push_back({.kind = Block::Kind::search, .buttons = {{PanelAct::ask_history_text, L"Salvar como texto"}}});
    const auto found = matches(facts, view.query);
    if (found.empty()) {
        page.push_back({.kind = Block::Kind::empty, .title = L"Nada com “" + view.query + L"”", .detail = L"A busca olha o texto e o nome do programa.", .buttons = {{PanelAct::clear_search, L"Limpar a busca"}}});
        return;
    }
    const bool searching = !wanted_text(view.query).empty();
    const auto shown = std::min(found.size(), view.most);
    std::optional<int> day;
    for (std::size_t i = 0; i < shown; ++i) {
        const auto& one = *found[i].entry;
        if (day != one.day) page.push_back({.kind = Block::Kind::day, .title = day_name(one.day, facts.today), .on = !searching, .day = one.day, .sure = view.sure_day == one.day});
        day = one.day;
        page.push_back({.kind = Block::Kind::entry, .title = one.program, .detail = one.text, .entry = one.id, .day = one.day, .hour = clock_name(one.minute), .found = found[i].text, .found_title = found[i].program});
    }
    if (shown < found.size()) {
        page.push_back(paragraph((L"Mostrando " + thousands(shown) + L" de " + thousands(found.size()) + L" ditados.").c_str()));
        page.push_back({.kind = Block::Kind::actions, .buttons = {{PanelAct::see_more, L"Mostrar mais"}}});
    }
    if (shut) page.push_back(paragraph(closed_note(shut).c_str()));
}

// Os termos que a busca acha, na ordem escolhida. São até cinco mil, então a conta só se repete quando algo muda.
const std::vector<std::size_t>& sorted(const std::shared_ptr<const Words>& list, const WordsView& view) {
    auto& kept = view.found;
    if (kept.list == list && kept.by_name == view.by_name && kept.query == view.query) return kept.order;
    kept = {list, view.by_name, view.query, {}};
    const auto wanted = wanted_text(view.query);
    const auto& terms = list->list();
    const auto has = [&](const std::wstring& text) { return place_of(text, wanted).end > 0; };
    for (std::size_t i = 0; i < terms.size(); ++i) if (wanted.empty() || has(terms[i].spelling) || std::ranges::any_of(terms[i].heard, has)) kept.order.push_back(i);
    if (!view.by_name) std::ranges::stable_sort(kept.order, std::greater{}, [&](std::size_t i) { return terms[i].uses; });
    else {
        std::vector<std::string> keys(terms.size());
        for (const auto i : kept.order) {
            const auto& text = terms[i].spelling;
            constexpr DWORD how = LCMAP_SORTKEY | LINGUISTIC_IGNORECASE;
            const auto key = [&](LPWSTR to, int size) { return LCMapStringEx(L"pt-BR", how, text.c_str(), static_cast<int>(text.size()), to, size, nullptr, nullptr, 0); };
            keys[i].resize(static_cast<std::size_t>(std::max(0, key(nullptr, 0))));
            key(reinterpret_cast<LPWSTR>(keys[i].data()), static_cast<int>(keys[i].size()));
        }
        std::ranges::stable_sort(kept.order, [&](std::size_t a, std::size_t b) { return keys[a] < keys[b]; });
    }
    return kept.order;
}
// Também com a lista vazia. A chave fica em Privacidade, com as outras escolhas do que vai para o disco.
void learning_row(std::vector<Block>& page, const WordsFacts& facts) {
    page.push_back({.kind = Block::Kind::row, .title = L"Aprender com as correções", .detail = facts.learning ? L"Ligado. Nomes corrigidos entram sozinhos, com aviso e desfazer." : L"Desligado. Só entra aqui o que você adicionar.",
        .buttons = {{PanelAct::see_learning, L"Mudar em Privacidade", Button::Look::link}}, .folding = true});
}
std::wstring origin_of(const Term& term, int today) {
    if (!term.learned) return L"Adicionado por você";
    const auto date = date_of(term.learned);
    return L"Aprendido em " + month_day(date) + (date.year == date_of(today).year ? L"" : L" de " + std::to_wstring(date.year));
}
void dictionary(std::vector<Block>& page, const PanelFacts& all, const WordsView& view) {
    const auto& facts = all.words;
    if (facts.locked) {
        page.push_back({.kind = Block::Kind::empty, .title = L"Dicionário indisponível", .detail = L"Enquanto isso, nenhuma palavra é trocada."});
        return;
    }
    if (!facts.list) return;
    const auto& terms = facts.list->list();
    if (terms.empty() && !view.fresh) {
        page.push_back({.kind = Block::Kind::empty, .title = L"Nenhum termo ainda", .detail = L"Ensine nomes e siglas que o motor costuma errar. Eles saem com a sua grafia, sempre marcados e com volta.",
            .buttons = {{PanelAct::add_word, L"Adicionar termo", Button::Look::primary, Glyph::plus}}});
        learning_row(page, facts);
        return;
    }
    const bool full = terms.size() >= term_limit;
    page.push_back({.kind = Block::Kind::word_tools, .buttons = {{PanelAct::add_word, L"Adicionar termo", Button::Look::primary, Glyph::plus, !full && !view.fresh}},
        .note = full ? thousands(term_limit) + L" de " + thousands(term_limit) + L" termos. Remova algum para adicionar outro." : L"", .alarm = true, .select = view.by_name ? L"De A a Z" : L"Mais usados"});
    if (view.fresh) page.push_back({.kind = Block::Kind::word_edit, .on = true, .refused = view.misspelled});
    if (terms.empty()) return learning_row(page, facts);
    const auto& found = sorted(facts.list, view);
    const auto chosen = view.open.empty() ? std::nullopt : facts.list->find(view.open);
    auto order = found;
    // O termo aberto continua à vista, mesmo com outra grafia ou depois do que cabe na página.
    std::size_t shown = std::min(order.size(), view.most);
    if (chosen) {
        const auto at = std::ranges::find(order, *chosen);
        if (at == order.end()) order.insert(order.begin(), *chosen), ++shown;
        else shown = std::max<std::size_t>(shown, at - order.begin() + 1);
    }
    for (std::size_t i = 0; i < shown; ++i) {
        const auto& one = terms[order[i]];
        std::wstring heard;
        for (const auto& text : one.heard) heard += (heard.empty() ? L"" : L", ") + text;
        const bool open = chosen == order[i];
        page.push_back({.kind = Block::Kind::word, .title = one.spelling, .detail = heard.empty() ? L"Sem variantes" : heard, .on = open, .tag = one.paused ? L"Pausado" : one.uses == 1 ? L"1 uso" : thousands(one.uses) + L" usos",
            .bare = !i, .enabled = !one.paused});
        if (open) page.push_back({.kind = Block::Kind::word_edit, .detail = origin_of(one, facts.today),
            .buttons = {{PanelAct::pause_word, one.paused ? L"Voltar a usar" : L"Pausar"}, {PanelAct::remove_word, L"Remover", Button::Look::harsh}},
            .note = view.misheard, .select = one.program.empty() ? L"Todos os programas" : one.program, .list = PanelWindow::word_place, .phrases = one.heard, .refused = view.misspelled,
            .misplaced = view.misplaced, .contested = view.contested});
    }
    if (order.empty()) page.push_back({.kind = Block::Kind::empty, .title = L"Nada com “" + view.query + L"”", .detail = L"A busca olha a grafia certa e as variantes.", .buttons = {{PanelAct::clear_search, L"Limpar a busca"}}});
    if (shown < order.size()) {
        page.push_back(paragraph((L"Mostrando " + thousands(shown) + L" de " + thousands(order.size()) + L" termos.").c_str()));
        page.push_back({.kind = Block::Kind::actions, .buttons = {{PanelAct::see_more, L"Mostrar mais"}}});
    }
    page.push_back({.kind = Block::Kind::row, .detail = many(terms.size(), L" termo", L" termos") + L" em dictionary.json, um arquivo que você pode ler. Ele não é cifrado.",
        .buttons = {{PanelAct::clear_words, L"Limpar tudo", Button::Look::harsh}}, .after = true});
    learning_row(page, facts);
}

void privacy(std::vector<Block>& page, const PanelFacts& all) {
    const auto& facts = all.privacy;
    page.push_back(paragraph(L"Com tudo desligado, nada do que você fala vai para o disco. Cada item é uma escolha sua."));
    left_behind(page, facts);
    constexpr const wchar_t* titles[]{L"Histórico", L"Rascunhos", L"Recuperação", L"Aprendizado", L"Estatísticas"};
    constexpr const wchar_t* details[]{L"O texto de cada ditado confirmado, a hora e o nome do programa. Cifrado.", L"O texto dos rascunhos abertos, para continuar depois de sair. Cifrado, por no máximo 7 dias.",
        L"O ditado em curso, para voltar após uma queda. Cifrado e apagado quando o ditado termina.",
        L"Nomes que você corrige entram no dicionário, com aviso e desfazer. Fica legível no arquivo.",
        L"Quantas palavras você dita, por quanto tempo, os recordes e os marcos. Só números e datas. Fica legível no arquivo."};
    constexpr const wchar_t* whats[]{L"o histórico guardado", L"os rascunhos guardados", L"o ditado de recuperação", L"os nomes aprendidos", L"as estatísticas"};
    constexpr const wchar_t* folders[]{L"Abrir pasta do histórico", L"Abrir pasta dos rascunhos", L"Abrir pasta da recuperação", L"Abrir pasta do dicionário", L"Abrir pasta das estatísticas"};
    const bool any = facts.terms || std::ranges::any_of(facts.stock, [](const Stock& one) { return one.bytes > 0; });
    // No alto: com as chaves ligadas, a lista passa do fim da janela.
    page.push_back({.kind = Block::Kind::row, .title = L"Apagar tudo", .detail = L"Remove histórico, rascunhos, recuperação, dicionário e estatísticas. As preferências ficam.", .buttons = {{PanelAct::ask_all, L"Apagar tudo", Button::Look::harsh, Glyph::none, any}}});
    for (int i = 0; i < static_cast<int>(keep_count); ++i) {
        const auto kind = static_cast<Keep>(i);
        const auto& stock = facts.stock[i];
        const auto plus = [&](PanelAct act) { return static_cast<PanelAct>(static_cast<int>(act) + i); };
        Block block{.kind = Block::Kind::keep, .act = plus(PanelAct::keep_history), .title = titles[i], .detail = details[i], .on = facts.on[i], .list = PanelWindow::term};
        if (kind == Keep::history && facts.on[i]) block.select = term_name(facts.days);
        if (kind == Keep::statistics && facts.on[i]) {
            block.detail += L" O prazo escolhido vale para o resumo de cada semana. O total e os recordes ficam até você apagar.";
            block.list = PanelWindow::week_term;
            block.select = week_term_name(facts.weeks);
        }
        if (stock.bytes && facts.asking[i] && !facts.on[i]) {
            block.note = L"Desligado. O que já existe continua guardado: " + amount(kind, stock) + L".";
            block.alarm = true;
            block.buttons = {{plus(PanelAct::wipe_history), L"Apagar agora", Button::Look::primary}, {plus(PanelAct::leave_history), L"Manter guardado"}};
        } else if (stock.bytes) {
            block.tag = amount(kind, stock);
            if (stock.shut && kind == Keep::statistics) block.note = L"O Enuncy não entendeu statistics.json, e a contagem parou. Apagar também o remove.";
            else if (stock.shut) block.note = closed_note(stock.shut) + L" Apagar também " + (stock.shut == 1 ? L"o remove." : L"os remove.");
            block.buttons = {{plus(PanelAct::folder_history), L"Abrir pasta", Button::Look::link, Glyph::none, true, folders[i]}, {plus(PanelAct::ask_history), L"Apagar", Button::Look::link, Glyph::none, true, std::wstring(L"Apagar ") + whats[i]}};
        }
        page.push_back(std::move(block));
    }
    page.push_back(heading(L"O que nunca é gravado"));
    page.push_back(paragraph(L"Áudio, texto original do motor, título de janela, endereço de página, conteúdo de outros programas e qualquer ditado feito em campo de senha."));
    page.push_back(heading(L"Arquivos do Enuncy"));
    Block table{.kind = Block::Kind::table, .rows = {{L"Arquivo", L"Para que serve", L"Tamanho"}}};
    for (const auto& file : local_files()) {
        const auto size = facts.sizes.find(file.id);
        table.rows.push_back({file.name, file.purpose, size == facts.sizes.end() ? std::wstring(L"Não existe") : size_name(size->second)});
    }
    page.push_back(std::move(table));
    auto limits = paragraph(L"Apagar não garante a remoção física em um SSD nem em cópias de segurança. A cifra protege contra outra conta e contra o disco copiado, não contra um programa aberto na sua conta.");
    limits.after = true;
    page.push_back(std::move(limits));
}

// ---------- estatísticas ----------

// "1º de setembro", como se diz.
std::wstring spoken_day(const Date& date) { return date.day == 1 ? L"1º" + month_day(date).substr(1) : month_day(date); }
std::wstring dated(int day, int today) {
    const auto date = date_of(day);
    return spoken_day(date) + (date.year == date_of(today).year ? L"" : L" de " + std::to_wstring(date.year));
}
std::wstring mark_name(std::uint64_t n) { return n == 1'000'000 ? L"1 milhão" : thousands(n); }
std::wstring word_count(std::uint64_t n) { return many(n, L" palavra", L" palavras"); }
// O tempo de fala, no minuto mais próximo.
std::wstring span_name(Id ms) {
    if (ms < 60'000) return std::to_wstring(ms / 1000) + L" s";
    const auto minutes = (ms + 30'000) / 60'000, hours = minutes / 60, rest = minutes % 60;
    if (!hours) return std::to_wstring(minutes) + L" min";
    return thousands(hours) + L" h" + (rest ? (rest < 10 ? L" 0" : L" ") + std::to_wstring(rest) + L" min" : L"");
}
// A lista de tamanhos aprovada em G1. O último só vale como conquista.
constexpr std::pair<int, const wchar_t*> likenesses[]{{50, L"um bilhete"}, {100, L"um e-mail curto"}, {250, L"uma página de livro"}, {500, L"duas páginas de livro"}, {750, L"um artigo de jornal"}, {1000, L"quatro páginas de livro"},
    {2500, L"dez páginas de livro"}, {5000, L"um conto curto"}, {10000, L"quarenta páginas de livro"}, {25000, L"um livro fino"}, {50000, L"um romance curto"}, {100000, L"um romance"}, {1'000'000, L"dez romances"}};
// O que tem um tamanho parecido. Perto de um item da lista aprovada em G1, vale ele. Longe, páginas de livro, de 250 palavras. Vazio para números pequenos.
std::wstring alike(std::uint64_t n) {
    const auto known = std::span(likenesses).first(std::size(likenesses) - 1);
    if (n < 40) return {};
    const auto words = static_cast<double>(n);
    const auto off = [&](const auto& one) { return std::abs(words / one.first - 1); };
    const auto& near_one = *std::ranges::min_element(known, {}, off);
    if (off(near_one) <= .2) return std::wstring(L"Cerca de ") + near_one.second;
    if (n < 200) return {};
    if (const auto novels = std::round(words / 100'000); novels > 1 && std::abs(words / novels / 100'000 - 1) <= .2) return L"Cerca de " + (novels == 10 ? std::wstring(L"dez") : thousands(static_cast<std::size_t>(novels))) + L" romances";
    const double pages = words / 250;
    if (pages < 1.75) return pages < 1.25 ? L"Cerca de uma página de livro" : L"Cerca de uma página e meia de livro";
    return L"Cerca de " + thousands(static_cast<std::size_t>(pages < 20 ? std::round(pages) : std::round(pages / 10) * 10)) + L" páginas de livro";
}

constexpr int days_shown = 56, bars_shown = 53;
Block hours_chart(const Figures& figures, int today) {
    Block chart{.kind = Block::Kind::chart, .title = L"Palavras por hora"};
    const auto hours = figures.hours_of(today);
    // O dia comum. Um ditado de madrugada ou tarde da noite alarga o desenho.
    int first = 7, last = 20;
    for (int i = 0; i < 24; ++i) if (hours[i]) first = std::min(first, i), last = std::max(last, i);
    for (int i = first; i <= last; ++i) {
        const auto name = std::to_wstring(i) + L"h";
        chart.bars.push_back({name, L"h" + std::to_wstring(i), hours[i]});
        chart.ticks.emplace_back(i - first, (i - first) % 2 ? L"" : name);
    }
    return chart;
}
Block week_chart(const Figures& figures, int today) {
    Block chart{.kind = Block::Kind::chart, .title = L"Palavras por dia"};
    constexpr const wchar_t* names[]{L"Domingo", L"Segunda", L"Terça", L"Quarta", L"Quinta", L"Sexta", L"Sábado"};
    for (int i = 0; i < 7; ++i) {
        const int day = week_of(today) + i;
        chart.bars.push_back({names[i] + std::wstring(day == today ? L", hoje" : L""), L"d" + std::to_wstring(day), figures.day(day).words});
        chart.ticks.emplace_back(i, std::wstring(names[i], 3));
    }
    return chart;
}
std::wstring short_month(const Date& date) { const auto name = month_day(date); return name.substr(name.find(L"de ") + 3, 3); }
std::wstring month_name(const Date& date) {
    auto name = short_month(date);
    name[0] = static_cast<wchar_t>(towupper(name[0]));
    return name;
}
// "De 27 de dezembro a 2 de janeiro".
std::wstring between(const Date& a, const Date& z) {
    const auto spoken = [](const Date& date, bool month) { const auto name = month_day(date); return (date.day == 1 ? L"1º" : std::to_wstring(date.day)) + (month ? name.substr(name.find(L' ')) : L""); };
    return L"De " + spoken(a, a.month != z.month || a.year != z.year) + L" a " + spoken(z, true);
}
// Uma semana é do mês e do ano do sábado dela. A de agora, dos de hoje, para o ano que vem não aparecer antes da hora.
Date home_of(int week, int today) { return date_of(week == week_of(today) ? today : week + 6); }
int year_of(int week, int today) { return home_of(week, today).year; }
// Os anos com palavras, só depois de o Total passar a somar semanas, e quando há mais de um.
std::vector<int> years_in(const Figures& figures, int today) {
    std::vector<int> years;
    for (const auto& [week, sum] : figures.weeks) if (sum.words && (years.empty() || years.back() != year_of(week, today))) years.push_back(year_of(week, today));
    if (years.size() < 2 || today - figures.weeks.begin()->first < days_shown) years.clear();
    return years;
}
// Um ano inteiro, de janeiro a dezembro, uma barra por semana. O que ainda não chegou fica vazio.
Block year_chart(const Figures& figures, int today, int year) {
    Block chart{.kind = Block::Kind::chart, .title = L"Palavras por semana em " + std::to_wstring(year), .detail = L"Cada barra soma uma semana, de domingo a sábado.", .spans = true};
    int week = week_of(figures.weeks.begin()->first);
    while (year_of(week, today) >= year) week -= 7;
    while (year_of(week, today) < year) week += 7;
    const int last = std::max(week_of(today), figures.weeks.rbegin()->first);
    unsigned month = 0;
    for (; year_of(week, today) == year; week += 7, ++chart.places) {
        const auto home = home_of(week, today);
        if (std::exchange(month, home.month) != home.month) chart.ticks.emplace_back(chart.places, month_name(home));
        if (week <= last) chart.bars.push_back({between(date_of(week), date_of(week + 6)), L"s1." + std::to_wstring(week), figures.week(week).words});
    }
    return chart;
}
// Uma barra por dia até oito semanas, uma por semana até 53, e depois grupos iguais de semanas, sempre com até 53 barras.
Block total_chart(const Figures& figures, int today) {
    Block chart{.kind = Block::Kind::chart, .spans = true};
    // O relógio pode ter voltado. As semanas que saíram pelo prazo não deixam espaço vazio no começo.
    const int last = std::max(today, figures.days.empty() ? today : figures.days.rbegin()->first);
    const int week = std::min(week_of(last), figures.weeks.empty() ? week_of(last) : figures.weeks.begin()->first);
    const int since = figures.since && week_of(figures.since) == week ? figures.since : week;
    if (last - since < days_shown) {
        chart.title = L"Palavras por dia";
        chart.detail = L"Cada barra é um dia. Depois de oito semanas, cada barra passa a somar uma semana.";
        const auto mark = [&](int day) { const auto date = date_of(day); chart.ticks.emplace_back(day - since, std::to_wstring(date.day) + L" " + short_month(date)); };
        for (int day = since; day <= last; ++day) {
            const auto date = date_of(day);
            if (!date.weekday) mark(day);
            chart.bars.push_back({spoken_day(date), L"d" + std::to_wstring(day), figures.day(day).words});
        }
        // Nos primeiros dias pode não haver domingo.
        if (chart.ticks.empty()) mark(since);
        chart.places = std::max(14, static_cast<int>(chart.bars.size()));
        return chart;
    }
    const int weeks = (week_of(last) - week) / 7 + 1, group = (weeks + bars_shown - 1) / bars_shown;
    const auto many_weeks = std::to_wstring(group) + L" semanas";
    chart.title = group > 1 ? L"Palavras a cada " + many_weeks : L"Palavras por semana";
    chart.detail = L"Cada barra soma " + (group > 1 ? many_weeks : std::wstring(L"uma semana")) + L", de domingo a sábado.";
    // Os anos em que cada barra termina, para quando os meses não cabem mais.
    std::vector<std::pair<int, std::wstring>> years;
    int year = 0;
    for (int at = 0; at < weeks; at += group) {
        const int from = week + at * 7, to = week + std::min(at + group, weeks) * 7 - 1, index = static_cast<int>(chart.bars.size());
        const auto a = date_of(from), z = date_of(to);
        std::uint64_t words = 0;
        for (auto it = figures.weeks.lower_bound(from); it != figures.weeks.end() && it->first <= to; ++it) words += it->second.words;
        chart.bars.push_back({between(a, z) + (group > 1 ? L" de " + std::to_wstring(z.year) : L""), L"s" + std::to_wstring(group) + L"." + std::to_wstring(from), words});
        const auto home = home_of(week_of(to), last);
        if (!index || a.day == 1 || a.month != home.month) chart.ticks.emplace_back(index, home.month == 1 ? std::to_wstring(home.year) : month_name(home));
        if (std::exchange(year, home.year) != home.year) years.emplace_back(index, std::to_wstring(home.year));
    }
    chart.places = std::max(9, static_cast<int>(chart.bars.size()));
    auto& ticks = chart.ticks;
    if (ticks.size() > 24) ticks = std::move(years);
    // Colado no segundo, o primeiro nome sai.
    if (ticks.size() > 1 && static_cast<float>(ticks[1].first) / chart.places < .07f) ticks.erase(ticks.begin());
    if (ticks.size() > 12) {
        // Um nome sim e outro não, sem perder o de janeiro.
        const auto january = std::ranges::find_if(ticks, [](const auto& one) { return iswdigit(one.second[0]) != 0; }) - ticks.begin();
        for (std::size_t i = 0; i < ticks.size(); ++i) if ((i + january) % 2) ticks[i].second.clear();
    }
    return chart;
}

void what_is_kept(std::vector<Block>& page) {
    auto title = heading(L"O que fica guardado");
    Block table{.kind = Block::Kind::table, .pairs = {{L"Só números e datas", L"Por quanto tempo"}, {L"Palavras em cada hora de hoje", L"Até o dia virar"}, {L"Um resumo por dia", L"8 semanas"},
        {L"Um resumo por semana", L"Até você apagar, ou 12 meses"}, {L"Total, recordes, marcos e dias seguidos", L"Até você apagar"},
        {L"Sua velocidade no teste de digitação, se você fizer", L"Até você apagar ou refazer"}}, .share = 62};
    auto text = paragraph(L"Nenhuma palavra, nome de programa ou site. Tudo fica neste computador, em statistics.json, um arquivo que você pode ler. Ele não é cifrado: quem usa a sua conta do Windows consegue ver quanto e em que horas você ditou.");
    text.after = true;
    for (auto* one : {&title, &table, &text}) { one->slim = true; page.push_back(std::move(*one)); }
}
// A chave dos avisos de conquista e a conta, no fim da página.
void how_it_counts(std::vector<Block>& page, const PanelFacts& all) {
    page.push_back(heading(L"Avisos"));
    page.push_back(toggle(PanelAct::tell_prizes, L"Avisar conquistas", L"Uma nota logo depois do ditado, quando você alcança um marco ou um recorde. No máximo três por dia.", all.figures.telling));
    if (all.figures.telling && !all.look.look.notes) {
        page.back().note = L"Avisos de sucesso está desligado em Aparência e sons. Enquanto estiver, a nota não aparece.";
        page.back().marked = {0, 17};
        page.back().alarm = true;
        page.push_back({.kind = Block::Kind::actions, .buttons = {{PanelAct::see_notes, L"Ver Aparência e sons", Button::Look::link}}});
    }
    page.push_back(heading(L"Como a conta é feita"));
    page.push_back(paragraph(L"Só conta o que veio da sua fala e ficou no texto, mesmo corrigido. O que você digita não entra. Por isso o número pode ser menor que o do aviso depois de inserir. Desfazer a inserção tira as palavras da conta."));
    page.push_back({.kind = Block::Kind::actions, .buttons = {{PanelAct::see_keeping, L"Guardar e apagar, em Privacidade", Button::Look::link}}});
}

using Prizes = std::vector<PanelPrize>;
std::wstring left_name(std::uint64_t left) { return (left == 1 ? L"Falta " : L"Faltam ") + thousands(left); }
// Um para cada marco de palavras. A data pode faltar em um arquivo mudado à mão.
Prizes word_prizes(const Figures& figures, int today) {
    using State = PanelPrize::State;
    static_assert(static_cast<int>(Glyph::shelf) - static_cast<int>(Glyph::note) + 1 == static_cast<int>(std::size(likenesses)));
    Prizes list;
    const auto words = figures.total.words;
    for (const auto& [at, name] : likenesses) {
        const auto goal = static_cast<std::uint64_t>(at);
        PanelPrize one{.glyph = static_cast<Glyph>(static_cast<int>(Glyph::note) + static_cast<int>(list.size())), .title = mark_name(goal), .detail = name};
        one.detail[0] = static_cast<wchar_t>(towupper(one.detail[0]));
        const auto day = figures.reached.find({Mark::total, goal});
        one.state = words >= goal ? State::got : list.empty() || list.back().state == State::got ? State::next : State::later;
        if (one.state == State::got) one.note = day == figures.reached.end() ? L"" : dated(day->second, today);
        else one.note = one.state == State::next ? left_name(goal - words) : L"Ainda não";
        // Só chega a 100 quem alcança.
        if (one.state == State::next) one.percent = static_cast<unsigned>(std::min(99., std::round(100. * static_cast<double>(words) / static_cast<double>(goal))));
        list.push_back(std::move(one));
    }
    return list;
}
// O que acontece uma vez na vida. O milhão já é um marco de palavras.
Prizes first_prizes(const Figures& figures, int today, std::optional<std::size_t> learned) {
    Prizes list;
    constexpr std::tuple<Mark, Glyph, const wchar_t*> once[]{{Mark::first, Glyph::speech, L"Primeiro ditado"}, {Mark::thousand, Glyph::sun, L"Mil palavras em um dia"}, {Mark::streak, Glyph::calendar, L"Sete dias seguidos"},
        {Mark::hour, Glyph::hour, L"Primeira hora poupada"}, {Mark::terms, Glyph::letters, L"Cem termos aprendidos"}};
    for (const auto& [mark, glyph, name] : once) {
        const auto found = std::ranges::find_if(figures.reached, [&](const auto& one) { return one.first.first == mark; });
        const bool got = found != figures.reached.end();
        auto note = got ? dated(found->second, today) : std::wstring(L"Ainda não");
        // O marco só é conferido em um ditado, então o número pode já ter passado.
        if (const auto so_far = mark == Mark::streak ? figures.streak_at(today) : mark == Mark::terms ? learned.value_or(0) : 0; !got && so_far) {
            const std::uint64_t goal = mark == Mark::streak ? 7 : 100;
            if (so_far < goal) note = std::to_wstring(so_far) + L" de " + std::to_wstring(goal);
        }
        // Sempre como estimativa.
        if (mark == Mark::hour && !got && !figures.typing.value) note = L"Precisa do teste de digitação";
        list.push_back({.glyph = glyph, .title = name, .detail = got && mark == Mark::hour ? L"Em estimativa" : L"", .note = std::move(note), .state = got ? PanelPrize::State::got : PanelPrize::State::later});
    }
    return list;
}
std::wstring got_of(const Prizes& marks, const Prizes& firsts) {
    std::size_t got = 0;
    for (const auto* list : {&marks, &firsts}) got += static_cast<std::size_t>(std::ranges::count(*list, PanelPrize::State::got, &PanelPrize::state));
    return std::to_wstring(got) + L" de " + std::to_wstring(marks.size() + firsts.size());
}
void prizes(std::vector<Block>& page, const Figures& figures, int today, std::optional<std::size_t> learned) {
    auto marks = word_prizes(figures, today), firsts = first_prizes(figures, today, learned);
    page.push_back({.kind = Block::Kind::prizes_top, .title = got_of(marks, firsts) + L" conquistas", .buttons = {{PanelAct::leave_prizes, L"Voltar"}}});
    page.push_back(heading(L"Palavras ditadas"));
    page.push_back({.kind = Block::Kind::prizes, .prizes = std::move(marks)});
    page.push_back(heading(L"Primeiras vezes"));
    page.push_back({.kind = Block::Kind::prizes, .prizes = std::move(firsts)});
}

// O tempo poupado, sempre arredondado: o minuto até dez minutos, de cinco em cinco até dez horas, e depois a hora.
std::wstring spared(std::int64_t ms) {
    const double minutes = static_cast<double>(ms) / 60'000;
    if (minutes < 10) return std::to_wstring(std::llround(minutes)) + L" min";
    if (minutes >= 600) return thousands(static_cast<std::uint64_t>(std::llround(minutes / 60))) + L" h";
    const auto near_five = std::llround(minutes / 5) * 5, hours = near_five / 60, rest = near_five % 60;
    if (!hours) return std::to_wstring(near_five) + L" min";
    return std::to_wstring(hours) + L" h" + (rest ? (rest < 10 ? L" 0" : L" ") + std::to_wstring(rest) + L" min" : L"");
}
// Menos de um minuto não é ganho.
bool gains(std::optional<std::int64_t> ms) { return ms && *ms >= 60'000; }
std::wstring typed_pace(std::uint64_t speed) { return many(speed, L" palavra por minuto", L" palavras por minuto"); }

// O convite, ou a velocidade do último teste. O teste não começa com um ditado aberto.
Block typing_row(const PanelFacts& all, const Trial& trial) {
    const auto& typing = all.figures.numbers->typing;
    const bool made = typing.value && typing.day, today = typing.day == all.figures.today;
    return {.kind = Block::Kind::row, .title = made ? L"Teste de digitação" : L"Faça o teste para estimar o tempo poupado",
        .detail = made ? typed_pace(typing.value) + (today ? L", hoje" : L", em " + dated(typing.day, all.figures.today)) + L". Vale o último teste." : L"Você copia um texto curto por um minuto. É opcional, e o que você digitar não é guardado.",
        .buttons = {{PanelAct::start_typing, made ? L"Refazer o teste" : L"Fazer o teste", Button::Look::normal, Glyph::none, !all.dictating && !all.look.listening}},
        .note = trial.stopped() == Trial::Stopped::dictation ? L"Um ditado começou, e o teste foi cancelado. Nada foi guardado." : trial.stopped() == Trial::Stopped::person ? L"Teste cancelado. Nada foi guardado." : L"",
        .folding = true};
}
// Do convite aceito até o resultado, o teste ocupa a página.
void typing_test(std::vector<Block>& page, const Figures& figures, const Trial& trial) {
    using Stage = Trial::Stage;
    const auto& copied = trial.copied();
    if (trial.stage() == Stage::short_one) {
        page.push_back(heading(L"Poucas palavras para medir"));
        auto told = copied.correct == 0 ? std::wstring(L"Nenhuma palavra saiu certa") : copied.correct == 1 ? std::wstring(L"Uma palavra saiu certa") : std::to_wstring(copied.correct) + L" palavras saíram certas";
        told += L", e o teste precisa de pelo menos dez. Nada foi guardado.";
        if (figures.typing.value) told += L" O resultado anterior, de " + typed_pace(figures.typing.value) + L", continua valendo.";
        page.push_back(paragraph(told.c_str()));
        page.push_back({.kind = Block::Kind::actions, .buttons = {{PanelAct::start_typing, L"Refazer o teste", Button::Look::primary}, {PanelAct::leave_typing, L"Voltar"}}, .after = true});
        return;
    }
    page.push_back(heading(L"Teste de digitação"));
    if (trial.stage() == Stage::done) {
        page.push_back({.kind = Block::Kind::big, .title = thousands(trial.speed()), .detail = trial.speed() == 1 ? L"palavra certa por minuto." : L"palavras certas por minuto."});
        const auto wrong = copied.wrong();
        page.push_back(paragraph(((wrong == 0 ? std::wstring(L"Nenhuma palavra com erro.") : wrong == 1 ? std::wstring(L"Uma palavra com erro ficou fora da conta.") : std::to_wstring(wrong) + L" palavras com erro ficaram fora da conta.") +
            L" Vale o último teste, e o que você digitou já sumiu.").c_str()));
        const auto saved = saved_ms(figures.total, trial.speed());
        std::wstring strong, rest = L"A estimativa do tempo poupado aparece depois do primeiro ditado.";
        if (figures.total.words && gains(saved)) strong = L"Cerca de " + spared(*saved) + L" poupados até agora, em estimativa.", rest = L" É a diferença entre digitar nessa velocidade tudo o que você já ditou e o tempo dos seus ditados.";
        else if (figures.total.words) strong = L"Ainda sem tempo poupado.", rest = L" Pela estimativa, digitar nessa velocidade teria levado o mesmo tempo que ditar, ou menos.";
        page.push_back({.kind = Block::Kind::paragraph, .detail = strong + rest, .strong = {0, strong.size()}});
        page.push_back({.kind = Block::Kind::actions, .buttons = {{PanelAct::leave_typing, L"Ver estatísticas", Button::Look::primary}, {PanelAct::start_typing, L"Refazer o teste"}}, .after = true});
        return;
    }
    page.push_back(paragraph(L"Copie o texto no seu ritmo normal. O minuto começa na primeira tecla. O que você digitar some no fim, e o microfone continua fechado."));
    const bool running = trial.stage() == Stage::running;
    const auto left = trial.seconds_left();
    page.push_back({.kind = Block::Kind::clock, .title = running ? L"Tempo restante" : L"O tempo ainda não começou", .detail = left == 60 ? L"1:00" : (left < 10 ? L"0:0" : L"0:") + std::to_wstring(left), .alarm = running && left <= 10,
        .along = static_cast<float>(trial.spent()) / Trial::whole_ms});
    Block text{.kind = Block::Kind::passage, .detail = std::wstring(trial.sample())};
    const auto words = words_in(trial.sample());
    for (std::size_t i = 0; i < words.size() && i < copied.at; ++i) (copied.right[i] ? text.faint : text.marred).push_back(words[i]);
    if (copied.at < words.size()) text.found = words[copied.at];
    page.push_back(std::move(text));
    page.push_back({.kind = Block::Kind::copy, .title = L"Digite aqui o texto acima", .detail = std::wstring(trial.sample()), .note = trial.pasted() ? L"Colar não vale. O teste mede a sua digitação." : L"", .alarm = true});
    page.push_back({.kind = Block::Kind::actions, .buttons = {{PanelAct::cancel_typing, L"Cancelar"}}, .after = true});
}

// Só mostra o que já foi contado. Nada aqui muda uma entrega ou abre o microfone.
void statistics(std::vector<Block>& page, const PanelFacts& all, const FiguresView& view) {
    const auto period = view.period;
    const auto& facts = all.figures;
    if (all.locked) {
        page.push_back({.kind = Block::Kind::empty, .title = L"Estatísticas indisponíveis", .detail = L"O arquivo continua na pasta, sem mudança."});
        return;
    }
    if (!facts.on) {
        // O disco ainda não respondeu.
        if (!facts.known) return;
        page.push_back({.kind = Block::Kind::empty, .title = L"As estatísticas estão desligadas", .detail = facts.shut ? L"Nada é contado. O arquivo de antes continua na pasta, mas o Enuncy não o entendeu." :
            facts.stored ? L"Nada novo é contado. Os números de antes continuam guardados e voltam a aparecer quando você ligar." : L"Nada é contado. Ligadas, elas somam as palavras que você ditar daqui para a frente.",
            .buttons = {{PanelAct::figures_on, L"Ligar estatísticas", Button::Look::primary}, {PanelAct::see_keeping, L"Ver Privacidade"}}});
        if (!facts.stored) what_is_kept(page);
        return;
    }
    if (!facts.numbers) {
        page.push_back({.kind = Block::Kind::banner, .title = L"O Enuncy não entendeu statistics.json", .detail = L"Nada foi alterado nele, e a contagem parou. O que você ditar agora não entra na conta.",
            .buttons = {{PanelAct::open_folder, L"Abrir a pasta"}, {PanelAct::read_again, L"Ler de novo"}, {PanelAct::ask_restart, L"Apagar e recomeçar", Button::Look::harsh}}, .alarm = true, .glyph = Glyph::lock, .below = true});
        page.push_back({.kind = Block::Kind::empty, .title = L"Estatísticas indisponíveis", .detail = L"O arquivo continua na pasta, sem mudança."});
        return;
    }
    // Enquanto a pessoa digita, nada aparece em cima do texto.
    if (facts.unsaved && !view.trial.open()) page.push_back({.kind = Block::Kind::banner, .title = L"Não deu para guardar", .detail = L"O disco recusou a gravação. Os números desta página valem até o Enuncy fechar.",
        .buttons = {{PanelAct::keep_again, L"Tentar de novo"}}, .alarm = true, .glyph = Glyph::warn});
    const auto& figures = *facts.numbers;
    const int today = facts.today;
    if (view.trial.stage() != Trial::Stage::none) return typing_test(page, figures, view.trial);
    if (!figures.total.words) {
        page.push_back({.kind = Block::Kind::empty, .title = L"Ainda sem números", .detail = L"A contagem começa no primeiro ditado confirmado."});
        page.push_back(typing_row(all, view.trial));
        return how_it_counts(page, all);
    }
    const auto learned_in = [&](const auto& when) { return all.words.list ? std::optional(static_cast<std::size_t>(std::ranges::count_if(all.words.list->list(), [&](const Term& term) { return term.learned && when(term.learned); }))) : std::nullopt; };
    if (view.prizes) return prizes(page, figures, today, learned_in([](int) { return true; }));
    page.push_back({.kind = Block::Kind::period, .title = L"Período", .segments = {{PanelAct::period_today, L"Hoje", period == Period::today}, {PanelAct::period_week, L"Semana", period == Period::week}, {PanelAct::period_total, L"Total", period == Period::total}},
        .group = PanelWindow::period_group});
    const auto years = period == Period::total ? years_in(figures, today) : std::vector<int>{};
    // O ano escolhido pode ter saído pelo prazo.
    const int year = std::ranges::find(years, view.year) == years.end() ? 0 : view.year;
    auto sum = period == Period::today ? figures.day(today) : period == Period::week ? figures.week(today) : figures.total;
    if (year) {
        sum = {};
        for (const auto& [week, part] : figures.weeks) if (year_of(week, today) == year) sum.words += part.words, sum.dictations += part.dictations, sum.speech_ms += part.speech_ms, sum.effort_ms += part.effort_ms;
    }
    auto when = std::wstring(sum.words == 1 ? L"palavra " : L"palavras ");
    if (period == Period::today) when += L"hoje.";
    else if (period == Period::week) when += L"nesta semana.";
    else if (year) when += L"em " + std::to_wstring(year) + L".";
    else {
        const auto since = dated(figures.since, today);
        when += L"desde " + since.substr(since.find(L"de ") + 3) + L".";
    }
    if (const auto size = alike(sum.words); !size.empty()) when += L" " + size + L", em comparação aproximada.";
    page.push_back({.kind = Block::Kind::big, .title = thousands(sum.words), .detail = std::move(when)});
    if (!years.empty()) {
        page.push_back({.kind = Block::Kind::years, .title = L"Período do desenho", .day = year, .years = {0}});
        page.back().years.insert(page.back().years.end(), years.begin(), years.end());
    }
    page.push_back(period == Period::today ? hours_chart(figures, today) : period == Period::week ? week_chart(figures, today) : year ? year_chart(figures, today, year) : total_chart(figures, today));
    if (!year) page.back().years = years;

    Block numbers{.kind = Block::Kind::metrics, .pairs = {{span_name(sum.speech_ms), L"falando"}}};
    if (const auto speed = pace(sum.words, sum.speech_ms)) numbers.pairs.push_back({thousands(*speed), *speed == 1 ? L"palavra por minuto" : L"palavras por minuto"});
    numbers.pairs.push_back({thousands(sum.dictations), sum.dictations == 1 ? L"ditado" : L"ditados"});
    if (const auto learned = learned_in([&](int day) { return year ? date_of(day).year == year : period == Period::total || (period == Period::today ? day == today : week_of(day) == week_of(today)); }))
        numbers.pairs.push_back({thousands(*learned), *learned == 1 ? L"termo aprendido" : L"termos aprendidos"});
    // Sem palavras no período não há o que comparar.
    const auto saved = sum.words ? saved_ms(sum, figures.typing.value) : std::nullopt;
    if (gains(saved)) numbers.pairs.push_back({spared(*saved), L"poupados, em estimativa"});
    page.push_back(std::move(numbers));
    if (gains(saved)) page.push_back(paragraph(L"O tempo poupado compara os seus ditados com o tempo de digitar as mesmas palavras, na velocidade do seu teste. É uma estimativa."));
    else if (saved) page.push_back({.kind = Block::Kind::no_gain, .title = L"Ainda sem tempo poupado", .detail = L"Pela estimativa, digitar essas palavras teria levado o mesmo tempo que ditar, ou menos."});
    page.push_back(typing_row(all, view.trial));

    page.push_back(heading(L"Recordes"));
    Block records{.kind = Block::Kind::records};
    const auto record = [&](const wchar_t* name, const Best& best, const std::wstring& value, const wchar_t* before = L"") { if (best.day) records.rows.push_back({name, value, before + dated(best.day, today)}); };
    record(L"Maior ditado", figures.longest, word_count(figures.longest.value));
    record(L"Maior velocidade", figures.fastest, many(figures.fastest.value, L" palavra por minuto", L" palavras por minuto"));
    record(L"Melhor dia", figures.busiest, word_count(figures.busiest.value));
    record(L"Dias seguidos", figures.steady, many(figures.steady.value, L" dia", L" dias"), L"até ");
    page.push_back(std::move(records));

    page.push_back(heading(L"Marcos"));
    const auto marks = word_prizes(figures, today);
    Block near_ones{.kind = Block::Kind::marks};
    const auto next = std::ranges::find(marks, PanelPrize::State::next, &PanelPrize::state);
    const auto named = [](PanelPrize one) { one.title += one.glyph == Glyph::shelf ? L" de palavras" : L" palavras"; return one; };
    if (next != marks.begin()) {
        near_ones.prizes.push_back(named(*(next - 1)));
        near_ones.prizes.back().note = L"Último marco" + (near_ones.prizes.back().note.empty() ? L"" : L", em " + near_ones.prizes.back().note);
    }
    if (next != marks.end()) near_ones.prizes.push_back(named(*next));
    page.push_back(std::move(near_ones));
    const auto firsts = first_prizes(figures, today, learned_in([](int) { return true; }));
    page.push_back({.kind = Block::Kind::actions, .buttons = {{PanelAct::see_prizes, L"Ver conquistas, " + got_of(marks, firsts)}}});
    how_it_counts(page, all);
}
} // namespace

Note prize_note(const Prize& prize, std::uint64_t words, std::uint64_t today) {
    const auto note = [](Glyph glyph, std::wstring title, std::wstring detail) { return Note{.glyph = glyph, .title = std::move(title), .detail = std::move(detail), .fine = true}; };
    switch (prize.mark) {
    case Mark::million: return note(Glyph::medal, L"Um milhão de palavras", L"Cerca de dez romances");
    case Mark::thousand: return note(Glyph::medal, L"Primeiro dia com mil palavras", word_count(today) + L" hoje");
    case Mark::terms: return note(Glyph::medal, L"Cem termos aprendidos", L"Todos estão no seu dicionário");
    case Mark::streak: return note(Glyph::calendar, L"Sete dias seguidos", L"Você ditou em todos eles");
    case Mark::first: return note(Glyph::medal, L"Seu primeiro ditado", many(words, L" palavra contada", L" palavras contadas"));
    case Mark::hour: return note(Glyph::medal, L"Primeira hora poupada", L"Em estimativa, pelo seu teste de digitação");
    case Mark::total: return note(Glyph::flag, word_count(prize.value) + L" no total", alike(prize.value));
    case Mark::day: return note(Glyph::flag, word_count(prize.value) + L" hoje", alike(prize.value));
    case Mark::record: break;
    }
    return note(Glyph::star, L"Novo recorde do dia", word_count(prize.value) + L". O anterior era " + thousands(prize.before));
}

std::wstring fold_text(std::wstring_view text) {
    std::wstring plain(text);
    for (auto& c : plain) c = fold_letter(c);
    return plain;
}
std::wstring size_text(std::uint64_t bytes) { return size_name(bytes); }
PanelQuestion wipe_question(PanelAct act, const PrivacyFacts& facts) {
    const int which = static_cast<int>(act) - static_cast<int>(PanelAct::ask_history);
    if (which >= 0 && which < static_cast<int>(keep_count)) {
        // Com a chave ligada, a pessoa precisa saber que a conta recomeça.
        if (static_cast<Keep>(which) == Keep::statistics) return {L"Apagar as estatísticas?", {{std::wstring(L"Saem o total, os recordes, os marcos e o resultado do teste de digitação. ") +
            (facts.on[which] ? L"A chave continua ligada, e a conta recomeça do zero no próximo ditado. " : L"") + L"Não há como desfazer."}}, L"Apagar", PanelAct::wipe_statistics};
        constexpr const wchar_t* titles[]{L"Apagar o histórico?", L"Apagar os rascunhos guardados?", L"Apagar o ditado guardado?", L"Apagar os nomes aprendidos?"};
        return {titles[which], {{static_cast<Keep>(which) == Keep::learning ? L"Os termos que você escreveu ficam. Não há como desfazer." : L"Não há como desfazer."}}, L"Apagar", static_cast<PanelAct>(static_cast<int>(PanelAct::wipe_history) + which)};
    }
    PanelQuestion all{L"Apagar tudo o que ficou no disco?", {{L"Não há como desfazer. Saem:"}}, L"Apagar tudo", PanelAct::wipe_all};
    const auto& [past, drafts, recovery, learning, numbers] = facts.stock;
    if (past.items) all.lines.push_back({L"o histórico, com " + items_name(Keep::history, past.items), true});
    std::wstring open;
    if (drafts.items) open = many(drafts.items, L" rascunho guardado", L" rascunhos guardados");
    if (recovery.items) open += (open.empty() ? L"" : L" e ") + many(recovery.items, L" ditado de recuperação", L" ditados de recuperação");
    if (!open.empty()) all.lines.push_back({open, true});
    if (const auto shut = past.shut + drafts.shut + recovery.shut + learning.shut) all.lines.push_back({many(shut, L" arquivo que não abre nesta conta", L" arquivos que não abrem nesta conta"), true});
    if (facts.terms) all.lines.push_back({L"o dicionário inteiro, com " + many(facts.terms, L" termo", L" termos"), true});
    if (facts.sizes.contains(Store::lessons)) all.lines.push_back({L"a contagem das suas correções", true});
    if (numbers.bytes) all.lines.push_back({numbers.shut ? std::wstring(L"o arquivo das estatísticas, que o Enuncy não entendeu") : L"as estatísticas, com " + items_name(Keep::statistics, numbers.items), true});
    all.lines.push_back({L"As preferências, as frases de comando e os destinos ficam. As chaves desta página não mudam."});
    return all;
}

const wchar_t* page_name(PanelPage page) {
    switch (page) {
    case PanelPage::general: return L"Geral";
    case PanelPage::review: return L"Transcrição e revisão";
    case PanelPage::audio: return L"Áudio e atalhos";
    case PanelPage::look: return L"Aparência e sons";
    case PanelPage::power: return L"Desempenho";
    case PanelPage::voice: return L"Comandos de voz";
    case PanelPage::words: return L"Dicionário";
    case PanelPage::places: return L"Destinos";
    case PanelPage::history: return L"Histórico";
    case PanelPage::figures: return L"Estatísticas";
    case PanelPage::privacy: return L"Privacidade";
    default: return L"Importar e exportar";
    }
}
bool locked_page(PanelPage page, const PanelFacts& facts) {
    // Em Importar e exportar, cada item diz o que não foi entendido.
    if (page == PanelPage::transfer) return false;
    return page == PanelPage::look ? facts.look.locked : page == PanelPage::voice ? facts.voice.locked : page == PanelPage::words ? facts.words.locked : page == PanelPage::places ? facts.places.locked : facts.locked;
}

std::vector<PanelBlock> compose_page(PanelPage page, const PanelFacts& facts, const PastView& view, const WordsView& words, const FiguresView& figures) {
    std::vector<Block> list;
    if (locked_page(page, facts))
        list.push_back({.kind = Block::Kind::banner, .title = std::wstring(L"O Enuncy não entendeu ") + (page == PanelPage::look ? L"editor.json" : page == PanelPage::voice ? L"commands.json" : page == PanelPage::words ? L"dictionary.json" : page == PanelPage::places ? L"profiles.json" : L"settings.json"), .detail = L"Nada foi alterado nele. Esta página mostra os padrões e fica bloqueada até o arquivo ser corrigido.",
            .buttons = {{PanelAct::open_folder, L"Abrir a pasta"}, {PanelAct::read_again, L"Ler de novo"}}, .alarm = true, .glyph = Glyph::lock});
    if (facts.failed)
        list.push_back({.kind = Block::Kind::banner, .title = L"Não deu para guardar", .detail = L"O disco recusou a gravação. A mudança vale até o Enuncy fechar.",
            .buttons = {{PanelAct::save_again, L"Tentar de novo"}}, .alarm = true, .glyph = Glyph::warn});
    // Com as estatísticas ligadas, a página delas não tem nada para mudar.
    if (facts.dictating && !(page == PanelPage::figures && facts.figures.on))
        // Suspender é o único controle daqui que mexe no ditado aberto.
        list.push_back({.kind = Block::Kind::banner, .title = L"Há um ditado em curso", .detail = page == PanelPage::general ?
            L"O que você mudar aqui vale a partir da próxima fala. Só suspender os atalhos fecha este ditado, que fica guardado nos rascunhos." :
            page == PanelPage::figures ? L"Ligadas agora, as estatísticas contam a partir do próximo ditado." :
            page == PanelPage::places ? L"O que você mudar aqui já vale para a próxima confirmação." :
            page == PanelPage::words || page == PanelPage::history || page == PanelPage::privacy ? L"O que você mudar aqui já vale para este ditado." : L"O que você mudar aqui vale a partir da próxima fala.", .glyph = Glyph::mic});
    constexpr void (*compose[])(std::vector<Block>&, const PanelFacts&){general, review, audio, looks, power, voice, nullptr, places, nullptr, nullptr, privacy, transfer};
    static_assert(std::size(compose) == panel_pages);
    if (page == PanelPage::history) past(list, facts, view);
    else if (page == PanelPage::words) dictionary(list, facts, words);
    else if (page == PanelPage::figures) statistics(list, facts, figures);
    else compose[static_cast<int>(page)](list, facts);
    return list;
}

// ---------- leitor de tela ----------

using Kind = PanelWindow::Kind;
class PanelRoot : public IRawElementProviderSimple, public IRawElementProviderFragment, public IRawElementProviderFragmentRoot {
public:
    explicit PanelRoot(PanelWindow* owner) : owner_(owner), window_(owner->window_) {}
    PanelWindow* owner() const { return owner_; }
    void detach() { owner_ = nullptr; }
    HRESULT give(int id, IRawElementProviderFragment** value);
    HRESULT beside(int id, int parent, int by, IRawElementProviderFragment** value);
    HRESULT simple(int id, IRawElementProviderSimple** value) {
        ComPtr<IRawElementProviderFragment> made;
        *value = nullptr;
        const auto result = give(id, &made);
        return made ? made->QueryInterface(IID_PPV_ARGS(value)) : result;
    }
    void raise(int id, EVENTID event) {
        ComPtr<IRawElementProviderSimple> element;
        if (UiaClientsAreListening() && SUCCEEDED(simple(id, &element)) && element) UiaRaiseAutomationEvent(element.Get(), event);
    }
    void changed(int id, PROPERTYID property, int before, int after) {
        VARIANT from{}, to{};
        from.vt = to.vt = VT_I4;
        from.lVal = before;
        to.lVal = after;
        ComPtr<IRawElementProviderSimple> element;
        if (UiaClientsAreListening() && SUCCEEDED(simple(id, &element)) && element) UiaRaiseAutomationPropertyChangedEvent(element.Get(), property, from, to);
    }
    void slid(int id, double before, double after) {
        VARIANT from{}, to{};
        from.vt = to.vt = VT_R8;
        from.dblVal = before;
        to.dblVal = after;
        ComPtr<IRawElementProviderSimple> element;
        if (UiaClientsAreListening() && SUCCEEDED(simple(id, &element)) && element) UiaRaiseAutomationPropertyChangedEvent(element.Get(), UIA_RangeValueValuePropertyId, from, to);
    }
    void tell(const std::wstring& text) {
        if (!UiaClientsAreListening()) return;
        const auto said = SysAllocString(text.c_str()), activity = SysAllocString(L"Enuncy.Paineis");
        UiaRaiseNotificationEvent(this, NotificationKind_Other, NotificationProcessing_MostRecent, said, activity);
        SysFreeString(said);
        SysFreeString(activity);
    }
    // A página é outra, ou ganhou e perdeu controles.
    void renewed() {
        int id[]{UiaAppendRuntimeId, 1};
        if (UiaClientsAreListening()) UiaRaiseStructureChangedEvent(this, StructureChangeType_ChildrenInvalidated, id, 2);
    }

    ULONG STDMETHODCALLTYPE AddRef() override { return InterlockedIncrement(&count_); }
    ULONG STDMETHODCALLTYPE Release() override {
        const auto left = InterlockedDecrement(&count_);
        if (!left) delete this;
        return left;
    }
    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID id, void** out) override {
        *out = nullptr;
        if (id == __uuidof(IUnknown) || id == __uuidof(IRawElementProviderSimple)) *out = static_cast<IRawElementProviderSimple*>(this);
        else if (id == __uuidof(IRawElementProviderFragment)) *out = static_cast<IRawElementProviderFragment*>(this);
        else if (id == __uuidof(IRawElementProviderFragmentRoot)) *out = static_cast<IRawElementProviderFragmentRoot*>(this);
        else return E_NOINTERFACE;
        AddRef();
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE get_ProviderOptions(ProviderOptions* value) override {
        *value = static_cast<ProviderOptions>(ProviderOptions_ServerSideProvider | ProviderOptions_UseComThreading);
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE GetPatternProvider(PATTERNID, IUnknown** value) override { *value = nullptr; return S_OK; }
    HRESULT STDMETHODCALLTYPE GetPropertyValue(PROPERTYID id, VARIANT* value) override {
        VariantInit(value);
        if (id == UIA_NamePropertyId) { value->vt = VT_BSTR; value->bstrVal = SysAllocString(L"Painéis do Enuncy"); }
        if (id == UIA_ControlTypePropertyId) { value->vt = VT_I4; value->lVal = UIA_WindowControlTypeId; }
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE get_HostRawElementProvider(IRawElementProviderSimple** value) override { return UiaHostProviderFromHwnd(window_, value); }
    HRESULT STDMETHODCALLTYPE Navigate(NavigateDirection direction, IRawElementProviderFragment** value) override {
        *value = nullptr;
        if (!owner_) return UIA_E_ELEMENTNOTAVAILABLE;
        const auto ids = owner_->children(PanelWindow::nothing);
        if (ids.empty()) return S_OK;
        if (direction == NavigateDirection_FirstChild) return give(ids.front(), value);
        if (direction == NavigateDirection_LastChild) return give(ids.back(), value);
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE GetRuntimeId(SAFEARRAY** value) override { *value = nullptr; return S_OK; }
    HRESULT STDMETHODCALLTYPE get_BoundingRectangle(UiaRect* value) override { *value = {}; return S_OK; }
    HRESULT STDMETHODCALLTYPE GetEmbeddedFragmentRoots(SAFEARRAY** value) override { *value = nullptr; return S_OK; }
    HRESULT STDMETHODCALLTYPE SetFocus() override { return S_OK; }
    HRESULT STDMETHODCALLTYPE get_FragmentRoot(IRawElementProviderFragmentRoot** value) override { *value = this; AddRef(); return S_OK; }
    HRESULT STDMETHODCALLTYPE ElementProviderFromPoint(double x, double y, IRawElementProviderFragment** value) override {
        *value = nullptr;
        if (!owner_) return UIA_E_ELEMENTNOTAVAILABLE;
        POINT p{static_cast<LONG>(x), static_cast<LONG>(y)};
        ScreenToClient(window_, &p);
        if (const int id = owner_->hit(p.x / owner_->unit(), p.y / owner_->unit())) return give(id, value);
        *value = this;
        AddRef();
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE GetFocus(IRawElementProviderFragment** value) override {
        *value = nullptr;
        if (!owner_ || ::GetFocus() != window_) return S_OK;
        return give(owner_->focused(), value);
    }

private:
    virtual ~PanelRoot() = default;
    LONG count_ = 1;
    PanelWindow* owner_;
    HWND window_;
};

class PanelElement : public IRawElementProviderSimple, public IRawElementProviderFragment, public IInvokeProvider, public IToggleProvider, public IValueProvider,
                     public IExpandCollapseProvider, public ISelectionProvider, public ISelectionItemProvider, public IScrollItemProvider, public IRangeValueProvider {
public:
    PanelElement(PanelRoot* root, int id, Kind kind, int parent) : root_(root), id_(id), kind_(kind), parent_(parent) { root_->AddRef(); }
    ULONG STDMETHODCALLTYPE AddRef() override { return InterlockedIncrement(&count_); }
    ULONG STDMETHODCALLTYPE Release() override {
        const auto left = InterlockedDecrement(&count_);
        if (!left) delete this;
        return left;
    }
    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID id, void** out) override {
        *out = nullptr;
        if (id == __uuidof(IUnknown) || id == __uuidof(IRawElementProviderSimple)) *out = static_cast<IRawElementProviderSimple*>(this);
        else if (id == __uuidof(IRawElementProviderFragment)) *out = static_cast<IRawElementProviderFragment*>(this);
        else if (id == __uuidof(IInvokeProvider)) *out = static_cast<IInvokeProvider*>(this);
        else if (id == __uuidof(IToggleProvider)) *out = static_cast<IToggleProvider*>(this);
        else if (id == __uuidof(IValueProvider)) *out = static_cast<IValueProvider*>(this);
        else if (id == __uuidof(IRangeValueProvider)) *out = static_cast<IRangeValueProvider*>(this);
        else if (id == __uuidof(IExpandCollapseProvider)) *out = static_cast<IExpandCollapseProvider*>(this);
        else if (id == __uuidof(ISelectionProvider)) *out = static_cast<ISelectionProvider*>(this);
        else if (id == __uuidof(ISelectionItemProvider)) *out = static_cast<ISelectionItemProvider*>(this);
        else if (id == __uuidof(IScrollItemProvider)) *out = static_cast<IScrollItemProvider*>(this);
        else return E_NOINTERFACE;
        AddRef();
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE get_ProviderOptions(ProviderOptions* value) override {
        *value = static_cast<ProviderOptions>(ProviderOptions_ServerSideProvider | ProviderOptions_UseComThreading);
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE GetPatternProvider(PATTERNID pattern, IUnknown** value) override {
        *value = nullptr;
        const auto is = [&](std::initializer_list<Kind> kinds) { return std::find(kinds.begin(), kinds.end(), kind_) != kinds.end(); };
        if (pattern == UIA_InvokePatternId && is({Kind::button, Kind::drawer})) *value = static_cast<IInvokeProvider*>(this);
        if (pattern == UIA_TogglePatternId && is({Kind::toggle, Kind::press})) *value = static_cast<IToggleProvider*>(this);
        if (pattern == UIA_ValuePatternId && is({Kind::pages, Kind::field})) *value = static_cast<IValueProvider*>(this);
        if (pattern == UIA_RangeValuePatternId && is({Kind::progress, Kind::slider})) *value = static_cast<IRangeValueProvider*>(this);
        if (pattern == UIA_ExpandCollapsePatternId && is({Kind::pages, Kind::drawer})) *value = static_cast<IExpandCollapseProvider*>(this);
        if (pattern == UIA_SelectionPatternId && is({Kind::tabs, Kind::pages, Kind::group})) *value = static_cast<ISelectionProvider*>(this);
        if (pattern == UIA_SelectionItemPatternId && is({Kind::tab, Kind::choice, Kind::radio})) *value = static_cast<ISelectionItemProvider*>(this);
        if (pattern == UIA_ScrollItemPatternId && !is({Kind::tabs, Kind::tab, Kind::pages, Kind::choice})) *value = static_cast<IScrollItemProvider*>(this);
        if (*value) AddRef();
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE GetPropertyValue(PROPERTYID id, VARIANT* value) override;
    HRESULT STDMETHODCALLTYPE get_HostRawElementProvider(IRawElementProviderSimple** value) override { *value = nullptr; return S_OK; }
    HRESULT STDMETHODCALLTYPE Navigate(NavigateDirection direction, IRawElementProviderFragment** value) override {
        *value = nullptr;
        if (!alive()) return UIA_E_ELEMENTNOTAVAILABLE;
        if (direction == NavigateDirection_Parent) {
            if (parent_) return root_->give(parent_, value);
            *value = root_;
            root_->AddRef();
            return S_OK;
        }
        if (direction == NavigateDirection_FirstChild || direction == NavigateDirection_LastChild) {
            const auto ids = root_->owner()->children(id_);
            return ids.empty() ? S_OK : root_->give(direction == NavigateDirection_LastChild ? ids.back() : ids.front(), value);
        }
        return root_->beside(id_, parent_, direction == NavigateDirection_NextSibling ? 1 : -1, value);
    }
    HRESULT STDMETHODCALLTYPE GetRuntimeId(SAFEARRAY** value) override {
        const int parts[]{UiaAppendRuntimeId, id_};
        *value = SafeArrayCreateVector(VT_I4, 0, 2);
        for (LONG i = 0; *value && i < 2; ++i) SafeArrayPutElement(*value, &i, const_cast<int*>(&parts[i]));
        return *value ? S_OK : E_OUTOFMEMORY;
    }
    HRESULT STDMETHODCALLTYPE get_BoundingRectangle(UiaRect* value) override {
        *value = {};
        if (!alive()) return UIA_E_ELEMENTNOTAVAILABLE;
        const auto* owner = root_->owner();
        const auto box = owner->view(id_);
        const float s = owner->unit();
        POINT corner{};
        ClientToScreen(owner->window(), &corner);
        *value = {corner.x + box.x * s, corner.y + box.y * s, box.w * s, box.h * s};
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE GetEmbeddedFragmentRoots(SAFEARRAY** value) override { *value = nullptr; return S_OK; }
    HRESULT STDMETHODCALLTYPE SetFocus() override {
        if (!alive()) return UIA_E_ELEMENTNOTAVAILABLE;
        auto* owner = root_->owner();
        if (kind_ == Kind::choice) owner->point(id_ - PanelWindow::choice0);
        else owner->focus(kind_ == Kind::tab ? static_cast<int>(PanelWindow::tabs) : id_);
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE get_FragmentRoot(IRawElementProviderFragmentRoot** value) override { *value = root_; root_->AddRef(); return S_OK; }

    // O leitor de tela não espera o resultado.
    HRESULT STDMETHODCALLTYPE Invoke() override { return post(); }
    HRESULT STDMETHODCALLTYPE Toggle() override { return post(); }
    HRESULT STDMETHODCALLTYPE get_ToggleState(ToggleState* value) override { *value = on() ? ToggleState_On : ToggleState_Off; return S_OK; }
    HRESULT STDMETHODCALLTYPE SetValue(LPCWSTR value) override {
        auto* owner = root_->owner();
        if (!owner) return UIA_E_ELEMENTNOTAVAILABLE;
        // Com uma pergunta aberta, só ela responde.
        if (owner->question_) return UIA_E_ELEMENTNOTENABLED;
        if (kind_ == Kind::field) {
            if (!alive()) return UIA_E_ELEMENTNOTAVAILABLE;
            // O texto inteiro de uma vez não é digitação.
            if (id_ == PanelWindow::copy_field) { owner->refuse_paste(); return UIA_E_INVALIDOPERATION; }
            if (!value || wcslen(value) > PanelWindow::longest(id_)) return E_INVALIDARG;
            owner->write(id_, value);
            return S_OK;
        }
        const auto items = owner->items(id_);
        for (std::size_t i = 0; value && i < items.size(); ++i) if (items[i].text == value) {
            if (!items[i].enabled) return UIA_E_ELEMENTNOTENABLED;
            if (id_ == PanelWindow::pages) owner->go(static_cast<int>(i));
            else if (!items[i].on) owner->take(id_, items[i]);
            return S_OK;
        }
        return E_INVALIDARG;
    }
    HRESULT STDMETHODCALLTYPE get_Value(BSTR* value) override {
        const auto* owner = root_->owner();
        *value = nullptr;
        if (!owner) return UIA_E_ELEMENTNOTAVAILABLE;
        if (kind_ == Kind::field) *value = SysAllocString(owner->written(id_).c_str());
        else for (const auto& one : owner->items(id_)) if (one.on) { *value = SysAllocString(one.text.c_str()); break; }
        return S_OK;
    }
    // Vale para as páginas, que aceitam um nome, e para a barra, que só mostra.
    HRESULT STDMETHODCALLTYPE get_IsReadOnly(BOOL* value) override { *value = kind_ == Kind::progress; return S_OK; }
    HRESULT STDMETHODCALLTYPE SetValue(double value) override {
        if (!alive()) return UIA_E_ELEMENTNOTAVAILABLE;
        if (kind_ != Kind::slider) return UIA_E_INVALIDOPERATION;
        if (!root_->owner()->node(id_)->enabled) return UIA_E_ELEMENTNOTENABLED;
        if (!(value >= opacity_least && value <= opacity_most)) return E_INVALIDARG;
        PostMessageW(root_->owner()->window(), slid, static_cast<WPARAM>(std::lround(value)), 0);
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE get_Value(double* value) override {
        const auto* found = root_->owner() ? root_->owner()->node(id_) : nullptr;
        *value = found ? found->percent : 0;
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE get_Maximum(double* value) override { *value = 100; return S_OK; }
    HRESULT STDMETHODCALLTYPE get_Minimum(double* value) override { *value = kind_ == Kind::slider ? opacity_least : 0; return S_OK; }
    HRESULT STDMETHODCALLTYPE get_LargeChange(double* value) override { *value = kind_ == Kind::slider ? 5 : 0; return S_OK; }
    HRESULT STDMETHODCALLTYPE get_SmallChange(double* value) override { *value = kind_ == Kind::slider ? 1 : 0; return S_OK; }
    HRESULT STDMETHODCALLTYPE Expand() override { return unfold(true); }
    HRESULT STDMETHODCALLTYPE Collapse() override { return unfold(false); }
    HRESULT STDMETHODCALLTYPE get_ExpandCollapseState(ExpandCollapseState* value) override {
        *value = opened() ? ExpandCollapseState_Expanded : ExpandCollapseState_Collapsed;
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE GetSelection(SAFEARRAY** value) override {
        *value = nullptr;
        auto* owner = root_->owner();
        if (!owner) return UIA_E_ELEMENTNOTAVAILABLE;
        int id = PanelWindow::nothing;
        if (kind_ == Kind::tabs) id = PanelWindow::tab0 + owner->page_;
        else if (kind_ == Kind::pages) {
            const auto items = owner->items(id_);
            const auto at = std::ranges::find(items, true, &PanelWindow::Item::on);
            id = owner->open_ == id_ && at != items.end() ? PanelWindow::choice0 + static_cast<int>(at - items.begin()) : 0;
        }
        else for (const auto& n : owner->nodes_) if (n.parent == id_ && n.on) id = n.id;
        ComPtr<IRawElementProviderSimple> chosen;
        if (id) root_->simple(id, &chosen);
        *value = SafeArrayCreateVector(VT_UNKNOWN, 0, chosen ? 1 : 0);
        LONG first = 0;
        if (*value && chosen) SafeArrayPutElement(*value, &first, chosen.Get());
        return *value ? S_OK : E_OUTOFMEMORY;
    }
    HRESULT STDMETHODCALLTYPE get_CanSelectMultiple(BOOL* value) override { *value = FALSE; return S_OK; }
    HRESULT STDMETHODCALLTYPE get_IsSelectionRequired(BOOL* value) override { *value = TRUE; return S_OK; }
    HRESULT STDMETHODCALLTYPE Select() override { return post(); }
    HRESULT STDMETHODCALLTYPE AddToSelection() override { return UIA_E_INVALIDOPERATION; }
    HRESULT STDMETHODCALLTYPE RemoveFromSelection() override { return UIA_E_INVALIDOPERATION; }
    HRESULT STDMETHODCALLTYPE get_IsSelected(BOOL* value) override { *value = on(); return S_OK; }
    HRESULT STDMETHODCALLTYPE get_SelectionContainer(IRawElementProviderSimple** value) override { return root_->simple(parent_, value); }
    HRESULT STDMETHODCALLTYPE ScrollIntoView() override {
        if (!alive()) return UIA_E_ELEMENTNOTAVAILABLE;
        auto* owner = root_->owner();
        if (owner->node(id_)->flow) owner->reveal(owner->view(id_));
        return S_OK;
    }

private:
    virtual ~PanelElement() { root_->Release(); }
    bool alive() const {
        const auto* owner = root_->owner();
        if (!owner) return false;
        if (kind_ == Kind::choice) return owner->open_ == parent_ && id_ - PanelWindow::choice0 < static_cast<int>(owner->items(parent_).size());
        if (kind_ == Kind::tab) return !owner->narrow_;
        const auto* found = owner->node(id_);
        return found && found->kind == kind_;
    }
    bool on() const {
        const auto* owner = root_->owner();
        if (!owner) return false;
        if (kind_ == Kind::tab) return id_ - PanelWindow::tab0 == owner->page_;
        if (kind_ == Kind::choice) {
            const auto items = owner->items(parent_);
            const auto at = static_cast<std::size_t>(id_ - PanelWindow::choice0);
            return at < items.size() && items[at].on;
        }
        const auto* found = owner->node(id_);
        return found && found->on;
    }
    // Uma opção que aparece na lista, mas não pode ser escolhida, diz que está desligada.
    bool offered() const {
        if (kind_ != Kind::choice || !root_->owner()) return true;
        const auto items = root_->owner()->items(parent_);
        const auto at = static_cast<std::size_t>(id_ - PanelWindow::choice0);
        return at >= items.size() || items[at].enabled;
    }
    HRESULT post() {
        if (!alive()) return UIA_E_ELEMENTNOTAVAILABLE;
        if (const auto* found = root_->owner()->node(id_); (found && !found->enabled) || !offered()) return UIA_E_ELEMENTNOTENABLED;
        PostMessageW(root_->owner()->window(), invoked, id_, 0);
        return S_OK;
    }
    HRESULT unfold(bool open) {
        if (!alive()) return UIA_E_ELEMENTNOTAVAILABLE;
        return opened() == open ? S_OK : post();
    }
    bool opened() const { return kind_ == Kind::drawer ? on() : root_->owner() && root_->owner()->open_ == id_; }
    LONG count_ = 1;
    PanelRoot* root_;
    int id_;
    Kind kind_;
    int parent_;
};

HRESULT PanelRoot::give(int id, IRawElementProviderFragment** value) {
    *value = nullptr;
    if (!owner_) return UIA_E_ELEMENTNOTAVAILABLE;
    if (!id) return S_OK;
    Kind kind = Kind::none;
    int parent = PanelWindow::nothing;
    if (id >= PanelWindow::choice0 && id < PanelWindow::text0) { if (owner_->open_) kind = Kind::choice; parent = owner_->open_; }
    else if (id >= PanelWindow::tab0 && id < PanelWindow::tab0 + panel_pages) { kind = Kind::tab; parent = PanelWindow::tabs; }
    else if (const auto* found = owner_->node(id)) { kind = found->kind; parent = found->parent; }
    if (kind == Kind::none) return UIA_E_ELEMENTNOTAVAILABLE;
    *value = new PanelElement(this, id, kind, parent);
    return S_OK;
}
HRESULT PanelRoot::beside(int id, int parent, int by, IRawElementProviderFragment** value) {
    *value = nullptr;
    if (!owner_) return UIA_E_ELEMENTNOTAVAILABLE;
    const auto ids = owner_->children(parent);
    const auto at = std::find(ids.begin(), ids.end(), id) - ids.begin() + by;
    return at >= 0 && at < static_cast<std::ptrdiff_t>(ids.size()) ? give(ids[at], value) : S_OK;
}
HRESULT PanelElement::GetPropertyValue(PROPERTYID id, VARIANT* value) {
    VariantInit(value);
    if (!alive()) return UIA_E_ELEMENTNOTAVAILABLE;
    const auto* owner = root_->owner();
    const auto* found = owner->node(id_);
    const auto flag = [&](bool on) { value->vt = VT_BOOL; value->boolVal = on ? VARIANT_TRUE : VARIANT_FALSE; };
    const auto number = [&](int n) { value->vt = VT_I4; value->lVal = n; };
    const auto text = [&](const std::wstring& t) { value->vt = VT_BSTR; value->bstrVal = SysAllocString(t.c_str()); };
    switch (id) {
    case UIA_NamePropertyId: text(owner->name(id_)); break;
    case UIA_ControlTypePropertyId:
        number(kind_ == Kind::tabs ? UIA_TabControlTypeId : kind_ == Kind::tab ? UIA_TabItemControlTypeId : kind_ == Kind::pages ? UIA_ComboBoxControlTypeId :
            kind_ == Kind::choice ? UIA_ListItemControlTypeId : kind_ == Kind::radio ? UIA_RadioButtonControlTypeId : kind_ == Kind::group ? UIA_GroupControlTypeId :
            kind_ == Kind::progress ? UIA_ProgressBarControlTypeId : kind_ == Kind::slider ? UIA_SliderControlTypeId : kind_ == Kind::image ? UIA_ImageControlTypeId : kind_ == Kind::bar ? UIA_DataItemControlTypeId : kind_ == Kind::field ? UIA_EditControlTypeId : kind_ == Kind::heading || kind_ == Kind::text ? UIA_TextControlTypeId : UIA_ButtonControlTypeId);
        break;
    // Como o Windows chama a chave de ligar e desligar.
    case UIA_LocalizedControlTypePropertyId: if (kind_ == Kind::toggle) text(L"chave"); if (kind_ == Kind::bar) text(L"barra"); break;
    case UIA_IsDialogPropertyId: flag(id_ == PanelWindow::question); break;
    case UIA_HelpTextPropertyId: if (found && !found->help.empty()) text(found->help); break;
    case UIA_HeadingLevelPropertyId: if (kind_ == Kind::heading) number(id_ == PanelWindow::title ? HeadingLevel1 : HeadingLevel2); break;
    case UIA_IsEnabledPropertyId: flag((!found || found->enabled) && offered()); break;
    case UIA_IsKeyboardFocusablePropertyId:
        flag(kind_ == Kind::tab || kind_ == Kind::choice || ((kind_ == Kind::pages || kind_ == Kind::radio || kind_ == Kind::toggle || kind_ == Kind::button || kind_ == Kind::slider || kind_ == Kind::press || kind_ == Kind::field || kind_ == Kind::drawer || kind_ == Kind::bar) && found && found->enabled));
        break;
    case UIA_HasKeyboardFocusPropertyId: flag(owner->focused() == id_ && ::GetFocus() == owner->window()); break;
    case UIA_IsOffscreenPropertyId: {
        if (kind_ == Kind::choice || kind_ == Kind::tabs) break;
        const auto box = owner->view(id_), seen = owner->viewport();
        if (!found && kind_ != Kind::tab) break;
        if (kind_ == Kind::tab) flag(box.y + box.h <= bar || box.y >= owner->height_);
        else if (found->flow) flag(box.y + box.h <= seen.y || box.y >= seen.y + seen.h);
        break;
    }
    case UIA_PositionInSetPropertyId: case UIA_SizeOfSetPropertyId:
        if (kind_ == Kind::tab || kind_ == Kind::choice || kind_ == Kind::radio || kind_ == Kind::bar) {
            const auto ids = owner->children(parent_);
            number(id == UIA_SizeOfSetPropertyId ? static_cast<int>(ids.size()) : static_cast<int>(std::find(ids.begin(), ids.end(), id_) - ids.begin()) + 1);
        }
        break;
    default: break;
    }
    return S_OK;
}

// ---------- janela ----------

bool PanelWindow::open(PanelPage page, const PanelFacts& facts, Theme theme, const Options& options) {
    if (window_) {
        show(facts);
        this->theme(theme);
        go(page);
        if (IsIconic(window_)) ShowWindow(window_, SW_RESTORE);
        options_.raise(window_);
        return true;
    }
    options_ = options;
    theme_ = theme;
    facts_ = facts;
    page_ = static_cast<int>(page);
    at_ = tabs;
    motion_ = options_.motion() && !facts_.look.look.still;
    WNDCLASSW type{};
    type.lpfnWndProc = route;
    type.style = CS_DBLCLKS;
    type.hInstance = GetModuleHandleW(nullptr);
    type.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    // O ícone do programa, na barra de tarefas e no Alt+Tab.
    type.hIcon = LoadIconW(type.hInstance, MAKEINTRESOURCEW(1));
    type.lpszClassName = window_class;
    RegisterClassW(&type);
    MONITORINFO info{sizeof(info), {}, {}, 0};
    POINT mouse{};
    GetCursorPos(&mouse);
    const auto monitor = MonitorFromPoint(mouse, MONITOR_DEFAULTTOPRIMARY);
    GetMonitorInfoW(monitor, &info);
    UINT across = 96;
    dpi_ = options.dpi;
    if (!dpi_) { GetDpiForMonitor(monitor, MDT_EFFECTIVE_DPI, &dpi_, &across); if (!dpi_) dpi_ = 96; }
    const auto& work = info.rcWork;
    // Só nas imagens a janela pode passar da tela. Assim as medidas não dependem do computador.
    const int most_w = options.screen ? work.right - work.left : 8000, most_h = options.screen ? work.bottom - work.top : 8000;
    const int w = std::min<int>(MulDiv(options.size.cx, dpi_, 96), most_w), h = std::min<int>(MulDiv(options.size.cy, dpi_, 96), most_h);
    // Com barra de título de verdade, o Narrador fala nas setas. A parte dela é desenhada aqui.
    constexpr DWORD style = WS_CAPTION | WS_SYSMENU | WS_THICKFRAME | WS_MINIMIZEBOX | WS_MAXIMIZEBOX;
    if (!CreateWindowExW(options.screen ? WS_EX_NOREDIRECTIONBITMAP : 0, window_class, L"Painéis do Enuncy", style, work.left + std::max(0, int(work.right - work.left - w) / 2),
            work.top + std::max(0, int(work.bottom - work.top - h) / 2), w, h, nullptr, nullptr, type.hInstance, this)) return false;
    const MARGINS frame{0, 0, 1, 0};
    DwmExtendFrameIntoClientArea(window_, &frame);
    // A primeira medida do Windows ainda conta com a barra de título dele.
    // Ele também corta o tamanho pela tela antes de a janela poder dizer o máximo dela, então o tamanho vai de novo.
    SetWindowPos(window_, nullptr, 0, 0, w, h, SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE | SWP_FRAMECHANGED);
    root_ = new PanelRoot(this);
    blocks_ = compose_page(page, facts_);
    recolor();
    arrange(Way::direct);
    if (options.screen && !surface_.create(window_)) { close(); return false; }
    if (options.screen) {
        ShowWindow(window_, SW_SHOWNORMAL);
        options_.raise(window_);
        SetFocus(window_);
        UpdateWindow(window_);
    }
    return true;
}

void PanelWindow::close() {
    if (!window_) return;
    leave_word();
    if (GetCapture() == window_) ReleaseCapture();
    if (moving_) KillTimer(window_, frame_timer);
    KillTimer(window_, typing_timer);
    moving_ = false;
    if (root_) {
        root_->detach();
        UiaReturnRawElementProvider(window_, 0, 0, nullptr);
        UiaDisconnectProvider(root_);
    }
    DestroyWindow(window_);
    surface_.drop();
    if (root_) std::exchange(root_, nullptr)->Release();
    std::vector<Node>().swap(nodes_);
    std::vector<Mark>().swap(marks_);
    std::vector<PanelBlock>().swap(blocks_);
    std::vector<Slot>().swap(slots_);
    numbers_.clear();
    wipe_typing();
    empty_field();
    past_ = {};
    words_ = {};
    // O próximo teste continua usando outro texto.
    shown_.trial.leave();
    shown_ = {.trial = shown_.trial};
    bar_ = nothing;
    question_.reset();
    ghosts_.clear();
    slides_.clear(), tall_.clear(), warm_.clear(), turns_.clear();
    zoom_.reset();
    plot_ = {};
    heading_ = {};
    last_menu_ = last_toast_ = last_question_ = {};
    lag_.set(0);
    entered_ = false;
    toned_ = -1e9;
    asked_from_ = nothing;
    dragging_ = false;
    offset_ = drift_ = mark_from_ = 0;
    open_ = over_ = pressed_ = switched_id_ = nothing;
    caption_ = 0;
    keyed_ = false;
    grab_.reset();
    toast_.reset();
    level_ = swing_ = 0;
    sliding_ = false;
    cue_.reset();
    mods_ = 0;
    saved_ = switched_ = paged_ = unfolded_ = asked_ = -1e9;
    if (closed) closed();
}

void PanelWindow::spare(Kit& kit) {
    // Nesta ordem, medida em F2.
    if (auto* screen = kit.screen()) screen->ClearResources(0);
    ComPtr<IDXGIDevice3> device;
    if (kit.dxgi() && SUCCEEDED(kit.dxgi()->QueryInterface(IID_PPV_ARGS(&device)))) device->Trim();
    HEAP_OPTIMIZE_RESOURCES_INFORMATION all{HEAP_OPTIMIZE_RESOURCES_CURRENT_VERSION, 0};
    HeapSetInformation(nullptr, HeapOptimizeResources, &all, sizeof(all));
}

double PanelWindow::now() const { return options_.time ? options_.time() : std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count(); }
float PanelWindow::progress(double start, double length) const { return motion_ && !whole_ ? static_cast<float>(std::clamp((now() - start) / length, 0., 1.)) : 1; }
void PanelWindow::animate() {
    if (!window_) return;
    const double time = now();
    // "Guardado" some sozinho mesmo sem animações.
    const bool wanted = options_.screen && (time - saved_ < 1.65 || (motion_ && ((facts_.audio.testing && page() == PanelPage::audio) || time - switched_ < .35 || time - paged_ < .5 || time - unfolded_ < .27 || time - asked_ < .35 || time - refused_ < .35 || stirring(time) || (cue_ && time - cued_ < cue_length(*cue_) + .1))));
    std::erase_if(ghosts_, [&](const Ghost& one) { return one.seen.resting(time); });
    std::erase_if(warm_, [&](const auto& one) { return one.second.resting(time) && one.second.goal() == 0; });
    if (zoom_ && zoom_->resting(time)) zoom_.reset();
    if (time - toned_ < .3 && tone_to_.back != palette_.back) {
        const float part = progress(toned_, .25);
        tone(part < 1 ? mixed(tone_from_, tone_to_, part) : tone_to_, part < 1 ? mixed(edge_from_, edge_to_, part) : edge_to_, part < 1 ? mixed(side_from_, side_to_, part) : side_to_);
    }
    if (wanted && !moving_) SetTimer(window_, frame_timer, 15, nullptr);
    if (!wanted && moving_) KillTimer(window_, frame_timer);
    moving_ = wanted;
    InvalidateRect(window_, nullptr, FALSE);
}

void PanelWindow::theme(Theme value) {
    if (theme_ == value) return;
    theme_ = value;
    if (window_) recolor();
}
void PanelWindow::recolor() {
    const auto next = options_.colors ? *options_.colors : choose_palette(theme_);
    const bool dark = GetRValue(next.back) < 128;
    tone_from_ = palette_, edge_from_ = edge_, side_from_ = side_;
    tone_to_ = next;
    edge_to_ = next.contrast ? next.ink : dark ? RGB(0x76, 0x7c, 0x85) : RGB(0x86, 0x8d, 0x97);
    side_to_ = next.contrast ? next.back : dark ? RGB(0x1a, 0x1c, 0x1f) : RGB(0xf5, 0xf6, 0xf8);
    // O alto contraste e a primeira vez valem na hora.
    if (motion_ && options_.screen && !blocks_.empty() && !nodes_.empty() && !next.contrast && !palette_.contrast && next.back != palette_.back) {
        toned_ = now();
        animate();
    } else {
        toned_ = -1e9;
        tone(tone_to_, edge_to_, side_to_);
    }
    const BOOL on = dark;
    DwmSetWindowAttribute(window_, DWMWA_USE_IMMERSIVE_DARK_MODE, &on, sizeof(on));
    InvalidateRect(window_, nullptr, FALSE);
}

void PanelWindow::tone(const Palette& palette, COLORREF edge, COLORREF side_color) { palette_ = palette, edge_ = edge, side_ = side_color; }

const PanelWindow::Node* PanelWindow::node(int id) const {
    const auto found = std::ranges::find(nodes_, id, &Node::id);
    return found == nodes_.end() ? nullptr : &*found;
}
std::wstring PanelWindow::name(int id) const {
    if (id >= choice0 && id < text0) {
        const auto list = items(open_);
        return id - choice0 < static_cast<int>(list.size()) ? list[id - choice0].text : L"";
    }
    if (id >= tab0 && id < tab0 + panel_pages) return page_name(static_cast<PanelPage>(id - tab0));
    const auto* found = node(id);
    return found ? found->name : L"";
}
std::vector<int> PanelWindow::children(int parent) const {
    std::vector<int> ids;
    if (parent == tabs || lists(parent)) {
        if (parent != tabs && open_ != parent) return ids;
        for (int i = 0; i < (parent == tabs ? panel_pages : static_cast<int>(items(parent).size())); ++i) ids.push_back((parent == tabs ? tab0 : choice0) + i);
    } else for (const auto& n : nodes_) if (n.parent == parent && (!question_ || n.above)) ids.push_back(n.id);
    return ids;
}

void PanelWindow::show(const PanelFacts& facts) {
    if (facts == facts_) return;
    const auto before = std::exchange(facts_, facts);
    if (!window_ || amending_) return;
    motion_ = options_.motion() && !facts_.look.look.still;
    if (facts_.voice.adding != before.voice.adding) {
        empty_field();
    }
    if (facts_.history.list != before.history.list) past_.sure_day.reset();
    if (facts_.words != before.words) follow_word();
    // Um ditado, ou o fim da contagem, encerra o teste de digitação.
    const bool interrupted = shown_.trial.open() && (facts_.dictating || facts_.look.listening);
    if (interrupted) wipe_typing(), shown_.trial.stop(Trial::Stopped::dictation);
    else if (!facts_.figures.on || !facts_.figures.numbers || facts_.locked) wipe_typing(), shown_.trial.leave();
    auto next = compose_page(page(), facts_, past_, words_, shown_);
    if (next == blocks_) return;
    const auto was_blocks = std::exchange(blocks_, std::move(next));
    const auto old = nodes_;
    arrange(shown_.trial.open() ? Way::direct : Way::flow);
    bool same = old.size() == nodes_.size();
    for (std::size_t i = 0; same && i < old.size(); ++i) same = old[i].id == nodes_[i].id;
    for (const auto& n : nodes_) {
        const auto was = std::ranges::find(old, n.id, &Node::id);
        if (was == old.end() || was->on == n.on) continue;
        if (n.kind == Kind::drawer) root_->changed(n.id, UIA_ExpandCollapseExpandCollapseStatePropertyId, was->on, n.on);
        if (n.kind == Kind::press) root_->changed(n.id, UIA_ToggleToggleStatePropertyId, was->on, n.on);
        if (n.kind == Kind::toggle) {
            switched_id_ = n.id;
            switched_ = now();
            root_->changed(n.id, UIA_ToggleToggleStatePropertyId, was->on, n.on);
        } else if (n.kind == Kind::radio && n.on) root_->raise(n.id, UIA_SelectionItem_ElementSelectedEventId);
    }
    if (!same) root_->renewed();
    if (open_ && !node(open_)) open_ = nothing;
    if (open_) pick_ = std::min(pick_, static_cast<int>(items(open_).size()) - 1);
    if (const auto* gone = slot(at_); gone && !node(at_) && page() == PanelPage::history) {
        left_row_ = 0;
        for (const auto& block : was_blocks) {
            if (block.kind == Block::Kind::entry && std::to_wstring(block.entry) == gone->name) break;
            if (block.kind == Block::Kind::day && gone->what == Slot::What::day && std::to_wstring(block.day) == gone->name) break;
            left_row_ += block.kind == Block::Kind::entry;
        }
    } else if (gone && !node(at_)) {
        const auto& phrases = before.voice.phrases;
        const auto& list = before.places.list;
        if (const auto said = std::ranges::find(phrases, gone->name, &Phrases::Written::text); gone->what == Slot::What::phrase && said != phrases.end()) left_say_ = static_cast<int>(said->say);
        left_row_ = static_cast<int>(std::ranges::find_if(list, [&](const PlaceFacts& one) { return one.name == gone->name && one.site == gone->site; }) - list.begin());
    }
    if (at_ == phrase_field && before.voice.adding >= 0) left_say_ = before.voice.adding;
    refocus();
    if (leaving_ && node(static_cast<int>(PanelAct::ask_history_text))) focus(static_cast<int>(PanelAct::ask_history_text), keyed_);
    if (page() == PanelPage::voice && facts_.voice.adding >= 0 && facts_.voice.adding != before.voice.adding) focus(phrase_field, keyed_);
    if (page() == PanelPage::transfer && facts_.transfer.stage != before.transfer.stage) {
        // O que mudou fica à vista, e o foco vai para a próxima escolha.
        scroll(length_);
        focus(static_cast<int>(facts_.transfer.stage == TransferFacts::Stage::preview ? facts_.transfer.replace ? PanelAct::replace_items : PanelAct::join_items :
            facts_.transfer.stage == TransferFacts::Stage::done ? PanelAct::leave_import : PanelAct::open_transfer), keyed_);
        if (!facts_.transfer.title.empty()) tell(facts_.transfer.title + L". " + facts_.transfer.told);
    }
    if (page() >= PanelPage::voice) {
        if (facts_.privacy.failed && !before.privacy.failed) tell(L"Não deu para guardar. O texto continua na memória até o Enuncy fechar.");
        if (facts_.failed && !before.failed) tell(L"Não deu para guardar. A mudança vale até o Enuncy fechar.");
        if (const auto &is = facts_.figures, &was = before.figures; page() == PanelPage::figures && is.on && was.on) {
            if (is.unsaved && !was.unsaved) tell(L"Não deu para guardar. Os números desta página valem até o Enuncy fechar.");
            if (!is.numbers && was.numbers) tell(L"O Enuncy não entendeu statistics.json. A contagem parou.");
        }
        if (interrupted && page() == PanelPage::figures) {
            // O aviso fica à vista.
            if (node(static_cast<int>(PanelAct::start_typing))) reveal(view(static_cast<int>(PanelAct::start_typing)));
            tell(L"Um ditado começou, e o teste foi cancelado.");
        }
        animate();
        return;
    }
    if (page() == PanelPage::audio) {
        const auto& was = before.audio;
        const auto& is = facts_.audio;
        if (is.capturing != was.capturing) mods_ = 0, last_down_ = 0;
        if (is.capturing >= 0 && is.capturing != was.capturing) tell(L"Aperte a nova tecla. Esc desiste.");
        else if (!is.refused.empty()) tell(is.refused);
        if (is.testing != was.testing) tell(is.testing ? L"Microfone aberto" : is.trouble == CaptureError::none ? L"Microfone fechado" : explain(is.trouble));
        else if (is.missing() && !was.missing()) tell(L"O aparelho escolhido sumiu. O microfone não abre.");
        if (!is.testing) level_ = swing_ = 0;
        animate();
        if (facts_.failed && !before.failed) tell(L"Não deu para guardar. A mudança vale até o Enuncy fechar.");
        return;
    }
    if (page() == PanelPage::look || page() == PanelPage::power) {
        if (before.look.look.opacity != facts_.look.look.opacity && node(opacity)) root_->slid(opacity, before.look.look.opacity, facts_.look.look.opacity);
        if (facts_.failed && !before.failed) tell(L"Não deu para guardar. A mudança vale até o Enuncy fechar.");
        animate();
        return;
    }
    // O andamento é da barra. O leitor de tela ouve só quando a situação muda.
    const bool engine = page() == PanelPage::general;
    if ((engine ? before.engine : before.reviewer).stand != (engine ? facts_.engine : facts_.reviewer).stand)
        for (const auto& block : blocks_)
            if (block.kind == Block::Kind::column) tell(block.percent ? std::wstring(L"Conferindo os arquivos") : block.note);
    if (facts_.failed && !before.failed) tell(L"Não deu para guardar. A mudança vale até o Enuncy fechar.");
    animate();
}
void PanelWindow::saved(const std::wstring& text, bool aloud) {
    if (!window_) return;
    saved_ = now();
    praise_ = text;
    if (aloud) tell(text);
    animate();
}
void PanelWindow::sift(Way way) {
    if (!window_) return;
    blocks_ = compose_page(page(), facts_, past_, words_, shown_);
    arrange(way);
    root_->renewed();
    refocus();
}
void PanelWindow::empty_field() {
    parked_.clear();
    tried_.clear();
    field_ = search_field;
    typed_.clear();
    caret_ = anchor_ = 0;
    shift_ = 0;
}
void PanelWindow::confirm(const PanelQuestion& question) {
    if (!window_ || question_) return;
    fold();
    asked_from_ = at_;
    question_ = question;
    asked_ = now();
    pressed_ = over_ = nothing;
    if (GetCapture() == window_) ReleaseCapture();
    arrange();
    root_->renewed();
    // O botão que não muda nada.
    focus(static_cast<int>(PanelAct::refuse), keyed_);
    animate();
}
void PanelWindow::answer(bool yes) {
    if (!question_) return;
    const auto act = question_->act;
    question_.reset();
    vanish(last_question_, .15);
    over_ = nothing;
    at_ = std::exchange(asked_from_, static_cast<int>(nothing));
    arrange();
    root_->renewed();
    refocus();
    if (const auto* n = node(at_); n && n->enabled) focus(at_, keyed_);
    if (yes && ask) ask(act);
}
void PanelWindow::tell(const std::wstring& text) { if (root_ && !text.empty()) root_->tell(text); }
void PanelWindow::toast(const std::wstring& text, PanelAct undo) {
    if (!window_) return;
    if (std::exchange(toast_, std::nullopt) && lapsed) lapsed();
    toast_ = Toast{text, undo};
    toasting_.set(0);
    toasting_.go(1, now(), motion_ ? .35 : 0);
    SetTimer(window_, toast_timer, 7000, nullptr);
    arrange();
    root_->renewed();
    tell(text);
}
void PanelWindow::untoast() {
    if (!toast_) return;
    toast_.reset();
    vanish(last_toast_, .25);
    if (!window_) return;
    KillTimer(window_, toast_timer);
    arrange();
    root_->renewed();
    refocus();
}
void PanelWindow::level(float value) {
    level_ = value;
    // Sem animações, o fio não vibra sozinho. Só a altura acompanha a voz.
    if (window_ && !motion_) { swing_ = value; InvalidateRect(window_, nullptr, FALSE); }
}
void PanelWindow::sounding(Cue cue) {
    cue_ = cue;
    cued_ = now();
    animate();
}
std::vector<PanelWindow::Item> PanelWindow::items(int list) const {
    std::vector<Item> all;
    if (list == pages) for (int i = 0; i < panel_pages; ++i) all.push_back({page_name(static_cast<PanelPage>(i)), {}, i == page_});
    if (list == idle) {
        const int now = facts_.power.idle_seconds;
        if (std::ranges::find(idles, now) == idles.end()) all.push_back({idle_name(now), std::to_wstring(now), true});
        for (const int seconds : idles) all.push_back({idle_name(seconds), std::to_wstring(seconds), seconds == now});
    }
    if (list == word_order) all = {{L"Mais usados", L"uses", !words_.by_name}, {L"De A a Z", L"name", words_.by_name}};
    if (const auto at = list == word_place && facts_.words.list ? facts_.words.list->find(words_.open) : std::nullopt) {
        const auto& chosen = facts_.words.list->list()[*at].program;
        all.push_back({L"Todos os programas", {}, chosen.empty()});
        for (const auto& one : facts_.words.programs) all.push_back({one, one, !_wcsicmp(one.c_str(), chosen.c_str())});
    }
    if (list == term) for (const int days : history_terms) all.push_back({term_name(days), std::to_wstring(days), days == facts_.privacy.days});
    if (list == week_term) for (const int days : statistics_terms) all.push_back({week_term_name(days), std::to_wstring(days), days == facts_.privacy.weeks});
    if (const auto* s = slot(list); s && s->what == Slot::What::list) if (const auto* at = row(*s)) {
        const bool can = at->unsendable.empty();
        all.push_back({L"Inserir", L"insert", at->wish.act == Act::insert});
        all.push_back({L"Copiar", L"copy", at->wish.act == Act::copy});
        all.push_back({can ? L"Inserir e enviar" : L"Inserir e enviar, desligado", L"send", at->wish.act == Act::send, can});
    }
    if (list != microphone) return all;
    const auto& facts = facts_.audio;
    const auto wide = [](const std::string& id) { return std::wstring(id.begin(), id.end()); };
    if (facts.missing()) all.push_back({lost_name(facts), wide(facts.chosen), true});
    all.push_back({usual_name(facts), {}, facts.chosen.empty()});
    for (const auto& one : facts.microphones.list) all.push_back({one.name, wide(one.id), one.id == facts.chosen});
    return all;
}
void PanelWindow::choose(int index) {
    const int list = open_;
    const auto all = items(list);
    // Uma opção desligada não fecha a lista. O motivo está na linha.
    if (index >= 0 && index < static_cast<int>(all.size()) && !all[index].enabled) return;
    fold();
    if (index < 0 || index >= static_cast<int>(all.size())) return;
    if (list == pages) go(index);
    else if (!all[index].on) take(list, all[index]);
}
void PanelWindow::take(int list, const Item& chosen) {
    if (list == microphone && pick) pick(narrow_id(chosen.value));
    if ((list == idle || list == term || list == week_term) && set) set(list, std::stoi(chosen.value), true);
    if (list == word_order) words_.by_name = chosen.value == L"name", words_.most = 100, sift();
    if (list == word_place) {
        amend(WordEdit::What::place, chosen.value, &WordsView::misplaced);
        sift();
        tell(words_.misplaced);
    }
    if (const auto* s = slot(list); s && change_place && chosen.enabled) if (const auto* at = row(*s))
        change_place(PlaceFacts(*at), chosen.value == L"send" ? Wish{Act::send} : chosen.value == L"copy" ? Wish{Act::copy} : Wish{Act::insert});
}
int PanelWindow::slot_id(const Slot& slot) {
    const auto [found, fresh] = numbers_.try_emplace(slot, static_cast<int>(slots_.size()));
    if (fresh) slots_.push_back(slot);
    return slot0 + found->second;
}
const Entry* PanelWindow::found(const Slot& slot) const {
    if (slot.what < Slot::What::copy || slot.what > Slot::What::erase || !facts_.history.list) return nullptr;
    const auto id = _wcstoui64(slot.name.c_str(), nullptr, 10);
    const auto at = std::ranges::find(*facts_.history.list, id, &Entry::id);
    return at == facts_.history.list->end() ? nullptr : &*at;
}
const PlaceFacts* PanelWindow::row(const Slot& slot) const {
    const auto& list = facts_.places.list;
    const auto found = std::ranges::find_if(list, [&](const PlaceFacts& one) { return one.name == slot.name && one.site == slot.site; });
    return found == list.end() ? nullptr : &*found;
}

// ---------- medidas ----------

float PanelWindow::lay_text(const std::wstring& text, Box box, Type type, COLORREF Palette::* color, Range strong, bool inside) {
    box.h = kit_.height(text, type, box.w);
    marks_.push_back({Mark::What::text, box, text, type, color, Glyph::none, strong, {}, true, inside});
    return box.h;
}
float PanelWindow::button_width(const PanelButton& b) const {
    using Look = Button::Look;
    const float w = kit_.width(b.text, b.look == Look::live ? control_type : button_type) + (b.look == Look::link ? 16 : 28) + (b.glyph == Glyph::none ? 0 : 25);
    if (b.look == Look::cross) return 32;
    if (b.look == Look::bare) return 36;
    return b.look == Look::key || b.look == Look::live ? std::max(148.f, w) : w;
}
float PanelWindow::lay_buttons(const std::vector<PanelButton>& buttons, float left, float top, float wide, bool inside) {
    float x = left, y = top;
    for (const auto& b : buttons) {
        const float w = std::min(wide, button_width(b));
        if (x > left && x + w > left + wide + .5f) { x = left; y += item + 8; }
        nodes_.push_back({.id = static_cast<int>(b.act), .kind = Kind::button, .box = {x, y, w, item}, .flow = true, .name = b.text, .enabled = b.enabled && (inside || !locked()),
            .shown = b.name.empty() ? L"" : b.text, .look = b.look, .glyph = b.glyph, .inside = inside});
        if (!b.name.empty()) nodes_.back().name = b.name;
        x += w + 8;
    }
    return buttons.empty() ? 0 : y + item - top;
}
void PanelWindow::lay(const PanelBlock& block, float left, float wide, float& y, float& pending, bool first, bool ruled) {
    using K = Block::Kind;
    const auto space = [&](float margin) { y += std::max(pending, margin); pending = 0; };
    const auto said = [&](Kind kind, const std::wstring& name, const Box& box, bool inside = false) {
        if (!name.empty()) nodes_.push_back({.id = text0 + static_cast<int>(nodes_.size()), .kind = kind, .box = box, .flow = true, .name = name, .inside = inside});
    };
    const float digits = kit_.width(L"0", help_type), most = 58 * digits;
    if (block.kind == K::heading) {
        space(first || block.slim ? 14.f : 26.f);
        const float h = lay_text(block.title, {left, y, wide, 0}, heading_type, &Palette::ink);
        said(Kind::heading, block.title, {left, y, wide, h});
        y += h;
        pending = 4;
        return;
    }
    if (block.kind == K::table) {
        space(0);
        if (block.rows.empty()) lay_table(block, left, wide, y);
        else lay_rows(block, left, wide, y);
        return;
    }
    if (block.kind == K::search) {
        space(14);
        // O botão fica ao lado da busca, ou embaixo se ela ficaria estreita demais.
        const float save = button_width(block.buttons.front());
        const bool beside = wide >= 200 + 8 + save;
        nodes_.push_back({.id = search_field, .kind = Kind::field, .box = {left, y, beside ? wide - save - 8 : wide, item}, .flow = true, .name = L"Buscar no histórico"});
        if (!beside) y += item + 8;
        lay_buttons(block.buttons, beside ? left + wide - save : left, y, wide, false);
        y += item;
        pending = 8;
        return;
    }
    if (block.kind == K::day) {
        space(20);
        const auto type = heading_type;
        const float tall = block.on ? item : 22.5f, top = y + (tall - 22.5f) / 2;
        float room = wide;
        if (block.on) {
            const Button wipe{PanelAct::none, L"Apagar o dia", Button::Look::link};
            const float w = block.sure ? 76 : button_width(wipe);
            room = wide - w - 8;
            said(Kind::heading, block.title, {left, top, room, 22.5f});
            if (block.sure) for (const auto& [what, glyph, name, help, x] : {std::tuple{Slot::What::yes, Glyph::check, L"Confirmar, apagar o dia: ", L"Apagar o dia", 0.f}, {Slot::What::no, Glyph::cross, L"Desistir de apagar o dia: ", L"Não apagar", 40.f}})
                nodes_.push_back({.id = slot_id({what, std::to_wstring(block.day)}), .kind = Kind::button, .box = {left + wide - w + x, y + 1, 36, 34}, .flow = true, .name = name + block.title, .help = help, .enabled = !locked(), .shown = L" ",
                    .look = Button::Look::bare, .glyph = glyph});
            else nodes_.push_back({.id = slot_id({Slot::What::day, std::to_wstring(block.day)}), .kind = Kind::button, .box = {left + wide - w, y, w, item}, .flow = true,
                .name = L"Apagar o dia: " + block.title, .enabled = !locked(), .shown = wipe.text, .look = wipe.look});
        } else said(Kind::heading, block.title, {left, top, room, 22.5f});
        lay_text(clip(block.title, type, room), {left, top, room, 0}, type, &Palette::ink);
        y += tall;
        return;
    }
    if (block.kind == K::entry || block.kind == K::keep) {
        space(0);
        if (ruled) marks_.push_back({.what = Mark::What::rule, .box = {left, y, wide, 1}});
        if (block.kind == K::entry) lay_entry(block, left, wide, y);
        else lay_keep(block, left, wide, y);
        return;
    }
    if (block.kind == K::empty) {
        space(0);
        constexpr Type strong{Face::strong, 17, 25.5f};
        marks_.push_back({.what = Mark::What::cord, .box = {left + std::max(0.f, wide - 320) / 2, y + 34, std::min(320.f, wide), 26}});
        y += 74.75f;
        const float whole = y, w = kit_.width(block.title, strong);
        y += lay_text(block.title, {left + (wide - w) / 2, y, w + 1, 0}, strong, &Palette::ink) + 4;
        const float room = std::min(wide, 66 * kit_.width(L"0", body_type)), word = kit_.width(block.detail.substr(block.strong.begin, block.strong.end - block.strong.begin), {Face::strong, 14, 21}) - kit_.width(block.detail.substr(block.strong.begin, block.strong.end - block.strong.begin), body_type),
            across = std::min(room, kit_.widest(block.detail, body_type, room) + word + 1);
        const auto text = marks_.size();
        // As linhas ficam no meio, e a caixa é do tamanho da mais larga.
        y += lay_text(block.detail, {left + (wide - across) / 2, y, across, 0}, body_type, &Palette::dim, block.strong);
        marks_[text].centered = true;
        said(Kind::text, block.title + L". " + block.detail, {left, whole, wide, y - whole});
        y += 14;
        if (!block.buttons.empty()) {
            // No meio, com um espaço entre eles, e um embaixo do outro se não couberem.
            float across_all = -4;
            for (const auto& b : block.buttons) across_all += button_width(b) + 4;
            const bool beside = across_all <= wide;
            float x = left + (wide - across_all) / 2;
            for (const auto& b : block.buttons) {
                const float one = std::min(wide, button_width(b));
                lay_buttons({b}, beside ? x : left + (wide - one) / 2, y, wide, false);
                x += one + 4;
                if (!beside) y += item + 8;
            }
            y += beside ? item : -8;
        }
        y += 34;
        return;
    }
    if (block.kind == K::word_tools) {
        space(14);
        lay_word_tools(block, left, wide, y);
        return;
    }
    if (block.kind == K::word || block.kind == K::word_edit) {
        space(0);
        if (block.kind == K::word ? !block.bare : block.on) marks_.push_back({.what = Mark::What::rule, .box = {left, y, wide, 1}});
        if (block.kind == K::word) lay_word(block, left, wide, y);
        else lay_word_edit(block, left, wide, y);
        return;
    }
    if (block.kind == K::phrases || block.kind == K::place) {
        space(0);
        if (ruled) marks_.push_back({.what = Mark::What::rule, .box = {left, y, wide, 1}});
        if (block.kind == K::phrases) lay_phrases(block, left, wide, y);
        else lay_place(block, left, wide, y);
        return;
    }
    if (block.kind == K::paragraph) {
        // O primeiro da página fica na altura de um título, e o último, um pouco mais longe da lista.
        space(first ? 14.f : page() == PanelPage::places || block.after ? 12.f : 4.f);
        const float w = std::min(wide, 66 * kit_.width(L"0", body_type));
        const float h = lay_text(block.detail, {left, y, w, 0}, body_type, &Palette::dim, block.strong);
        said(Kind::text, block.detail, {left, y, w, h});
        y += h;
        pending = 10;
        return;
    }
    if (block.kind == K::actions) {
        space(block.after ? 14.f : 0.f);
        y += lay_buttons(block.buttons, left, y, wide, false);
        if (!block.note.empty()) {
            const float from = y;
            y += lay_warning(block.note, block.alarm, left, y, wide);
            said(Kind::text, block.note, {left, from + 6, wide, y - from - 6});
        }
        return;
    }
    if (block.kind == K::example) {
        space(14);
        nodes_.push_back({.id = example, .kind = Kind::image, .box = {left, y, wide, 216}, .flow = true, .name = L"Exemplo da janela sobre um programa"});
        y += 216;
        pending = 4;
        return;
    }
    if (block.kind == K::period) {
        space(14);
        lay_segments(block, left, y);
        y += 38;
        return;
    }
    if (block.kind == K::big) {
        space(16);
        constexpr Type number{Face::strong, 44, 48.4f}, words{Face::text, 15, 22.5f};
        const float w = kit_.width(block.title, number) - .02f * number.size * block.title.size(), rest = kit_.width(block.detail, words), top = y;
        // Na mesma linha de base, ou embaixo se não couber.
        const bool beside = w + 12 + rest <= wide;
        lay_text(block.title, {left, y, kit_.width(block.title, number) + 1, 0}, number, &Palette::ink);
        y += number.line;
        if (beside) lay_text(block.detail, {left + w + 12, top + 24.96f, rest + 1, 0}, words, &Palette::dim);
        else y += 4 + lay_text(block.detail, {left, y + 4, wide, 0}, words, &Palette::dim);
        said(Kind::text, block.title + L" " + block.detail, {left, top, beside ? w + 12 + rest : wide, y - top});
        return;
    }
    if (block.kind == K::chart) {
        space(14);
        lay_chart(block, left, wide, y);
        if (block.detail.empty()) pending = 8;
        else {
            const float w = std::min(wide, 66 * kit_.width(L"0", {Face::text, 13, 19.5f}));
            const float h = lay_text(block.detail, {left, y + 4, w, 0}, {Face::text, 13, 19.5f}, &Palette::dim);
            said(Kind::text, block.detail, {left, y + 4, w, h});
            y += 4 + h;
            pending = 10;
        }
        return;
    }
    if (block.kind == K::metrics) {
        space(12);
        lay_metrics(block, left, wide, y);
        pending = 12;
        return;
    }
    if (block.kind == K::records) {
        space(0);
        lay_records(block, left, wide, y);
        return;
    }
    if (block.kind == K::years) {
        space(14);
        lay_years(block, left, wide, y);
        return;
    }
    if (block.kind == K::no_gain) {
        space(4);
        marks_.push_back({.what = Mark::What::glyph, .box = {left, y + 1, 20, 20}, .color = &Palette::dim, .glyph = Glyph::info});
        const float top = y;
        y += lay_text(block.title, {left + 30, y, wide - 30, 0}, heading_type, &Palette::ink);
        y += lay_text(block.detail, {left + 30, y, wide - 30, 0}, body_type, &Palette::dim);
        said(Kind::text, block.title + L". " + block.detail, {left, top, wide, y - top});
        pending = 10;
        return;
    }
    if (block.kind == K::clock) {
        space(14);
        lay_clock(block, left, wide, y);
        pending = 6;
        return;
    }
    if (block.kind == K::passage) {
        space(14);
        const float h = kit_.height(block.detail, passage_type, wide);
        marks_.push_back({.what = Mark::What::passage, .box = {left, y, wide, h}, .text = block.detail, .type = passage_type, .found = block.found, .faint = block.faint, .marred = block.marred});
        said(Kind::text, block.detail, {left, y, wide, h});
        y += h;
        pending = 14;
        return;
    }
    if (block.kind == K::copy) {
        space(0);
        nodes_.push_back({.id = copy_field, .kind = Kind::field, .box = {left, y, wide, copy_height}, .flow = true, .name = block.title, .help = block.detail});
        y += copy_height;
        if (!block.note.empty()) {
            const float from = y;
            y += lay_warning(block.note, block.alarm, left, y, wide);
            said(Kind::text, block.note, {left, from + 6, wide, y - from - 6});
        }
        return;
    }
    if (block.kind == K::marks) {
        space(10);
        lay_marks(block, left, wide, y);
        pending = 12;
        return;
    }
    if (block.kind == K::prizes_top) {
        space(12);
        const float w = lay_buttons(block.buttons, left, y, wide, false) > 0 ? button_width(block.buttons.front()) : 0;
        const float x = left + w + 12, h = lay_text(block.title, {x, y + 7.5f, left + wide - x, 0}, {Face::strong, 14, 21}, &Palette::ink);
        said(Kind::text, block.title, {x, y + 7.5f, left + wide - x, h});
        y += 36;
        pending = 4;
        return;
    }
    if (block.kind == K::prizes) {
        space(10);
        lay_prizes(block, left, wide, y);
        pending = 4;
        return;
    }
    if (block.kind == K::memory) {
        space(4);
        y += 10;
        const std::pair<const wchar_t*, const std::optional<Burden::Part>*> parts[]{{L"RAM", &block.memory.ram}, {L"Vídeo", &block.memory.vram}};
        const auto shown = [](const Burden::Part& part) { return gigabytes(part.ours) + L" de " + whole_gigabytes(part.total) + L" GB"; };
        float names = 0, sizes = 0;
        for (const auto& [name, part] : parts) if (*part) names = std::max(names, kit_.width(name, button_type)), sizes = std::max(sizes, kit_.width(shown(**part), control_type));
        for (const auto& [name, part] : parts) if (*part) {
            const float across = std::max(20.f, wide - names - sizes - 28);
            lay_text(name, {left, y, names + 1, 0}, {Face::strong, 14, 21}, &Palette::ink);
            lay_text(shown(**part), {left + names + 28 + across, y, sizes + 1, 0}, body_type, &Palette::dim);
            nodes_.push_back({.id = part == &block.memory.ram ? ram_bar : video_bar, .kind = Kind::image, .box = {left + names + 14, y + 5.5f, across, 10}, .flow = true,
                .name = std::wstring(name) + L": Enuncy usa " + gigabytes((*part)->ours) + L" GB de " + whole_gigabytes((*part)->total) + L" GB"});
            y += 27;
        }
        y += 4;
        float x = left;
        constexpr std::pair<const wchar_t*, COLORREF Palette::*> legend[]{{L"Enuncy", &Palette::live}, {L"Outros programas", &Palette::dim}, {L"Livre", nullptr}};
        for (const auto& [name, color] : legend) {
            const float w = kit_.width(name, count_type);
            if (x > left && x + 16 + w > left + wide) x = left, y += 23.5f;
            marks_.push_back({.what = Mark::What::square, .box = {x, y + 6, 10, 10}, .color = color});
            lay_text(name, {x + 16, y, w + 1, 0}, {Face::text, 13, 19.5f}, &Palette::dim);
            x += 16 + w + 18;
        }
        y += 19.5f;
        pending = 10;
        return;
    }
    if (block.kind == K::banner) {
        space(14);
        const float top = y, inner = wide - 28 - 32;
        float buttons = 0;
        for (const auto& b : block.buttons) buttons += kit_.width(b.text, button_type) + 28 + 12;
        const bool beside = !block.below && buttons > 0 && inner - buttons >= 260;
        const float w = beside ? inner - buttons : inner;
        const auto place = marks_.size();
        marks_.push_back({.what = Mark::What::sheet, .inside = true});
        const float detail_w = std::min(w, 66 * kit_.width(L"0", body_type));
        const float text_h = kit_.height(block.title, heading_type, w) + kit_.height(block.detail, body_type, detail_w);
        const float tall = beside ? std::max(text_h, item) : text_h;
        const float from = top + 12 + (tall - text_h) / 2;
        marks_.push_back({.what = Mark::What::glyph, .box = {left + 14, top + 12 + tall / 2 - 10, 20, 20}, .color = block.alarm ? &Palette::attention : &Palette::live, .glyph = block.glyph, .inside = true});
        const float title_h = lay_text(block.title, {left + 46, from, w, 0}, heading_type, &Palette::ink, {}, true);
        lay_text(block.detail, {left + 46, from + title_h, detail_w, 0}, body_type, &Palette::dim, {}, true);
        said(Kind::text, block.title + L". " + block.detail, {left + 46, from, w, text_h}, true);
        y = top + 12 + tall;
        if (beside) {
            // Cada botão tem 12 de distância.
            float x = left + 14 + 32 + w + 12;
            for (const auto& b : block.buttons) {
                lay_buttons({b}, x, top + 12 + (tall - item) / 2, wide, true);
                x += nodes_.back().box.w + 12;
            }
        } else if (buttons > 0) y += 12 + lay_buttons(block.buttons, left + (block.below ? 46 : 14), y + 12, block.below ? inner : wide - 28, true);
        y += 12;
        marks_[place].box = {left, top, wide, y - top};
        if (page() == PanelPage::figures) pending = 4;
        else y += 4;
        return;
    }
    if (block.kind == K::option) {
        space(0);
        const float w = wide - 32, text = left + 32, top = y + 11;
        const float h = kit_.height(block.title, heading_type, w);
        const float title_w = kit_.width(block.title + L"\u00a0", heading_type);
        const auto id = static_cast<int>(block.act);
        const auto at = nodes_.size();
        nodes_.push_back({.id = id, .kind = Kind::radio, .flow = true, .name = block.title + (block.tag.empty() ? L"" : L", " + block.tag), .help = block.detail, .on = block.on,
            .enabled = block.enabled && !locked(), .parent = group});
        lay_text(block.title, {text, top, w, 0}, heading_type, block.enabled ? &Palette::ink : &Palette::dim);
        if (!block.tag.empty())
            marks_.push_back({.what = Mark::What::tag, .box = {text + title_w + 8, top + 1.25f, kit_.width(block.tag, tag_type) + 14, 20}, .text = block.tag, .type = tag_type, .color = &Palette::attention});
        const float more = lay_text(block.detail, {text, top + h, w, 0}, help_type, &Palette::dim);
        nodes_[at].box = {left - 12, y, wide + 24, 22 + h + more};
        y += 22 + h + more;
        return;
    }
    // As linhas com controle.
    space(block.kind == K::row && block.after ? 12.f : 0.f);
    if (ruled) marks_.push_back({.what = Mark::What::rule, .box = {left, y, wide, 1}});
    const float top = y + 14;
    const bool stacked = block.kind == K::column;
    float control = 0;
    if (block.kind == K::toggle) control = 44;
    else if (!stacked && !block.cue) for (const auto& b : block.buttons) control += button_width(b) + (&b == block.buttons.data() ? 0 : 8);
    if (!block.select.empty()) control = std::min(wide, kit_.width(block.select, control_type) + 44);
    if (block.percentage) control = slider_width + 8 + output_width;
    if (block.cue) control = cue_width + 12 + 44;
    if (!block.segments.empty()) {
        control = 6 + 2.f * (block.segments.size() - 1);
        for (const auto& s : block.segments) control += segment_width(s);
    }
    const bool folded = block.folding && width_ <= 560;
    const float room = control > 0 && !folded ? wide - control - 24 : wide, help_w = std::min(room, most);
    const auto first_mark = marks_.size();
    float text = 0;
    if (block.swapped) {
        text += 1;
        text += lay_text(block.detail, {left, top + text, help_w, 0}, help_type, &Palette::dim);
        text += lay_text(block.title, {left, top + text, room, 0}, label_type, &Palette::ink);
    } else if (!block.title.empty()) text += lay_text(block.title, {left, top, room, 0}, label_type, &Palette::ink);
    if (block.kind == K::toggle && !block.tag.empty())
        marks_.push_back({.what = Mark::What::tag, .box = {left + kit_.width(block.title + L"\u00a0", label_type) + 8, top + .75f, kit_.width(block.tag, tag_type) + 14, 20}, .text = block.tag, .type = tag_type, .color = &Palette::attention});
    std::wstring detail = block.swapped ? L"" : block.detail;
    if (block.percent) {
        // Uma pasta pode vir antes da barra.
        if (const auto cut = detail.find(L'\n'); cut != detail.npos) {
            text += 1 + lay_text(detail.substr(0, cut), {left, top + text + 1, help_w, 0}, help_type, &Palette::dim);
            detail.erase(0, cut + 1);
        }
        text += 12;
        nodes_.push_back({.id = block.buttons.empty() || block.buttons[0].act == PanelAct::engine_stop ? engine_progress : reviewer_progress, .kind = Kind::progress,
            .box = {left, top + text, wide, 3}, .flow = true, .name = L"Conferindo a pasta", .percent = *block.percent});
        text += 9;
    }
    const float above = block.percent ? 0.f : 1.f;
    if (!detail.empty()) text += above + lay_text(detail, {left, top + text + above, help_w, 0}, help_type, &Palette::dim, block.strong);
    const auto warn = [&] { text += lay_warning(block.note, block.alarm, left, top + text, room, block.marked); };
    if (!block.note.empty() && !block.after) warn();
    float inner = text;
    if (stacked) {
        std::wstring all = block.title;
        for (const std::wstring* part : {static_cast<const std::wstring*>(&detail), &block.note}) if (!part->empty()) all += (all.empty() ? L"" : L". ") + *part;
        said(Kind::text, all, {left, top, room, text});
        if (block.level) {
            nodes_.push_back({.id = level_meter, .kind = Kind::image, .box = {left, top + text + 8, wide, 64}, .flow = true, .name = L"Nível do microfone"});
            text += 72;
            inner = text;
        }
        if (!block.buttons.empty()) inner += (text > 0 ? 8 : 0) + lay_buttons(block.buttons, left, top + text + (text > 0 ? 8 : 0), wide, false);
        if (!block.note.empty() && block.after) {
            text = inner + 7;
            warn();
            inner = text + 2;
        }
    } else {
        const float control_h = block.kind == K::toggle ? 24.f : !block.segments.empty() ? 38.f : block.percentage || block.cue ? 28.f : block.buttons.empty() && block.select.empty() ? 0.f : item;
        inner = folded ? text : std::max(text, control_h);
        for (auto i = first_mark; i < marks_.size(); ++i) marks_[i].box.y += (inner - text) / 2;
        float x = folded ? left : left + wide - control;
        const float at = folded ? top + text + 8 : top + (inner - control_h) / 2;
        const auto place = [&](Node node, float w) {
            node.box = {x, at, w, control_h};
            x += w + 8;
            nodes_.push_back(std::move(node));
        };
        if (block.kind == K::toggle)
            place({.id = static_cast<int>(block.act), .kind = Kind::toggle, .flow = true, .name = block.title + (block.tag.empty() ? L"" : L", " + block.tag), .help = block.detail + (block.note.empty() ? L"" : L" " + block.note), .on = block.on, .enabled = block.enabled && !locked()}, control);
        else {
            if (block.detail.empty() || block.title.empty()) said(Kind::text, block.title + block.detail, {left, top, room, inner});
            else said(Kind::text, block.swapped ? block.detail + L" " + block.title : block.title + L". " + block.detail + (block.note.empty() ? L"" : L" " + block.note), {left, top, room, inner});
            if (!block.select.empty()) place({.id = block.list, .kind = Kind::pages, .flow = true, .name = block.title, .enabled = !locked(), .shown = block.select}, control);
            if (!block.segments.empty()) lay_segments(block, x, at);
            if (block.percentage) {
                nodes_.push_back({.id = opacity, .kind = Kind::slider, .box = {x, at, slider_width, 28}, .flow = true, .name = block.title, .help = block.detail, .enabled = !locked(), .percent = static_cast<unsigned>(*block.percentage)});
                const auto number = std::to_wstring(*block.percentage) + L"%";
                const float w = kit_.width(number, control_type);
                lay_text(number, {x + control - w, at + 3.5f, w + 1, 0}, body_type, &Palette::ink);
            }
            if (block.cue) {
                marks_.push_back({.what = Mark::What::cue, .box = {x, at, cue_width, 28}, .cue = *block.cue});
                nodes_.push_back({.id = static_cast<int>(block.act), .kind = Kind::toggle, .box = {x + cue_width + 12, at + 2, 44, 24}, .flow = true, .name = block.title, .help = block.detail, .on = block.on, .enabled = block.enabled && !locked()});
            } else for (const auto& b : block.buttons)
                place({.id = static_cast<int>(b.act), .kind = Kind::button, .flow = true, .name = b.name.empty() ? b.text : b.name, .enabled = b.enabled && !locked(),
                    .shown = b.name.empty() ? L"" : b.text, .look = b.look, .glyph = b.glyph}, button_width(b));
        }
        if (folded) inner += 8 + control_h;
        if (block.cue) inner += 8 + lay_buttons(block.buttons, left, top + inner + 8, wide, false);
    }
    y = top + inner + 13;
}

void PanelWindow::lay_segments(const PanelBlock& block, float left, float top) {
    const auto at = nodes_.size();
    nodes_.push_back({.id = block.group, .kind = Kind::group, .flow = true, .name = block.title, .help = block.detail, .beside = true});
    float x = left + 3;
    for (const auto& s : block.segments) {
        const float w = segment_width(s);
        nodes_.push_back({.id = static_cast<int>(s.act), .kind = Kind::radio, .box = {x, top + 3, w, 32}, .flow = true, .name = s.text, .on = s.on, .enabled = !locked(), .parent = block.group, .beside = true});
        x += w + 2;
    }
    nodes_[at].box = {left, top, x + 1 - left, 38};
}
// As barras saem do meio, para cima e para baixo. A altura inteira de cada coluna recebe o mouse.
void PanelWindow::lay_chart(const PanelBlock& block, float left, float wide, float& y) {
    constexpr Type tiny{Face::text, 12, 18};
    const int count = static_cast<int>(block.bars.size());
    const float column = wide / std::max(count, block.places);
    std::uint64_t most = 1;
    for (const auto& one : block.bars) most = std::max(most, one.words);
    marks_.push_back({.what = Mark::What::rule, .box = {left, y + 59, wide, 2}});
    if (block.spans) for (const auto& [at, name] : block.ticks) marks_.push_back({.what = Mark::What::rule, .box = {left + at * column, y, 1, 120}});
    nodes_.push_back({.id = chart_group, .kind = Kind::group, .box = {left, y, wide, 120}, .flow = true, .name = block.title});
    for (int i = 0; i < count; ++i) {
        const auto& one = block.bars[i];
        const auto tall = static_cast<unsigned>(std::lround(100. * static_cast<double>(one.words) / static_cast<double>(most)));
        const float x = left + i * column, w = kit_.width(one.when + L", " + thousands(one.words), count_type) + 18;
        // A nota da primeira e a da última não saem da página. As barras finas do Total inclinam a nota aos poucos.
        const float from = block.spans ? x + column / 2 - w * (i + .5f) * column / wide : !i ? x : i + 1 == count ? x + column - w : x + column / 2 - w / 2;
        nodes_.push_back({.id = slot_id({Slot::What::bar, one.key}), .kind = Kind::bar, .box = {x, y, column, 120}, .flow = true, .name = one.when + L": " + word_count(one.words), .parent = chart_group,
            .shown = one.when + L", " + thousands(one.words), .percent = tall, .tip = {std::clamp(from, left, std::max(left, left + wide - w)), y + 60 - tall / 2.f - 6 - 25.5f, w, 25.5f}});
    }
    y += 120;
    float free = left - 1;
    for (const auto& [at, name] : block.ticks) {
        if (name.empty()) continue;
        const float w = kit_.width(name, tiny);
        // No fim do desenho, o nome recua para caber. Se bater no anterior, não aparece.
        const float x = block.spans ? std::min(left + at * column + 4, left + wide - w) : left + (at + .5f) * column - w / 2;
        if (x < free) continue;
        lay_text(name, {x, y, w + 1, 0}, tiny, &Palette::dim);
        if (std::ranges::any_of(block.years, [&](int year) { return std::to_wstring(year) == name; })) marks_.back().link = slot_id({Slot::What::year, name});
        free = x + w + 2;
    }
    y += 18;
}
// Fichas lado a lado, que passam para a linha de baixo. Para o leitor de tela são opções, como o período.
void PanelWindow::lay_years(const PanelBlock& block, float left, float wide, float& y) {
    const auto at = nodes_.size();
    nodes_.push_back({.id = year_group, .kind = Kind::group, .flow = true, .name = block.title});
    float x = left;
    const float top = y;
    for (const int year : block.years) {
        const bool on = year == block.day;
        const auto name = year ? std::to_wstring(year) : std::wstring(L"Todos os anos");
        const float w = kit_.width(name, on ? button_type : control_type) + 24;
        if (x > left && x + w > left + wide) x = left, y += 38;
        nodes_.push_back({.id = slot_id({Slot::What::year, std::to_wstring(year)}), .kind = Kind::radio, .box = {x, y, w, 32}, .flow = true, .name = name, .on = on, .enabled = !locked(), .parent = year_group, .beside = true});
        x += w + 6;
    }
    y += 32;
    nodes_[at].box = {left, top, wide, y - top};
}
void PanelWindow::lay_seal(const PanelPrize& prize, PanelPrize::State state, float x, float y) {
    marks_.push_back({.what = Mark::What::seal, .box = {x, y, 52, 52}, .glyph = prize.glyph, .state = state, .percent = prize.percent});
}
// O último marco e o próximo, lado a lado ou um sobre o outro.
void PanelWindow::lay_marks(const PanelBlock& block, float left, float wide, float& y) {
    constexpr Type name{Face::strong, 15, 21.75f}, small_print{Face::text, 13, 18.85f};
    const int count = static_cast<int>(block.prizes.size()), across = std::clamp(static_cast<int>((wide + 10) / 260), 1, std::max(1, count));
    const float w = (wide - 10 * (across - 1)) / across, room = w - 94;
    const auto height = [&](const PanelPrize& one) { return measure(one.title, name, room, {}).second + measure(one.note, small_print, room, {}).second + (one.state == PanelPrize::State::next ? 10.f : 0.f); };
    for (int i = 0; i < count; i += across) {
        float inner = 52;
        for (int k = i; k < std::min(count, i + across); ++k) inner = std::max(inner, height(block.prizes[k]));
        for (int k = i; k < std::min(count, i + across); ++k) {
            const auto& one = block.prizes[k];
            const bool next = one.state == PanelPrize::State::next;
            const float x = left + (k - i) * (w + 10), text = x + 78, from = y + 12 + (inner - height(one)) / 2;
            marks_.push_back({.what = Mark::What::card, .box = {x, y, w, inner + 24}});
            lay_seal(one, next ? PanelPrize::State::later : one.state, x + 12, y + 12 + (inner - 52) / 2);
            float at = from + lay_text(one.title, {text, from, room, 0}, name, &Palette::ink);
            at += lay_text(one.note, {text, at, room, 0}, small_print, &Palette::dim);
            nodes_.push_back({.id = text0 + static_cast<int>(nodes_.size()), .kind = Kind::text, .box = {text, from, room, at - from}, .flow = true, .name = (next ? L"Próximo marco, " : L"") + one.title + L". " + one.note});
            if (next) nodes_.push_back({.id = next_mark, .kind = Kind::progress, .box = {text, at + 7, room, 3}, .flow = true, .name = std::to_wstring(one.percent) + L"% do caminho até " + one.title, .percent = one.percent});
        }
        y += inner + 24 + (i + across < count ? 10 : 0);
    }
}
// As conquistas em fichas, com a altura da maior de cada linha.
void PanelWindow::lay_prizes(const PanelBlock& block, float left, float wide, float& y) {
    constexpr Type got{Face::strong, 15, 22.5f}, far_off{Face::text, 15, 22.5f}, small_print{Face::text, 12.5f, 16.875f};
    const int count = static_cast<int>(block.prizes.size()), across = std::max(1, static_cast<int>((wide + 10) / 158));
    const float w = (wide - 10 * (across - 1)) / across, room = w - 16;
    const auto name = [&](const PanelPrize& one) { return one.state == PanelPrize::State::later ? far_off : got; };
    const auto height = [&](const PanelPrize& one) {
        float h = 78 + measure(one.title, name(one), room, {}).second + 2 + 13;
        for (const auto* line : {&one.detail, &one.note}) if (!line->empty()) h += measure(*line, small_print, room, {}).second;
        return h;
    };
    for (int i = 0; i < count; i += across) {
        float tall = 0;
        for (int k = i; k < std::min(count, i + across); ++k) tall = std::max(tall, height(block.prizes[k]));
        for (int k = i; k < std::min(count, i + across); ++k) {
            const auto& one = block.prizes[k];
            const float x = left + (k - i) * (w + 10);
            marks_.push_back({.what = Mark::What::card, .box = {x, y, w, tall}, .state = one.state});
            lay_seal(one, one.state, x + (w - 52) / 2, y + 16);
            // Cada texto no meio da ficha, na largura que ele pede.
            const auto put = [&](const std::wstring& text, Type type, float at, COLORREF Palette::* color) {
                DWRITE_TEXT_METRICS lines{};
                if (const auto made = kit_.layout(text, type, room, true)) made->GetMetrics(&lines);
                const float own = std::min(room, lines.width + 1);
                const float h = lay_text(text, {x + (w - own) / 2, at, own, 0}, type, color);
                marks_.back().centered = true;
                return h;
            };
            float at = y + 78;
            at += put(one.title, name(one), at, one.state == PanelPrize::State::later ? &Palette::dim : &Palette::ink) + 2;
            for (const auto* line : {&one.detail, &one.note}) if (!line->empty()) at += put(*line, small_print, at, &Palette::dim);
            const auto said = one.title + (one.detail.empty() ? L"" : (iswdigit(one.title[0]) ? L" palavras. " : L". ") + one.detail) + (one.note.empty() ? L"" : L". " + one.note) + (one.state == PanelPrize::State::got ? L". Conquistada" : one.state == PanelPrize::State::next ? L", " + std::to_wstring(one.percent) + L"% do caminho" : L"");
            nodes_.push_back({.id = text0 + static_cast<int>(nodes_.size()), .kind = Kind::text, .box = {x, y, w, tall}, .flow = true, .name = said});
        }
        y += tall + (i + across < count ? 10 : 0);
    }
}
void PanelWindow::lay_metrics(const PanelBlock& block, float left, float wide, float& y) {
    const int count = static_cast<int>(block.pairs.size()), across = std::clamp(static_cast<int>((wide + 20) / 170), 1, count);
    const float w = (wide - 20 * (across - 1)) / across;
    for (int i = 0; i < count; ++i) {
        const float x = left + i % across * (w + 20), top = y + i / across * 66.5f;
        const auto& [value, name] = block.pairs[i];
        lay_text(value, {x, top, w, 0}, {Face::strong, 20, 30}, &Palette::ink);
        lay_text(name, {x, top + 32.33f, w, 0}, {Face::text, 13, 19.5f}, &Palette::dim);
        nodes_.push_back({.id = text0 + static_cast<int>(nodes_.size()), .kind = Kind::text, .box = {x, top, w, 52.5f}, .flow = true, .name = value + L" " + name});
    }
    y += (count + across - 1) / across * 66.5f - 14;
}
// Um nome, o valor em negrito e a data à direita. Sem valor em nenhuma linha, a data fica com o que sobra.
void PanelWindow::lay_records(const PanelBlock& block, float left, float wide, float& y) {
    const auto width = [&](const std::wstring& text, bool bold) { return text.empty() ? 0.f : measure(text, body_type, 0, bold ? std::vector<Range>{{0, text.size()}} : std::vector<Range>{}).first; };
    std::array<float, 3> most{};
    for (const auto& row : block.rows) for (int k = 0; k < 3; ++k) most[k] = std::max(most[k], width(row[k], k == 1) + (k < 2 && !row[k].empty() ? 12.f : 0.f));
    // As pontas não quebram a linha. O que falta sai do meio.
    const float all = most[0] + most[1] + most[2];
    const float first = all <= wide ? wide * most[0] / all : most[0], second = all <= wide ? wide * most[1] / all : std::max(40.f, wide - most[0] - most[2]);
    for (const auto& row : block.rows) {
        marks_.push_back({.what = Mark::What::rule, .box = {left, y, wide, 1}});
        const float top = y + 8, last = width(row[2], false);
        float tall = lay_text(row[0], {left, top, row[1].empty() ? wide - most[2] - 12 : first - 11, 0}, body_type, &Palette::ink);
        if (!row[1].empty()) {
            lay_text(row[1], {left + first, top, second - 11.5f, 0}, body_type, &Palette::ink);
            marks_.back().bold = {{0, row[1].size()}};
            marks_.back().box.h = measure(row[1], body_type, second - 11.5f, marks_.back().bold).second;
            tall = std::max(tall, marks_.back().box.h);
        }
        tall = std::max(tall, lay_text(row[2], {left + wide - last, top, last + 1, 0}, body_type, &Palette::dim));
        nodes_.push_back({.id = text0 + static_cast<int>(nodes_.size()), .kind = Kind::text, .box = {left, top, wide, tall}, .flow = true, .name = row[0] + (row[1].empty() ? L"" : L". " + row[1]) + L". " + row[2]});
        y = top + tall + 7;
    }
}

// O nome à esquerda e o tempo à direita, na mesma linha de base, e o fio do minuto embaixo.
void PanelWindow::lay_clock(const PanelBlock& block, float left, float wide, float& y) {
    constexpr Type digits{Face::strong, 20, 30, true};
    const float w = kit_.width(block.detail, digits), name = std::max(1.f, wide - w - 12);
    lay_text(block.title, {left, y + 6, name, 0}, body_type, &Palette::dim);
    lay_text(block.detail, {left + wide - w, y, w + 1, 0}, digits, block.alarm ? &Palette::attention : &Palette::ink);
    nodes_.push_back({.id = text0 + static_cast<int>(nodes_.size()), .kind = Kind::text, .box = {left, y, wide, 30}, .flow = true, .name = block.title + L", " + block.detail});
    y += 30 + 12;
    marks_.push_back({.what = Mark::What::gauge, .box = {left, y, wide, 3}, .along = block.along});
    y += 3;
}

float PanelWindow::lay_warning(const std::wstring& note, bool alarm, float left, float top, float wide, Range strong) {
    const auto color = alarm ? &Palette::attention : &Palette::dim;
    marks_.push_back({.what = Mark::What::glyph, .box = {left, top + 7, 16, 16}, .color = color, .glyph = alarm ? Glyph::warn : Glyph::info});
    return 6 + lay_text(note, {left + 24, top + 6, wide - 24, 0}, help_type, color, strong);
}
std::pair<float, float> PanelWindow::measure(const std::wstring& text, Type type, float wide, const std::vector<Range>& bold) {
    const auto made = kit_.layout(text, type, wide, wide > 0);
    DWRITE_TEXT_METRICS metrics{};
    if (!made) return {};
    for (const auto& one : bold) made->SetFontWeight(DWRITE_FONT_WEIGHT_BOLD, {static_cast<UINT32>(one.begin), static_cast<UINT32>(one.end - one.begin)});
    made->GetMetrics(&metrics);
    return {metrics.widthIncludingTrailingWhitespace, metrics.height};
}
std::wstring PanelWindow::clip(const std::wstring& text, Type type, float wide) const {
    if (kit_.width(text, type) <= wide) return text;
    auto cut = text;
    while (!cut.empty() && kit_.width(cut + L"…", type) > wide) cut.pop_back();
    return cut + L"…";
}
// O nome da ação à esquerda e as frases dela à direita, com a mais alta das duas partes dando a altura.
// As variantes de um termo usam o mesmo desenho.
void PanelWindow::lay_phrases(const PanelBlock& block, float left, float wide, float& y) {
    const bool heard = block.kind == Block::Kind::word_edit;
    const float top = y + (heard ? 10 : 14), names = wide * .4f, from = left + names + 24, room = wide - names - 24;
    const auto first_mark = marks_.size(), first_node = nodes_.size();
    float text = lay_text(block.title, {left, top, names, 0}, label_type, &Palette::ink);
    text += 1 + lay_text(block.detail, {left, top + text + 1, std::min(names, 58 * kit_.width(L"0", help_type)), 0}, help_type, &Palette::dim);
    std::wstring all = block.title + L". " + block.detail;
    if (!block.note.empty()) all += L". " + block.note;
    nodes_.push_back({.id = text0 + static_cast<int>(nodes_.size()), .kind = Kind::text, .box = {left, top, names, text}, .flow = true, .name = all});
    const auto right_mark = marks_.size(), right_node = nodes_.size();

    // Uma linha de fichas tem a altura do que há de mais alto nela.
    float x = from, line = top, tall = 0;
    std::vector<std::pair<std::size_t, std::size_t>> row;
    const auto finish = [&] {
        for (const auto& [mark, at] : row) {
            const float by = (tall - nodes_[at].box.h) / 2;
            nodes_[at].box.y += by;
            if (mark < marks_.size()) marks_[mark].box.y += by;
        }
        row.clear();
    };
    const auto next = [&](float w, float h) {
        if (x > from && x + w > from + room + .5f) {
            finish();
            line += tall + 6;
            x = from;
            tall = 0;
        }
        tall = std::max(tall, h);
    };
    for (const auto& phrase : block.phrases) {
        const auto shown = clip(phrase, control_type, room - 43);
        const float w = 43 + kit_.width(shown, control_type);
        next(w, 32);
        row.push_back({marks_.size(), nodes_.size()});
        marks_.push_back({.what = Mark::What::chip, .box = {x, line, w, 32}, .text = shown, .type = control_type, .color = &Palette::ink});
        nodes_.push_back({.id = slot_id({heard ? Slot::What::variant : Slot::What::phrase, phrase}), .kind = Kind::button, .box = {x + w - 32, line, 32, 32}, .flow = true, .name = (heard ? L"Remover a variante " : L"Remover a frase ") + phrase, .enabled = !locked(),
            .shown = L" ", .look = Button::Look::cross, .glyph = Glyph::cross});
        x += w + 6;
    }
    if (block.on) {
        const float w = std::min(170.f, room);
        next(w, 32);
        row.push_back({marks_.size(), nodes_.size()});
        nodes_.push_back({.id = heard ? word_heard : phrase_field, .kind = Kind::field, .box = {x, line, w, 32}, .flow = true, .name = heard ? std::wstring(L"Nova variante") : L"Nova frase para " + block.title, .help = block.refused, .enabled = !locked()});
    } else {
        const Button add{block.act, L"Frase", Button::Look::link, Glyph::plus};
        const float w = button_width(add);
        next(w, item);
        row.push_back({marks_.size(), nodes_.size()});
        nodes_.push_back({.id = static_cast<int>(block.act), .kind = Kind::button, .box = {x, line, w, item}, .flow = true, .name = L"Adicionar frase a " + block.title, .enabled = !locked(), .shown = add.text,
            .look = add.look, .glyph = add.glyph});
    }
    finish();
    float side_by = line + tall - top;
    if (!block.refused.empty()) side_by += lay_warning(block.refused, true, from, top + side_by, room);
    if (!block.note.empty()) side_by += lay_warning(block.note, false, from, top + side_by, room);

    const float inner = std::max(text, side_by);
    for (auto i = first_mark; i < marks_.size(); ++i) marks_[i].box.y += (inner - (i < right_mark ? text : side_by)) / 2;
    for (auto i = first_node; i < nodes_.size(); ++i) nodes_[i].box.y += (inner - (i < right_node ? text : side_by)) / 2;
    y = top + inner + (heard ? 9 : 13);
}
// A busca ocupa o que sobra na linha. Em janela estreita, o que não cabe desce.
void PanelWindow::lay_word_tools(const PanelBlock& block, float left, float wide, float& y) {
    const auto& add = block.buttons.front();
    const std::array<float, 3> w{200, kit_.width(block.select, control_type) + 44, button_width(add)};
    float x = left + std::min(wide, w[0]);
    // Quantos cabem ao lado da busca.
    int beside = 0;
    for (; beside < 2 && x + 8 + w[beside + 1] <= left + wide + .5f; ++beside) x += 8 + w[beside + 1];
    const float search = std::min(wide, w[0]) + left + wide - x;
    nodes_.push_back({.id = search_field, .kind = Kind::field, .box = {left, y, search, item}, .flow = true, .name = L"Buscar no dicionário", .enabled = !locked()});
    x = left + search + 8;
    for (int i = 0; i < 2; ++i) {
        if (i == beside || (i > beside && x + w[i + 1] > left + wide + .5f)) x = left, y += item + 8;
        if (!i) nodes_.push_back({.id = word_order, .kind = Kind::pages, .box = {x, y, w[1], item}, .flow = true, .name = L"Ordem", .enabled = !locked(), .shown = block.select});
        else lay_buttons({add}, x, y, wide, false);
        x += w[i + 1] + 8;
    }
    y += item + 8;
    if (!block.note.empty()) {
        const float tall = lay_warning(block.note, block.alarm, left, y - 6, wide) - 6;
        nodes_.push_back({.id = text0 + static_cast<int>(nodes_.size()), .kind = Kind::text, .box = {left, y, wide, tall}, .flow = true, .name = block.note});
        y += tall;
    }
}
// Um termo na lista. A linha inteira abre e fecha os campos dele.
void PanelWindow::lay_word(const PanelBlock& block, float left, float wide, float& y) {
    const float tall = std::max(46.f, 14 + kit_.height(block.title, heading_type, wide * .34f));
    nodes_.push_back({.id = slot_id({Slot::What::term, block.title}), .kind = Kind::drawer, .box = {left - 10, y + 1, wide + 20, tall}, .flow = true, .name = block.title + L". " + block.detail + L". " + block.tag,
        .on = block.on, .enabled = !locked(), .shown = block.title, .more = block.detail, .side = block.tag, .struck = !block.enabled});
    y += 1 + tall;
}
void PanelWindow::lay_word_edit(const PanelBlock& block, float left, float wide, float& y) {
    y += block.on ? 5 : 4;
    const bool narrow = width_ <= 560;
    // Uma linha com o texto à esquerda e o controle à direita. Em janela estreita, algumas passam o controle para baixo.
    const auto line = [&](const std::wstring& title, const std::wstring& detail, const std::wstring& refused, float w, bool folds, bool ruled, const auto& control) {
        if (ruled) marks_.push_back({.what = Mark::What::rule, .box = {left, y, wide, 1}});
        const bool folded = folds && narrow;
        const float top = y + 10, room = folded ? wide : wide - w - 24;
        const auto first = marks_.size();
        float text = title.empty() ? 0 : lay_text(title, {left, top, room, 0}, label_type, &Palette::ink);
        if (!detail.empty()) text += 1 + lay_text(detail, {left, top + text + 1, std::min(room, 58 * kit_.width(L"0", help_type)), 0}, help_type, &Palette::dim);
        if (!refused.empty()) text += lay_warning(refused, true, left, top + text, room);
        const float inner = folded ? text : std::max(text, item);
        for (auto i = first; i < marks_.size(); ++i) marks_[i].box.y += (inner - text) / 2;
        std::wstring all;
        for (const auto* part : {&title, &detail, &refused}) if (!part->empty()) all += (all.empty() ? L"" : all.ends_with(L'.') ? L" " : L". ") + *part;
        // Só o título já é o nome do controle.
        if (all != title) nodes_.push_back({.id = text0 + static_cast<int>(nodes_.size()), .kind = Kind::text, .box = {left, top + (inner - text) / 2, room, text}, .flow = true, .name = all});
        control(folded ? left : left + wide - w, folded ? top + text + 8 : top + (inner - item) / 2);
        y = top + inner + (folded ? 8 + item : 0) + 9;
    };
    const float spelling = std::min(230.f, wide);
    line(L"Grafia certa", L"Acento e maiúscula saem como você escrever.", block.refused, spelling, true, false, [&](float x, float at) {
        nodes_.push_back({.id = word_spelling, .kind = Kind::field, .box = {x, at, spelling, item}, .flow = true, .name = L"Grafia certa", .help = block.refused, .enabled = !locked()});
    });
    if (block.on) {
        y += lay_buttons({{PanelAct::create_word, L"Adicionar", Button::Look::primary}, {PanelAct::cancel_word, L"Cancelar"}}, left, y, wide, false) + 16;
        return;
    }
    auto heard = block;
    heard.title = L"Variantes ouvidas";
    heard.detail = L"O que o motor escreve no lugar. Até 10.";
    heard.refused = block.note;
    heard.note.clear();
    heard.on = true;
    marks_.push_back({.what = Mark::What::rule, .box = {left, y, wide, 1}});
    lay_phrases(heard, left, wide, y);
    const float list_w = std::min(wide * .7f, kit_.width(block.select, control_type) + 44);
    line(L"Vale em", facts_.words.programs.empty() ? L"Outros programas aparecem aqui depois de um ditado neles." : L"", block.misplaced, list_w, false, true, [&](float x, float at) {
        nodes_.push_back({.id = word_place, .kind = Kind::pages, .box = {x, at, list_w, item}, .flow = true, .name = L"Vale em", .help = block.misplaced, .enabled = !locked(), .shown = block.select});
    });
    const float acts = button_width(block.buttons[0]) + 8 + button_width(block.buttons[1]);
    line(L"", block.detail, block.contested, acts, true, true, [&](float x, float at) { lay_buttons(block.buttons, x, at, acts + 1, false); });
    y += 16;
}
// Um destino, com a lista da ação e o X à direita. Quem envia tem as teclas embaixo do nome.
void PanelWindow::lay_place(const PanelBlock& block, float left, float wide, float& y) {
    const auto& at = block.place;
    const auto id = [&](Slot::What what) { return slot_id({what, at.name, at.site}); };
    const bool sends = at.wish.act == Act::send, folded = width_ <= 560;
    const std::wstring shown = sends ? L"Inserir e enviar" : at.wish.act == Act::copy ? L"Copiar" : L"Inserir";
    const float list_w = kit_.width(shown, control_type) + 44, control = list_w + 8 + 36, room = folded ? wide : wide - control - 24, top = y + 14;
    const auto first_mark = marks_.size(), first_node = nodes_.size();
    float text = lay_text(block.title, {left, top, room, 0}, label_type, &Palette::ink);
    text += 1 + lay_text(block.detail, {left, top + text + 1, std::min(room, 58 * kit_.width(L"0", help_type)), 0}, help_type, &Palette::dim);
    if (!block.note.empty()) text += lay_warning(block.note, false, left, top + text, room);
    nodes_.push_back({.id = text0 + static_cast<int>(nodes_.size()), .kind = Kind::text, .box = {left, top, room, text}, .flow = true, .name = block.title + L". " + block.detail + (block.note.empty() ? L"" : L". " + block.note)});
    if (sends) {
        text += 8;
        float x = left;
        for (const auto& [what, part, name] : {std::tuple{Slot::What::ctrl, SendKey::ctrl_enter, L"Ctrl"}, {Slot::What::alt, SendKey::alt_enter, L"Alt"}, {Slot::What::shift, SendKey::shift_enter, L"Shift"}}) {
            const bool on = presses(at.wish.key, part);
            const Button made{PanelAct::none, name, on ? Button::Look::primary : Button::Look::normal, on ? Glyph::check : Glyph::none};
            const float w = button_width(made);
            nodes_.push_back({.id = id(what), .kind = Kind::press, .box = {x, top + text, w, item}, .flow = true, .name = std::wstring(name) + L" no envio em " + at.name, .on = on, .enabled = !locked(), .shown = name,
                .look = made.look, .glyph = made.glyph});
            x += w + 6;
        }
        lay_text(L"+ Enter", {x, top + text + 7.5f, kit_.width(L"+ Enter", body_type) + 1, 0}, body_type, &Palette::ink);
        text += item;
    }
    const float inner = folded ? text : std::max(text, item);
    for (auto i = first_mark; i < marks_.size(); ++i) marks_[i].box.y += (inner - text) / 2;
    for (auto i = first_node; i < nodes_.size(); ++i) nodes_[i].box.y += (inner - text) / 2;
    const float x = folded ? left : left + wide - control, line = folded ? top + text + 8 : top + (inner - item) / 2;
    nodes_.push_back({.id = id(Slot::What::list), .kind = Kind::pages, .box = {x, line, list_w, item}, .flow = true, .name = L"Ação em " + at.name, .enabled = !locked(), .shown = shown});
    nodes_.push_back({.id = id(Slot::What::remove), .kind = Kind::button, .box = {x + list_w + 8, line + 1, 36, 34}, .flow = true, .name = L"Remover " + at.name, .help = L"Volta a Inserir", .enabled = !locked(),
        .shown = L" ", .look = Button::Look::bare, .glyph = Glyph::cross});
    y = top + inner + (folded ? 8 + item : 0) + 13;
}
// Duas colunas, com a largura repartida pelo que cada uma pede, como no navegador.
void PanelWindow::lay_table(const PanelBlock& block, float left, float wide, float& y) {
    constexpr Type head{Face::text, 13, 19.5f};
    // Os textos sem as marcas, e onde fica o negrito.
    struct Cell { std::wstring text; std::vector<Range> bold; };
    std::vector<std::array<Cell, 2>> cells(block.pairs.size());
    std::array<float, 2> most{12, 0}, least{12, 0};
    for (std::size_t i = 0; i < block.pairs.size(); ++i) for (int k = 0; k < 2; ++k) {
        auto& cell = cells[i][k];
        std::wstring_view from = block.pairs[i][k];
        for (bool on = false;; on = !on) {
            const auto cut = from.find(L"**");
            const auto begin = cell.text.size();
            cell.text += from.substr(0, cut);
            if (on) cell.bold.push_back({begin, cell.text.size()});
            if (cut == from.npos) break;
            from.remove_prefix(cut + 2);
        }
        const auto type = i ? body_type : head;
        const float pad = k ? 0.f : 12.f;
        most[k] = std::max(most[k], measure(cell.text, type, 0, cell.bold).first + pad);
        std::wstringstream words(cell.text);
        for (std::wstring word; words >> word;) least[k] = std::max(least[k], kit_.width(word, type) + pad);
    }
    const float all = most[0] + most[1], tight = least[0] + least[1];
    const float first = block.share ? wide * block.share / 100 : all <= wide ? wide * most[0] / all : least[0] + std::max(0.f, wide - tight) * (most[0] - least[0]) / std::max(1.f, all - tight);
    const auto put = [&](const Cell& cell, Box box, Type type, COLORREF Palette::* color) {
        const float tall = lay_text(cell.text, box, type, color);
        if (cell.bold.empty()) return tall;
        marks_.back().bold = cell.bold;
        return marks_.back().box.h = measure(cell.text, type, box.w, cell.bold).second;
    };
    for (std::size_t i = 0; i < block.pairs.size(); ++i) {
        if (i) marks_.push_back({.what = Mark::What::rule, .box = {left, y, wide, 1}});
        const float top = y + (i ? 8 : 7);
        const auto type = i ? body_type : head;
        const auto color = i ? &Palette::ink : &Palette::dim;
        const float a = put(cells[i][0], {left, top, first - 12, 0}, type, color), b = put(cells[i][1], {left + first, top, wide - first, 0}, type, color);
        // Cada linha é dita com o título das colunas.
        if (i) nodes_.push_back({.id = text0 + static_cast<int>(nodes_.size()), .kind = Kind::text, .box = {left, top, wide, std::max(a, b)}, .flow = true,
            .name = cells[0][0].text + L": " + cells[i][0].text + L" " + cells[0][1].text + L": " + cells[i][1].text});
        y = top + std::max(a, b) + 7;
    }
}
// Três colunas. As das pontas não quebram a linha, e a do meio fica com o que sobra.
void PanelWindow::lay_rows(const PanelBlock& block, float left, float wide, float& y) {
    constexpr Type head{Face::text, 13, 19.5f};
    std::array<float, 3> least{}, most{};
    for (std::size_t i = 0; i < block.rows.size(); ++i) for (int k = 0; k < 3; ++k) {
        const auto type = i ? body_type : head;
        const float pad = k < 2 ? 12.f : 0.f, whole = kit_.width(block.rows[i][k], type) + pad;
        most[k] = std::max(most[k], whole);
        if (k != 1) { least[k] = std::max(least[k], whole); continue; }
        std::wstringstream words(block.rows[i][k]);
        for (std::wstring word; words >> word;) least[k] = std::max(least[k], kit_.width(word, type) + pad);
    }
    const float all = most[0] + most[1] + most[2], tight = least[0] + least[1] + least[2];
    std::array<float, 3> w{};
    for (int k = 0; k < 3; ++k) w[k] = all <= wide ? wide * most[k] / all : least[k] + std::max(0.f, wide - tight) * (most[k] - least[k]) / std::max(1.f, all - tight);
    for (std::size_t i = 0; i < block.rows.size(); ++i) {
        if (i) marks_.push_back({.what = Mark::What::rule, .box = {left, y, wide, 1}});
        const float top = y + (i ? 8 : 7);
        const auto type = i ? body_type : head;
        const auto color = i ? &Palette::ink : &Palette::dim;
        const float last_w = kit_.width(block.rows[i][2], type);
        float tall = lay_text(block.rows[i][0], {left, top, w[0] - 12 + 1, 0}, type, color);
        tall = std::max(tall, lay_text(block.rows[i][1], {left + w[0], top, w[1] - 12 + .5f, 0}, type, color));
        tall = std::max(tall, lay_text(block.rows[i][2], {left + wide - last_w, top, last_w + 1, 0}, type, color));
        if (i) nodes_.push_back({.id = text0 + static_cast<int>(nodes_.size()), .kind = Kind::text, .box = {left, top, wide, tall}, .flow = true,
            .name = block.rows[i][0] + L". " + block.rows[i][1] + L". " + block.rows[i][2]});
        y = top + tall + 7;
    }
}
// Um ditado do histórico: a hora, o texto com o programa embaixo, e os três botões.
void PanelWindow::lay_entry(const PanelBlock& block, float left, float wide, float& y) {
    const float top = y + 11;
    const auto id = std::to_wstring(block.entry);
    const float control = 108, room = std::max(1.f, wide - 52 - 12 - 12 - control), from = left + 64;
    lay_text(block.hour, {left, top + 3, 52, 0}, {Face::text, 13, 17, true}, &Palette::dim);
    float text = lay_text(block.detail, {from, top, room, 0}, past_type, &Palette::ink);
    marks_.back().found = block.found;
    lay_text(clip(block.title, count_type, room), {from, top + text, room, 0}, {Face::text, 13, 22.5f}, &Palette::dim);
    if (marks_.back().text == block.title) marks_.back().found = block.found_title;
    text += 22.5f;
    nodes_.push_back({.id = text0 + static_cast<int>(nodes_.size()), .kind = Kind::text, .box = {left, top, 64 + room, text}, .flow = true, .name = block.hour + L". " + block.title + L". " + block.detail});
    float x = left + wide - control;
    for (const auto& [what, glyph, name, help] : {std::tuple{Slot::What::copy, Glyph::copy, L"Copiar", L"Copiar"}, {Slot::What::reopen, Glyph::undo, L"Reabrir", L"Reabrir na janela. Nada é enviado"}, {Slot::What::erase, Glyph::trash, L"Apagar", L"Apagar"}}) {
        nodes_.push_back({.id = slot_id({what, id}), .kind = Kind::button, .box = {x, top, 36, 34}, .flow = true, .name = std::wstring(name) + L" o ditado das " + block.hour, .help = help, .enabled = !locked(), .shown = L" ",
            .look = Button::Look::bare, .glyph = glyph});
        x += 36;
    }
    y = top + std::max(text, 34.f) + 10;
}
// O que pode ficar no disco, com a chave na altura do título e o que já existe embaixo do texto.
void PanelWindow::lay_keep(const PanelBlock& block, float left, float wide, float& y) {
    const float top = y + 14, list_w = block.select.empty() ? 0 : kit_.width(block.select, control_type) + 44, control = 44 + (list_w ? list_w + 8 : 0);
    const bool folded = width_ <= 560;
    const float room = folded ? wide : wide - control - 24;
    float text = lay_text(block.title, {left, top, room, 0}, label_type, &Palette::ink);
    text += 1 + lay_text(block.detail, {left, top + text + 1, std::min(room, 58 * kit_.width(L"0", help_type)), 0}, help_type, &Palette::dim);
    if (!block.note.empty()) text += lay_warning(block.note, block.alarm, left, top + text, room);
    nodes_.push_back({.id = text0 + static_cast<int>(nodes_.size()), .kind = Kind::text, .box = {left, top, room, text}, .flow = true,
        .name = block.title + L". " + block.detail + (block.tag.empty() ? L"" : L" Guardado: " + block.tag + L".") + (block.note.empty() ? L"" : L" " + block.note)});
    if (!block.buttons.empty()) {
        float x = left, line = top + text + (block.tag.empty() ? 8 : 6);
        if (!block.tag.empty()) {
            const float w = kit_.width(block.tag, help_type);
            lay_text(block.tag, {left, line + (item - 18.85f) / 2, w + 1, 0}, help_type, &Palette::dim);
            x += w + 12;
        }
        for (const auto& b : block.buttons) {
            const float w = button_width(b);
            if (x > left && x + w > left + room + .5f) { x = left; line += item + 6; }
            lay_buttons({b}, x, line, room, false);
            x += w + 6;
        }
        text = line + item - top;
    }
    // Com a lista ao lado, a chave fica no meio da altura dela.
    const float line = folded ? top + text + 8 : top, tall = list_w ? item : 24;
    float x = folded ? left : left + wide - control;
    if (list_w) {
        nodes_.push_back({.id = block.list, .kind = Kind::pages, .box = {x, line, list_w, item}, .flow = true, .name = block.list == week_term ? L"Prazo do resumo de cada semana" : L"Prazo do histórico", .enabled = !locked(), .shown = block.select});
        x += list_w + 8;
    }
    nodes_.push_back({.id = static_cast<int>(block.act), .kind = Kind::toggle, .box = {x, line + (tall - 24) / 2, 44, 24}, .flow = true, .name = block.act == PanelAct::keep_learning ? std::wstring(L"Aprender com as correções") : L"Guardar " + fold_text(block.title.substr(0, 1)) + block.title.substr(1), .help = block.detail,
        .on = block.on, .enabled = !locked()});
    y = top + (folded ? text + 8 + tall : std::max(text, tall)) + 13;
}
// A pergunta, no meio da janela.
void PanelWindow::lay_question() {
    const float w = std::min(460.f, width_ - 32), inner = w - 48, left = (width_ - w) / 2 + 24;
    const auto first_mark = marks_.size(), first_node = nodes_.size();
    float y = 22;
    std::wstring all;
    y += lay_text(question_->title, {left, y, inner, 0}, question_type, &Palette::ink) + 6;
    for (std::size_t i = 0; i < question_->lines.size(); ++i) {
        const auto& line = question_->lines[i];
        const bool more = i + 1 < question_->lines.size() && question_->lines[i + 1].item;
        if (line.item) marks_.push_back({.what = Mark::What::dot, .box = {left + 3, y + 8, 5, 5}, .color = &Palette::dim});
        y += lay_text(line.text, {left + (line.item ? 18 : 0), y, inner - (line.item ? 18 : 0), 0}, body_type, &Palette::dim) + (!line.item ? 12 : more ? 0 : 14);
        all += (all.empty() ? L"" : L" ") + line.text;
    }
    nodes_.push_back({.id = question, .kind = Kind::group, .name = question_->title, .help = all});
    nodes_.push_back({.id = text0 + static_cast<int>(nodes_.size()), .kind = Kind::text, .box = {left, 22, inner, y - 22}, .name = question_->title + L" " + all, .parent = question});
    const Button no{PanelAct::refuse, L"Cancelar"}, yes{PanelAct::accept, question_->button, Button::Look::primary};
    const float yes_w = button_width(yes), no_w = button_width(no);
    for (const auto& [b, x, wide] : {std::tuple{&no, left + inner - yes_w - 8 - no_w, no_w}, {&yes, left + inner - yes_w, yes_w}})
        nodes_.push_back({.id = static_cast<int>(b->act), .kind = Kind::button, .box = {x, y, wide, item}, .name = b->text, .parent = question, .look = b->look});
    y += item + 22;
    question_box_ = {left - 24, std::max(0.f, (height_ - y) / 2), w, y};
    nodes_[first_node].box = {question_box_.x, 0, w, y};
    for (auto i = first_mark; i < marks_.size(); ++i) marks_[i].box.y += question_box_.y, marks_[i].above = true;
    for (auto i = first_node; i < nodes_.size(); ++i) nodes_[i].box.y += question_box_.y, nodes_[i].above = true;
}

// Tudo em pixels a 100%. O que rola guarda a posição dentro da página.
void PanelWindow::arrange(Way way) {
    if (!root_) return;
    if (std::exchange(entered_, false)) way = Way::entry;
    if (!motion_) way = Way::direct;
    const double time = now();
    const auto was = way == Way::flow ? snapshot(time) : Snapshot{};
    const auto plotted = std::exchange(plot_, {});
    const bool counted = facts_.figures.numbers && !facts_.figures.numbers->weeks.empty();
    auto named = plotted.weeks && counted && way == Way::flow ? names_of(view_of(plotted.year)) : Names{};
    RECT client{};
    GetClientRect(window_, &client);
    const float s = unit();
    width_ = client.right / s;
    height_ = client.bottom / s;
    narrow_ = width_ < 720;
    nodes_.clear();
    marks_.clear();
    mark_owner_.clear();
    node_owner_.clear();
    owners_.clear();
    mark_moves_.clear();
    node_moves_.clear();
    const float left = narrow_ ? 20.f : side + 32, wide = std::max(1.f, width_ - left - (narrow_ ? 20 : 32));
    const auto* now_page = heading_name();
    if (narrow_) {
        now_page = page_name(page());
        nodes_.push_back({.id = pages, .kind = Kind::pages, .box = {left, 58, std::min(wide, kit_.width(now_page, control_type) + 44), item}, .name = L"Página"});
        if (at_ == tabs) at_ = pages;
    } else {
        nodes_.push_back({.id = tabs, .kind = Kind::tabs, .box = {0, bar, side, height_ - bar}, .name = L"Páginas"});
        nodes_.push_back({.id = title, .kind = Kind::heading, .box = {left, 62, wide - 90, 32}, .name = now_page});
        if (at_ == pages) at_ = tabs;
    }
    heading_.say(now_page, false, time, .24, way != Way::direct && !heading_.text.empty());
    constexpr auto nobody = static_cast<std::size_t>(-1);
    node_owner_.resize(nodes_.size(), nobody);
    float y = 6, pending = 0;
    std::optional<std::size_t> radios;
    for (std::size_t i = 0; i < blocks_.size(); ++i) {
        const auto& block = blocks_[i];
        if (block.kind == Block::Kind::option && !radios) {
            y += std::exchange(pending, 0.f);
            radios = nodes_.size();
            nodes_.push_back({.id = group, .kind = Kind::group, .box = {left - 12, y, wide + 24, 0}, .flow = true, .name = page() == PanelPage::audio ? L"Como iniciar" : page() == PanelPage::power ? L"Perfil de desempenho" : page() == PanelPage::transfer ? L"Como importar" : page() == PanelPage::look ? L"Ao começar a ditar" : L"Modo de revisão"});
        }
        // A primeira linha depois de um título não leva traço.
        const bool after_title = i && (blocks_[i - 1].kind == Block::Kind::heading ||
            (blocks_[i - 1].kind == Block::Kind::paragraph && i > 1 && blocks_[i - 2].kind == Block::Kind::heading));
        const float across = block.slim ? std::min(640.f, wide) : wide;
        lay(block, left + (wide - across) / 2, across, y, pending, i == 0 || blocks_[i - 1].kind == Block::Kind::banner, !after_title && !block.bare);
        if (block.kind == Block::Kind::option) nodes_[*radios].box.h = y - nodes_[*radios].box.y;
        // O nome do bloco não muda com o que ele mostra, para o número novo surgir no lugar do antigo.
        const bool numbers = block.kind == Block::Kind::big || block.kind == Block::Kind::chart || block.kind == Block::Kind::metrics || block.kind == Block::Kind::clock || block.kind == Block::Kind::prizes_top;
        auto own = std::format(L"{}|{}|{}|{}|{}|{}|", static_cast<int>(block.kind), static_cast<int>(block.act), block.kind == Block::Kind::years ? 0 : block.entry, block.kind == Block::Kind::years ? 0 : block.day, block.group, block.place.name) + (numbers ? L"" : block.title);
        const auto twins = std::ranges::count_if(owners_, [&](const auto& one) { return one.starts_with(own + L'#'); });
        owners_.push_back(own + L'#' + std::to_wstring(twins));
        mark_owner_.resize(marks_.size(), i);
        node_owner_.resize(nodes_.size(), i);
        if (block.kind == Block::Kind::chart) plot_ = {true, shown_.period == Period::total && (shown_.year || block.bars.empty() || block.bars.front().key.starts_with(L"s")), shown_.period, shown_.year};
    }
    length_ = y + pending + (narrow_ ? 24 : 28);
    offset_ = std::clamp(offset_, 0.f, std::max(0.f, length_ - viewport().h));
    if (!narrow_) drift(drift_);
    if (toast_) {
        const float text = kit_.width(toast_->text, control_type), undo = toast_->undo == PanelAct::none ? -14 : kit_.width(L"Desfazer", button_type), w = std::min(32 + text + 14 + undo, width_ - 32);
        toast_box_ = {(width_ - w) / 2, height_ - 16 - 44, w, 44};
        nodes_.push_back({.id = text0 + static_cast<int>(nodes_.size()), .kind = Kind::text, .box = {toast_box_.x + 16, toast_box_.y, w - 46 - undo, 44}, .name = toast_->text});
        if (toast_->undo != PanelAct::none) nodes_.push_back({.id = static_cast<int>(toast_->undo), .kind = Kind::button, .box = {toast_box_.x + w - 16 - undo, toast_box_.y + 6, undo, 32}, .name = L"Desfazer"});
    }
    if (question_) lay_question();
    mark_owner_.resize(marks_.size(), nobody);
    node_owner_.resize(nodes_.size(), nobody);
    if (way == Way::flow) flow(was, time);
    else ghosts_.clear(), lag_.set(0), zoom_.reset(), turns_.clear();
    // As opções lado a lado: o fundo da escolhida desliza até ela.
    std::set<int> groups;
    for (const auto& n : nodes_) {
        if (n.kind != Kind::radio || !n.beside || !n.on) continue;
        const auto* whole = node(n.parent);
        if (!whole) continue;
        groups.insert(n.parent);
        auto& slide = slides_[n.parent];
        const Box to{n.box.x - whole->box.x, n.box.y - whole->box.y, n.box.w, n.box.h};
        const bool first = slide.on == nothing || way != Way::flow;
        for (auto [glide, value] : {std::pair{&slide.x, to.x}, {&slide.y, to.y}, {&slide.w, to.w}, {&slide.h, to.h}}) {
            if (first) glide->set(value);
            else if (glide->goal() != value) glide->go(value, time, .35);
        }
        if (slide.on == n.id) continue;
        slide.was = slide.on;
        slide.on = n.id;
        slide.ink.set(first ? 1.f : 0.f);
        if (!first) slide.ink.go(1, time, .25, Ease::smooth);
    }
    std::erase_if(slides_, [&](const auto& one) { return !groups.contains(one.first); });
    // As barras: as mesmas se ajustam, e as novas sobem da linha.
    if (!plot_.there || way == Way::direct) tall_.clear();
    else {
        const auto before = std::exchange(tall_, {});
        const bool same = way == Way::flow && plotted.there && plotted.period == plot_.period && plotted.year == plot_.year;
        for (const auto& n : nodes_) if (n.kind == Kind::bar) {
            const auto found = before.find(n.id);
            auto& tall = tall_[n.id] = same && found != before.end() ? found->second : Glide(0);
            if (tall.goal() != static_cast<float>(n.percent)) tall.go(static_cast<float>(n.percent), time, .5);
        }
    }
    if (way == Way::flow && plotted.weeks && plot_.weeks && counted && (plotted.year != plot_.year || zoom_)) {
        if (plotted.year != plot_.year) zoom(plotted, std::move(named), time);
    } else zoom_.reset();
    if (stirring(time)) animate();
    InvalidateRect(window_, nullptr, FALSE);
}
Box PanelWindow::viewport() const { const float left = narrow_ ? 0 : side; return {left, body_top, width_ - left, std::max(0.f, height_ - body_top)}; }
Box PanelWindow::view(int id) const {
    if (id >= choice0 && id < text0) return open_ ? choice_box(id - choice0) : Box{};
    if (id >= tab0 && id < tab0 + panel_pages) return {8, tab_top(id - tab0) - drift_, 220, 38};
    const auto* n = node(id);
    if (!n) return {};
    auto box = n->box;
    if (n->flow) box.y += body_top - offset_;
    return box;
}
Box PanelWindow::choice_box(int index) const {
    const auto from = view(open_);
    const auto list = items(open_);
    float w = from.w;
    for (const auto& one : list) w = std::max(w, kit_.width(one.text, control_type) + 56);
    w = std::min(w, width_ - 16);
    const int seen = std::min(static_cast<int>(list.size()), longest_list);
    Box all{std::min(from.x, width_ - w - 8), from.y + from.h + 4, w, item * seen + 10};
    // Sem lugar embaixo, abre para cima.
    if (all.y + all.h > height_ - 8) all.y = std::max(bar + 4, std::min(from.y - 4 - all.h, height_ - 8 - all.h));
    if (index < 0) return all;
    if (index < roll_ || index >= roll_ + seen) return {};
    return {all.x + 5, all.y + 5 + item * (index - roll_), all.w - 10, item};
}
const wchar_t* PanelWindow::heading_name() const {
    return std::ranges::any_of(blocks_, [](const Block& block) { return block.kind == Block::Kind::prizes_top; }) ? L"Conquistas" : page_name(page());
}
int PanelWindow::hit(float x, float y) const {
    if (question_) {
        for (const auto& n : nodes_) if (n.above && n.kind != Kind::group && n.box.contains(x, y)) return n.id;
        return question_box_.contains(x, y) ? question : nothing;
    }
    if (open_ && choice_box(-1).contains(x, y)) {
        for (int i = 0; i < static_cast<int>(items(open_).size()); ++i) if (const auto box = choice_box(i); box.w > 0 && box.contains(x, y)) return choice0 + i;
        return nothing;
    }
    if (toast_ && toast_->undo == PanelAct::none && toast_box_.contains(x, y)) return nothing;
    if (toast_ && toast_box_.contains(x, y)) return view(static_cast<int>(toast_->undo)).contains(x, y) ? static_cast<int>(toast_->undo) : nothing;
    if (!narrow_ && x < side) {
        for (int i = 0; i < panel_pages; ++i) if (y > bar && view(tab0 + i).contains(x, y)) return tab0 + i;
        return y > bar ? tabs : nothing;
    }
    const auto seen = viewport();
    // O ano embaixo do desenho é o mesmo da lista de anos.
    if (seen.contains(x, y)) for (const auto& mark : marks_) if (mark.link && Box{mark.box.x - 4, mark.box.y + body_top - offset_, mark.box.w + 8, mark.box.h}.contains(x, y)) return mark.link;
    int around = nothing;
    for (const auto& n : nodes_) {
        if (n.id == tabs || (n.flow && !seen.contains(x, y)) || !shown(n).contains(x, y)) continue;
        if (n.kind != Kind::group) return n.id;
        around = n.id;
    }
    return around;
}
std::vector<int> PanelWindow::stops() const {
    std::vector<int> ids;
    for (const auto& n : nodes_) {
        if (!n.enabled || (question_ && !n.above)) continue;
        if (n.kind == Kind::tabs || n.kind == Kind::pages || n.kind == Kind::toggle || n.kind == Kind::button || n.kind == Kind::slider || n.kind == Kind::press || n.kind == Kind::field || n.kind == Kind::drawer) ids.push_back(n.id);
        // As barras do desenho também são uma parada só, na última em que o foco esteve.
        if (n.kind == Kind::bar) {
            const auto mates = children(n.parent);
            const auto has = [&](int id) { return std::ranges::find(mates, id) != mates.end(); };
            if (n.id == (has(at_) ? at_ : has(bar_) ? bar_ : mates.front())) ids.push_back(n.id);
        }
        // Um grupo de opções é uma parada só, na opção em uso, ou na primeira se nenhuma está.
        if (n.kind != Kind::radio) continue;
        const auto mates = children(n.parent);
        const bool any = std::ranges::any_of(mates, [&](int id) { return node(id)->on; });
        if (any ? n.on : n.id == mates.front()) ids.push_back(n.id);
    }
    return ids;
}
int PanelWindow::focused() const { return open_ && open_ == at_ ? choice0 + pick_ : at_ == tabs ? tab0 + page_ : at_; }

// ---------- ações ----------

void PanelWindow::moved(int id) { if (root_) root_->raise(id, UIA_AutomationFocusChangedEventId); }
void PanelWindow::focus(int id, bool keyed) {
    leaving_ = false;
    if (at_ == word_spelling && id != at_) leave_word();
    const auto* n = node(id);
    if (!n || !n->enabled || (question_ && !n->above)) return;
    if (n->kind == Kind::field) use_field(id);
    if (n->kind == Kind::bar) bar_ = id;
    if (open_ && id != open_) open_ = nothing, vanish(last_menu_, .15);
    at_ = id;
    keyed_ = keyed;
    if (GetFocus() != window_ && IsWindowVisible(window_)) SetFocus(window_);
    if (n->flow) reveal(view(id));
    moved(focused());
    blink();
    InvalidateRect(window_, nullptr, FALSE);
}
// O controle com o foco saiu da página. O foco vai para o que ficou no lugar dele.
void PanelWindow::refocus() {
    if (const auto* n = node(at_); n && n->enabled) return;
    const auto act = static_cast<PanelAct>(at_);
    const auto within = [&](std::initializer_list<PanelAct> list) { return std::find(list.begin(), list.end(), act) != list.end(); };
    std::vector<PanelAct> next;
    if (within({PanelAct::engine_stop, PanelAct::engine_check, PanelAct::engine_choose})) next = {PanelAct::engine_stop, PanelAct::engine_check, PanelAct::engine_choose};
    if (within({PanelAct::reviewer_stop, PanelAct::reviewer_check, PanelAct::reviewer_choose})) next = {PanelAct::reviewer_stop, PanelAct::reviewer_check, PanelAct::reviewer_choose};
    if (within({PanelAct::test, PanelAct::test_stop})) next = {PanelAct::test, PanelAct::test_stop};
    if (within({PanelAct::undo_wipe})) next = {static_cast<PanelAct>(search_field), PanelAct::history_on};
    if (within({PanelAct::undo_keys})) next = {PanelAct::default_keys};
    if (within({PanelAct::give_up})) next = {static_cast<PanelAct>(left_key_)};
    if (within({PanelAct::see_star, PanelAct::resume_review})) next = {PanelAct::see_star, PanelAct::resume_review};
    if (within({PanelAct::load, PanelAct::release})) next = {PanelAct::load, PanelAct::release};
    // A frase saiu, ou o campo fechou. O lugar mais perto é o botão de adicionar da mesma ação.
    const auto* gone = slot(at_);
    if (at_ == phrase_field || (gone && gone->what == Slot::What::phrase)) next = {static_cast<PanelAct>(static_cast<int>(PanelAct::add_phrase) + left_say_)};
    if (gone && gone->what != Slot::What::phrase && gone->what < Slot::What::copy && !facts_.places.list.empty()) {
        const auto& near_one = facts_.places.list[std::min(left_row_, static_cast<int>(facts_.places.list.size()) - 1)];
        // As teclas somem quando o destino deixa de enviar, e a linha continua lá.
        const auto* same = row(*gone);
        next = {static_cast<PanelAct>(same ? slot_id({Slot::What::list, same->name, same->site}) : slot_id({Slot::What::remove, near_one.name, near_one.site}))};
    }
    // O que apagava ou mantinha some com a resposta. A chave do mesmo item continua lá.
    if (const int which = static_cast<int>(act) - static_cast<int>(PanelAct::folder_history); which >= 0 && act <= PanelAct::leave_statistics) next = {static_cast<PanelAct>(static_cast<int>(PanelAct::keep_history) + which % static_cast<int>(keep_count))};
    if (within({PanelAct::wipe_again, PanelAct::keep_again, PanelAct::ask_all})) next = {PanelAct::ask_all, PanelAct::keep_history};
    if (within({PanelAct::history_on, PanelAct::clear_search, PanelAct::see_more})) next = {static_cast<PanelAct>(search_field)};
    if (page() == PanelPage::history && gone) {
        // As respostas do dia entram no lugar do botão dele, e o botão volta com a desistência.
        if (gone->what >= Slot::What::day && std::ranges::any_of(blocks_, [&](const Block& b) { return b.kind == Block::Kind::day && std::to_wstring(b.day) == gone->name; }))
            next = {static_cast<PanelAct>(slot_id({gone->what == Slot::What::day ? Slot::What::no : Slot::What::day, gone->name}))};
        else if (found(*gone)) next = {static_cast<PanelAct>(slot_id({Slot::What::erase, gone->name}))};
        else {
            std::vector<const Block*> list;
            for (const auto& block : blocks_) if (block.kind == Block::Kind::entry) list.push_back(&block);
            if (!list.empty()) next = {static_cast<PanelAct>(slot_id({Slot::What::copy, std::to_wstring(list[std::min<std::size_t>(left_row_, list.size() - 1)]->entry)}))};
        }
        next.push_back(static_cast<PanelAct>(search_field));
        next.push_back(PanelAct::history_on);
    }
    if (within({PanelAct::save_transfer})) next = {PanelAct::pack_preferences, PanelAct::pack_commands, PanelAct::pack_places, PanelAct::pack_dictionary};
    if (within({PanelAct::open_transfer, PanelAct::join_items, PanelAct::replace_items, PanelAct::import_items, PanelAct::leave_import}))
        next = {facts_.transfer.replace ? PanelAct::replace_items : PanelAct::join_items, PanelAct::leave_import, PanelAct::open_transfer};
    if (page() == PanelPage::figures) {
        next = {static_cast<PanelAct>(static_cast<int>(PanelAct::period_today) + static_cast<int>(shown_.period)), PanelAct::keep_again, PanelAct::read_again, PanelAct::see_keeping};
        if (gone && gone->what == Slot::What::year) next.insert(next.begin(), static_cast<PanelAct>(slot_id({Slot::What::year, L"0"})));
        // O dia ou a semana virou, e a barra saiu do desenho.
        if (gone && gone->what == Slot::What::bar) if (const auto bars = children(chart_group); !bars.empty()) next.insert(next.begin(), static_cast<PanelAct>(bars.front()));
    }
    if (page() == PanelPage::words) next = {within({PanelAct::create_word, PanelAct::cancel_word}) ? PanelAct::add_word : static_cast<PanelAct>(search_field), PanelAct::add_word};
    const bool fallen = within({PanelAct::usual});
    at_ = fallen && node(microphone) ? static_cast<int>(microphone) : narrow_ ? pages : tabs;
    for (const auto a : next) if (const auto* n = node(static_cast<int>(a)); n && n->enabled) { at_ = static_cast<int>(a); break; }
    if (GetFocus() == window_) moved(focused());
}
void PanelWindow::step(bool back) {
    const auto ids = stops();
    if (ids.empty()) return;
    const int size = static_cast<int>(ids.size()), found = static_cast<int>(std::ranges::find(ids, at_) - ids.begin());
    focus(ids[found == size ? 0 : (found + (back ? size - 1 : 1)) % size]);
}
void PanelWindow::reveal(const Box& box) {
    const auto seen = viewport();
    if (box.y - 12 < seen.y) glide(offset_ + box.y - 12 - seen.y);
    else if (box.y + box.h + 12 > seen.y + seen.h) glide(offset_ + std::min(box.y - 12 - seen.y, box.y + box.h + 12 - seen.y - seen.h));
}
void PanelWindow::scroll(float y) {
    const float next = std::clamp(y, 0.f, std::max(0.f, length_ - viewport().h));
    if (next == offset_) return;
    offset_ = next;
    lag_.set(0);
    InvalidateRect(window_, nullptr, FALSE);
}
void PanelWindow::glide(float y) {
    const float next = std::clamp(y, 0.f, std::max(0.f, length_ - viewport().h));
    if (next == offset_) return;
    if (!motion_) return scroll(y);
    const double time = now();
    lag_.set(lag_.at(time) + offset_ - next);
    lag_.go(0, time, .25);
    offset_ = next;
    animate();
}
void PanelWindow::show_prizes(bool shown) {
    fold();
    shown_.prizes = shown;
    offset_ = 0;
    turn_page();
    mark_from_ = tab_top(page_) + 19;
    sift();
    focus(static_cast<int>(shown ? PanelAct::leave_prizes : PanelAct::see_prizes), keyed_);
    animate();
}
void PanelWindow::go(int page) {
    leaving_ = false;
    // A tela de conquistas e o teste de digitação são de Estatísticas, e a lista volta para ela.
    if (page == page_ && shown_.trial.open()) return stop_typing(Trial::Stopped::person);
    if (page == page_ && shown_.trial.stage() != Trial::Stage::none) return leave_typing();
    if (page == page_ && shown_.prizes) return show_prizes(false);
    if (page == page_ || page < 0 || page >= panel_pages) return;
    fold();
    question_.reset();
    leave_word();
    // Sair da página cancela o teste, sem guardar nada.
    wipe_typing();
    shown_.trial.leave();
    empty_field();
    past_ = {};
    words_ = {.by_name = words_.by_name};
    // O teste de nível e a troca de tecla acabam aqui, antes de a outra página aparecer.
    if (turned) turned();
    mark_from_ = tab_top(page_) + 19;
    page_ = page;
    offset_ = 0;
    turn_page();
    bar_ = nothing;
    shown_.year = 0, shown_.prizes = false;
    blocks_ = compose_page(this->page(), facts_, past_, words_, shown_);
    arrange();
    root_->renewed();
    root_->raise(tab0 + page_, UIA_SelectionItem_ElementSelectedEventId);
    if (!node(at_)) at_ = narrow_ ? pages : tabs;
    if (GetFocus() == window_) moved(focused());
    animate();
}
// Em janela baixa, a lista de páginas rola e a página atual fica à vista.
void PanelWindow::drift(float y) {
    const float room = height_ - bar, top = tab_top(page_) - bar - 8, whole = tab_top(panel_pages - 1) + 50 - bar;
    if (y > top) y = top;
    if (y < top + 54 - room) y = top + 54 - room;
    drift_ = std::clamp(y, 0.f, std::max(0.f, whole - room));
}
void PanelWindow::unfold(int list) {
    open_ = list;
    roll_ = 0;
    unfolded_ = now();
    root_->changed(list, UIA_ExpandCollapseExpandCollapseStatePropertyId, ExpandCollapseState_Collapsed, ExpandCollapseState_Expanded);
    const auto all = items(list);
    point(static_cast<int>(std::ranges::find(all, true, &Item::on) - all.begin()));
    animate();
}
void PanelWindow::fold() {
    const int list = std::exchange(open_, static_cast<int>(nothing));
    if (!list) return;
    vanish(last_menu_, .15);
    root_->changed(list, UIA_ExpandCollapseExpandCollapseStatePropertyId, ExpandCollapseState_Expanded, ExpandCollapseState_Collapsed);
    moved(focused());
    InvalidateRect(window_, nullptr, FALSE);
}
void PanelWindow::point(int index) {
    pick_ = std::clamp(index, 0, std::max(0, static_cast<int>(items(open_).size()) - 1));
    roll_ = std::clamp(roll_, pick_ - longest_list + 1, pick_);
    roll_ = std::max(roll_, 0);
    moved(focused());
    InvalidateRect(window_, nullptr, FALSE);
}
void PanelWindow::use_field(int id) {
    if (page() != PanelPage::words || id == field_) return;
    parked_[field_] = std::exchange(typed_, written(id));
    parked_.erase(id);
    field_ = id;
    caret_ = anchor_ = typed_.size();
    shift_ = 0;
    if (node(id)) place_caret(caret_, false);
}
void PanelWindow::fill_field(int id, const std::wstring& text) {
    if (id != field()) { parked_[id] = text; return; }
    typed_ = text;
    caret_ = anchor_ = typed_.size();
    shift_ = 0;
}
const std::wstring& PanelWindow::written(int id) const {
    static const std::wstring none;
    if (id == field()) return typed_;
    const auto found = parked_.find(id);
    return found == parked_.end() ? none : found->second;
}
bool PanelWindow::amend(WordEdit::What what, const std::wstring& text, std::wstring WordsView::* reason) {
    if (!change_word || amending_) return false;
    const bool failed = facts_.failed;
    amending_ = true;
    const auto why = change_word({what, words_.open, text});
    amending_ = false;
    words_.misspelled.clear(), words_.misheard.clear(), words_.misplaced.clear(), words_.contested.clear();
    if (why && reason) words_.*reason = *why;
    if (facts_.failed && !failed) tell(L"Não deu para guardar. A mudança vale até o Enuncy fechar.");
    // O arquivo pode ter mudado por fora, mesmo com a mudança recusada. Com outra grafia, quem pediu acerta o termo aberto.
    if (why || what != WordEdit::What::spell) follow_word();
    return !why;
}
void PanelWindow::follow_word() {
    if (facts_.words.locked) words_.fresh = false;
    if (words_.open.empty()) return;
    const auto at = facts_.words.list ? facts_.words.list->find(words_.open) : std::nullopt;
    if (!at) { words_.open.clear(); return; }
    const auto& now = facts_.words.list->list()[*at].spelling;
    if (written(word_spelling) == words_.open) fill_field(word_spelling, now);
    words_.open = now;
}
void PanelWindow::open_word(const std::wstring& spelling) {
    words_.open = spelling;
    words_.fresh = false;
    words_.misspelled.clear(), words_.misheard.clear(), words_.misplaced.clear(), words_.contested.clear();
    tried_.clear();
    fill_field(word_spelling, spelling);
    fill_field(word_heard, L"");
}
void PanelWindow::create_word() {
    const auto text = written(word_spelling);
    if (!amend(WordEdit::What::add, text, &WordsView::misspelled)) {
        sift();
        focus(word_spelling, keyed_);
        return tell(words_.misspelled);
    }
    const auto at = facts_.words.list ? facts_.words.list->find(text) : std::nullopt;
    open_word(at ? facts_.words.list->list()[*at].spelling : std::wstring());
    sift();
    focus(word_heard, keyed_);
}
void PanelWindow::respell_word() {
    const auto text = tried_ = written(word_spelling), was = words_.open;
    if (text == was) return;
    if (amend(WordEdit::What::spell, text, &WordsView::misspelled)) {
        const auto at = facts_.words.list ? facts_.words.list->find(text) : std::nullopt;
        words_.open = at ? facts_.words.list->list()[*at].spelling : std::wstring();
        fill_field(word_spelling, words_.open);
        tried_.clear();
        // A linha é a mesma, então o número dela também.
        const auto old = numbers_.find({Slot::What::term, was});
        if (const Slot now{Slot::What::term, words_.open}; old != numbers_.end() && !numbers_.contains(now)) {
            const int number = old->second;
            numbers_.erase(old);
            numbers_[now] = number;
            slots_[number] = now;
        }
    }
    sift();
    tell(words_.misspelled);
}
void PanelWindow::hear_word() {
    const auto text = written(word_heard);
    if (std::ranges::all_of(text, [](wchar_t c) { return iswspace(c) != 0; })) return;
    if (amend(WordEdit::What::hear, text, &WordsView::misheard)) fill_field(word_heard, L"");
    sift();
    tell(words_.misheard);
}
void PanelWindow::leave_word() {
    if (page() != PanelPage::words || words_.open.empty() || words_.fresh || amending_ || question_ || !node(word_spelling)) return;
    if (const auto& text = written(word_spelling); text != words_.open && text != tried_) respell_word();
}
// Falso se o controle não é do dicionário.
bool PanelWindow::act_word(int id) {
    if (const auto* s = slot(id)) {
        const auto one = *s;
        if (one.what == Slot::What::variant) {
            amend(WordEdit::What::unhear, one.name, &WordsView::misheard);
            sift();
            focus(word_heard, keyed_);
            tell(words_.misheard);
        } else {
            const bool closing = words_.open == one.name;
            open_word(closing ? std::wstring() : one.name);
            sift();
            root_->changed(id, UIA_ExpandCollapseExpandCollapseStatePropertyId, closing, !closing);
            if (!closing) reveal(view(static_cast<int>(PanelAct::remove_word)));
            reveal(view(id));
        }
        return true;
    }
    switch (static_cast<PanelAct>(id)) {
    case PanelAct::add_word:
        open_word({});
        words_.fresh = true;
        sift();
        focus(word_spelling, keyed_);
        return true;
    case PanelAct::create_word: create_word(); return true;
    case PanelAct::cancel_word:
        open_word({});
        sift();
        return true;
    case PanelAct::pause_word:
        amend(WordEdit::What::pause, {}, &WordsView::contested);
        sift();
        tell(words_.contested);
        return true;
    case PanelAct::remove_word: case PanelAct::clear_words:
        if (amend(id == static_cast<int>(PanelAct::remove_word) ? WordEdit::What::remove : WordEdit::What::clear, {}, nullptr)) open_word({});
        sift();
        return true;
    case PanelAct::see_more: words_.most += 100; sift(); return true;
    default: return false;
    }
}
void PanelWindow::act(int id) {
    if (id >= choice0 && id < text0) { if (open_) choose(id - choice0); return; }
    if (id >= tab0 && id < tab0 + panel_pages) { go(id - tab0); return; }
    const auto* n = node(id);
    if (!n || !n->enabled || (question_ && !n->above)) return;
    if (page() == PanelPage::words && !question_) {
        if (at_ != word_spelling || id != at_) leave_word();
        // A grafia nova pode ter tirado este controle da página.
        n = node(id);
        if (!n || !n->enabled || act_word(id)) return;
    }
    if (n->above && n->kind == Kind::button) return answer(id == static_cast<int>(PanelAct::accept));
    if (n->kind == Kind::pages) { if (open_) fold(); else { focus(id, keyed_); unfold(id); } return; }
    if (n->kind != Kind::radio && n->kind != Kind::toggle && n->kind != Kind::button && n->kind != Kind::press && n->kind != Kind::drawer) return;
    if (const auto* s = slot(id)) {
        // Por cópia, porque a página muda no meio do caminho.
        const auto now = *s;
        if (now.what == Slot::What::phrase) { if (drop_phrase) drop_phrase(now.name); return; }
        if (now.what == Slot::What::year) {
            if (n->on) return;
            shown_.year = std::stoi(now.name);
            bar_ = nothing;
            sift();
            return root_->raise(id, UIA_SelectionItem_ElementSelectedEventId);
        }
        if (now.what >= Slot::What::day) {
            const int day = std::stoi(now.name);
            if (now.what == Slot::What::yes) { if (drop_day) drop_day(day); return; }
            past_.sure_day.reset();
            if (now.what == Slot::What::day) past_.sure_day = day, sure_at_ = this->now();
            sift();
            return tell(now.what == Slot::What::day ? L"Confirme para apagar o dia" : L"O dia continua guardado");
        }
        if (now.what >= Slot::What::copy) {
            const auto* at = this->found(now);
            if (!at) return;
            if (past) past(Entry(*at), now.what == Slot::What::copy ? Past::copy : now.what == Slot::What::reopen ? Past::reopen : Past::erase);
            return;
        }
        const auto* found = row(now);
        if (!found || !change_place) return;
        const auto at = *found;
        if (now.what == Slot::What::remove) return change_place(at, {});
        const auto part = now.what == Slot::What::ctrl ? SendKey::ctrl_enter : now.what == Slot::What::alt ? SendKey::alt_enter : SendKey::shift_enter;
        return change_place(at, Wish{Act::send, static_cast<SendKey>(static_cast<unsigned>(at.wish.key) ^ static_cast<unsigned>(part))});
    }
    if ((id >= static_cast<int>(PanelAct::ask_history) && id <= static_cast<int>(PanelAct::ask_statistics)) || id == static_cast<int>(PanelAct::ask_all)) return confirm(wipe_question(static_cast<PanelAct>(id), facts_.privacy));
    if (id == static_cast<int>(PanelAct::ask_history_text))
        return confirm({L"Salvar o histórico como texto?", {{L"O arquivo fica legível para quem o abrir. O histórico cifrado continua aqui."}}, L"Escolher onde salvar", PanelAct::save_history_text});
    if (id == static_cast<int>(PanelAct::ask_restart)) return confirm({L"Apagar o arquivo e recomeçar?",
        {{L"Saem todos os números guardados nele, mesmo os que o Enuncy não entendeu. A conta recomeça do zero no próximo ditado. Não há como desfazer."}}, L"Apagar e recomeçar", PanelAct::wipe_statistics});
    if (id >= static_cast<int>(PanelAct::period_today) && id <= static_cast<int>(PanelAct::period_total)) {
        if (n->on) return;
        shown_ = {.period = static_cast<Period>(id - static_cast<int>(PanelAct::period_today)), .trial = shown_.trial};
        bar_ = nothing;
        sift();
        root_->raise(id, UIA_SelectionItem_ElementSelectedEventId);
        return;
    }
    if (id == static_cast<int>(PanelAct::start_typing)) return start_typing();
    if (id == static_cast<int>(PanelAct::cancel_typing)) return stop_typing(Trial::Stopped::person);
    if (id == static_cast<int>(PanelAct::leave_typing)) return leave_typing();
    if (id == static_cast<int>(PanelAct::see_prizes) || id == static_cast<int>(PanelAct::leave_prizes)) return show_prizes(id == static_cast<int>(PanelAct::see_prizes));
    if (id == static_cast<int>(PanelAct::see_keeping)) {
        go(PanelPage::privacy);
        return focus(static_cast<int>(PanelAct::keep_statistics), keyed_);
    }
    if (id == static_cast<int>(PanelAct::see_notes)) {
        go(PanelPage::look);
        return focus(static_cast<int>(PanelAct::notes), keyed_);
    }
    if (id == static_cast<int>(PanelAct::see_privacy)) return go(PanelPage::privacy);
    if (id == static_cast<int>(PanelAct::see_history)) {
        go(PanelPage::history);
        focus(static_cast<int>(PanelAct::ask_history_text), keyed_);
        leaving_ = !node(static_cast<int>(PanelAct::ask_history_text));
        return;
    }
    if (id == static_cast<int>(PanelAct::see_learning)) {
        go(PanelPage::privacy);
        return focus(static_cast<int>(PanelAct::keep_learning), keyed_);
    }
    if (id == static_cast<int>(PanelAct::see_more)) { past_.most += 100; return sift(); }
    if (id == static_cast<int>(PanelAct::clear_search)) {
        write(search_field, {});
        return focus(search_field, keyed_);
    }
    // Escolher de novo o modo em uso só religa o que a estrela suspendeu.
    if (n->kind == Kind::radio && n->on && !facts_.resting) return;
    // A nova tecla chega por esta janela, então o teclado precisa estar nela.
    if (id >= static_cast<int>(PanelAct::key_start) && id <= static_cast<int>(PanelAct::key_cancel)) {
        left_key_ = id;
        focus(id, keyed_);
    }
    if (ask) ask(static_cast<PanelAct>(id));
}
// Uma tecla sendo trocada recebe tudo antes da página. Verdadeiro se a mensagem acabou aqui.
bool PanelWindow::capture(UINT message, WPARAM key, LPARAM detail) {
    if (facts_.audio.capturing < 0 || !pressed) return false;
    const auto held = [&] {
        return (down(VK_CONTROL) ? MOD_CONTROL : 0u) | (down(VK_MENU) ? MOD_ALT : 0u) | (down(VK_SHIFT) ? MOD_SHIFT : 0u) | (down(VK_LWIN) || down(VK_RWIN) ? MOD_WIN : 0u);
    };
    const auto modifier = [](WPARAM k) { return k == VK_CONTROL || k == VK_MENU || k == VK_SHIFT || k == VK_LWIN || k == VK_RWIN; };
    if (message == WM_XBUTTONDOWN || message == WM_XBUTTONDBLCLK) {
        pressed({held(), GET_XBUTTON_WPARAM(key) == XBUTTON1 ? UINT{VK_XBUTTON1} : UINT{VK_XBUTTON2}});
        return true;
    }
    if (message == WM_XBUTTONUP || message == WM_CHAR || message == WM_SYSCHAR) return true;
    if (message == WM_KEYDOWN || message == WM_SYSKEYDOWN) {
        // A repetição de uma tecla presa não é outra escolha.
        if (detail & (1 << 30)) return true;
        if (modifier(key)) { mods_ = held(); return true; }
        last_down_ = key;
        const Chord made{held(), static_cast<UINT>(key)};
        // Esc desiste, menos ao trocar a tecla que cancela.
        if (made == Chord{0, VK_ESCAPE} && facts_.audio.capturing != 3) { if (ask) ask(PanelAct::give_up); }
        else pressed(made);
        return true;
    }
    if (message == WM_KEYUP || message == WM_SYSKEYUP) {
        if (modifier(key)) return true;
        // Uma combinação que é de outro programa não desce aqui. Só a subida da tecla chega.
        const bool ours = std::exchange(last_down_, WPARAM{0}) == key;
        if (const Chord made{mods_, static_cast<UINT>(key)}; !ours && mods_ && unfit(made).empty()) pressed(made);
        return true;
    }
    return false;
}

// Verdadeiro se a tecla era da janela.
bool PanelWindow::command(WPARAM key) {
    const bool shift = down(VK_SHIFT), ctrl = down(VK_CONTROL), alt = down(VK_MENU);
    const bool forward = key == VK_DOWN || key == VK_RIGHT, back = key == VK_UP || key == VK_LEFT;
    if (key != VK_SHIFT && key != VK_CONTROL && key != VK_MENU) keyed_ = true;
    if (open_) {
        if (key == VK_TAB) { fold(); step(shift); }
        else if (key == VK_ESCAPE || (alt && key == VK_UP)) fold();
        else if (key == VK_RETURN || key == VK_SPACE) choose(pick_);
        else if (key == VK_HOME || key == VK_END) point(key == VK_HOME ? 0 : static_cast<int>(items(open_).size()));
        else if (forward || back) point(pick_ + (forward ? 1 : -1));
        return true;
    }
    if (question_) {
        if (key == VK_TAB || key == VK_LEFT || key == VK_RIGHT) step(key == VK_TAB ? shift : key == VK_LEFT);
        else if (key == VK_ESCAPE) answer(false);
        else if (key == VK_RETURN || key == VK_SPACE) act(at_);
        InvalidateRect(window_, nullptr, FALSE);
        return true;
    }
    if (now() - last_key_ < calm && !shown_.trial.open() && shown_.trial.stage() != Trial::Stage::none && !ctrl && !alt && key != VK_ESCAPE && key != VK_TAB) { last_key_ = now(); return true; }
    if (key == VK_TAB && !ctrl && !alt) { step(shift); return true; }
    if (at_ == field() && node(at_) && edit(key, ctrl, alt, shift)) return true;
    // O campo da frase nova fecha antes da janela.
    if (key == VK_ESCAPE && facts_.voice.adding >= 0 && page() == PanelPage::voice) { if (ask) ask(PanelAct::give_up); return true; }
    // Um pedido de apagar pela metade, e depois a busca, também.
    if (key == VK_ESCAPE && page() == PanelPage::history && past_.sure_day) { past_.sure_day.reset(); sift(); return true; }
    if (key == VK_ESCAPE && page() == PanelPage::history && !typed_.empty()) { write({}); focus(search_field, keyed_); return true; }
    // No dicionário, a grafia pela metade volta, depois o termo fecha, e depois a busca.
    if (key == VK_ESCAPE && page() == PanelPage::words) {
        if (!words_.open.empty() && written(word_spelling) != words_.open) {
            fill_field(word_spelling, words_.open);
            tried_.clear(), words_.misspelled.clear();
            sift();
            return true;
        }
        if (words_.fresh) { act_word(static_cast<int>(PanelAct::cancel_word)); return true; }
        if (!words_.open.empty()) {
            const int row = slot_id({Slot::What::term, words_.open});
            open_word({});
            sift();
            focus(row, keyed_);
            return true;
        }
        if (!words_.query.empty()) { write(search_field, {}); focus(search_field, keyed_); return true; }
    }
    // O teste aberto fecha antes da janela.
    if (key == VK_ESCAPE && facts_.audio.testing && page() == PanelPage::audio) { if (ask) ask(PanelAct::test_stop); return true; }
    // A prévia de uma importação também.
    if (key == VK_ESCAPE && facts_.transfer.stage == TransferFacts::Stage::preview && page() == PanelPage::transfer) { if (ask) ask(PanelAct::leave_import); return true; }
    // O teste de digitação para, ou o resultado dele sai, antes de a janela fechar.
    if (key == VK_ESCAPE && page() == PanelPage::figures && shown_.trial.stage() != Trial::Stage::none) { shown_.trial.open() ? stop_typing(Trial::Stopped::person) : leave_typing(); return true; }
    // Conquistas volta para a página antes de a janela fechar.
    if (key == VK_ESCAPE && shown_.prizes) { show_prizes(false); return true; }
    if (key == VK_ESCAPE) { PostMessageW(window_, WM_CLOSE, 0, 0); return true; }
    if (ctrl || alt) {
        if (lists(at_) && alt && (forward || back)) { unfold(at_); return true; }
        return false;
    }
    const auto* n = node(at_);
    const auto kind = n ? n->kind : Kind::none;
    const bool press = key == VK_RETURN || key == VK_SPACE;
    if (kind == Kind::tabs && (forward || back)) { go((page_ + (forward ? 1 : panel_pages - 1)) % panel_pages); return true; }
    if (kind == Kind::tabs && (key == VK_HOME || key == VK_END)) { go(key == VK_HOME ? 0 : panel_pages - 1); return true; }
    if (kind == Kind::pages && (press || forward || back || key == VK_F4)) { unfold(at_); return true; }
    if (kind == Kind::slider) {
        const int value = static_cast<int>(n->percent), by = key == VK_UP || key == VK_RIGHT ? 1 : key == VK_DOWN || key == VK_LEFT ? -1 : key == VK_PRIOR ? 5 : key == VK_NEXT ? -5 : 0;
        if (by || key == VK_HOME || key == VK_END) {
            settle(key == VK_HOME ? opacity_least : key == VK_END ? opacity_most : value + by);
            return true;
        }
    }
    if (kind == Kind::radio && (forward || back)) {
        auto ids = children(n->parent);
        std::erase_if(ids, [&](int id) { return !node(id)->enabled; });
        const int size = static_cast<int>(ids.size()), at = static_cast<int>(std::ranges::find(ids, at_) - ids.begin());
        const int next = ids[(at + (forward ? 1 : size - 1)) % size];
        focus(next);
        act(next);
        return true;
    }
    if (kind == Kind::bar && (key == VK_LEFT || key == VK_RIGHT || key == VK_HOME || key == VK_END)) {
        const auto ids = children(n->parent);
        const int size = static_cast<int>(ids.size()), at = static_cast<int>(std::ranges::find(ids, at_) - ids.begin());
        focus(ids[key == VK_HOME ? 0 : key == VK_END ? size - 1 : (at + (key == VK_RIGHT ? 1 : size - 1)) % size]);
        return true;
    }
    if (press && n) { act(at_); return true; }
    if (key == VK_NEXT || key == VK_PRIOR) { glide(offset_ + (key == VK_NEXT ? 1 : -1) * viewport().h * .9f); return true; }
    if (key == VK_HOME || key == VK_END) { glide(key == VK_HOME ? 0 : length_); return true; }
    if (key == VK_DOWN || key == VK_UP) { glide(offset_ + (key == VK_DOWN ? 48 : -48)); return true; }
    return false;
}
// ---------- o campo da frase nova e o da busca ----------

void PanelWindow::blink() {
    if (!window_ || !options_.screen) return;
    const bool here = !question_ && at_ == field() && node(at_) && GetFocus() == window_;
    dark_ = false;
    const auto pace = GetCaretBlinkTime();
    if (here && motion_ && pace != INFINITE) SetTimer(window_, blink_timer, pace, nullptr);
    else KillTimer(window_, blink_timer);
    // O cursor do Windows, sem aparecer, diz à lupa e ao teclado de outros idiomas onde a pessoa escreve.
    DestroyCaret();
    if (!here) return;
    if (field() == copy_field) {
        const auto box = view(copy_field), at = copy_caret();
        const float s = unit();
        CreateCaret(window_, nullptr, 1, static_cast<int>(at.h * s));
        SetCaretPos(static_cast<int>((box.x + copy_side + at.x) * s), static_cast<int>((box.y + copy_top + at.y - climb_) * s));
        return;
    }
    const auto box = view(field());
    const float s = unit(), x = box.x + 12 - shift_ + kit_.width(typed_.substr(0, caret_), control_type);
    CreateCaret(window_, nullptr, 1, static_cast<int>(18 * s));
    SetCaretPos(static_cast<int>(x * s), static_cast<int>((box.y + (box.h - 18) / 2) * s));
}
void PanelWindow::place_caret(std::size_t at, bool keep) {
    caret_ = std::min(at, typed_.size());
    if (!keep) anchor_ = caret_;
    if (field() == copy_field) {
        // O campo rola com o cursor, sem folga embaixo.
        const auto here = copy_caret();
        const float seen = copy_height - 2 * copy_top;
        float whole = here.y + here.h;
        DWRITE_TEXT_METRICS metrics{};
        if (const auto made = copy_layout(); made && SUCCEEDED(made->GetMetrics(&metrics))) whole = std::max(whole, metrics.height);
        climb_ = std::clamp(climb_, here.y + here.h - seen, here.y);
        climb_ = std::clamp(climb_, 0.f, std::max(0.f, whole - seen));
        blink();
        InvalidateRect(window_, nullptr, FALSE);
        return;
    }
    // Uma frase maior que o campo anda com o cursor.
    const float seen = view(field()).w - 24, x = kit_.width(typed_.substr(0, caret_), control_type), all = kit_.width(typed_, control_type);
    shift_ = std::clamp(shift_, x - seen + 1, x);
    shift_ = std::clamp(shift_, 0.f, std::max(0.f, all + 1 - seen));
    blink();
    InvalidateRect(window_, nullptr, FALSE);
}
std::size_t PanelWindow::caret_at(float x) const {
    x -= view(field()).x + 12 - shift_;
    std::size_t at = 0;
    float before = 0;
    for (std::size_t i = 1; i <= typed_.size(); ++i) {
        const float here = kit_.width(typed_.substr(0, i), control_type);
        if (x > (before + here) / 2) at = i;
        before = here;
    }
    return at;
}
// Entra no lugar da seleção, até o limite do campo.
void PanelWindow::type(const std::wstring& text) {
    if (!node(field())) return;
    const auto [begin, end] = typing();
    typed_.replace(begin, end - begin, text, 0, longest(field()) - (typed_.size() - (end - begin)));
    place_caret(std::min(begin + text.size(), typed_.size()), false);
    root_->raise(field(), UIA_Text_TextChangedEventId);
    if (field() == copy_field) {
        last_key_ = now();
        const bool ready = shown_.trial.stage() == Trial::Stage::ready;
        if (shown_.trial.write(typed_, typing_now())) return end_typing();
        if (ready && shown_.trial.stage() == Trial::Stage::running) SetTimer(window_, typing_timer, 250, nullptr);
        return redraw_typing();
    }
    if (page() == PanelPage::words && field() != search_field) { if (field() == word_spelling) tried_.clear(); return; }
    if (page() == PanelPage::words && typed_ != words_.query) {
        words_.query = typed_;
        words_.most = 100;
        if (!words_.fresh) open_word({});
        sift();
        if (typed_.empty() || !facts_.words.list) return;
        const auto count = sorted(facts_.words.list, words_).size();
        return tell(count ? many(count, L" termo", L" termos") : L"Nada encontrado");
    }
    if (page() != PanelPage::history || typed_ == past_.query) return;
    // A lista muda a cada letra.
    past_ = {.query = typed_};
    sift();
    if (!typed_.empty()) {
        const auto count = matches(facts_.history, typed_).size();
        tell(count ? items_name(Keep::history, count) : L"Nada encontrado");
    }
}
bool PanelWindow::edit(WPARAM key, bool ctrl, bool alt, bool shift) {
    if (alt) return false;
    if (field() == copy_field) return edit_copy(key, ctrl, shift);
    const auto [begin, end] = typing();
    const auto word = [&](bool forward) {
        auto at = caret_;
        if (forward) {
            while (at < typed_.size() && typed_[at] != L' ') ++at;
            while (at < typed_.size() && typed_[at] == L' ') ++at;
        } else {
            while (at && typed_[at - 1] == L' ') --at;
            while (at && typed_[at - 1] != L' ') --at;
        }
        return at;
    };
    const auto cut = [&](std::size_t from, std::size_t to) { anchor_ = from; caret_ = to; type({}); };
    const auto copy = [&] {
        const auto bytes = (end - begin + 1) * sizeof(wchar_t);
        const auto memory = begin < end ? GlobalAlloc(GMEM_MOVEABLE | GMEM_ZEROINIT, bytes) : nullptr;
        if (!memory) return false;
        if (auto* at = static_cast<wchar_t*>(GlobalLock(memory))) typed_.copy(at, end - begin, begin);
        GlobalUnlock(memory);
        bool kept = false;
        if (OpenClipboard(window_)) {
            kept = EmptyClipboard() && SetClipboardData(CF_UNICODETEXT, memory);
            CloseClipboard();
        }
        if (!kept) GlobalFree(memory);
        return kept;
    };
    switch (key) {
    case VK_RETURN:
        if (field() == word_heard) hear_word();
        if (field() == word_spelling) words_.fresh ? create_word() : respell_word();
        if (field() == phrase_field && add_phrase) add_phrase(std::wstring(typed_)); return true;
    case VK_LEFT: place_caret(ctrl ? word(false) : !shift && begin < end ? begin : caret_ ? caret_ - 1 : 0, shift); return true;
    case VK_RIGHT: place_caret(ctrl ? word(true) : !shift && begin < end ? end : caret_ + 1, shift); return true;
    case VK_HOME: place_caret(0, shift); return true;
    case VK_END: place_caret(typed_.size(), shift); return true;
    case VK_BACK: if (begin < end) cut(begin, end); else if (caret_) cut(ctrl ? word(false) : caret_ - 1, caret_); return true;
    case VK_DELETE:
        if (shift && begin < end) { if (copy()) cut(begin, end); }
        else if (begin < end) cut(begin, end);
        else if (caret_ < typed_.size()) cut(caret_, ctrl ? word(true) : caret_ + 1);
        return true;
    case VK_SPACE: return true;
    case 'A': if (!ctrl) return false; anchor_ = 0; place_caret(typed_.size(), true); return true;
    case 'C': if (!ctrl) return false; copy(); return true;
    case 'X': if (!ctrl) return false; if (copy()) cut(begin, end); return true;
    case VK_INSERT: case 'V': {
        if (key == VK_INSERT ? !shift : !ctrl) { if (key == VK_INSERT && ctrl) copy(); return key == VK_INSERT; }
        std::wstring text;
        if (!OpenClipboard(window_)) return true;
        if (const auto memory = GetClipboardData(CF_UNICODETEXT)) if (const auto* at = static_cast<const wchar_t*>(GlobalLock(memory))) {
            // Só a primeira linha, e o bastante para passar do limite.
            text.assign(at, wcsnlen(at, std::min<std::size_t>(GlobalSize(memory) / sizeof(wchar_t), longest(field()) * 4)));
            GlobalUnlock(memory);
        }
        CloseClipboard();
        text.erase(std::min(text.find_first_of(L"\r\n"), text.size()));
        type(text);
        return true;
    }
    default: return false;
    }
}

// ---------- o teste de digitação ----------

void PanelWindow::start_typing() {
    fold();
    wipe_typing();
    // O campo não troca de lugar na memória, então nada do que foi digitado fica em um pedaço antigo dela.
    typed_.reserve(longest_copy + 1);
    shown_.prizes = false;
    shown_.trial.begin();
    offset_ = 0;
    turn_page();
    sift();
    focus(copy_field, keyed_);
    animate();
}
void PanelWindow::wipe_typing() {
    if (window_) KillTimer(window_, typing_timer);
    warned_ = false;
    if (page() != PanelPage::figures) return;
    typed_.resize(typed_.capacity());
    SecureZeroMemory(typed_.data(), typed_.size() * sizeof(wchar_t));
    typed_.clear();
    caret_ = anchor_ = 0;
    climb_ = 0;
}
void PanelWindow::redraw_typing() {
    auto next = compose_page(page(), facts_, past_, words_, shown_);
    if (next == blocks_) return;
    const auto before = nodes_.size();
    blocks_ = std::move(next);
    arrange();
    if (nodes_.size() != before) root_->renewed();
}
void PanelWindow::tick_typing() {
    if (shown_.trial.tick(typing_now())) return end_typing();
    if (shown_.trial.stage() != Trial::Stage::running) { KillTimer(window_, typing_timer); return; }
    if (shown_.trial.seconds_left() <= 10 && !std::exchange(warned_, true)) tell(L"Faltam dez segundos");
    redraw_typing();
}
void PanelWindow::end_typing() {
    wipe_typing();
    const bool done = shown_.trial.stage() == Trial::Stage::done;
    const auto speed = shown_.trial.speed();
    offset_ = 0;
    turn_page();
    sift();
    focus(static_cast<int>(done ? PanelAct::leave_typing : PanelAct::start_typing), keyed_);
    std::wstring told;
    for (const auto& block : blocks_) if (block.kind != Block::Kind::actions && block.kind != Block::Kind::banner) told += (told.empty() ? L"" : L" ") + block.title + (block.kind == Block::Kind::heading ? L"." : block.title.empty() ? L"" : L" ") + block.detail;
    tell(told);
    animate();
    if (chime) chime(Cue::typed);
    if (done && typed_speed) typed_speed(speed);
}
void PanelWindow::stop_typing(Trial::Stopped why) {
    if (!shown_.trial.open()) return;
    wipe_typing();
    shown_.trial.stop(why);
    offset_ = 0;
    turn_page();
    sift();
    focus(static_cast<int>(PanelAct::start_typing), keyed_);
    tell(L"Teste cancelado.");
    animate();
}
void PanelWindow::leave_typing() {
    if (shown_.trial.open()) return;
    shown_.trial.leave();
    offset_ = 0;
    turn_page();
    sift();
    const int period = static_cast<int>(PanelAct::period_today) + static_cast<int>(shown_.period);
    focus(node(period) ? period : static_cast<int>(PanelAct::start_typing), keyed_);
    animate();
}
void PanelWindow::refuse_paste() {
    if (!shown_.trial.open()) return;
    shown_.trial.refuse_paste();
    refused_ = now();
    if (chime) chime(Cue::refused);
    redraw_typing();
    tell(L"Colar não vale.");
    animate();
}
ComPtr<IDWriteTextLayout> PanelWindow::copy_layout() const { return kit_.layout(typed_, copy_type, std::max(1.f, view(copy_field).w - 2 * copy_side), true); }
Box PanelWindow::copy_caret() const {
    const auto made = copy_layout();
    DWRITE_HIT_TEST_METRICS metrics{};
    float x = 0, y = 0;
    if (made) made->HitTestTextPosition(static_cast<UINT32>(caret_), FALSE, &x, &y, &metrics);
    // Os espaços no fim de uma linha passam da largura dela.
    return {std::min(x, std::max(1.f, view(copy_field).w - 2 * copy_side)), y, 1.5f, copy_type.line};
}
std::size_t PanelWindow::copy_at(float x, float y) const {
    const auto made = copy_layout();
    const auto box = view(copy_field);
    BOOL after = FALSE, inside = FALSE;
    DWRITE_HIT_TEST_METRICS metrics{};
    if (!made || FAILED(made->HitTestPoint(x - box.x - copy_side, y - box.y - copy_top + climb_, &after, &inside, &metrics))) return typed_.size();
    return std::min<std::size_t>(metrics.textPosition + (after ? metrics.length : 0), typed_.size());
}
// Nada sai deste campo pela área de transferência, e nada entra por ela.
bool PanelWindow::edit_copy(WPARAM key, bool ctrl, bool shift) {
    const auto [begin, end] = typing();
    const auto word = [&](bool forward) {
        auto at = caret_;
        if (forward) {
            while (at < typed_.size() && typed_[at] != L' ') ++at;
            while (at < typed_.size() && typed_[at] == L' ') ++at;
        } else {
            while (at && typed_[at - 1] == L' ') --at;
            while (at && typed_[at - 1] != L' ') --at;
        }
        return at;
    };
    const auto cut = [&](std::size_t from, std::size_t to) { anchor_ = from; caret_ = to; type({}); };
    const auto box = view(copy_field);
    const auto here = [&] { const auto at = copy_caret(); return D2D1_POINT_2F{box.x + copy_side + at.x, box.y + copy_top + at.y - climb_ + at.h / 2}; };
    switch (key) {
    // Quem copia pode apertar Enter no fim da linha. Vale um espaço.
    case VK_RETURN: if (!ctrl) type(L" "); return true;
    case VK_LEFT: place_caret(ctrl ? word(false) : !shift && begin < end ? begin : caret_ ? caret_ - 1 : 0, shift); return true;
    case VK_RIGHT: place_caret(ctrl ? word(true) : !shift && begin < end ? end : caret_ + 1, shift); return true;
    case VK_UP: case VK_DOWN: { const auto at = here(); place_caret(copy_at(at.x, at.y + (key == VK_UP ? -1 : 1) * copy_type.line), shift); return true; }
    case VK_HOME: place_caret(ctrl ? 0 : copy_at(box.x, here().y), shift); return true;
    case VK_END: place_caret(ctrl ? typed_.size() : copy_at(box.x + box.w, here().y), shift); return true;
    case VK_BACK: if (begin < end) cut(begin, end); else if (caret_) cut(ctrl ? word(false) : caret_ - 1, caret_); return true;
    case VK_DELETE: if (begin < end) cut(begin, end); else if (caret_ < typed_.size()) cut(caret_, ctrl ? word(true) : caret_ + 1); return true;
    case VK_SPACE: return true;
    case 'A': if (!ctrl) return false; anchor_ = 0; place_caret(typed_.size(), true); return true;
    case 'C': case 'X': case 'Z': return ctrl;
    case 'V': if (!ctrl) return false; refuse_paste(); return true;
    case VK_INSERT: if (shift) refuse_paste(); return true;
    default: return false;
    }
}

// O meio do botão vai de 9 a 211 dos 220 da faixa.
void PanelWindow::slide(float x) {
    const auto box = view(opacity);
    const float part = std::clamp((x - box.x - 9) / (box.w - 18), 0.f, 1.f);
    settle(static_cast<int>(std::lround(opacity_least + part * (opacity_most - opacity_least))), false);
}
void PanelWindow::settle(int value, bool settled) {
    value = std::clamp(value, opacity_least, opacity_most);
    const auto* n = node(opacity);
    if (!n || !n->enabled || !set || (settled && !sliding_ && value == static_cast<int>(n->percent)) || (!settled && value == static_cast<int>(n->percent))) return;
    set(opacity, value, settled);
}
void PanelWindow::drag(float y) {
    if (!grab_) return;
    const float seen = viewport().h, thumb = std::max(32.f, seen * seen / length_);
    scroll((y - *grab_ - body_top) / std::max(1.f, seen - thumb) * (length_ - seen));
}

LRESULT CALLBACK PanelWindow::route(HWND window, UINT message, WPARAM w, LPARAM l) {
    if (message == WM_NCCREATE) SetWindowLongPtrW(window, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(reinterpret_cast<CREATESTRUCTW*>(l)->lpCreateParams));
    auto* self = reinterpret_cast<PanelWindow*>(GetWindowLongPtrW(window, GWLP_USERDATA));
    if (!self) return DefWindowProcW(window, message, w, l);
    if (message == WM_NCDESTROY) {
        SetWindowLongPtrW(window, GWLP_USERDATA, 0);
        self->window_ = nullptr;
        return DefWindowProcW(window, message, w, l);
    }
    self->window_ = window;
    return self->handle(message, w, l);
}
LRESULT PanelWindow::handle(UINT message, WPARAM w, LPARAM l) {
    const auto standard = [&] { return DefWindowProcW(window_, message, w, l); };
    if (message == WM_NCCALCSIZE) {
        if (!w) return standard();
        if (IsZoomed(window_)) {
            MONITORINFO info{sizeof(info), {}, {}, 0};
            GetMonitorInfoW(MonitorFromWindow(window_, MONITOR_DEFAULTTONEAREST), &info);
            reinterpret_cast<NCCALCSIZE_PARAMS*>(l)->rgrc[0] = info.rcWork;
        }
        return 0;
    }
    if (message == WM_GETMINMAXINFO) {
        auto* limits = reinterpret_cast<MINMAXINFO*>(l);
        limits->ptMinTrackSize = {MulDiv(480, dpi_, 96), MulDiv(360, dpi_, 96)};
        if (!options_.screen) limits->ptMaxTrackSize = {8000, 8000};
        return 0;
    }
    if (!root_) return standard();
    if (capture(message, w, l)) return message == WM_XBUTTONDOWN || message == WM_XBUTTONUP || message == WM_XBUTTONDBLCLK;
    const float s = unit();
    const auto place = [&](bool screen) {
        POINT p{GET_X_LPARAM(l), GET_Y_LPARAM(l)};
        if (screen) ScreenToClient(window_, &p);
        return D2D1_POINT_2F{p.x / s, p.y / s};
    };
    switch (message) {
    case WM_NCHITTEST: {
        const auto [x, y] = place(true);
        constexpr float grip = 6;
        if (!IsZoomed(window_)) {
            const bool a = x < grip, b = x >= width_ - grip, c = y < grip, d = y >= height_ - grip;
            if (c) return a ? HTTOPLEFT : b ? HTTOPRIGHT : HTTOP;
            if (d) return a ? HTBOTTOMLEFT : b ? HTBOTTOMRIGHT : HTBOTTOM;
            if (a || b) return a ? HTLEFT : HTRIGHT;
        }
        if (y >= bar) return HTCLIENT;
        return x >= width_ - 46 ? HTCLOSE : x >= width_ - 92 ? HTMAXBUTTON : x >= width_ - 138 ? HTMINBUTTON : HTCAPTION;
    }
    case WM_NCMOUSEMOVE: case WM_NCMOUSELEAVE: {
        const int next = message == WM_NCMOUSEMOVE && (w == HTCLOSE || w == HTMAXBUTTON || w == HTMINBUTTON) ? static_cast<int>(w) : 0;
        if (next != caption_) {
            caption_ = next;
            TRACKMOUSEEVENT track{sizeof(track), TME_LEAVE | TME_NONCLIENT, window_, 0};
            TrackMouseEvent(&track);
            InvalidateRect(window_, nullptr, FALSE);
        }
        return standard();
    }
    case WM_NCLBUTTONDOWN:
        // O Windows desenharia os botões antigos.
        if (w == HTCLOSE || w == HTMAXBUTTON || w == HTMINBUTTON) return 0;
        return standard();
    case WM_NCLBUTTONUP:
        if (w == HTCLOSE) PostMessageW(window_, WM_CLOSE, 0, 0);
        else if (w == HTMINBUTTON) ShowWindow(window_, SW_MINIMIZE);
        else if (w == HTMAXBUTTON) ShowWindow(window_, IsZoomed(window_) ? SW_RESTORE : SW_MAXIMIZE);
        else return standard();
        return 0;
    case WM_NCACTIVATE: return DefWindowProcW(window_, message, w, -1);
    case WM_SIZE:
        if (w != SIZE_MINIMIZED) { fold(); arrange(Way::direct); }
        return 0;
    case WM_DPICHANGED: {
        if (options_.dpi) return 0;
        dpi_ = HIWORD(w);
        const auto& r = *reinterpret_cast<RECT*>(l);
        SetWindowPos(window_, nullptr, r.left, r.top, r.right - r.left, r.bottom - r.top, SWP_NOZORDER | SWP_NOACTIVATE);
        arrange();
        return 0;
    }
    case WM_SYSCOLORCHANGE: case WM_SETTINGCHANGE: case WM_THEMECHANGED:
        motion_ = options_.motion() && !facts_.look.look.still;
        recolor();
        return standard();
    case WM_GETOBJECT:
        if (static_cast<long>(l) == UiaRootObjectId) return UiaReturnRawElementProvider(window_, w, l, root_);
        return standard();
    case WM_SETFOCUS: case WM_KILLFOCUS:
        if (message == WM_KILLFOCUS) {
            fold();
            leave_word();
            if (facts_.audio.capturing >= 0 && ask) ask(PanelAct::give_up);
        }
        else moved(focused());
        blink();
        InvalidateRect(window_, nullptr, FALSE);
        return 0;
    case WM_CHAR:
        // As teclas de edição já foram tratadas quando desceram.
        if (at_ != field() || !node(at_) || question_ || open_ || w < 32 || w == 127) return standard();
        type(std::wstring(1, static_cast<wchar_t>(w)));
        return 0;
    case WM_SETCURSOR:
        if (const auto* n = node(over_); LOWORD(l) != HTCLIENT || !n || n->kind != Kind::field) return standard();
        SetCursor(LoadCursorW(nullptr, IDC_IBEAM));
        return TRUE;
    case WM_ERASEBKGND: return 1;
    case WM_PAINT: {
        PAINTSTRUCT area{};
        BeginPaint(window_, &area);
        EndPaint(window_, &area);
        if (options_.screen && !present()) ++failures;
        return 0;
    }
    case WM_CLOSE: close(); return 0;
    case invoked: act(static_cast<int>(w)); return 0;
    case slid: settle(static_cast<int>(w)); return 0;
    case WM_TIMER:
        if (w == typing_timer) { tick_typing(); return 0; }
        if (w == blink_timer) { dark_ = !dark_; InvalidateRect(window_, nullptr, FALSE); return 0; }
        if (w == toast_timer) { untoast(); if (lapsed) lapsed(); return 0; } if (w == frame_timer) { animate(); return 0; } return standard();
    case WM_MOUSEWHEEL: {
        const float by = GET_WHEEL_DELTA_WPARAM(w) / 120.f * 100;
        if (question_) return 0;
        if (open_) { point(pick_ + (by > 0 ? -1 : 1)); return 0; }
        if (!narrow_ && place(true).x < side) {
            drift_ = std::clamp(drift_ - by, 0.f, std::max(0.f, tab_top(panel_pages - 1) + 50 - height_));
            InvalidateRect(window_, nullptr, FALSE);
        } else scroll(offset_ - by);
        return 0;
    }
    case WM_LBUTTONDOWN: case WM_LBUTTONDBLCLK: {
        const auto [x, y] = place(false);
        const int id = hit(x, y);
        keyed_ = false;
        if (GetFocus() != window_) SetFocus(window_);
        if (open_ && !(id >= choice0 && id < text0)) { const int was = open_; fold(); if (id == was) return 0; }
        // Clicar em outro lugar desiste da troca.
        if (facts_.audio.capturing >= 0 && id != static_cast<int>(PanelAct::key_start) + facts_.audio.capturing && id != static_cast<int>(PanelAct::give_up) && ask) ask(PanelAct::give_up);
        const auto seen = viewport();
        SetCapture(window_);
        if (!question_ && length_ > seen.h && x >= width_ - 12 && seen.contains(x, y)) {
            const float thumb = std::max(32.f, seen.h * seen.h / length_), top = body_top + offset_ / (length_ - seen.h) * (seen.h - thumb);
            grab_ = y >= top && y < top + thumb ? y - top : thumb / 2;
            drag(y);
            return 0;
        }
        pressed_ = id;
        if (id >= tab0 && id < tab0 + panel_pages) focus(tabs, false);
        else if (const auto* n = node(id); n && (n->kind == Kind::pages || n->kind == Kind::radio || n->kind == Kind::toggle || n->kind == Kind::button || n->kind == Kind::slider || n->kind == Kind::press || n->kind == Kind::field || n->kind == Kind::drawer || n->kind == Kind::bar)) focus(id, false);
        if (id == field() && node(id)) {
            if (message == WM_LBUTTONDBLCLK) { anchor_ = 0; place_caret(typed_.size(), true); }
            else { dragging_ = true; place_caret(id == copy_field ? copy_at(x, y) : caret_at(x), down(VK_SHIFT)); }
        }
        if (const auto* n = node(id); n && n->kind == Kind::slider && n->enabled) { sliding_ = true; slide(x); }
        InvalidateRect(window_, nullptr, FALSE);
        return 0;
    }
    case WM_MOUSEMOVE: {
        const auto [x, y] = place(false);
        if (grab_) { drag(y); return 0; }
        if (sliding_) { slide(x); return 0; }
        if (dragging_) { place_caret(field() == copy_field ? copy_at(x, y) : caret_at(x), true); return 0; }
        const int id = hit(x, y);
        if (id != over_) {
            warm(id);
            if (open_ && id >= choice0 && id < text0) point(id - choice0);
            TRACKMOUSEEVENT track{sizeof(track), TME_LEAVE, window_, 0};
            TrackMouseEvent(&track);
            InvalidateRect(window_, nullptr, FALSE);
        }
        return 0;
    }
    case WM_LBUTTONUP: {
        const auto [x, y] = place(false);
        const int id = hit(x, y), was = std::exchange(pressed_, static_cast<int>(nothing));
        grab_.reset();
        ReleaseCapture();
        InvalidateRect(window_, nullptr, FALSE);
        if (const auto* one = slot(id); one && one->what == Slot::What::yes && now() - sure_at_ < GetDoubleClickTime() / 1000.) return 0;
        if (id && id == was) act(id);
        return 0;
    }
    case WM_CAPTURECHANGED:
        pressed_ = nothing;
        dragging_ = false;
        grab_.reset();
        // Só o valor em que a pessoa parou é guardado.
        if (sliding_) {
            if (const auto* n = node(opacity)) settle(static_cast<int>(n->percent));
            sliding_ = false;
        }
        return 0;
    case WM_MOUSELEAVE: warm(nothing); return 0;
    case WM_KEYDOWN:
        // Esc preso, depois de desistir de uma tecla ou de fechar uma lista, não fecha a janela.
        if (w == VK_ESCAPE && l & (1 << 30)) return 0;
        return command(w) ? 0 : standard();
    case WM_SYSKEYDOWN: return lists(at_) && (w == VK_DOWN || w == VK_UP) && command(w) ? 0 : standard();
    default: return standard();
    }
}

// ---------- movimento ----------

bool PanelWindow::charted(std::size_t owner) const { return owner < owners_.size() && owners_[owner].starts_with(std::to_wstring(static_cast<int>(Block::Kind::chart)) + L'|'); }
// A frase embaixo do desenho não anda com as barras. Ela muda como qualquer outro texto.
bool PanelWindow::zooms(std::size_t i) const {
    const auto* chart = node(chart_group);
    return charted(mark_owner_[i]) && !(chart && marks_[i].what == Mark::What::text && marks_[i].box.y >= chart->box.y + 130);
}
template<class Each> void PanelWindow::pieces(Each each) const {
    std::map<std::wstring, int> seen;
    const auto numbered = [&](std::wstring name) { const int copy = seen[name]++; return name + L'#' + std::to_wstring(copy); };
    for (std::size_t i = 0; i < marks_.size(); ++i) {
        const auto& mark = marks_[i];
        const auto owner = mark_owner_[i];
        if (mark.above || owner >= owners_.size()) continue;
        // Nestes blocos, outro texto é outra peça: o novo surge enquanto o de antes some. Nos demais, o texto muda no lugar.
        const auto kind = static_cast<Block::Kind>(std::stoi(owners_[owner]));
        const bool words = kind == Block::Kind::big || kind == Block::Kind::metrics || kind == Block::Kind::chart || kind == Block::Kind::phrases;
        each(numbered(owners_[owner] + L'm' + std::to_wstring(static_cast<int>(mark.what)) + (words ? mark.text : L"")), i, false);
    }
    for (std::size_t i = 0; i < nodes_.size(); ++i) {
        const auto& n = nodes_[i];
        if (n.above || !n.flow || node_owner_[i] >= owners_.size() || n.kind == Kind::text || n.kind == Kind::heading) continue;
        each(numbered(L"n" + std::to_wstring(n.id)), i, true);
    }
}
PanelWindow::Snapshot PanelWindow::snapshot(double time) const {
    Snapshot all;
    const float up = offset_ + lag_.at(time);
    for (const auto& ghost : ghosts_) {
        if (ghost.seen.resting(time)) continue;
        const float y = (ghost.mark ? ghost.mark->box.y : ghost.node->box.y) - up;
        all.pieces[ghost.name] = {.ghost = ghost, .move = {.y = 0, .seen = ghost.seen}, .top = y, .base = y, .leaving = true};
    }
    pieces([&](const std::wstring& name, std::size_t i, bool node) {
        const auto& moves = node ? node_moves_ : mark_moves_;
        Piece one{.ghost = {.name = name, .chart = node ? charted(node_owner_[i]) : zooms(i)}};
        if (node) one.ghost.node = nodes_[i];
        else one.ghost.mark = marks_[i];
        if (i < moves.size()) one.move = moves[i];
        const float y = node ? nodes_[i].box.y : marks_[i].box.y;
        one.base = y - offset_;
        one.top = y + one.move.y.at(time) - up;
        all.pieces[name] = std::move(one);
    });
    for (const auto& n : nodes_) if ((n.kind == Kind::radio && !n.beside) || n.kind == Kind::drawer) all.on[n.id] = n.on;
    return all;
}
void PanelWindow::flow(const Snapshot& was, double time) {
    const float up = offset_ + lag_.at(time), far_off = std::max(1.f, viewport().h);
    mark_moves_.assign(marks_.size(), {});
    node_moves_.assign(nodes_.size(), {});
    std::set<std::wstring> kept;
    pieces([&](const std::wstring& name, std::size_t i, bool node) {
        kept.insert(name);
        auto& move = node ? node_moves_[i] : mark_moves_[i];
        const float y = node ? nodes_[i].box.y : marks_[i].box.y;
        const auto found = was.pieces.find(name);
        if (found == was.pieces.end()) {
            move.seen.set(0);
            move.seen.go(1, time, .3, Ease::smooth, .06);
            return;
        }
        const auto& old = found->second;
        move = old.move;
        if (old.leaving) move.seen.go(1, time, .3, Ease::smooth);
        // Parada no mesmo lugar, continua o caminho que já fazia.
        if (!old.leaving && std::abs(old.base - (y - offset_)) < .01f) return;
        move.y.set(std::clamp(old.top + up - y, -far_off, far_off));
        move.y.go(0, time, .32);
    });
    ghosts_.clear();
    for (const auto& [name, old] : was.pieces) {
        if (kept.contains(name)) continue;
        auto ghost = old.ghost;
        if (ghost.node && (ghost.node->kind == Kind::field || ghost.node->kind == Kind::slider || ghost.node->kind == Kind::image || ghost.node->kind == Kind::group)) continue;
        (ghost.mark ? ghost.mark->box.y : ghost.node->box.y) = old.top + up;
        if (!old.leaving) ghost.seen = old.move.seen, ghost.seen.go(0, time, .14, Ease::smooth);
        ghosts_.push_back(std::move(ghost));
    }
    std::erase_if(turns_, [&](const auto& one) { return !node(one.first); });
    for (const auto& n : nodes_) {
        const auto old = was.on.find(n.id);
        if (old == was.on.end() || old->second == n.on) continue;
        auto& turn = turns_.try_emplace(n.id, old->second ? 1.f : 0.f).first->second;
        turn.go(n.on ? 1.f : 0.f, time, n.kind == Kind::drawer ? .3 : .25);
    }
}
bool PanelWindow::stirring(double time) const {
    const auto walking = [&](const auto& moves) { return std::ranges::any_of(moves, [&](const Move& one) { return !one.y.resting(time) || !one.seen.resting(time); }); };
    const auto going = [&](const auto& map) { return std::ranges::any_of(map, [&](const auto& one) { return !one.second.resting(time); }); };
    return walking(mark_moves_) || walking(node_moves_) || std::ranges::any_of(ghosts_, [&](const Ghost& one) { return !one.seen.resting(time); }) || going(tall_) || going(warm_) || going(turns_) || (zoom_ && !zoom_->resting(time)) || !lag_.resting(time) || !toasting_.resting(time) || !heading_.resting(time) ||
        std::ranges::any_of(slides_, [&](const auto& one) { const auto& s = one.second; return !s.x.resting(time) || !s.y.resting(time) || !s.w.resting(time) || !s.h.resting(time) || !s.ink.resting(time); }) ||
        last_menu_.fading(time) || last_toast_.fading(time) || last_question_.fading(time) || time - toned_ < .3 || (page() == PanelPage::figures && time - paged_ < .7);
}
Box PanelWindow::shown(const Node& n) const {
    auto box = n.box;
    if (!n.flow) return box;
    box.y += body_top - drawn_offset();
    if (const auto i = &n - nodes_.data(); i >= 0 && i < static_cast<std::ptrdiff_t>(node_moves_.size())) box.y += node_moves_[i].y.at(moment());
    return box;
}
void PanelWindow::warm(int id) {
    const double time = now();
    if (motion_) {
        if (over_ != nothing) warm_[over_].go(0, time, .15, Ease::smooth);
        if (id != nothing) warm_[id].go(1, time, .15, Ease::smooth);
    }
    over_ = id;
    if (motion_) animate();
    InvalidateRect(window_, nullptr, FALSE);
}
float PanelWindow::warmth(int id) const {
    if (const auto* n = node(id); n && !n->enabled) return 0;
    const auto found = warm_.find(id);
    if (!motion_ || palette_.contrast || found == warm_.end() || (found->second.goal() > 0) != (over_ == id)) return over_ == id ? 1.f : 0.f;
    return found->second.at(moment());
}
float PanelWindow::turned_on(const Node& n) const {
    const auto found = turns_.find(n.id);
    return found == turns_.end() ? n.on ? 1.f : 0.f : found->second.at(moment());
}
float PanelWindow::tall_of(const Node& n) const {
    const auto found = tall_.find(n.id);
    return found == tall_.end() ? static_cast<float>(n.percent) : found->second.at(moment());
}
float PanelWindow::filled() const { return static_cast<float>(curve(progress(paged_ + .08, .6))); }

void PanelWindow::overlay(Pen& pen, Fading& last, bool there, const std::function<void()>& paint) {
    ComPtr<ID2D1DeviceContext> context;
    if (FAILED(pen.target()->QueryInterface(IID_PPV_ARGS(&context)))) { if (there) paint(); return; }
    if (there) {
        last = {};
        // Sem animações, nada some aos poucos, e o último desenho não precisa ficar guardado.
        if (!motion_ || whole_) return paint();
        last.image = recorded(context.Get(), paint);
        mist(context.Get(), last.image.Get(), 1, 0, 0);
    } else if (last.image) {
        const double time = moment();
        if (last.seen.resting(time)) last = {};
        else mist(context.Get(), last.image.Get(), last.seen.at(time), 0, 0);
    }
}
void PanelWindow::vanish(Fading& last, double length) {
    if (!motion_ || !window_ || !last.image) { last = {}; return; }
    last.seen.set(1);
    last.seen.go(0, now(), length, Ease::smooth);
    animate();
}
std::vector<PanelWindow::Veil> PanelWindow::veils(ID2D1DeviceContext* target) {
    const double time = moment();
    const auto seen = viewport();
    const float by = body_top - drawn_offset();
    const auto visible = [&](const Box& box) { return box.y + box.h + 8 > seen.y && box.y - 8 < seen.y + seen.h; };
    // O que tem a mesma opacidade vai junto, em um desenho só.
    struct Batch { std::vector<std::size_t> marks, nodes, ghosts; };
    std::map<float, Batch> batches;
    const bool zooming = zoom_ && !zoom_->resting(time);
    for (std::size_t i = 0; i < mark_moves_.size(); ++i) if (const float part = mark_moves_[i].seen.at(time); part < 1 && part > 0 && !(zooming && zooms(i))) batches[part].marks.push_back(i);
    for (std::size_t i = 0; i < node_moves_.size(); ++i) if (const float part = node_moves_[i].seen.at(time); part < 1 && part > 0 && !(zooming && nodes_[i].kind == Kind::bar)) batches[part].nodes.push_back(i);
    for (std::size_t i = 0; i < ghosts_.size(); ++i) if (const float part = ghosts_[i].seen.at(time); part > 0) batches[std::min(part, .999f)].ghosts.push_back(i);
    std::vector<Veil> all;
    // O que some não é texto da página, então a medida dos textos não o vê.
    for (const auto& [part, batch] : batches) {
        auto image = recorded(target, [&] {
            Pen pen(kit_, target);
            auto* said = std::exchange(said_, nullptr);
            for (const auto i : batch.ghosts) {
                const auto& ghost = ghosts_[i];
                if (ghost.node) { if (visible(shown(*ghost.node))) paint_node(pen, *ghost.node); continue; }
                auto box = ghost.mark->box;
                box.y += by;
                if (visible(box)) paint_mark(pen, *ghost.mark, box);
            }
            said_ = said;
            const auto behind = [](const Node& n) { return n.kind == Kind::radio || n.beside; };
            for (const auto i : batch.nodes) if (behind(nodes_[i]) && visible(shown(nodes_[i]))) paint_node(pen, nodes_[i]);
            for (const auto i : batch.marks) {
                auto box = marks_[i].box;
                box.y += by + mark_moves_[i].y.at(time);
                if (visible(box)) paint_mark(pen, marks_[i], box);
            }
            for (const auto i : batch.nodes) if (!behind(nodes_[i]) && visible(shown(nodes_[i]))) paint_node(pen, nodes_[i]);
        });
        if (image) all.push_back({std::move(image), part});
    }
    return all;
}

// ---------- o ano que se abre ----------

std::pair<std::vector<double>, int> PanelWindow::weeks() const {
    const auto& figures = *facts_.figures.numbers;
    const int last = std::max(facts_.figures.today, figures.days.empty() ? facts_.figures.today : figures.days.rbegin()->first);
    const int first = std::min(week_of(last), figures.weeks.empty() ? week_of(last) : figures.weeks.begin()->first), count = (week_of(last) - first) / 7 + 1;
    std::vector<double> all(static_cast<std::size_t>(count));
    for (const auto& [week, sum] : figures.weeks) if (const int at = (week - first) / 7; at >= 0 && at < count) all[at] = static_cast<double>(sum.words);
    // A semana de agora ainda está nos dias.
    all.back() = static_cast<double>(figures.week(week_of(last)).words);
    return {std::move(all), (count + bars_shown - 1) / bars_shown};
}
// De que semana a que semana o desenho vai, contadas da primeira do Total, e a maior barra dele.
PanelWindow::View PanelWindow::view_of(int year) const {
    const auto [single, group] = weeks();
    const int count = static_cast<int>(single.size()), today = facts_.figures.today;
    double most = 1;
    if (!year) {
        const int bars = (count + group - 1) / group;
        for (int i = 0; i < bars; ++i) most = std::max(most, std::accumulate(single.begin() + i * group, single.begin() + std::min(count, (i + 1) * group), 0.));
        return {0, static_cast<float>(std::max(9, bars) * group), static_cast<float>(most)};
    }
    const int first = week_of(facts_.figures.numbers->weeks.begin()->first);
    int from = first;
    while (year_of(from, today) >= year) from -= 7;
    while (year_of(from, today) < year) from += 7;
    int places = 0;
    for (int week = from; year_of(week, today) == year; week += 7, ++places)
        if (const int at = (week - first) / 7; at >= 0 && at < count) most = std::max(most, single[at]);
    const int start = (from - first) / 7;
    return {static_cast<float>(start), static_cast<float>(start + places), static_cast<float>(most)};
}
// Os nomes e os traços do desenho que está na página, em semanas.
PanelWindow::Names PanelWindow::names_of(const View& view) const {
    Names all;
    const auto* chart = node(chart_group);
    if (!chart || chart->box.w <= 0) return all;
    const auto week = [&](float x) { return view.from + (x - chart->box.x) / chart->box.w * (view.to - view.from); };
    for (std::size_t i = 0; i < marks_.size(); ++i) {
        const auto& mark = marks_[i];
        if (!zooms(i)) continue;
        if (mark.what == Mark::What::rule && mark.box.h > 2) all.lines.push_back(week(mark.box.x));
        // Só os nomes embaixo do desenho.
        if (mark.what == Mark::What::text && mark.box.y >= chart->box.y + 119) all.words.emplace_back(week(mark.box.x - 4), mark.text);
    }
    return all;
}
void PanelWindow::zoom(const Plot& was, Names left, double time) {
    const auto from = view_of(was.year), to = view_of(plot_.year);
    if (!zoom_) {
        zoom_.emplace();
        zoom_->from.set(from.from), zoom_->to.set(from.to), zoom_->most.set(from.most), zoom_->apart.set(was.year ? 1.f : 0.f);
        left.seen.set(1);
        zoom_->names.push_back(std::move(left));
    }
    auto& all = *zoom_;
    std::tie(all.single, all.group) = weeks();
    all.joined.clear();
    for (std::size_t i = 0; i < all.single.size(); i += all.group) all.joined.push_back(std::accumulate(all.single.begin() + i, all.single.begin() + std::min(all.single.size(), i + all.group), 0.));
    all.before = std::max({all.before, static_cast<int>(-from.from), static_cast<int>(-to.from)});
    all.from.go(to.from, time, .5), all.to.go(to.to, time, .5), all.most.go(to.most, time, .5), all.apart.go(plot_.year ? 1.f : 0.f, time, .5);
    std::erase_if(all.names, [&](const Names& one) { return one.seen.resting(time) && one.seen.goal() == 0; });
    for (auto& one : all.names) one.seen.go(0, time, .12, Ease::smooth);
    auto next = names_of(to);
    next.seen.go(1, time, .3, Ease::smooth, .1);
    all.names.push_back(std::move(next));
    // As barras e os nomes parados esperam prontos embaixo do movimento.
    tall_.clear();
    std::erase_if(ghosts_, [](const Ghost& one) { return one.chart; });
    for (std::size_t i = 0; i < marks_.size(); ++i) if (zooms(i)) mark_moves_[i].seen.set(1);
    for (std::size_t i = 0; i < nodes_.size(); ++i) if (nodes_[i].kind == Kind::bar) node_moves_[i].seen.set(1);
}
std::vector<PanelWindow::Drawn> PanelWindow::zoomed(float wide, double time) const {
    const auto& all = *zoom_;
    const float from = all.from.at(time), to = all.to.at(time), apart = all.apart.at(time), most = std::max(1.f, all.most.at(time)), step = wide / std::max(1.f, to - from);
    const auto mix = [apart](float a, float b) { return a + (b - a) * apart; };
    // A mesma conta das barras paradas.
    const auto thick = [&](float column) { return std::min(8.f, column * (wide / column > 26 ? .62f : 1.f)); };
    std::vector<Drawn> bars;
    const int count = static_cast<int>(all.single.size());
    for (int i = -all.before; i < count; ++i) {
        const int g = i < 0 ? 0 : i / all.group;
        // Paradas juntas, as semanas de um grupo são uma barra só.
        if (apart <= 0 && (i < 0 || i % all.group)) continue;
        const float middle = i < 0 ? i + .5f : mix((g + .5f) * all.group, i + .5f), x = (middle - from) * step;
        if (x < -20 || x > wide + 20) continue;
        const float words = i < 0 ? 0 : mix(static_cast<float>(all.joined[g]), static_cast<float>(all.single[i]));
        const float edge = std::clamp(std::min(x + 14, wide - x + 14) / 16, 0.f, 1.f);
        bars.push_back({x, mix(thick(step * all.group), thick(step)), std::max(2.f, words / most * 100), i < 0 ? edge * apart : edge});
    }
    return bars;
}
void PanelWindow::paint_zoom(Pen& pen, const Box& box, double time) {
    constexpr Type tiny{Face::text, 12, 18};
    const float from = zoom_->from.at(time), step = box.w / std::max(1.f, zoom_->to.at(time) - from);
    for (const auto& names : zoom_->names) {
        const float seen = names.seen.at(time);
        if (seen <= 0) continue;
        const auto near_edge = [&](float x) { return seen * std::clamp(std::min(x + 16, box.w - x + 16) / 16, 0.f, 1.f); };
        for (const float week : names.lines) if (const float x = (week - from) * step, part = near_edge(x); part > 0) pen.fill({box.x + x, box.y, 1, 120}, tint(palette_.line, part));
        auto* said = std::exchange(said_, nullptr);
        for (const auto& [week, name] : names.words) if (const float x = (week - from) * step, part = near_edge(x); part > 0) write(pen, name, {box.x + x + 4, box.y + 120, kit_.width(name, tiny) + 1, 18}, tiny, palette_.dim, wrapped | flowing, part);
        said_ = said;
    }
    for (const auto& one : zoomed(box.w, time)) pen.fill({box.x + one.x - one.w / 2, box.y + 60 - one.h / 2, one.w, one.h}, tint(palette_.dim, one.seen), std::min(4.f, std::min(one.w, one.h) / 2));
}
std::vector<std::wstring> PanelWindow::moving_names() const {
    std::vector<std::wstring> all;
    if (zoom_) for (const auto& names : zoom_->names) for (const auto& [week, name] : names.words) all.push_back(name);
    return all;
}
std::vector<std::pair<float, float>> PanelWindow::drawn_bars() const {
    std::vector<std::pair<float, float>> all;
    const auto* chart = node(chart_group);
    if (!chart) return all;
    const double time = moment();
    if (zoom_ && !zoom_->resting(time)) for (const auto& one : zoomed(chart->box.w, time)) all.emplace_back(chart->box.x + one.x, one.h);
    else for (const auto& n : nodes_) if (n.kind == Kind::bar) all.emplace_back(n.box.x + n.box.w / 2, std::max(2.f, tall_of(n)));
    std::ranges::sort(all);
    return all;
}

// ---------- desenho ----------

bool PanelWindow::present() {
    RECT client{};
    GetClientRect(window_, &client);
    if (!client.right || !client.bottom) return true;
    const auto draw = [&] { return surface_.present(client.right, client.bottom, [&](ID2D1DeviceContext* target) { paint(target); }); };
    if (!draw()) {
        // O que estava guardado era da placa que se perdeu.
        last_menu_ = last_toast_ = last_question_ = {};
        if (!surface_.create(window_) || !draw()) return false;
    }
    ++frames;
    return true;
}
bool PanelWindow::still(Image& image, std::vector<Said>* said) {
    RECT client{};
    GetClientRect(window_, &client);
    said_ = said;
    // O que some é da placa da janela, e a imagem é de outra. Sem janela à vista, a imagem mostra tudo no fim.
    Fading kept[3];
    Fading* const parts[]{&last_menu_, &last_toast_, &last_question_};
    for (int i = 0; i < 3; ++i) kept[i] = std::exchange(*parts[i], Fading{});
    whole_ = !options_.screen && !options_.time;
    const bool made = surface_.picture(client.right, client.bottom, image, [&](ID2D1DeviceContext* target) { paint(target); });
    said_ = nullptr;
    whole_ = false;
    for (int i = 0; i < 3; ++i) *parts[i] = std::move(kept[i]);
    return made;
}
void PanelWindow::write(Pen& pen, const std::wstring& text, const Box& box, Type type, COLORREF color, unsigned style, float opacity, Range strong, const std::vector<Range>& more) {
    const auto made = kit_.layout(text, type, std::max(1.f, box.w), (style & wrapped) != 0);
    if (!made) return;
    // Títulos grandes levam as letras um pouco mais juntas.
    const float closer = type.size > 20 ? type.size * (type.size > 40 ? .02f : .01f) : 0;
    ComPtr<IDWriteTextLayout1> spaced;
    if (closer && SUCCEEDED(made.As(&spaced))) spaced->SetCharacterSpacing(0, -closer, 0, {0, static_cast<UINT32>(text.size())});
    const auto bold = strong.end > strong.begin ? text.substr(strong.begin, strong.end - strong.begin) : std::wstring{};
    const float wider = said_ && !bold.empty() ? kit_.width(bold, {Face::strong, type.size}) - kit_.width(bold, type) : 0;
    if (said_) said_->push_back({text, box, (more.empty() ? kit_.width(text, type) : measure(text, type, 0, more).first) + wider - closer * text.size(), !(style & wrapped) ? type.size * 1.2f : more.empty() ? kit_.height(text, type, box.w) : measure(text, type, box.w, more).second, (style & wrapped) != 0, (style & flowing) != 0});
    made->SetMaxHeight(std::max(1.f, box.h));
    if (style & struck) made->SetStrikethrough(TRUE, {0, static_cast<UINT32>(text.size())});
    if (!(style & wrapped)) made->SetParagraphAlignment(DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
    if (style & (right | centered)) made->SetTextAlignment(style & right ? DWRITE_TEXT_ALIGNMENT_TRAILING : DWRITE_TEXT_ALIGNMENT_CENTER);
    if (strong.end > strong.begin) {
        const DWRITE_TEXT_RANGE range{static_cast<UINT32>(strong.begin), static_cast<UINT32>(strong.end - strong.begin)};
        made->SetFontWeight(DWRITE_FONT_WEIGHT_SEMI_BOLD, range);
        made->SetDrawingEffect(pen.brush(tint(palette_.ink, opacity)).Get(), range);
    }
    for (const auto& one : more) made->SetFontWeight(DWRITE_FONT_WEIGHT_BOLD, {static_cast<UINT32>(one.begin), static_cast<UINT32>(one.end - one.begin)});
    pen.target()->DrawTextLayout({box.x, box.y}, made.Get(), pen.brush(tint(color, opacity)).Get(), D2D1_DRAW_TEXT_OPTIONS_NONE);
}
void PanelWindow::ring(Pen& pen, const Box& box, float radius, float gap) {
    pen.target()->DrawRoundedRectangle({inset(box, -gap).rect(), radius + gap, radius + gap}, pen.brush(tint(palette_.blue)).Get(), 2);
}
void PanelWindow::paint(ID2D1DeviceContext* target) {
    const float s = unit();
    target->SetDpi(96, 96);
    target->SetTextAntialiasMode(D2D1_TEXT_ANTIALIAS_MODE_GRAYSCALE);
    target->SetTransform(D2D1::Matrix3x2F::Scale(s, s));
    target->Clear(tint(palette_.back));
    Pen pen(kit_, target);
    pen.fill({0, 0, width_, bar}, tint(side_));
    write(pen, L"Enuncy", {16, 0, 200, bar}, {Face::strong, 13}, palette_.ink);
    for (const int code : {HTMINBUTTON, HTMAXBUTTON, HTCLOSE}) {
        const float x = width_ - (code == HTCLOSE ? 46.f : code == HTMAXBUTTON ? 92.f : 138.f), cx = x + 23, cy = 20;
        const bool hot = caption_ == code;
        if (hot) pen.fill({x, 0, 46, bar}, tint(code == HTCLOSE ? RGB(0xc4, 0x2b, 0x1c) : palette_.contrast ? palette_.selection : palette_.button));
        const auto color = hot && code == HTCLOSE ? tint(RGB(255, 255, 255)) : hot && palette_.contrast ? tint(palette_.selected) : tint(palette_.ink);
        if (code == HTMINBUTTON) pen.line(cx - 5, cy + .5f, cx + 5, cy + .5f, color);
        else if (code == HTMAXBUTTON) target->DrawRoundedRectangle({{cx - 4.5f, cy - 4.5f, cx + 4.5f, cy + 4.5f}, 1.5f, 1.5f}, pen.brush(color).Get(), 1);
        else { pen.line(cx - 4.5f, cy - 4.5f, cx + 4.5f, cy + 4.5f, color); pen.line(cx - 4.5f, cy + 4.5f, cx + 4.5f, cy - 4.5f, color); }
    }
    const float left = narrow_ ? 20.f : side + 32, wide = width_ - left - (narrow_ ? 20 : 32);
    if (!narrow_) {
        pen.fill({0, bar, side, height_ - bar}, tint(side_));
        if (palette_.contrast) pen.line(side, bar, side, height_, tint(edge_));
        target->PushAxisAlignedClip({0, bar, side, height_}, D2D1_ANTIALIAS_MODE_ALIASED);
        for (int i = 0; i < panel_pages; ++i) {
            const auto box = view(tab0 + i);
            const bool chosen = i == page_, over = over_ == tab0 + i;
            if (const float heat = warmth(tab0 + i); heat > 0) pen.fill(box, tint(palette_.contrast ? palette_.selection : palette_.button, heat), 8);
            const auto ink = over && palette_.contrast ? palette_.selected : chosen || over ? palette_.ink : palette_.dim;
            if (!chosen) pen.fill({box.x + 14, box.y + 17.5f, 12, 3}, tint(over && palette_.contrast ? ink : edge_), 1.5f);
            write(pen, name(tab0 + i), {box.x + 42, box.y, box.w - 52, box.h}, chosen ? nav_strong : nav_type, ink, flowing);
            if (chosen && at_ == tabs && keyed_ && ours()) ring(pen, box, 8, -2);
        }
        const float goal = tab_top(page_) + 19, part = static_cast<float>(curve(progress(paged_, .45)));
        pen.fill({18, mark_from_ + (goal - mark_from_) * (mark_from_ ? part : 1) - 1.5f - drift_, 22, 3}, tint(palette_.live), 1.5f);
        target->PopAxisAlignedClip();
        const auto at = view(title);
        spoken(target, heading_, moment(), s, [&](const std::wstring& text, bool, float) { write(pen, text, at, title_type, palette_.ink); });
    } else paint_select(pen, pages, page_name(page()));
    pen.fill({left, 110, wide, 2}, tint(palette_.line), 1);
    if (const double age = now() - saved_; age < 1.6) {
        const float p = static_cast<float>(std::clamp(age / .9, 0., 1.));
        // O vermelho entra pela esquerda e sai pela direita.
        const float from = p < .45f ? 0 : (p - .45f) / .55f, to = p < .45f ? p / .45f : 1;
        if (motion_ && to > from) pen.fill({left + wide * from, 110, wide * (to - from), 2}, tint(palette_.live), 1);
        write(pen, praise_, {left + wide - 120, 62, 120, 32}, count_type, palette_.dim, right, motion_ ? static_cast<float>(std::clamp((1.6 - age) / .25, 0., 1.)) : 1);
    }
    const auto seen = viewport();
    // O que surge ou some é desenhado à parte, antes de qualquer recorte, e entra na página com desfoque e opacidade.
    const auto misty = veils(target);
    if (seen.h > 0) {
        target->PushAxisAlignedClip(seen.rect(), D2D1_ANTIALIAS_MODE_ALIASED);
        const float come = static_cast<float>(curve(progress(paged_, .32)));
        if (come < 1) {
            target->PushLayer(D2D1::LayerParameters(seen.rect(), nullptr, D2D1_ANTIALIAS_MODE_PER_PRIMITIVE, D2D1::IdentityMatrix(), come), nullptr);
            target->SetTransform(D2D1::Matrix3x2F::Translation(0, 10 * (1 - come)) * D2D1::Matrix3x2F::Scale(s, s));
        }
        // Bloqueada, a página esmaece inteira, menos o aviso que diz por quê.
        const bool faded = locked() && !palette_.contrast;
        if (faded) pen.fade(seen, .55f);
        paint_page(pen, false);
        if (faded) pen.solid();
        paint_page(pen, true);
        for (const auto& one : misty) mist(target, one.image.Get(), one.seen, (1 - one.seen) * 4 * s, 0);
        if (come < 1) target->PopLayer();
        target->SetTransform(D2D1::Matrix3x2F::Scale(s, s));
        if (length_ > seen.h) {
            const float thumb = std::max(32.f, seen.h * seen.h / length_), top = seen.y + drawn_offset() / (length_ - seen.h) * (seen.h - thumb);
            pen.fill({width_ - 8, top + 2, 4, thumb - 4}, tint(edge_), 2);
        }
        target->PopAxisAlignedClip();
    }
    overlay(pen, last_toast_, toast_.has_value(), [&] { paint_toast(pen); });
    overlay(pen, last_menu_, open_ != nothing, [&] { paint_menu(pen); });
    overlay(pen, last_question_, question_.has_value(), [&] { paint_question(pen); });
}
void PanelWindow::paint_question(Pen& pen) {
    auto* target = pen.target();
    const float come = static_cast<float>(curve(progress(asked_, .3)));
    if (come < 1) target->PushLayer(D2D1::LayerParameters(D2D1::InfiniteRect(), nullptr, D2D1_ANTIALIAS_MODE_PER_PRIMITIVE, D2D1::IdentityMatrix(), come), nullptr);
    pen.fill({0, 0, width_, height_}, tint(RGB(0x0b, 0x0d, 0x11), .5f));
    if (!palette_.contrast) pen.shadow(question_box_, 14, 0, 30, 80, tint(RGB(0, 0, 0), .45f));
    pen.fill(question_box_, tint(palette_.solid), 14);
    outline(pen, question_box_, 13.5f, tint(palette_.contrast ? edge_ : palette_.line));
    for (const auto& mark : marks_) if (mark.above) paint_mark(pen, mark, mark.box);
    for (const auto& n : nodes_) if (n.above && n.kind == Kind::button) paint_node(pen, n);
    if (const auto* n = node(at_); n && n->above && keyed_ && ours()) ring(pen, n->box, 9);
    if (come < 1) target->PopLayer();
}
void PanelWindow::paint_page(Pen& pen, bool inside) {
    const float by = body_top - drawn_offset();
    const double time = moment();
    const auto seen = viewport();
    const auto whole = [&](const std::vector<Move>& moves, std::size_t i) { return i >= moves.size() || moves[i].seen.at(time) >= 1; };
    const bool zooming = zoom_ && !zoom_->resting(time);
    const auto visible = [&](const Box& box) { return box.y + box.h + 8 > seen.y && box.y - 8 < seen.y + seen.h; };
    // O destaque de uma opção fica atrás do texto dela.
    for (std::size_t i = 0; i < nodes_.size(); ++i) if (const auto& n = nodes_[i]; (n.kind == Kind::radio || n.beside) && n.inside == inside && whole(node_moves_, i) && visible(shown(n))) paint_node(pen, n);
    for (std::size_t i = 0; i < marks_.size(); ++i) {
        const auto& mark = marks_[i];
        if (mark.inside != inside || mark.above || !whole(mark_moves_, i)) continue;
        // Enquanto o ano se abre ou se fecha, os nomes e os traços são do movimento. A linha do meio fica.
        if (zooming && zooms(i) && !(mark.what == Mark::What::rule && mark.box.h == 2)) continue;
        auto box = mark.box;
        box.y += by + (i < mark_moves_.size() ? mark_moves_[i].y.at(time) : 0);
        if (!visible(box)) continue;
        paint_mark(pen, mark, box);
    }
    for (std::size_t i = 0; i < nodes_.size(); ++i) if (const auto& n = nodes_[i]; n.kind != Kind::radio && !n.beside && n.inside == inside && n.flow && !(zooming && n.kind == Kind::bar) && whole(node_moves_, i) && visible(shown(n))) paint_node(pen, n);
    if (const auto* chart = node(chart_group); zooming && chart && !inside) paint_zoom(pen, shown(*chart), time);
    if (const auto* n = node(at_); n && n->flow && n->inside == inside && keyed_ && ours() && !open_)
        ring(pen, shown(*n), n->look == Button::Look::cross ? 8.f : n->kind == Kind::toggle ? 12.f : n->beside ? 8.f : n->kind == Kind::radio ? 10.f : n->kind == Kind::bar ? 6.f : n->id == copy_field ? 12.f : 9.f, n->kind == Kind::radio && !n->beside ? 0.f : 2.f);
    if (inside) return;
    // A nota de uma barra fica sobre as vizinhas. A do mouse vence a do teclado.
    const auto* tipped = node(over_);
    if (!tipped || tipped->kind != Kind::bar) tipped = node(at_);
    if (tipped && tipped->kind == Kind::bar && lit(*tipped) && !question_ && !zooming) paint_tip(pen, *tipped);
}
void PanelWindow::paint_mark(Pen& pen, const Mark& mark, const Box& box) {
    const bool linked = mark.link && over_ == mark.link;
    const auto color = linked ? palette_.ink : mark.color ? palette_.*mark.color : edge_;
    if (linked) pen.fill({box.x, box.y + box.h - 3, kit_.width(mark.text, mark.type), 1}, tint(color));
    switch (mark.what) {
    case Mark::What::text:
        if (mark.found.end > mark.found.begin) if (const auto made = kit_.layout(mark.text, mark.type, std::max(1.f, box.w), true)) {
            std::array<DWRITE_HIT_TEST_METRICS, 16> parts{};
            UINT32 count = 0;
            if (SUCCEEDED(made->HitTestTextRange(static_cast<UINT32>(mark.found.begin), static_cast<UINT32>(mark.found.end - mark.found.begin), box.x, box.y, parts.data(), static_cast<UINT32>(parts.size()), &count)))
                for (UINT32 i = 0; i < count; ++i) {
                    const Box lit{parts[i].left, parts[i].top + 1, parts[i].width, parts[i].height - 2};
                    if (palette_.contrast) outline(pen, lit, 3, tint(edge_));
                    else pen.fill(lit, tint(palette_.selection), 3);
                }
        }
        write(pen, mark.text, box, mark.type, color, wrapped | flowing | (mark.centered ? centered : plain), 1, mark.strong, mark.bold); break;
    case Mark::What::glyph: pen.icon(mark.glyph, box.x, box.y, box.w, tint(color)); break;
    case Mark::What::rule: pen.fill(box, tint(palette_.line)); break;
    case Mark::What::sheet:
        pen.fill(box, tint(palette_.button), 12);
        if (palette_.contrast) outline(pen, box, 12, tint(edge_));
        break;
    case Mark::What::cue: paint_cue(pen, box, mark.cue); break;
    case Mark::What::dot: pen.fill(box, tint(color), box.w / 2); break;
    case Mark::What::square:
        // Outros programas têm a cor das bordas, e o que está livre, só o contorno.
        if (mark.color) pen.fill(box, tint(mark.color == &Palette::live ? color : edge_), 2);
        else outline(pen, box, 2, tint(edge_));
        break;
    case Mark::What::card:
        if (mark.state == PanelPrize::State::got) pen.fill(box, tint(side_), 12);
        if (mark.state != PanelPrize::State::got || palette_.contrast) outline(pen, box, 11.5f, tint(palette_.contrast ? edge_ : palette_.line));
        break;
    case Mark::What::seal: paint_seal(pen, mark, box); break;
    case Mark::What::gauge:
        pen.fill(box, tint(palette_.line), 2);
        if (mark.along > 0) pen.fill({box.x, box.y, box.w * std::min(1.f, mark.along), box.h}, tint(palette_.live), 2);
        break;
    case Mark::What::passage: paint_passage(pen, mark, box); break;
    case Mark::What::cord: paint_cord(pen, box, .5f, 1.3, edge_); break;
    case Mark::What::chip:
        pen.fill(box, tint(palette_.button), 8);
        if (palette_.contrast) outline(pen, box, 8, tint(edge_));
        write(pen, mark.text, {box.x + 11, box.y, box.w - 42, box.h}, mark.type, color, flowing);
        break;
    case Mark::What::tag:
        outline(pen, box, 5, tint(color));
        write(pen, mark.text, {box.x + 7, box.y, box.w - 13, box.h}, mark.type, color, flowing);
        break;
    }
}
void PanelWindow::paint_node(Pen& pen, const Node& n) {
    const auto box = shown(n);
    const bool over = over_ == n.id && n.enabled;
    if (n.beside) return paint_segment(pen, n);
    if (n.kind == Kind::slider) paint_slider(pen, n);
    if (n.kind == Kind::radio) {
        if (const float heat = warmth(n.id); heat > 0) pen.fill(box, tint(palette_.button, heat), 10);
        if (over && palette_.contrast) outline(pen, box, 10, tint(edge_));
        const Box dot{box.x + 12, box.y + 13, 18, 18};
        const auto active = palette_.contrast ? palette_.selection : palette_.blue;
        const float full = turned_on(n);
        outline(pen, dot, 8.25f - 2 * full, blend(edge_, active, full), 1.5f + 4 * full);
    }
    if (n.kind == Kind::toggle) {
        const bool faded = !n.enabled && !locked();
        if (faded) pen.fade({box.x - 1, box.y - 1, box.w + 2, box.h + 2}, .45f);
        const float part = switched_id_ == n.id ? static_cast<float>(curve(progress(switched_, .3))) : 1, on = n.on ? part : 1 - part;
        const auto active = palette_.contrast ? palette_.selection : palette_.blue;
        if (on > 0) pen.fill(box, tint(active, on), 12);
        if (on < 1 || palette_.contrast) outline(pen, box, 11.25f, tint(edge_, palette_.contrast ? 1 : 1 - on), 1.5f);
        const auto dot = palette_.contrast ? blend(edge_, palette_.selected, on) : blend(edge_, palette_.back, on);
        const float size = over ? 14 * 1.12f : 14;
        pen.fill({box.x + 12 + 20 * on - size / 2, box.y + 12 - size / 2, size, size}, dot, size / 2);
        if (faded) pen.solid();
    }
    if (n.kind == Kind::field) return paint_field(pen, n);
    if (n.kind == Kind::drawer) return paint_word(pen, n);
    if (n.kind == Kind::bar) return paint_bar(pen, n);
    if (n.look == Button::Look::cross || n.look == Button::Look::bare) {
        // Só o desenho. O fundo é o da ficha, ou nenhum até o mouse passar.
        const bool chip = n.look == Button::Look::cross;
        const float size = chip ? 14.f : 20.f;
        // O ✓ que apaga o dia já vem com fundo e na cor de atenção.
        const bool wipes = n.glyph == Glyph::check;
        if (const float heat = wipes ? 1 : warmth(n.id); heat > 0 && !chip) pen.fill(box, tint(palette_.button, heat), 8);
        if (over && palette_.contrast) outline(pen, box, 8, tint(edge_));
        pen.icon(n.glyph, box.x + (box.w - size) / 2, box.y + (box.h - size) / 2, size, tint(wipes ? palette_.attention : over ? palette_.ink : palette_.dim));
        return;
    }
    if (n.kind == Kind::button || n.kind == Kind::press) {
        using Look = Button::Look;
        const bool faded = !n.enabled && !locked();
        if (faded) pen.fade({box.x - 1, box.y - 1, box.w + 2, box.h + 2}, .45f);
        const bool key = n.look == Look::key || n.look == Look::live;
        const auto back = n.look == Look::primary ? palette_.inverse : n.look == Look::link ? palette_.back : n.inside ? palette_.back : palette_.button;
        if (n.look != Look::link && !key) pen.fill(box, tint(back), 9);
        if (const float heat = warmth(n.id); heat > 0 && (n.look == Look::link || key)) pen.fill(box, tint(palette_.button, heat), 9);
        if (n.look == Look::live) outline(pen, box, 8, tint(palette_.live), 2);
        else if (key || (palette_.contrast ? n.look != Look::link || over : warmth(n.id) > 0 && n.look != Look::link)) outline(pen, box, 8.5f, tint(edge_, key || palette_.contrast ? 1 : warmth(n.id)));
        const auto ink = n.look == Look::primary ? palette_.inverted : n.look == Look::link ? palette_.blue : n.look == Look::harsh ? palette_.attention : palette_.ink;
        const float pad = n.look == Look::link ? 8.f : 14.f, from = n.glyph == Glyph::none ? pad : pad + 25;
        if (n.glyph != Glyph::none) pen.icon(n.glyph, box.x + pad, box.y + (box.h - 17) / 2, 17, tint(ink));
        if (key) {
            // No meio do botão, medido para o teste comparar o lugar da frase.
            const auto type = n.look == Look::live ? control_type : button_type;
            const float w = kit_.width(n.shown, type);
            write(pen, n.shown, {box.x + (box.w - w) / 2, box.y, w + 1, box.h}, type, ink, flowing);
        } else write(pen, n.shown.empty() ? n.name : n.shown, {box.x + from, box.y, box.w - from - pad + 1, box.h}, button_type, ink, flowing);
        if (faded) pen.solid();
    }
    if (n.kind == Kind::pages) paint_select(pen, n.id, n.shown);
    if (n.id == level_meter) paint_level(pen, box);
    for (const auto& block : blocks_) {
        if (n.id == example && block.kind == Block::Kind::example) paint_example(pen, box, block.look);
        if (n.id == ram_bar && block.memory.ram) paint_memory(pen, box, *block.memory.ram);
        if (n.id == video_bar && block.memory.vram) paint_memory(pen, box, *block.memory.vram);
    }
    if (n.kind == Kind::progress) {
        pen.fill(box, tint(palette_.line), 1.5f);
        // O caminho até o próximo marco enche uma vez, ao abrir a página.
        if (n.percent) pen.fill({box.x, box.y, box.w * std::min(n.percent, 100u) / 100 * (n.id == next_mark ? filled() : 1), box.h}, tint(palette_.live), 1.5f);
        if (palette_.contrast) outline(pen, inset(box, -2), 2, tint(edge_));
    }
}
void PanelWindow::paint_bar(Pen& pen, const Node& n) {
    const auto box = shown(n);
    const auto* chart = node(chart_group);
    // Muitas barras finas deixam um respiro entre elas.
    const float w = std::min(8.f, box.w * (chart && chart->box.w / box.w > 26 ? .62f : 1.f)), h = std::max(2.f, tall_of(n));
    pen.fill({box.x + (box.w - w) / 2, box.y + 60 - h / 2, w, h}, tint(lit(n) ? palette_.live : palette_.dim), std::min(4.f, std::min(w, h) / 2));
}
void PanelWindow::paint_tip(Pen& pen, const Node& n) {
    auto box = n.tip;
    box.y += body_top - drawn_offset();
    pen.fade(inset(box, -1), at_ == n.id && keyed_ && ours() ? 1 : warmth(n.id));
    pen.fill(box, tint(palette_.inverse), 6);
    if (palette_.contrast) outline(pen, box, 6, tint(edge_));
    write(pen, n.shown, {box.x + 9, box.y, box.w - 17, box.h}, count_type, palette_.inverted, flowing);
    pen.solid();
}
// Em janela estreita, a página é escolhida em uma lista, no lugar do título.
void PanelWindow::paint_select(Pen& pen, int id, const std::wstring& text) {
    const auto box = shown(id);
    const bool open = open_ == id;
    if (const float heat = warmth(id); heat > 0) pen.fill(box, tint(palette_.button, heat), 9);
    outline(pen, box, 8.5f, tint(edge_));
    write(pen, text, {box.x + 12, box.y, box.w - 43, box.h}, control_type, palette_.ink, id == pages ? plain : flowing);
    const float turn = open ? 180 * static_cast<float>(curve(progress(unfolded_, .22))) : 0, x = box.x + box.w - 24, y = box.y + box.h / 2 - 8;
    D2D1_MATRIX_3X2_F before{};
    pen.target()->GetTransform(&before);
    pen.target()->SetTransform(D2D1::Matrix3x2F::Rotation(turn, {x + 8, y + 8}) * *D2D1::Matrix3x2F::ReinterpretBaseType(&before));
    pen.icon(Glyph::down, x, y, 16, tint(palette_.dim));
    pen.target()->SetTransform(before);
    // O que rola já ganha o contorno com a página.
    if (id == pages && at_ == id && !open_ && keyed_ && ours()) ring(pen, box, 9);
}
void PanelWindow::paint_toast(Pen& pen) {
    const int id = static_cast<int>(toast_->undo);
    // Sobe 14 e surge. O clique já vale no lugar final.
    const float come = toasting_.at(moment()), rise = 14 * (1 - come);
    auto box = toast_box_, button = view(id);
    box.y += rise, button.y += rise;
    pen.fade(box, come);
    pen.fill(box, tint(palette_.inverse), 10);
    if (palette_.contrast) outline(pen, box, 10, tint(edge_));
    write(pen, toast_->text, {box.x + 16, box.y, (button.w > 0 ? button.x - box.x - 30 : box.w - 32) + 1, box.h}, control_type, palette_.inverted);
    if (button.w <= 0) return pen.solid();
    write(pen, L"Desfazer", {button.x, button.y, button.w + 1, button.h}, button_type, palette_.inverted);
    pen.fill({button.x, button.y + 25, button.w, over_ == id ? 2.f : 1.f}, tint(palette_.inverted));
    if (at_ == id && keyed_ && ours()) outline(pen, inset(button, -4), 6, tint(palette_.inverted), 2);
    pen.solid();
}
// Cheio para o que já veio, um anel para o próximo e um contorno tracejado para o resto.
void PanelWindow::paint_seal(Pen& pen, const Mark& mark, const Box& box) {
    using State = PanelPrize::State;
    const float x = box.x + box.w / 2, y = box.y + box.h / 2;
    const auto arc = [&](float radius, float from, float part, const D2D1_COLOR_F& color, float width) {
        ComPtr<ID2D1PathGeometry> path;
        ComPtr<ID2D1GeometrySink> sink;
        if (FAILED(kit_.drawing()->CreatePathGeometry(&path)) || FAILED(path->Open(&sink))) return;
        const auto at = [&](float turn) { const float angle = (turn - .25f) * 6.2831853f; return D2D1_POINT_2F{x + radius * std::cos(angle), y + radius * std::sin(angle)}; };
        sink->BeginFigure(at(from), D2D1_FIGURE_BEGIN_HOLLOW);
        sink->AddArc({at(from + part), {radius, radius}, 0, D2D1_SWEEP_DIRECTION_CLOCKWISE, part > .5f ? D2D1_ARC_SIZE_LARGE : D2D1_ARC_SIZE_SMALL});
        sink->EndFigure(D2D1_FIGURE_END_OPEN);
        if (SUCCEEDED(sink->Close())) pen.target()->DrawGeometry(path.Get(), pen.brush(color).Get(), width);
    };
    if (mark.state == State::got) pen.fill(box, tint(palette_.ink), 26);
    if (mark.state == State::next) {
        outline(pen, inset(box, 1), 25, tint(palette_.line), 3);
        if (mark.percent) arc(24.5f, 0, mark.percent / 100.f * filled(), tint(palette_.live), 3);
    }
    if (mark.state == State::later) for (int i = 0; i < 30; ++i) arc(25.25f, i / 30.f, .6f / 30, tint(palette_.line), 1.5f);
    pen.icon(mark.glyph, x - 12.5f, y - 12.5f, 25, tint(mark.state == State::got ? palette_.back : mark.state == State::next ? palette_.ink : palette_.dim, mark.state == State::later && !palette_.contrast ? .55f : 1));
}
void PanelWindow::paint_segment(Pen& pen, const Node& n) {
    const auto box = shown(n);
    const bool over = over_ == n.id && n.enabled;
    if (n.kind == Kind::group) {
        if (n.id != year_group) pen.fill(box, tint(palette_.button), 10);
        if (palette_.contrast && n.id != year_group) outline(pen, box, 10, tint(edge_));
        // A marca vem antes dos nomes, que ficam por cima dela enquanto anda.
        const auto found = slides_.find(n.id);
        if (found == slides_.end()) return;
        const double time = moment();
        const auto& slide = found->second;
        const Box at{box.x + slide.x.at(time), box.y + slide.y.at(time), slide.w.at(time), slide.h.at(time)};
        if (n.id != year_group) return pen.fill(at, tint(palette_.inverse), 8);
        pen.fill(at, tint(palette_.button), 8);
        {
            // O traço azul acompanha a curva de baixo da ficha.
            auto* target = pen.target();
            target->PushAxisAlignedClip({at.x, at.y + at.h - 9, at.x + at.w, at.y + at.h}, D2D1_ANTIALIAS_MODE_PER_PRIMITIVE);
            pen.fill(at, tint(palette_.blue), 8);
            pen.fill({at.x, at.y, at.w, at.h - 2}, tint(palette_.button), 8);
            target->PopAxisAlignedClip();
        }
        return;
    }
    const auto slid_to = slides_.find(n.parent);
    const float ink_part = slid_to == slides_.end() ? 1 : slid_to->second.ink.at(moment());
    const float marked = n.on ? ink_part : slid_to != slides_.end() && slid_to->second.was == n.id ? 1 - ink_part : 0;
    if (n.parent == year_group) {
        if (const float heat = n.on ? 0 : warmth(n.id); heat > 0) pen.fill(box, tint(palette_.button, heat), 8);
        if (palette_.contrast && (n.on || over)) outline(pen, box, 8, tint(edge_));
        return void(write(pen, n.name, {box.x + 12, box.y, box.w - 23, box.h}, n.on ? button_type : control_type, n.on || over ? palette_.ink : palette_.dim, flowing));
    }
    if (!n.on && over && palette_.contrast) outline(pen, box, 8, tint(edge_));
    const auto type = n.on ? button_type : control_type;
    write(pen, n.name, {box.x + 14, box.y, box.w - 27, box.h}, type, mixed(palette_.ink, palette_.inverted, marked), flowing);
}
void PanelWindow::paint_slider(Pen& pen, const Node& n) {
    const auto box = shown(n);
    const float part = (static_cast<float>(n.percent) - opacity_least) / (opacity_most - opacity_least), middle = box.y + box.h / 2, x = box.x + 9 + (box.w - 18) * part;
    pen.fill({box.x, middle - 1.5f, box.w, 3}, tint(edge_), 1.5f);
    if (part > 0) pen.fill({box.x, middle - 1.5f, x - box.x, 3}, tint(palette_.ink), 1.5f);
    // O botão, com um respiro da cor do fundo em volta.
    pen.fill({x - 9, middle - 9, 18, 18}, tint(palette_.back), 9);
    pen.fill({x - 6, middle - 6, 12, 12}, tint(palette_.ink), 6);
    outline(pen, {x - 10.5f, middle - 10.5f, 21, 21}, 10.5f, tint(palette_.ink), 1.5f);
}
void PanelWindow::paint_cue(Pen& pen, const Box& box, Cue cue) {
    // O exemplo que a pessoa ouviu por último neste grupo toma o lugar do primeiro.
    if (cue_ && group_of(*cue_) == group_of(cue)) cue = *cue_;
    static std::array<std::optional<std::array<float, cue_bars>>, cue_count> shapes;
    auto& shape = shapes[static_cast<std::size_t>(cue)];
    if (!shape) shape = cue_shape(cue);
    const bool playing = motion_ && cue_ == cue;
    const double at = playing ? (now() - cued_) / cue_length(cue) : -1;
    for (int k = 0; k < cue_bars; ++k) {
        const float x = box.x + 2 + k * 4, half = std::max(.8f, (*shape)[k] * 12), middle = box.y + 14;
        const double here = static_cast<double>(k) / (cue_bars - 1);
        pen.fill({x - 1, middle - half - 1, 2, 2 * half + 2}, tint(playing && std::abs(at - here) < .09 ? palette_.live : palette_.dim), 1);
    }
}
void PanelWindow::paint_memory(Pen& pen, const Box& box, const Burden::Part& part) {
    const float whole = static_cast<float>(std::max<Id>(part.total, 1));
    float x = box.x;
    const auto segment = [&](Id size, COLORREF color) {
        if (!size) return;
        const float w = std::max(2.f, std::min(box.w * size / whole, box.x + box.w - x));
        pen.fill({x, box.y, w, box.h}, tint(color), 2);
        x += w + 2;
    };
    segment(part.ours, palette_.live);
    segment(part.used > part.ours ? part.used - part.ours : 0, edge_);
    if (box.x + box.w - x >= 2) outline(pen, {x, box.y, box.x + box.w - x, box.h}, 2, tint(edge_));
}
// A janela do ditado sobre um programa qualquer, com o tema, a opacidade, a largura e o lugar escolhidos.
void PanelWindow::paint_example(Pen& pen, const Box& box, const Look& look) {
    auto* target = pen.target();
    ComPtr<ID2D1RoundedRectangleGeometry> frame;
    if (FAILED(kit_.drawing()->CreateRoundedRectangleGeometry({box.rect(), 12, 12}, &frame))) return;
    target->PushLayer(D2D1::LayerParameters(box.rect(), frame.Get()), nullptr);
    pen.fill(box, tint(RGB(0xdf, 0xe9, 0xf2)));
    // A paisagem cobre a caixa inteira, cortada no que sobra.
    const float zoom = std::max(box.w / 1600, box.h / 500), dx = box.x + (box.w - 1600 * zoom) / 2, dy = box.y + (box.h - 500 * zoom) / 2;
    struct Hill { COLORREF color; float from; std::array<D2D1_POINT_2F, 6> curve; };
    // Os pontos de c260-90 480 60 800-20 s560-60 800 30, já somados.
    constexpr Hill hills[]{{RGB(0x9d, 0xbb, 0xd0), 240, {{{260, 150}, {480, 300}, {800, 220}, {1120, 140}, {1360, 160}, {1600, 250}}}},
        {RGB(0x86, 0xa9, 0xc1), 370, {{{300, 260}, {560, 420}, {860, 360}, {1160, 300}, {1380, 290}, {1600, 360}}}}};
    for (const auto& hill : hills) {
        ComPtr<ID2D1PathGeometry> path;
        ComPtr<ID2D1GeometrySink> sink;
        if (FAILED(kit_.drawing()->CreatePathGeometry(&path)) || FAILED(path->Open(&sink))) break;
        const auto to = [&](D2D1_POINT_2F p) { return D2D1_POINT_2F{dx + p.x * zoom, dy + p.y * zoom}; };
        sink->BeginFigure(to({0, hill.from}), D2D1_FIGURE_BEGIN_FILLED);
        sink->AddBezier({to(hill.curve[0]), to(hill.curve[1]), to(hill.curve[2])});
        sink->AddBezier({to(hill.curve[3]), to(hill.curve[4]), to(hill.curve[5])});
        sink->AddLine(to({1600, 500}));
        sink->AddLine(to({0, 500}));
        sink->EndFigure(D2D1_FIGURE_END_CLOSED);
        sink->Close();
        target->FillGeometry(path.Get(), pen.brush(tint(hill.color)).Get());
    }
    constexpr COLORREF paper = RGB(0xfb, 0xfb, 0xfb), written = RGB(0x56, 0x5b, 0x63), ink = RGB(0x15, 0x17, 0x1b);
    const Box app{box.x + box.w * .07f, box.y + 20, box.w * .86f, 240};
    pen.shadow(app, 7, 0, 8, 24, tint(RGB(0, 0, 0), .27f));
    pen.fill(app, tint(paper), 7);
    pen.fill({app.x, app.y, app.w, 14}, tint(RGB(0xe8, 0xea, 0xee)), 7);
    pen.fill({app.x, app.y + 7, app.w, 13}, tint(RGB(0xe8, 0xea, 0xee)));
    write(pen, L"Mensagem — Editor de exemplo", {app.x + 10, app.y + 1.5f, app.w - 20, 16.5f}, small_type, written, flowing);
    const float wide = std::min(app.w - 32, 66 * kit_.width(L"0", small_type));
    float y = app.y + 29;
    for (const wchar_t* text : {L"Cozinha da Marina. Bancada de 2,40 m, com a pia ao lado da janela. Pendências: piso, vidro e armários.", L"Visita na quarta, às 16h. O eletricista já terminou os três pontos novos."}) {
        const float h = kit_.height(text, small_type, wide);
        write(pen, text, {app.x + 16, y, wide, h}, small_type, written, wrapped | flowing);
        y += h + 9;
    }
    const Box field{app.x + 16, app.y + app.h - 58 - 24, 250, 24};
    pen.fill(field, tint(RGB(255, 255, 255)), 5);
    outline(pen, field, 5, tint(RGB(0x86, 0x8d, 0x97)));
    const float said = kit_.width(L"Oi, Marina.", small_type);
    write(pen, L"Oi, Marina.", {field.x + 9, field.y + 3.5f, said + 1, 16.5f}, small_type, written, flowing);
    pen.fill({field.x + 10 + said, field.y + 5.5f, 1.5f, 13}, tint(ink));

    constexpr Type state{Face::text, 9.5f, 14.25f}, text{Face::text, 12, 17.4f};
    const float w = look.width <= 480 ? 210.f : look.width <= 780 ? 300.f : 380.f;
    const std::wstring sample = L"Precisamos decidir o piso ainda esta semana.";
    const float lines = kit_.height(sample, text, w - 20);
    const Box window{look.placing == Placing::fixed ? box.x + (box.w - w) / 2 : box.x + box.w * .07f + (look.placing == Placing::field ? 16 : 150), box.y + (look.placing == Placing::fixed ? 14 : 78), w, 7 + 14.25f + lines + 13 + 8};
    pen.shadow(window, 9, 0, 8, 26, tint(RGB(10, 20, 40), .35f));
    // O desfoque apaga as letras de trás, e sobra a cor do papel.
    pen.fill(window, tint(paper), 9);
    const auto seen = veil(palette_, look.opacity);
    pen.fill(window, tint(palette_.back, seen.contrast ? 1 : seen.opacity), 9);
    outline(pen, inset(window, -1), 10, tint(RGB(120, 130, 145), palette_.contrast ? 1 : .25f));
    write(pen, L"Pausado", {window.x + 10, window.y + 7, w - 20, 14.25f}, state, seen.dim, flowing);
    write(pen, sample, {window.x + 10, window.y + 21.25f, w - 20, lines}, text, seen.ink, wrapped | flowing);
    for (float x = 0; x < w - 20; x += 4) {
        // A mesma variação do protótipo, mais clara nas pontas de cada parte.
        const float part = x / (w - 20), strength = part < .3f ? 1 : part < .4f ? 1 - 5 * (part - .3f) : part < .6f ? .5f + 2.5f * (part - .4f) : 1 - 1.5f * (part - .6f);
        pen.fill({window.x + 10 + x, window.y + 25.25f + lines, 1, 9}, tint(seen.dim, .6f * strength));
    }
    target->PopLayer();
    outline(pen, inset(box, -1), 13, tint(palette_.contrast ? edge_ : palette_.line));
}
// A mesma corda da janela do ditado, com três fios.
void PanelWindow::paint_level(Pen& pen, const Box& box) {
    if (motion_) swing_ += (level_ - swing_) * .2f;
    paint_cord(pen, box, swing_, motion_ ? std::fmod(now(), 3600.) : 1.2, palette_.live);
}
void PanelWindow::paint_cord(Pen& pen, const Box& box, float swing, double t, COLORREF color) {
    const float middle = box.y + box.h / 2;
    for (int q = 2; q >= 0; --q) {
        ComPtr<ID2D1PathGeometry> path;
        ComPtr<ID2D1GeometrySink> sink;
        if (FAILED(kit_.drawing()->CreatePathGeometry(&path)) || FAILED(path->Open(&sink))) return;
        for (float x = 0; x <= box.w + 2.9f; x += 3) {
            const double u = std::min(x, box.w) / box.w, pi = 3.14159265;
            const D2D1_POINT_2F at{box.x + std::min(x, box.w), static_cast<float>(middle + std::sin(pi * u) * swing * (box.h / 2 - 4) *
                (std::sin(u * pi * (3 + q * 2) + t * (9 + q * 3)) * .62 + std::sin(u * pi * (9 + q * 4) - t * (14 + q * 2)) * .38) * (1 - q * .28))};
            if (x == 0) sink->BeginFigure(at, D2D1_FIGURE_BEGIN_HOLLOW);
            else sink->AddLine(at);
        }
        sink->EndFigure(D2D1_FIGURE_END_OPEN);
        sink->Close();
        constexpr float strength[]{1, .4f, .2f};
        pen.target()->DrawGeometry(path.Get(), pen.brush(tint(color, strength[q])).Get(), q ? 1.5f : 2.5f);
    }
}
// A grafia certa, as variantes na mesma linha, o uso e a seta.
void PanelWindow::paint_word(Pen& pen, const Node& n) {
    const auto box = shown(n);
    const bool over = over_ == n.id && n.enabled;
    if (const float heat = warmth(n.id); heat > 0) pen.fill(box, tint(palette_.button, heat), 8);
    if (over && palette_.contrast) outline(pen, box, 8, tint(edge_));
    const float left = box.x + 10, wide = box.w - 20, names = wide * .34f, uses = kit_.width(n.side, count_type), text = kit_.height(n.shown, heading_type, names), room = wide - names - uses - 52;
    const unsigned line = n.struck ? struck : plain;
    write(pen, n.shown, {left, box.y + (box.h - text) / 2, names, text}, heading_type, n.struck ? palette_.dim : palette_.ink, wrapped | flowing | line);
    write(pen, clip(n.more, control_type, room), {left + names + 12, box.y, room + 1, box.h}, control_type, palette_.dim, flowing | line);
    write(pen, n.side, {left + wide - 28 - uses, box.y, uses + 1, box.h}, count_type, palette_.dim, flowing);
    const D2D1_POINT_2F at{left + wide - 8, box.y + box.h / 2};
    D2D1_MATRIX_3X2_F before{};
    pen.target()->GetTransform(&before);
    pen.target()->SetTransform(D2D1::Matrix3x2F::Rotation(180 * turned_on(n), at) * *D2D1::Matrix3x2F::ReinterpretBaseType(&before));
    pen.icon(Glyph::down, at.x - 8, at.y - 8, 16, tint(palette_.dim));
    pen.target()->SetTransform(before);
}
// O que já saiu certo esmaece, o que não saiu ganha um risco ondulado, e a palavra de agora tem fundo.
void PanelWindow::paint_passage(Pen& pen, const Mark& mark, const Box& box) {
    const auto made = kit_.layout(mark.text, mark.type, std::max(1.f, box.w), true);
    if (!made) return;
    if (said_) said_->push_back({mark.text, box, kit_.widest(mark.text, mark.type, box.w), box.h, true, true});
    const auto each = [&](const Range& range, auto&& draw) {
        std::array<DWRITE_HIT_TEST_METRICS, 4> parts{};
        UINT32 count = 0;
        if (range.empty() || FAILED(made->HitTestTextRange(static_cast<UINT32>(range.begin), static_cast<UINT32>(range.end - range.begin), box.x, box.y, parts.data(), static_cast<UINT32>(parts.size()), &count))) return;
        for (UINT32 i = 0; i < count; ++i) draw(parts[i]);
    };
    each(mark.found, [&](const DWRITE_HIT_TEST_METRICS& at) {
        // A altura da letra, e não a da entrelinha.
        const Box lit{at.left - 3, at.top + (at.height - mark.type.size * 1.33f) / 2 - 3, at.width + 6, mark.type.size * 1.33f + 6};
        if (palette_.contrast) outline(pen, lit, 5, tint(palette_.blue), 2);
        else pen.fill(lit, tint(palette_.selection), 5);
    });
    const auto quiet = pen.brush(tint(palette_.dim)), wave = pen.brush(tint(palette_.attention));
    for (const auto& one : mark.faint) made->SetDrawingEffect(quiet.Get(), {static_cast<UINT32>(one.begin), static_cast<UINT32>(one.end - one.begin)});
    pen.target()->DrawTextLayout({box.x, box.y}, made.Get(), pen.brush(tint(palette_.ink)).Get(), D2D1_DRAW_TEXT_OPTIONS_NONE);
    const float base = (mark.type.line - mark.type.size * 1.33f) / 2 + mark.type.size * 1.079f + 6;
    for (const auto& one : mark.marred) each(one, [&](const DWRITE_HIT_TEST_METRICS& at) {
        const auto high = [&](float x) { return at.top + base + 1.4f * std::sin(x * 6.2832f / 6.5f); };
        for (float x = 0; x < at.width; x += 1) pen.target()->DrawLine({at.left + x, high(x)}, {at.left + std::min(at.width, x + 1.2f), high(x + 1.2f)}, wave.Get(), 1.5f);
    });
}
void PanelWindow::paint_copy(Pen& pen, const Node& n) {
    auto box = shown(n);
    const bool here = at_ == n.id && ours();
    // Um texto colado faz o campo dizer que não.
    if (const float p = progress(refused_, .3); p < 1) box.x += 5 * (p < .25f ? -4 * p : p < .75f ? -1 + 4 * (p - .25f) : 4 * (1 - p));
    outline(pen, box, 11.5f, tint(edge_));
    if (here && !keyed_) ring(pen, box, 12);
    const Box inner{box.x + copy_side, box.y + copy_top, box.w - 2 * copy_side, box.h - 2 * copy_top};
    if (typed_.empty()) write(pen, L"Digite aqui", {inner.x, inner.y, inner.w, copy_type.line}, copy_type, palette_.dim, flowing);
    const auto made = copy_layout();
    if (!made) return;
    pen.target()->PushAxisAlignedClip({box.x + 1, inner.y - 4, box.x + box.w - 1, inner.y + inner.h + 4}, D2D1_ANTIALIAS_MODE_ALIASED);
    const auto [begin, end] = typing();
    if (begin < end && here) {
        std::vector<DWRITE_HIT_TEST_METRICS> parts(64);
        UINT32 count = 0;
        if (SUCCEEDED(made->HitTestTextRange(static_cast<UINT32>(begin), static_cast<UINT32>(end - begin), inner.x, inner.y - climb_, parts.data(), static_cast<UINT32>(parts.size()), &count)))
            for (UINT32 i = 0; i < count; ++i) pen.fill({parts[i].left, parts[i].top + 2, parts[i].width, parts[i].height - 4}, tint(palette_.selection));
        if (palette_.contrast) made->SetDrawingEffect(pen.brush(tint(palette_.selected)).Get(), {static_cast<UINT32>(begin), static_cast<UINT32>(end - begin)});
    }
    pen.target()->DrawTextLayout({inner.x, inner.y - climb_}, made.Get(), pen.brush(tint(palette_.ink)).Get(), D2D1_DRAW_TEXT_OPTIONS_NONE);
    if (here && !dark_ && begin == end) {
        const auto at = copy_caret();
        pen.fill({inner.x + at.x, inner.y + at.y - climb_ + 3, 1.5f, at.h - 6}, tint(palette_.ink));
    }
    pen.target()->PopAxisAlignedClip();
}
void PanelWindow::paint_field(Pen& pen, const Node& n) {
    if (n.id == copy_field) return paint_copy(pen, n);
    const auto box = shown(n);
    const Box inner{box.x + 12, box.y, box.w - 24, box.h};
    const float pad = (box.h - 18) / 2;
    const bool here = at_ == n.id && ours();
    outline(pen, box, 8.5f, tint(edge_));
    // O contorno do campo em uso aparece também com o mouse, como no protótipo.
    if (here && !keyed_) ring(pen, box, 9);
    if (n.id != field()) {
        // Outro campo da página, sem cursor.
        if (const auto& text = written(n.id); !text.empty()) {
            pen.target()->PushAxisAlignedClip({inner.x - 1, inner.y, inner.x + inner.w + 1, inner.y + inner.h}, D2D1_ANTIALIAS_MODE_ALIASED);
            write(pen, text, {inner.x, inner.y, kit_.width(text, control_type) + 1, inner.h}, control_type, palette_.ink, flowing);
            pen.target()->PopAxisAlignedClip();
            return;
        }
    }
    const bool words = page() == PanelPage::words;
    if (written(n.id).empty()) write(pen, clip(n.id == word_spelling ? L"" : n.id == word_heard ? L"Nova variante e Enter" : n.id == search_field ? words ? L"Buscar termo ou variante" : L"Buscar no texto ou no programa" : L"Nova frase e Enter", control_type, inner.w), inner, control_type, palette_.dim, flowing);
    if (n.id != field()) return;
    pen.target()->PushAxisAlignedClip({inner.x - 1, inner.y, inner.x + inner.w + 1, inner.y + inner.h}, D2D1_ANTIALIAS_MODE_ALIASED);
    const auto along = [&](std::size_t at) { return inner.x - shift_ + kit_.width(typed_.substr(0, at), control_type); };
    const auto [begin, end] = typing();
    if (!typed_.empty()) {
        const auto width = [&](std::size_t a, std::size_t b) { return Box{along(a), inner.y, along(b) - along(a) + 1, inner.h}; };
        write(pen, typed_, width(0, typed_.size()), control_type, palette_.ink, flowing);
        if (begin < end && here) {
            const Box marked{along(begin), box.y + pad, along(end) - along(begin), 18};
            pen.fill(marked, tint(palette_.selection));
            pen.target()->PushAxisAlignedClip(marked.rect(), D2D1_ANTIALIAS_MODE_ALIASED);
            const auto* said = std::exchange(said_, nullptr);
            write(pen, typed_, width(0, typed_.size()), control_type, palette_.contrast ? palette_.selected : palette_.ink, flowing);
            said_ = const_cast<std::vector<Said>*>(said);
            pen.target()->PopAxisAlignedClip();
        }
    }
    if (here && !dark_ && begin == end) pen.fill({along(caret_), box.y + pad, 1.5f, 18}, tint(palette_.ink));
    pen.target()->PopAxisAlignedClip();
}
void PanelWindow::paint_menu(Pen& pen) {
    const auto all = choice_box(-1);
    const float come = static_cast<float>(curve(progress(unfolded_, .22)));
    auto* target = pen.target();
    D2D1_MATRIX_3X2_F before{};
    target->GetTransform(&before);
    if (come < 1) {
        target->PushLayer(D2D1::LayerParameters(D2D1::InfiniteRect(), nullptr, D2D1_ANTIALIAS_MODE_PER_PRIMITIVE, D2D1::IdentityMatrix(), come), nullptr);
        target->SetTransform(D2D1::Matrix3x2F::Translation(0, -6 * (1 - come)) * *D2D1::Matrix3x2F::ReinterpretBaseType(&before));
    }
    if (!palette_.contrast) pen.shadow(all, 12, 0, 12, 32, tint(RGB(10, 20, 40), .34f));
    pen.fill(all, tint(palette_.solid), 12);
    outline(pen, all, 11.5f, tint(palette_.contrast ? edge_ : palette_.line));
    const auto list = items(open_);
    for (int i = 0; i < static_cast<int>(list.size()); ++i) {
        const auto box = choice_box(i);
        if (box.w <= 0) continue;
        const bool on = i == pick_;
        if (on) pen.fill(box, tint(palette_.contrast ? palette_.selection : palette_.button), 8);
        const auto ink = on && palette_.contrast ? palette_.selected : list[i].enabled ? palette_.ink : palette_.dim;
        if (list[i].on) pen.icon(Glyph::check, box.x + 8, box.y + 10, 16, tint(on && palette_.contrast ? ink : palette_.blue));
        write(pen, list[i].text, {box.x + 34, box.y, box.w - 40, box.h}, control_type, ink);
        if (on && keyed_) ring(pen, box, 8, -2);
    }
    if (come < 1) target->PopLayer();
    target->SetTransform(before);
}
} // namespace enuncy
