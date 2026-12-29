// Rascunhos, confirmação e reabertura, em uma área de trabalho própria e com texto fictício.
// Sem microfone nem motor real. Nada aparece na tela em uso.
#include "desk.hpp"

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <string_view>

using namespace enuncy;
using desk::Desk;
using desk::pump;
#define CHECK(expr) do { if (!(expr)) { \
    std::printf("falha na linha %d: %s\n", __LINE__, #expr); return false; } } while (false)

namespace enuncy {
std::wstring fixture;
void observe(HANDLE) {}
void before_payload() {}
}

namespace {
void engine(const wchar_t* mode, const wchar_t* delay = L"0") {
    fixture = L"engine";
    SetEnvironmentVariableW(L"ENUNCY_ENGINE", mode);
    SetEnvironmentVariableW(L"ENUNCY_RUN_MS", delay);
}
// O motor falso devolve a quantidade de bytes que ouviu, então a duração identifica cada fala.
std::wstring said(int packets) { return std::to_wstring(packets * 320) + L" "; }
bool has(const std::wstring& text, std::wstring_view part) { return text.find(part) != text.npos; }

struct Rig : Desk {
    explicit Rig(bool voice = false, const Look& look = {}, decltype(&windows_motion) motion = windows_motion) : Desk(voice, {false, 96, desk::front, desk::raise, motion}, look, true) {}
    void ten() { for (int i = 0; i < 10; ++i) press(Action::confirm); }
    // Uma fala inteira, que segue para a transcrição.
    bool say(Action action, int packets) {
        if (!speak(action, packets)) return false;
        press(Action::pause);
        return wait([&] { return input.draft().phase != Phase::dictating; });
    }
    bool settle() { return wait([&] { return !input.busy(); }); }
    const Document* text(Id id) const {
        for (const auto& d : input.drafts()) if (d.id == id) return d.document;
        return nullptr;
    }
    void write(std::wstring_view text) { input.replace({0, kept().size()}, text, false); show(); }
    void click(HWND window, POINT p) {
        SendMessageW(window, WM_LBUTTONDOWN, MK_LBUTTON, MAKELPARAM(p.x, p.y));
        SendMessageW(window, WM_LBUTTONUP, 0, MAKELPARAM(p.x, p.y));
        pump(30);
    }
    void click(POINT p) { click(editor.window(), p); }
    bool open() const { return IsWindowVisible(editor.window()) != FALSE; }
};

// Destino, versão, histórico e trechos pendentes de cada rascunho. O resultado de um nunca entra no outro.
bool isolate() {
    engine(L"", L"400");
    Rig d(true);
    CHECK(d.ready && d.say(Action::start, 100));
    const auto first = d.input.draft().serial;
    const auto one = d.input.drafts()[0].id;
    CHECK(d.input.busy() && d.kept().empty() && d.input.drafts()[0].waiting);

    // O segundo nasce em outro programa, enquanto o primeiro transcreve.
    d.focus = 43;
    const auto generation = d.input.generation();
    d.input.add_draft(d.focus);
    d.show();
    CHECK(d.input.generation() != generation && d.input.drafts().size() == 2 && d.input.pristine());
    const auto two = d.input.drafts()[1].id;
    CHECK(d.input.draft().destination == 43 && d.input.draft().serial != first && !d.input.draft().task);
    d.write(L"segundo ");
    const auto version = d.input.draft().version;
    const auto steps = d.input.draft().document.can_undo();
    CHECK(steps && d.settle());
    // O texto chegou ao primeiro. O segundo não mudou em nada.
    CHECK(has(d.text(one)->text(), said(100)) && d.kept() == L"segundo " && d.input.draft().version == version);
    CHECK(d.input.draft().original.empty() && d.input.draft().segments.empty() && d.shown() == L"segundo ");

    // Cada um tem a própria fala, também com os dois na fila.
    CHECK(d.say(Action::pause, 150));
    d.input.open_draft(one);
    d.focus = 42;
    d.show();
    CHECK(d.input.draft().destination == 42 && d.input.draft().serial == first);
    CHECK(d.say(Action::pause, 200) && d.settle());
    const auto a = d.text(one)->text(), b = d.text(two)->text();
    CHECK(has(a, said(100)) && has(a, said(200)) && !has(a, said(150)) && !has(a, L"segundo"));
    CHECK(has(b, said(150)) && b.starts_with(L"segundo ") && !has(b, said(100)) && !has(b, said(200)));

    // Desfazer tudo em um não toca no outro. Refazer continua disponível depois de ir e voltar.
    while (d.input.undo()) {}
    d.show();
    CHECK(d.kept().empty() && d.text(two)->text() == b);
    d.input.open_draft(two);
    d.show();
    CHECK(d.kept() == b && d.shown() == b && d.input.draft().document.can_undo() && !d.input.draft().document.can_redo());
    d.input.open_draft(one);
    while (d.input.redo()) {}
    d.show();
    CHECK(d.kept() == a && d.shown() == a && d.text(two)->text() == b);

    // A posição do cursor também é de cada um.
    d.input.select({2, 5});
    d.input.open_draft(two);
    d.input.select({1, 1});
    d.input.open_draft(one);
    CHECK(d.at() == (Range{2, 5}));

    // O comando de voz só vale no destino do rascunho.
    d.focus = 43;
    const int opens = d.device.opens;
    d.press(Action::pause);
    d.ten();
    CHECK(d.input.take_refusal() == Refusal::elsewhere && d.device.opens == opens && !d.input.confirmations());
    CHECK(d.kept() == a);
    return !d.device.violations;
}

// Uma falha, um descarte e uma fila cheia em um rascunho não mudam os outros.
bool queue() {
    engine(L"run_throw");
    Rig d(true);
    CHECK(d.ready && d.say(Action::start, 100) && d.settle());
    const auto one = d.input.drafts()[0].id;
    CHECK(d.input.situation().retained && d.input.drafts()[0].failed);
    d.input.add_draft(42);
    d.show();
    CHECK(!d.input.situation().retained && d.input.situation().failure == Failure::none && !d.input.retained());
    engine(L"", L"300");
    CHECK(d.say(Action::pause, 150));
    const auto two = d.input.drafts()[1].id;
    // Descartado durante a transcrição, o texto dele não aparece em lugar nenhum.
    d.input.drop_draft(two);
    d.show();
    CHECK(d.input.drafts().size() == 1 && d.input.drafts()[0].id == one && d.input.situation().retained && d.settle());
    CHECK(d.kept().empty() && d.input.situation().retained && d.input.drafts().size() == 1);
    d.input.add_draft(42);
    d.write(L"outro");
    d.ten();
    CHECK(d.input.confirmations() == 1 && d.input.drafts().size() == 1 && !d.input.situation().active);
    // O trecho com falha continua no dele e pode ser repetido.
    CHECK(d.input.open_drafts());
    d.show();
    CHECK(d.input.situation().retained);
    d.press(Action::pause);
    CHECK(d.settle() && !d.input.situation().retained && has(d.kept(), said(100)) && !has(d.kept(), said(150)));
    return !d.device.violations;
}

// Dez toques em Mouse 5 geram uma intenção, só do rascunho à vista.
bool confirm() {
    engine(L"", L"300");
    Rig d(true);
    CHECK(d.ready && d.say(Action::start, 100));
    const auto one = d.input.drafts()[0].id;
    d.input.add_draft(42);
    CHECK(d.say(Action::pause, 150));
    const auto two = d.input.drafts()[1].id;
    // Com o texto ainda por chegar, os dez valem uma vez só, quando ele chegar.
    d.ten();
    CHECK(d.input.confirmations() == 0 && d.input.draft().phase == Phase::pending);
    CHECK(d.wait([&] { return d.input.confirmations() > 0; }) && d.settle());
    d.ten();
    CHECK(d.input.confirmations() == 1 && !d.input.situation().active && !d.text(two));
    CHECK(d.input.drafts().size() == 1 && d.input.drafts()[0].id == one && has(d.text(one)->text(), said(100)));
    CHECK(d.input.closed_confirmed() && d.input.reopen());
    d.show();
    CHECK(has(d.kept(), said(150)) && !has(d.kept(), said(100)));

    // Trocar de rascunho desfaz a confirmação que esperava.
    CHECK(d.say(Action::pause, 200));
    d.press(Action::confirm);
    CHECK(d.input.draft().phase == Phase::pending);
    d.input.open_draft(one);
    d.show();
    CHECK(d.settle() && d.input.confirmations() == 1 && d.input.drafts().size() == 2);
    // Ir e voltar antes de o texto chegar também desfaz.
    const auto other = d.input.drafts()[1].id;
    d.input.open_draft(other);
    CHECK(d.say(Action::pause, 250));
    d.press(Action::confirm);
    CHECK(d.input.draft().phase == Phase::pending);
    d.input.open_draft(one);
    d.input.open_draft(other);
    d.show();
    CHECK(d.settle() && d.input.confirmations() == 1 && d.input.drafts().size() == 2 && has(d.kept(), said(250)));
    d.input.open_draft(one);
    d.show();
    // Vale o texto que está na tela, com a edição.
    d.write(L"texto visível");
    d.ten();
    CHECK(d.input.confirmations() == 2 && d.input.drafts().size() == 1 && d.shown() == L"texto visível");
    return !d.device.violations;
}

// Confirmar durante a revisão usa o texto visível. A sugestão atrasada não entra nem volta depois.
bool review() {
    for (const bool edited : {false, true}) {
        Session s(false, true, true);
        s.focus_changed(7);
        s.start(100);
        s.frame(true);
        CHECK(s.pause(400) && !s.complete(*s.current().task, "texto direto"));
        const auto late = *s.current().task;
        CHECK(late.engine == Engine::review && s.current().phase == Phase::reviewing);
        std::optional<SimulatedIntent> intent;
        if (edited) {
            // A edição já dispensa a revisão, e a confirmação sai na hora.
            CHECK(s.replace({0, 5}, L"frase"));
            intent = s.confirm(500);
            CHECK(intent && !s.complete(late, "SUGESTÃO"));
        } else {
            // Mouse 5 não espera a revisão. Vale o texto que estava na tela.
            intent = s.confirm(500);
            CHECK(intent && !s.expects(late) && !s.complete(late, "SUGESTÃO"));
            for (int i = 0; i < 10; ++i) CHECK(!s.confirm(500));
        }
        CHECK(intent && intent->text == (edited ? "frase direto" : "texto direto") && intent->destination == 7);
        CHECK(s.closed() && s.closed()->confirmed && s.closed()->draft.suggestion.empty() && !s.closed()->draft.task);
        CHECK(!s.confirm(600) && !s.complete(late, "SUGESTÃO") && s.reopen());
        CHECK(s.current().editable == intent->text && s.current().suggestion.empty() && !s.current().task);
        CHECK(!s.expects(late) && !s.complete(late, "SUGESTÃO") && s.current().editable == intent->text);
    }
    return true;
}

// Cancelar por engano tem volta, com texto, destino, histórico e áudio.
bool recover() {
    engine(L"", L"0");
    Rig d(true);
    CHECK(d.ready && d.say(Action::start, 100) && d.settle());
    d.input.replace({d.kept().size(), d.kept().size()}, L"digitado", false);
    d.show();
    const auto text = d.kept();
    const auto serial = d.input.draft().serial;
    d.press(Action::cancel);
    CHECK(!d.input.situation().active && d.input.drafts().empty() && d.input.closed() && !d.input.closed_confirmed());
    const auto closed = d.input.closed();
    CHECK(d.input.transcript().empty() && d.input.reopen());
    d.show();
    CHECK(d.kept() == text && d.shown() == text && d.input.draft().destination == 42 && d.input.draft().serial == serial);
    CHECK(!d.input.closed() && !d.input.reopen() && d.input.draft().phase == Phase::editing && d.input.undo() && d.kept().size() < text.size());
    CHECK(d.input.redo() && d.kept() == text);

    // Cancelado durante a transcrição, o áudio espera para ser repetido.
    engine(L"", L"500");
    CHECK(d.say(Action::pause, 150) && d.input.busy());
    d.press(Action::cancel);
    CHECK(d.settle() && d.input.closed() > closed && d.input.reopen());
    d.show();
    CHECK(d.input.situation().retained && d.kept() == text);
    engine(L"", L"0");
    d.press(Action::pause);
    CHECK(d.settle() && has(d.kept(), said(150)) && has(d.kept(), said(100)));

    // Cancelado no meio da fala, o que já foi dito também espera.
    CHECK(d.speak(Action::pause, 200));
    d.press(Action::cancel);
    CHECK(d.settle() && d.device.closed() && d.input.reopen());
    d.show();
    CHECK(d.input.situation().retained && d.input.situation().retained_ms >= 1900);
    d.press(Action::pause);
    CHECK(d.settle() && !d.input.situation().retained);
    const auto whole = d.kept();
    CHECK(d.input.draft().segments.size() == 3);

    // Um toque sem fala nem texto não toma o lugar do último ditado.
    d.press(Action::cancel);
    const auto last = d.input.closed();
    CHECK(d.speak(Action::start, 20));
    d.press(Action::cancel);
    CHECK(last && d.input.closed() == last && d.settle());
    // Outro ditado encerrado substitui o anterior, e só ele volta.
    CHECK(d.say(Action::start, 120) && d.settle());
    d.press(Action::confirm);
    CHECK(d.input.confirmations() == 1 && d.input.closed() > last && d.input.closed_confirmed() && d.input.reopen());
    d.show();
    CHECK(has(d.kept(), said(120)) && d.kept() != whole && !d.input.closed());
    d.ten();
    CHECK(d.input.confirmations() == 2);
    return !d.device.violations;
}

// Descartar apaga de vez. Suspender e desligar conservam.
bool memory() {
    engine(L"", L"0");
    Rig d(true);
    CHECK(d.ready && d.say(Action::start, 100) && d.settle());
    const auto one = d.input.drafts()[0].id;
    d.input.add_draft(42);
    d.write(L"dois");
    const auto two = d.input.drafts()[1].id;
    d.input.drop_draft(two);
    CHECK(d.input.drafts().size() == 1 && d.input.draft().serial == 1 && !d.input.closed() && !d.input.reopen());
    d.input.open_draft(two);
    CHECK(d.input.drafts()[0].current && d.input.drafts()[0].id == one && !d.text(two));

    // Repouso do Windows no meio da fala.
    CHECK(d.speak(Action::pause, 200));
    d.input.suspend();
    d.show();
    CHECK(d.settle() && !d.input.enabled() && d.device.closed() && d.input.drafts().size() == 1 && has(d.kept(), said(100)));
    d.input.wake();
    d.show();
    // A fala interrompida espera para ser repetida.
    CHECK(d.input.situation().active && d.input.editable() && d.input.situation().retained_ms >= 1900);
    d.press(Action::pause);
    CHECK(d.settle() && !d.input.situation().retained);

    // Desligar e ligar os atalhos guarda tudo, com o microfone fechado.
    CHECK(d.speak(Action::pause, 200));
    d.input.disable();
    d.show();
    CHECK(d.settle() && d.device.closed() && d.input.drafts().size() == 1 && !d.input.open_drafts() && !d.input.reopen());
    d.input.enable(nullptr, {});
    d.show();
    CHECK(!d.input.situation().active && d.input.open_drafts());
    d.show();
    CHECK(has(d.kept(), said(100)) && d.input.situation().retained);
    d.press(Action::pause);
    CHECK(d.settle() && !d.input.situation().retained);

    // Apagar o último encerrado, a pedido.
    d.press(Action::cancel);
    CHECK(d.input.closed());
    d.input.forget_closed();
    d.show();
    CHECK(!d.input.closed() && !d.input.reopen() && d.input.drafts().empty() && !d.input.open_drafts());
    CHECK(d.input.draft().document.text().empty() && !d.input.draft().document.can_undo() && d.input.draft().original.empty());
    return !d.device.violations;
}

bool limit() {
    engine(L"", L"0");
    Rig d(true);
    CHECK(d.ready && d.say(Action::start, 100) && d.settle());
    // Um rascunho vazio não se multiplica e pode mudar de destino.
    d.input.add_draft(43);
    d.input.add_draft(43);
    CHECK(d.input.drafts().size() == 2);
    d.focus = 44;
    CHECK(d.speak(Action::pause, 20) && d.input.draft().destination == 44);

    // Com o microfone aberto nada troca.
    const auto one = d.input.drafts()[0].id, two = d.input.drafts()[1].id;
    d.input.add_draft(42);
    CHECK(d.input.take_refusal() == Refusal::recording);
    d.input.open_draft(one);
    CHECK(d.input.take_refusal() == Refusal::recording);
    d.input.drop_draft(one);
    CHECK(d.input.take_refusal() == Refusal::recording && d.input.take_refusal() == Refusal::none);
    d.input.drop_draft(two);
    CHECK(d.input.drafts().size() == 2 && d.input.draft().phase == Phase::dictating);
    d.press(Action::pause);
    CHECK(d.settle());

    d.focus = 42;
    while (d.input.drafts().size() < draft_limit) {
        d.input.add_draft(42);
        d.write(L"texto " + std::to_wstring(d.input.drafts().size()));
    }
    d.input.add_draft(42);
    CHECK(d.input.take_refusal() == Refusal::crowded && d.input.drafts().size() == draft_limit);
    // No limite e em repouso, Mouse 4 mostra os rascunhos e não abre o microfone.
    d.input.disable();
    d.input.enable(nullptr, {});
    const int opens = d.device.opens;
    d.press(Action::start);
    CHECK(d.input.take_refusal() == Refusal::crowded && d.device.opens == opens && d.input.situation().active);
    CHECK(d.input.drafts().size() == draft_limit && d.input.draft().phase == Phase::editing);
    // Reabrir também respeita o limite, sem perder o que estava guardado.
    d.press(Action::cancel);
    const auto closed = d.input.closed();
    CHECK(closed && d.say(Action::start, 100) && d.settle());
    CHECK(d.input.drafts().size() == draft_limit && !d.input.reopen() && d.input.take_refusal() == Refusal::crowded && d.input.closed() == closed);
    d.input.drop_draft(d.input.drafts()[0].id);
    CHECK(d.input.reopen() && !d.input.closed() && d.input.drafts().size() == draft_limit);

    // A fila de áudio é uma só. Três trechos em rascunhos diferentes já a enchem.
    engine(L"", L"1500");
    for (std::size_t i = 0; i < piece_limit; ++i) {
        d.input.open_draft(d.input.drafts()[i].id);
        d.focus = d.input.draft().destination;
        CHECK(d.say(Action::pause, 30));
    }
    d.input.open_draft(d.input.drafts()[3].id);
    d.focus = d.input.draft().destination;
    const int full = d.device.opens;
    d.press(Action::pause);
    CHECK(d.input.take_refusal() == Refusal::waiting && d.device.opens == full);
    // Um ditado novo respeita a mesma fila e mostra os rascunhos.
    d.ten();
    CHECK(d.input.confirmations() == 1 && !d.input.situation().active && d.input.drafts().size() == 4);
    d.press(Action::start);
    CHECK(d.input.take_refusal() == Refusal::waiting && d.device.opens == full && d.input.situation().active && d.settle());
    return !d.device.violations;
}

// Abrir a lista, trocar, criar e descartar com o mouse, sem o clique no texto passar por baixo.
bool panel() {
    Rig d;
    CHECK(d.ready && d.begin(L"primeiro texto"));
    const auto tool = [&](const wchar_t* name) { return desk::read(d.editor.window(), name); };
    tool(L"Novo rascunho");
    CHECK(!d.asked.empty() && d.asked.back() == Command::add && d.input.drafts().size() == 2 && d.kept().empty() && d.shown().empty());
    // Um rascunho vazio já basta.
    tool(L"Novo rascunho");
    CHECK(d.input.drafts().size() == 2);
    d.input.replace({0, 0}, L"segundo", false);
    d.show();
    pump(500);
    CHECK(d.shown() == L"segundo");

    // Os traços da lateral trocam sem abrir a lista.
    CHECK(!d.editor.listing());
    d.click(d.editor.middle(Command::open, 0));
    pump(500);
    CHECK(d.shown() == L"primeiro texto" && d.input.drafts()[0].current);
    CHECK(d.editor.middle(Command::drop, 0).x < 0);

    tool(L"Rascunhos");
    pump(600);
    CHECK(d.editor.listing() && d.input.drafts().size() == 2);
    // Clique na área da lista não chega ao texto, nem no vão entre duas linhas.
    const auto at = d.at();
    const auto row = d.editor.middle(Command::open, 1);
    desk::facing = nullptr;
    d.click({row.x, row.y - 28});
    CHECK(d.editor.listing() && desk::facing != d.editor.window() && d.at() == at);
    d.click({row.x, row.y});
    CHECK(d.shown() == L"segundo" && !d.editor.listing() && d.kept() == L"segundo");
    d.click(d.editor.middle(Command::open, 0));
    CHECK(d.at() == at);

    tool(L"Rascunhos");
    pump(500);
    d.click(d.editor.middle(Command::drop, 1));
    CHECK(d.asked.back() == Command::drop && d.input.drafts().size() == 1 && d.editor.listing() && d.shown() == L"primeiro texto");
    // Esc fecha a lista primeiro. O ditado continua.
    CHECK(d.editor.dismiss() && !d.editor.listing() && !d.editor.dismiss() && d.open());

    // Cinco rascunhos cabem na menor janela.
    while (d.input.drafts().size() < draft_limit) {
        d.input.add_draft(42);
        d.input.replace({0, 0}, L"mais um", false);
        d.show();
    }
    tool(L"Rascunhos");
    pump(700);
    RECT client{};
    GetClientRect(d.editor.window(), &client);
    for (std::size_t i = 0; i < draft_limit; ++i) {
        const auto open = d.editor.middle(Command::open, i), drop = d.editor.middle(Command::drop, i);
        CHECK(open.x > 0 && drop.x > open.x && open.y + 27 < client.bottom && (!i || open.y - d.editor.middle(Command::open, i - 1).y >= 50));
    }
    // Com o microfone aberto o × não atende e a troca explica por quê.
    d.press(Action::pause);
    CHECK(d.input.draft().phase == Phase::dictating);
    if (!d.editor.listing()) tool(L"Rascunhos");
    d.click(d.editor.middle(Command::drop, 0));
    CHECK(d.input.drafts().size() == draft_limit);
    d.click(d.editor.middle(Command::open, 0));
    CHECK(d.input.take_refusal() == Refusal::recording && d.input.drafts().back().current);
    d.press(Action::pause);
    // Na janela estreita, a lista cobre o botão Retomar. O clique vale para a lista.
    {
        Look narrow;
        narrow.width = 380;
        Rig tight(false, narrow);
        CHECK(tight.ready && tight.begin(L"um"));
        while (tight.input.drafts().size() < draft_limit) {
            tight.input.add_draft(42);
            tight.input.replace({0, 0}, L"mais um", false);
            tight.show();
        }
        tight.input.open_draft(tight.input.drafts()[0].id);
        tight.show();
        const auto resume = tight.editor.middle(Command::main);
        desk::read(tight.editor.window(), L"Rascunhos");
        pump(700);
        const auto last = tight.editor.middle(Command::open, draft_limit - 1), under = tight.editor.middle(Command::main);
        CHECK(resume.x > 0 && under.x < 284 && std::abs(under.y - last.y) < 27);
        tight.click(under);
        CHECK(tight.input.draft().phase != Phase::dictating && tight.input.drafts().back().current);
    }
    // Descartar o último rascunho devolve o repouso.
    while (!d.input.drafts().empty()) d.input.drop_draft(d.input.draft().serial ? d.input.drafts().back().id : 0);
    d.show();
    pump(300);
    CHECK(!d.input.situation().active && !d.open() && !d.editor.farewell());
    return true;
}

// O aviso com Reabrir continua depois que a janela sai, sem tomar o foco.
bool offer() {
    const auto front = CreateWindowExW(0, L"EDIT", L"", WS_POPUP | WS_VISIBLE, 0, 0, 200, 40, nullptr, nullptr, nullptr, nullptr);
    desk::raise(front);
    Rig d;
    CHECK(d.ready && d.begin(L"texto que volta"));
    d.press(Action::cancel);
    pump(500);
    const auto notice = d.editor.farewell();
    CHECK(notice && !d.open() && desk::facing == front && GetFocus() == front);
    CHECK((GetWindowLongPtrW(notice, GWL_EXSTYLE) & (WS_EX_NOACTIVATE | WS_EX_TRANSPARENT)) == WS_EX_NOACTIVATE);
    CHECK(SendMessageW(notice, WM_MOUSEACTIVATE, 0, 0) == MA_NOACTIVATE);
    RECT r{};
    GetClientRect(notice, &r);
    // Fora do botão nada acontece. Apertar em um e soltar no outro também não.
    const POINT words{40, r.bottom / 2}, button{r.right - 50, r.bottom / 2};
    d.click(notice, words);
    CHECK(d.asked.empty() || d.asked.back() != Command::reopen);
    SendMessageW(notice, WM_LBUTTONDOWN, 0, MAKELPARAM(words.x, words.y));
    SendMessageW(notice, WM_LBUTTONUP, 0, MAKELPARAM(button.x, button.y));
    CHECK(!d.input.situation().active);
    d.click(notice, button);
    CHECK(d.asked.back() == Command::reopen && d.input.situation().active && d.open() && !d.editor.farewell());
    pump(500);
    CHECK(d.shown() == L"texto que volta" && desk::facing == front);

    // Confirmar também oferece a volta. Um ditado novo retira a oferta, e ela não reaparece sozinha.
    d.press(Action::confirm);
    pump(300);
    CHECK(d.input.confirmations() == 1 && d.editor.farewell());
    CHECK(d.input.reopen());
    d.show();
    CHECK(!d.editor.farewell());
    d.press(Action::cancel);
    pump(200);
    CHECK(d.editor.farewell());
    const auto start = GetTickCount64();
    while (d.editor.farewell() && GetTickCount64() - start < 15000) { d.show(); pump(20); }
    const auto lasted = GetTickCount64() - start;
    CHECK(lasted > 4000 && lasted < 12000);
    d.show();
    pump(100);
    // Pela bandeja ainda dá, até haver outro encerrado.
    CHECK(!d.editor.farewell() && d.input.closed() && d.input.reopen());
    DestroyWindow(front);
    return true;
}

// Tudo pelo teclado e pelo leitor de tela.
bool access() {
    Rig d;
    CHECK(d.ready && d.begin(L"uma frase"));
    d.editor.enter();
    const auto ask = [&](const wchar_t* press) { return desk::names(desk::read(d.editor.window(), press)); };
    auto names = ask(nullptr);
    CHECK(has(names, L"Novo rascunho|Rascunhos|") && !has(names, L"Descartar"));
    ask(L"Novo rascunho");
    d.letters(L"outra");
    CHECK(d.kept() == L"outra");
    ask(L"Rascunhos");
    pump(500);
    names = ask(nullptr);
    CHECK(has(names, L"Abrir rascunho: uma frase|") && has(names, L"Descartar rascunho: uma frase|") &&
          has(names, L"Rascunho aberto: outra|") && has(names, L"Descartar rascunho: outra|"));
    // Os rascunhos vêm antes do texto, na ordem da tela.
    CHECK(names.find(L"Rascunho aberto") < names.find(L"Texto do ditado"));
    // Tab chega a cada um. Espaço abre.
    bool reached = false;
    for (int i = 0; i < 20 && !reached; ++i) {
        d.key(VK_TAB);
        reached = has(ask(nullptr), L"Abrir rascunho: uma frase<|");
    }
    CHECK(reached);
    d.key(VK_SPACE);
    pump(500);
    CHECK(d.kept() == L"uma frase" && !d.editor.listing());
    // Letras voltam ao texto do rascunho aberto.
    d.editor.enter();
    d.key(VK_END, false, true);
    d.letters(L"!");
    CHECK(d.kept() == L"uma frase!" && d.input.drafts()[1].document->text() == L"outra");
    ask(L"Rascunhos");
    ask(L"Descartar rascunho: outra");
    CHECK(d.input.drafts().size() == 1);
    d.editor.enter();
    d.key(VK_ESCAPE);
    CHECK(!d.editor.listing() && d.open());
    return true;
}

// A entrega vista pela janela: trava, animação, aviso e cartão. O foco nunca é tomado.
// Com e sem as animações do Windows, qualquer que seja a escolha neste computador.
bool deliver(bool tiny, bool moving) {
    const auto front = CreateWindowExW(0, L"EDIT", L"", WS_POPUP | WS_VISIBLE, 0, 0, 200, 40, nullptr, nullptr, nullptr, nullptr);
    desk::raise(front);
    desk::Script target;
    Look look;
    look.compact = tiny;
    Rig d(false, look, moving ? +[] { return true; } : +[] { return false; });
    d.input.disable();
    d.input.use_target(target);
    d.clocked = true;
    d.input.enable(nullptr, {});
    const auto text = L"frase que vai embora";
    const auto start = [&] {
        d.press(Action::start);
        d.press(Action::pause);
        d.write(text);
        pump(700);
        return d.open() && d.kept() == text && d.composer.compose(d.input).mood == Mood::paused;
    };
    const auto low = [&] { RECT r{}; GetClientRect(d.editor.window(), &r); return r.bottom < 100; };
    CHECK(d.ready && start() && low() == tiny);
    const auto confirm = d.editor.middle(Command::confirm), main = d.editor.middle(Command::main);
    // Segurado antes de escrever: nenhum botão faz nada, e o texto não muda.
    target.hold = true;
    d.click(confirm);
    CHECK(d.input.delivering() && d.asked.back() == Command::confirm);
    const auto asked = d.asked.size();
    d.click(d.editor.middle(Command::confirm));
    d.click(d.editor.middle(Command::main));
    d.letters(L"abc");
    CHECK(d.asked.size() == asked && d.kept() == text && d.open());
    d.press(Action::cancel);
    CHECK(!d.input.delivering() && d.open() && d.kept() == text && target.written.empty());
    // Um cartão com a saída. No modo pequeno, o alerta leva até ele.
    target.hold = false;
    target.check = Barrier::elevated;
    pump(400);
    d.press(Action::confirm);
    CHECK(d.wait([&] { return !d.input.delivering(); }));
    pump(500);
    if (tiny) {
        CHECK(d.editor.middle(Command::retry).x < 0);
        d.click({28, 28});
        pump(900);
    }
    CHECK(!low() && d.editor.middle(Command::retry).x > 0);
    d.click(d.editor.middle(Command::retry));
    CHECK(d.asked.back() == Command::copy);
    if (tiny) { d.click(d.editor.middle(Command::none)); pump(900); CHECK(low()); }
    // Aceito, o texto sai aos poucos e só depois vem o aviso.
    target.check = Barrier::none;
    d.press(Action::confirm);
    const auto began = GetTickCount64();
    CHECK(d.wait([&] { return !d.input.delivering(); }) && target.written.size() == 1 && target.written[0] == enuncy::narrow(text));
    if (moving) CHECK(GetTickCount64() - began < 500 && d.open() && !d.editor.farewell());
    const auto over = [&] { return tiny ? d.editor.told() == L"Inserido" : d.editor.farewell() != nullptr; };
    CHECK(d.wait(over, 4000));
    const auto lasted = GetTickCount64() - began;
    CHECK(moving ? lasted >= 700 && lasted < 2500 : lasted < 500);
    pump(400);
    // No modo pequeno, o resultado ocupa o lugar do fio.
    CHECK(d.open() == tiny && desk::facing == front && !d.input.situation().active);
    CHECK(d.wait([&] { return !d.open() && !d.editor.farewell(); }, 12000));
    // O resultado incerto fica mais tempo, e também sai sozinho. O texto continua guardado.
    target.seen = false;
    CHECK(start());
    d.press(Action::confirm);
    CHECK(d.wait([&] { return !d.input.delivering() && (tiny ? d.editor.told() == L"Não conferido. Olhe lá" : d.editor.farewell() != nullptr); }, 4000));
    const auto end = GetTickCount64() + 8500;
    while (GetTickCount64() < end) { d.show(); pump(20); }
    CHECK(tiny ? d.open() : d.editor.farewell() != nullptr);
    CHECK(d.wait([&] { return !d.open() && !d.editor.farewell(); }, 6000));
    CHECK(d.input.closed());
    // Um ditado novo tira o aviso.
    CHECK(start());
    d.press(Action::confirm);
    CHECK(d.wait([&] { return !d.input.delivering() && (tiny ? d.editor.told() == L"Não conferido. Olhe lá" : d.editor.farewell() != nullptr); }, 4000));
    target.seen = true;
    CHECK(start() && !d.editor.farewell());
    // Um ditado começado durante a animação aparece na hora, sem o aviso do anterior por cima.
    d.press(Action::confirm);
    CHECK(d.wait([&] { return !d.input.delivering(); }) && d.open() == (moving || tiny));
    CHECK(start() && d.shown() == text && !d.editor.farewell());
    DestroyWindow(front);
    return true;
}

// O botão da nota desfaz, sem tomar o foco, e o rascunho volta com o motivo quando não dá.
bool withdraw(bool tiny) {
    const auto front = CreateWindowExW(0, L"EDIT", L"", WS_POPUP | WS_VISIBLE, 0, 0, 200, 40, nullptr, nullptr, nullptr, nullptr);
    desk::raise(front);
    desk::Script target;
    target.known = true;
    Look look;
    look.compact = tiny;
    Rig d(false, look, +[] { return false; });
    d.input.disable();
    d.input.use_target(target);
    d.clocked = true;
    d.input.enable(nullptr, {});
    const auto text = L"frase que volta";
    const auto put = [&] {
        d.press(Action::start);
        d.press(Action::pause);
        d.write(text);
        d.press(Action::confirm);
        return d.wait([&] { return !d.input.delivering() && (tiny ? d.editor.told() == L"Inserido" : d.editor.farewell() != nullptr); }, 4000);
    };
    for (const auto refused : {Barrier::none, Barrier::edited}) {
        target.undo = refused;
        CHECK(d.ready && put());
        if (tiny) {
            // No modo pequeno não há botão. A bandeja oferece a mesma ação.
            CHECK(d.input.undoable() && d.input.withdraw(d.input.closed()));
            d.show();
        } else {
            const auto notice = d.editor.farewell();
            RECT r{};
            GetClientRect(notice, &r);
            d.click(notice, {r.right - 50, r.bottom / 2});
            CHECK(d.asked.back() == Command::withdraw);
        }
        CHECK(d.wait([&] { return !d.input.delivering(); }) && target.undos == (refused == Barrier::none ? 1 : 2));
        pump(500);
        d.show();
        CHECK(d.open() && !d.editor.farewell() && d.kept() == text && d.shown() == text && desk::facing == front && GetFocus() == front && !d.input.closed());
        const auto scene = d.composer.compose(d.input);
        CHECK(scene.editable && scene.refused == (refused != Barrier::none) && scene.card.has_value() == scene.refused);
        d.press(Action::cancel);
        pump(100);
    }
    // Sem como conferir, o botão volta a não existir.
    target.known = false;
    CHECK(put() && !d.input.undoable() && !d.input.withdraw(d.input.closed()));
    DestroyWindow(front);
    return true;
}

// Com outra janela em uso, o botão de texto leva o rascunho para lá. Só ele faz isso.
bool elsewhere() {
    for (const int width : {660, 380}) {
        Look look;
        look.width = width;
        Rig d(false, look);
        CHECK(d.ready && d.begin(L"uma frase"));
        d.composer.strayed = [&] { return d.focus != d.input.draft().destination; };
        const auto first = d.input.draft().destination;
        const auto names = [&](const wchar_t* press) { return desk::names(desk::read(d.editor.window(), press)); };
        d.show();
        CHECK(d.editor.middle(Command::move).x < 0 && !has(names(nullptr), L"Usar este campo"));
        d.focus = 77;
        d.show();
        pump(50);
        CHECK(d.input.draft().destination == first && has(names(nullptr), L"Usar este campo como destino|"));
        const auto at = d.editor.middle(Command::move), main = d.editor.middle(Command::main), confirm = d.editor.middle(Command::confirm);
        RECT r{};
        GetClientRect(d.editor.window(), &r);
        // Na janela estreita, a dica tem uma linha só dela, acima dos botões.
        CHECK(PtInRect(&r, at) && PtInRect(&r, confirm) && (width == 380 ? at.y < main.y : at.x < main.x));
        d.click(at);
        CHECK(d.asked.back() == Command::move && d.input.draft().destination == 77 && d.kept() == L"uma frase" && d.editor.middle(Command::move).x < 0);
        // Pelo leitor de tela.
        d.focus = 78;
        d.show();
        names(L"Usar este campo como destino");
        CHECK(d.input.draft().destination == 78);
        // Gravando, não.
        d.press(Action::pause);
        d.focus = 79;
        d.show();
        CHECK(d.input.draft().destination == 78 && d.editor.middle(Command::move).x < 0);
    }
    return true;
}

// As regras de largura aprovadas em E3. Os botões e a dica cabem, e nada sai da janela.
bool widths() {
    int before = 0;
    for (const int width : {660, 521, 520, 380}) {
        Look look;
        look.width = width;
        Rig d(false, look);
        CHECK(d.ready && d.begin(L"uma frase"));
        RECT r{};
        GetClientRect(d.editor.window(), &r);
        const auto main = d.editor.middle(Command::main), confirm = d.editor.middle(Command::confirm);
        CHECK(PtInRect(&r, main) && PtInRect(&r, confirm) && confirm.x - main.x > 80 && r.right == width);
        // Até 520, a dica ganha uma linha, e os botões dividem a largura.
        if (width == 660) before = r.bottom;
        CHECK(r.bottom == (width <= 520 ? before + 28 : before));
        const auto names = desk::names(desk::read(d.editor.window(), nullptr));
        CHECK((names.find(L"Desfazer") == names.npos) == (width <= 520) && names.find(L"Copiar") != names.npos && names.find(L"Rascunhos") != names.npos);
    }
    return true;
}

// A escolha entre inserir e copiar, por mouse, teclado e leitor de tela, em cada largura.
bool choose() {
    for (const int width : {660, 520, 380}) {
        const auto other = CreateWindowExW(0, L"EDIT", L"", WS_POPUP | WS_VISIBLE, 0, 0, 200, 40, nullptr, nullptr, nullptr, nullptr);
        desk::raise(other);
        desk::Script target;
        Look look;
        look.width = width;
        Rig d(false, look, [] { return false; });
        d.input.disable();
        d.input.use_target(target);
        d.clocked = true;
        d.input.enable(nullptr, {});
        auto& editor = d.editor;
        Aim aim{L"Bloco de Notas", true, true};
        aim.program = L"notepad";
        std::vector<std::pair<std::wstring, Wish>> chosen;
        d.composer.place = [&](Id) { return aim; };
        editor.choose = [&](const Aim& at, Wish wish) {
            chosen.push_back({at.program, wish});
            aim.wanted = aim.kept = wish;
            d.input.deliver(planned(aim, d.kept()), wish == Act::copy);
            d.show();
        };
        CHECK(d.ready && d.begin(L"uma frase"));
        const auto closed = [&] { return !editor.choosing() && !editor.selection(Act::copy); };
        const auto names = [&](const wchar_t* press = nullptr) { return desk::names(desk::read(editor.window(), press)); };
        const auto row = [&](Act act) { POINT p{-1, -1}; const auto menu = editor.selection(act, &p); d.click(menu, p); };
        CHECK(closed() && has(names(), L"Destino: Bloco de Notas, inserir|") && !has(names(), L"Você cola"));

        // Pelo mouse, sem tomar o foco de ninguém. O balão cabe na tela e não cobre o próprio botão.
        const auto button = editor.destination(), main = editor.middle(Command::main);
        RECT r{};
        GetClientRect(editor.window(), &r);
        CHECK(PtInRect(&r, button) && (width <= 520 ? button.y < main.y : button.x < main.x));
        d.click(button);
        CHECK(editor.choosing() && editor.selection(Act::copy) && desk::facing == other && !editor.activations);
        MONITORINFO area{sizeof(area), {}, {}, 0};
        GetMonitorInfoW(MonitorFromWindow(editor.window(), MONITOR_DEFAULTTONEAREST), &area);
        POINT one{}, two{};
        const auto menu = editor.selection(Act::insert, &one);
        editor.selection(Act::copy, &two);
        ClientToScreen(menu, &one);
        ClientToScreen(menu, &two);
        CHECK(PtInRect(&area.rcWork, one) && PtInRect(&area.rcWork, two) && two.y > one.y);
        CHECK(SendMessageW(menu, WM_NCHITTEST, 0, MAKELPARAM(two.x, two.y)) == HTCLIENT && SendMessageW(menu, WM_MOUSEACTIVATE, 0, 0) == MA_NOACTIVATE);
        d.click(button);
        CHECK(closed() && chosen.empty());
        d.click(button);
        row(Act::copy);
        CHECK(closed() && chosen.size() == 1 && chosen[0] == (std::pair<std::wstring, Wish>{L"notepad", Act::copy}));
        CHECK(has(names(), L"Destino: Bloco de Notas, copiar|") && has(names(), L"|Copiar|") && desk::facing == other);
        // Apertar em uma ação e soltar em outra não escolhe nenhuma.
        d.click(button);
        POINT from{}, to{};
        const auto again = editor.selection(Act::copy, &from);
        editor.selection(Act::insert, &to);
        SendMessageW(again, WM_LBUTTONDOWN, MK_LBUTTON, MAKELPARAM(from.x, from.y));
        SendMessageW(again, WM_LBUTTONUP, 0, MAKELPARAM(to.x, to.y));
        CHECK(editor.choosing() && chosen.size() == 1);
        // Um clique em outro lugar da janela fecha.
        d.click(editor.timeline(.5f));
        CHECK(closed() && d.kept() == L"uma frase");
        desk::raise(other);
        pump();

        // Pelo teclado. O foco vai para a ação em uso, anda, escolhe e volta para onde estava.
        editor.enter();
        d.select(3, 3);
        d.chord('D');
        CHECK(editor.choosing() && has(names(), L"Copiar. Você cola onde quiser<|"));
        d.letters(L"d");
        CHECK(d.kept() == L"uma frase");
        for (const int key : {VK_DOWN, VK_UP, VK_TAB}) {
            const std::wstring_view rows[]{L"Inserir. Põe o texto no campo<|", L"Copiar. Você cola onde quiser<|", L"Inserir e enviar. Só envia se o texto for conferido<|"};
            const auto now = std::ranges::find_if(rows, [&](std::wstring_view row) { return has(names(), row); }) - rows;
            d.key(static_cast<WORD>(key));
            CHECK(now < 3 && editor.choosing() && has(names(), rows[(now + (key == VK_UP ? 2 : 1)) % 3]) && chosen.size() == 1);
        }
        // Da última linha, a volta recomeça na primeira.
        d.key(VK_DOWN);
        CHECK(has(names(), L"Inserir. Põe o texto no campo<|"));
        d.key(VK_RETURN);
        CHECK(closed() && chosen.size() == 2 && chosen[1].second == Act::insert && d.kept() == L"uma frase" && d.at() == (Range{3, 3}));
        CHECK(!has(names(), L"Destino: Bloco de Notas, inserir<|"));
        // O texto voltou a ter o foco e recebe a próxima letra.
        d.letters(L"x");
        CHECK(d.kept() == L"umax frase");
        // Esc fecha sem escolher, e as teclas do texto não passam com a escolha aberta.
        d.chord('D');
        d.key(VK_BACK);
        d.key(VK_DELETE);
        CHECK(editor.choosing() && d.kept().size() == 10 && editor.dismiss() && closed() && !editor.dismiss() && chosen.size() == 2);
        // Aberta pelo botão, o foco volta ao botão.
        for (int i = 0; i < 20 && !has(names(), L"Destino: Bloco de Notas, inserir<|"); ++i) d.key(VK_TAB);
        CHECK(has(names(), L"Destino: Bloco de Notas, inserir<|"));
        d.key(VK_SPACE);
        CHECK(editor.choosing() && has(names(), L"Inserir. Põe o texto no campo<|"));
        d.key(VK_ESCAPE);
        CHECK(closed() && has(names(), L"Destino: Bloco de Notas, inserir<|"));
        // Sair da janela fecha, e o foco não é puxado de volta.
        d.chord('D');
        CHECK(editor.choosing());
        desk::raise(other);
        pump(50);
        CHECK(closed() && GetFocus() == other && desk::facing == other);

        // Pelo leitor de tela.
        const auto find = [&](const wchar_t* press, std::wstring_view name) {
            for (const auto& s : desk::read(editor.window(), press)) if (s.name == name) return s;
            return desk::Seen{};
        };
        CHECK(find(nullptr, L"Destino: Bloco de Notas, inserir").open == ExpandCollapseState_Collapsed);
        names(L"Destino: Bloco de Notas, inserir");
        CHECK(editor.choosing() && find(nullptr, L"Destino: Bloco de Notas, inserir").open == ExpandCollapseState_Expanded);
        const auto copy = find(nullptr, L"Copiar. Você cola onde quiser"), insert = find(nullptr, L"Inserir. Põe o texto no campo");
        CHECK(copy.type == UIA_RadioButtonControlTypeId && copy.chosen == 0 && insert.chosen == 1 && copy.enabled && copy.open < 0);
        names(L"Copiar. Você cola onde quiser");
        CHECK(closed() && chosen.size() == 3 && chosen[2].second == Act::copy);

        // Outro programa no lugar, ou outro rascunho, fecha a escolha antes que ela valha para o errado.
        d.click(editor.destination());
        CHECK(editor.choosing());
        aim.program = L"outro";
        aim.name = L"Outro programa com um nome bem comprido que não cabe na janela";
        d.show();
        pump(30);
        CHECK(closed());
        const auto stretched = editor.destination();
        CHECK(PtInRect(&r, stretched) && (width <= 520 ? stretched.y < main.y : stretched.x < main.x));
        aim.program = L"notepad";
        aim.name = L"Bloco de Notas";
        d.show();
        // Gravando, dá para escolher. Na entrega, não.
        d.press(Action::pause);
        d.click(editor.destination());
        CHECK(editor.choosing());
        row(Act::insert);
        CHECK(closed() && chosen.size() == 4);
        d.press(Action::pause);
        d.click(editor.destination());
        CHECK(editor.choosing());
        target.hold = true;
        d.press(Action::confirm);
        pump(30);
        CHECK(d.input.delivering() && closed());
        d.click(editor.destination());
        d.chord('D');
        CHECK(closed() && chosen.size() == 4);
        d.press(Action::cancel);
        // Cancelada a entrega, a escolha não reaparece sozinha.
        CHECK(!d.input.delivering() && closed());
        // No modo pequeno ela não existe.
        d.click(editor.middle(Command::none).x < 0 ? POINT{width - 32, 26} : editor.middle(Command::none));
        pump(50);
        d.chord('D');
        CHECK(editor.look().compact && closed());
        // Sem saber qual é o programa, também não.
        aim = Aim{};
        d.show();
        d.click(editor.middle(Command::none));
        pump(50);
        d.chord('D');
        CHECK(!editor.look().compact && closed() && editor.destination().x < 0);
        desk::raise(other);
        pump();
        DestroyWindow(other);
    }
    return true;
}

// Inserir e enviar: a tecla, a linha desligada com o motivo, o nome do site e a saída da onda.
bool sending() {
    for (const int width : {660, 520, 380}) {
        const auto other = CreateWindowExW(0, L"EDIT", L"", WS_POPUP | WS_VISIBLE, 0, 0, 200, 40, nullptr, nullptr, nullptr, nullptr);
        desk::raise(other);
        desk::Script target;
        Look look;
        look.width = width;
        Rig d(false, look, [] { return true; });
        d.input.disable();
        d.input.use_target(target);
        d.clocked = true;
        d.input.enable(nullptr, {});
        auto& editor = d.editor;
        Aim aim{L"Navegador", true, true};
        aim.program = L"chrome";
        aim.site = {L"exemplo.com", false};
        std::vector<std::pair<Aim, Wish>> chosen;
        d.composer.place = [&](Id) { return aim; };
        const auto plan = [&] { d.input.deliver(planned(aim, d.kept()), false, {aim.wanted.key, aim.site.name, Barrier::none}); d.show(); };
        editor.choose = [&](const Aim& at, Wish wish) {
            chosen.push_back({at, wish});
            aim.wanted = aim.kept = wish;
            plan();
        };
        CHECK(d.ready && d.begin(L"uma frase"));
        const auto names = [&](const wchar_t* press = nullptr) { return desk::names(desk::read(editor.window(), press)); };
        const auto closed = [&] { return !editor.choosing() && !editor.selection(Act::copy); };
        const auto click = [&](Act act, std::optional<SendKey> key = {}) { POINT p{-1, -1}; const auto menu = editor.selection(act, &p, key); d.click(menu, p); return p.x >= 0; };
        const Wish enter{Act::send}, ctrl{Act::send, SendKey::ctrl_enter}, alt{Act::send, SendKey::alt_enter};
        CHECK(has(names(), L"Destino: exemplo.com, inserir|"));
        d.click(editor.destination());
        pump(20);
        // As teclas só aparecem depois de escolher enviar, com a escolha ainda aberta.
        POINT key{-1, -1};
        const auto menu = editor.selection(Act::send, &key, SendKey::enter);
        CHECK(menu && !has(names(), L"Enviar com"));
        RECT without{}, with{};
        GetWindowRect(menu, &without);
        CHECK(click(Act::send) && editor.choosing() && chosen.size() == 1 && chosen[0].second == enter && chosen[0].first.site.name == L"exemplo.com");
        GetWindowRect(menu, &with);
        CHECK(with.bottom - with.top > without.bottom - without.top);
        CHECK(has(names(), L"Enviar com Enter|") && has(names(), L"Enviar com Ctrl + Enter|") && has(names(), L"Enviar com Alt + Enter|") && desk::facing == other);
        CHECK(has(names(), L"|Inserir e enviar em exemplo.com, com Enter|") && has(names(), L"Destino: exemplo.com, inserir e enviar com Enter|"));
        CHECK(click(Act::send, SendKey::alt_enter) && closed() && chosen.size() == 2 && chosen[1].second == alt && has(names(), L"Inserir e enviar em exemplo.com, com Alt + Enter|"));
        // Escolher enviar de novo não troca a tecla.
        d.click(editor.destination());
        CHECK(click(Act::send) && chosen.size() == 3 && chosen[2].second == alt && editor.dismiss() && closed());
        // Pelo teclado, a volta passa pelas teclas.
        editor.enter();
        d.chord('D');
        CHECK(has(names(), L"Inserir e enviar. Só envia se o texto for conferido<|"));
        d.key(VK_DOWN);
        CHECK(has(names(), L"Enviar com Enter<|"));
        d.key(VK_RIGHT);
        CHECK(has(names(), L"Enviar com Ctrl + Enter<|"));
        for (const auto& s : desk::read(editor.window(), nullptr)) if (s.name.starts_with(L"Enviar com")) CHECK(s.type == UIA_RadioButtonControlTypeId && s.chosen == (s.name == L"Enviar com Alt + Enter" ? 1 : 0));
        d.key(VK_RETURN);
        CHECK(closed() && chosen.size() == 4 && chosen[3].second == ctrl && d.kept() == L"uma frase");
        // Outro site no mesmo programa fecha a escolha. Sem site, a linha explica e não aceita clique nem foco.
        d.click(editor.destination());
        CHECK(editor.choosing());
        aim.site = {{}, true};
        plan();
        pump(20);
        CHECK(closed() && has(names(), L"|Inserir em Navegador|") && has(names(), L"Destino: Navegador, inserir e enviar com Ctrl + Enter|"));
        d.chord('D');
        CHECK(editor.choosing() && has(names(), L"Inserir. Põe o texto no campo<|") && has(names(), L"Inserir e enviar. O site não foi identificado. O envio fica desligado") && !has(names(), L"Enviar com"));
        CHECK(click(Act::send) && editor.choosing() && chosen.size() == 4);
        for (const auto* name : {L"Copiar. Você cola onde quiser<|", L"Inserir. Põe o texto no campo<|"}) { d.key(VK_DOWN); CHECK(has(names(), name)); }
        for (const auto& s : desk::read(editor.window(), nullptr)) if (s.name.starts_with(L"Inserir e enviar.")) CHECK(!s.enabled);
        CHECK(editor.dismiss());
        desk::raise(other);
        aim.site = {L"exemplo.com", false};
        plan();
        // A saída só começa depois de a tecla ter saído. O aviso espera por ela.
        const auto deliver = [&] {
            target.hold = true;
            d.press(Action::confirm);
            pump(750);
            const bool waits = d.input.delivering() && editor.status() == L"Inserindo" && !editor.farewell();
            target.hold = false;
            for (int i = 0; i < 8; ++i) d.input.poll(42);
            d.show();
            return waits;
        };
        CHECK(deliver());
        pump(100);
        CHECK(editor.status() == L"Enviando" && !editor.farewell());
        pump(1300);
        CHECK(editor.farewell() && target.written.size() == 1 && target.written[0] == "uma frase");
        // Sem envio, ela não aparece.
        CHECK(d.begin(L"outra frase"));
        plan();
        target.recheck = Barrier::list;
        CHECK(deliver());
        for (int i = 0; i < 12; ++i) { CHECK(editor.status() != L"Enviando"); pump(20); }
        CHECK(editor.farewell() && target.written.size() == 2);
        DestroyWindow(other);
    }
    return true;
}
// As notas do dicionário: depois do resultado, uma de cada vez, nunca com a janela aberta, e com cada botão no lugar.
bool after_notes(bool tiny, const wchar_t* pictures) {
    const auto front = CreateWindowExW(0, L"EDIT", L"", WS_POPUP | WS_VISIBLE, 0, 0, 200, 40, nullptr, nullptr, nullptr, nullptr);
    desk::raise(front);
    for (const auto theme : {Theme::light, Theme::dark}) {
        Look look;
        look.compact = tiny, look.theme = theme;
        // No claro, com animação. No escuro, sem ela.
        const bool moving = theme == Theme::light;
        desk::Script target;
        Rig d(false, look, moving ? +[] { return true; } : +[] { return false; });
        d.input.disable();
        d.input.use_target(target);
        d.clocked = true;
        d.input.enable(nullptr, {});
        std::vector<Id> seen;
        d.editor.appeared = [&](Id id) { seen.push_back(id); };
        std::vector<std::pair<Command, Id>> said;
        const auto before = d.editor.manage;
        d.editor.manage = [&](Command command, Id id, unsigned generation) { command >= Command::unlearn ? said.push_back({command, id}) : before(command, id, generation); };
        const Note fresh{.glyph = Glyph::book, .title = L"Rennan adicionado ao dicionário", .detail = L"As próximas vezes já saem assim", .button = L"Desfazer", .brief = L"Rennan no dicionário", .command = Command::unlearn, .fine = true};
        const Note doubt{.glyph = Glyph::book, .title = L"Sempre trocar “cloud” por “Claude”?", .detail = L"Você já corrigiu isso duas vezes", .button = L"Trocar sempre", .command = Command::always, .other = L"Não", .second = Command::never};
        const Note tired{.glyph = Glyph::book, .title = L"Renan não será mais trocado", .detail = L"Você restaurou o original duas vezes", .button = L"Voltar a trocar", .command = Command::resume};
        const auto find = [&](const Note& note) -> HWND {
            for (const auto w : d.editor.beside()) {
                wchar_t text[200]{};
                GetWindowTextW(w, text, 200);
                if (text == note.title || (tiny && text == note.brief)) return w;
            }
            return nullptr;
        };
        const auto box = [](HWND window) { RECT r{}; GetWindowRect(window, &r); return r; };
        const auto still = [&](HWND window) { const auto top = box(window).top; pump(60); return box(window).top == top; };
        const auto snap = [&](HWND window, const char* name) {
            if (!pictures) return true;
            const auto shot = d.editor.aside_still(window);
            CHECK(shot);
            const auto& i = shot->image;
            const int size[]{static_cast<int>(i.width), static_cast<int>(i.height)};
            std::ofstream file(std::filesystem::path(pictures) / (std::string(name) + (tiny ? "-mini" : "") + (theme == Theme::dark ? "-e" : "") + ".bgra"), std::ios::binary);
            file.write(reinterpret_cast<const char*>(size), 8).write(reinterpret_cast<const char*>(i.data.data()), static_cast<std::streamsize>(i.data.size()));
            return true;
        };
        // No modo pequeno, o resultado fica na própria janela.
        const auto result = [&]() -> HWND { return d.input.delivering() || d.input.situation().active ? nullptr : tiny ? (d.open() && d.editor.told() == L"Inserido" ? d.editor.window() : nullptr) : d.editor.farewell(); };
        const auto none = [&] { return d.editor.beside().empty(); };
        const Note reply{.glyph = Glyph::check, .title = L"Certo", .detail = L"Sem botão"};
        CHECK(d.ready && d.begin(L"frase"));
        // Durante o ditado, nada aparece.
        d.editor.after(fresh, 7);
        d.editor.after(reply, 8);
        d.editor.after(doubt, 9);
        d.editor.after(tired, 10);
        pump(900);
        CHECK(seen.empty() && none());
        d.press(Action::confirm);
        CHECK(d.wait([&] { return result() != nullptr; }, 5000) && none());
        // Com o resultado ainda à vista, a primeira desce para o lugar dela, e a segunda, para baixo dela. A resposta antiga já não interessa.
        CHECK(d.wait([&] { return find(fresh) != nullptr; }, 2500));
        const auto name = find(fresh);
        const auto high = box(name).top;
        CHECK(result() && d.wait([&] { return find(doubt) != nullptr; }, 1500) && d.wait([&] { return still(name) && still(find(doubt)); }, 3000));
        const auto question = find(doubt);
        CHECK((moving ? box(name).top > high : box(name).top == high) && box(name).left == box(question).left && box(result()).top < box(name).top && box(name).top < box(question).top);
        // A margem da sombra tem 14 de cada lado. Os corpos ficam a 8 um do outro.
        CHECK(box(question).top - box(name).bottom == 8 - 28 && result() && (tiny || box(name).top - box(result()).bottom == 8 - 28));
        CHECK((seen == std::vector<Id>{7, 9}) && snap(name, "nome") && snap(question, "duvida"));
        // Não cabem três. A próxima entra no lugar de quem sair, e as outras não se mexem.
        pump(400);
        CHECK(!find(tired) && d.editor.beside().size() == 2);
        pump(900);
        const auto first = box(name), second = box(question);
        RECT r{};
        GetClientRect(name, &r);
        d.click(name, {60, r.bottom / 2});
        CHECK(said.empty() && find(fresh));
        d.click(name, {r.right - 50, r.bottom / 2});
        CHECK(said == std::vector{std::pair(Command::unlearn, Id{7})} && !find(fresh) && GetFocus() == front);
        CHECK(d.wait([&] { return find(tired) != nullptr; }, 1500) && d.wait([&] { return find(tired) && box(find(tired)).top == first.top; }, 3000) && EqualRect(&second, &(r = box(question))) && snap(find(tired), "pausa"));
        // Apertar em um botão e soltar no outro não responde nada.
        GetClientRect(question, &r);
        const POINT no{r.right - 40, r.bottom / 2}, yes{r.right - 110, r.bottom / 2};
        SendMessageW(question, WM_LBUTTONDOWN, 0, MAKELPARAM(no.x, no.y));
        SendMessageW(question, WM_LBUTTONUP, 0, MAKELPARAM(yes.x, yes.y));
        CHECK(said.size() == 1 && find(doubt));
        d.click(question, no);
        CHECK(said.size() == 2 && said.back() == std::pair(Command::never, Id{9}) && !find(doubt));
        // Respondida pela bandeja, ela sai da tela.
        d.editor.answered(10);
        CHECK(none());
        d.editor.after(doubt, 11);
        CHECK(d.wait([&] { return find(doubt) != nullptr; }, 1500));
        // Um atraso no meio da descida não a deixa pela metade.
        Sleep(1600);
        CHECK(d.wait([&] { return find(doubt) && box(find(doubt)).top == first.top; }, 500));
        d.click(find(doubt), yes);
        CHECK(said.size() == 3 && said.back() == std::pair(Command::always, Id{11}) && none());
        // Um ditado novo tira todas. O que pede resposta volta depois do próximo resultado. O nome, não.
        d.editor.after(fresh, 12);
        d.editor.after(tired, 13);
        CHECK(d.wait([&] { return find(fresh) && find(tired); }, 2500));
        CHECK(d.begin(L"outra") && none());
        pump(900);
        CHECK(none());
        d.press(Action::confirm);
        CHECK(d.wait([&] { return result() != nullptr; }, 5000) && d.wait([&] { return find(tired) != nullptr; }, 2500) && result() && !find(fresh));
        // Ela fica até o fim do tempo dela, sem mudar de lugar quando o resultado sai, e não volta depois.
        CHECK(d.wait([&] { return still(find(tired)); }, 3000));
        // O último pixel só chega no fim da animação.
        pump(900);
        const auto rest = box(find(tired));
        CHECK(d.wait([&] { return !result(); }, 9000) && (!find(tired) || EqualRect(&rest, &(r = box(find(tired))))) && d.wait(none, 3000));
        pump(700);
        CHECK(none());
        // Sem os avisos de sucesso, a palavra entra calada, e a pergunta continua aparecendo.
        look.notes = false;
        d.editor.restyle(look);
        d.editor.after(fresh, 15);
        d.editor.after(doubt, 16);
        CHECK(d.wait([&] { return find(doubt) != nullptr; }, 4000) && seen.back() == 16 && std::ranges::find(seen, Id{15}) == seen.end());
    }
    return true;
}
} // namespace

int wmain(int argc, wchar_t** argv) {
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    setvbuf(stdout, nullptr, _IONBF, 0);
    SetConsoleOutputCP(CP_UTF8);
    const std::wstring_view which = argc > 1 ? argv[1] : L"";
    const auto name = L"Enuncy.D6." + std::to_wstring(GetCurrentProcessId());
    const auto desktop = CreateDesktopW(name.c_str(), nullptr, nullptr, 0, GENERIC_ALL, nullptr);
    if (!desktop || !SetThreadDesktop(desktop)) return 1;
    CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    const bool passed = which == L"isolate" ? isolate() : which == L"queue" ? queue() : which == L"confirm" ? confirm() :
        which == L"review" ? review() : which == L"recover" ? recover() : which == L"memory" ? memory() :
        which == L"limit" ? limit() : which == L"panel" ? panel() : which == L"offer" ? offer() : which == L"after" ? after_notes(false, argc > 2 ? argv[2] : nullptr) : which == L"after_small" ? after_notes(true, argc > 2 ? argv[2] : nullptr) : which == L"deliver" ? deliver(false, true) : which == L"deliver_still" ? deliver(false, false) : which == L"shrunk" ? deliver(true, true) : which == L"shrunk_still" ? deliver(true, false) : which == L"withdraw" ? withdraw(false) : which == L"withdraw_small" ? withdraw(true) : which == L"elsewhere" ? elsewhere() : which == L"narrow" ? widths() : which == L"choose" ? choose() : which == L"sending" ? sending() : which == L"access" && access();
    return passed ? 0 : 1;
}
