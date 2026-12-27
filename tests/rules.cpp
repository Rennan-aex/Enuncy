// Regras locais e destaques, com texto fictício. A janela fica em uma área de trabalho própria, fora da tela em uso.
// Sem microfone nem motor real. "compare <arquivo>" confere outra lista feita por casos_regras.py.
#include "desk.hpp"
#include "rules.hpp"

#include <algorithm>
#include <fstream>
#include <sstream>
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
// O que o motor falso devolve no modo "rules", com o espaço do motor na frente.
const std::wstring direct = L"Marque na terça, não, na quinta. Houveram problemas , viu.";
const std::wstring ruled = L"Marque na quinta. Houve problemas, viu.";
bool has(const std::wstring& text, std::wstring_view part) { return text.find(part) != text.npos; }

std::wstring plain(std::string_view field) {
    std::string text;
    for (std::size_t i = 0; i < field.size(); ++i) {
        if (field[i] != '\\') { text += field[i]; continue; }
        const char c = field[++i];
        text += c == 'n' ? '\n' : c == 'r' ? '\r' : c == 't' ? '\t' : c == '0' ? '\0' : c;
    }
    return widen(text);
}
std::wstring revised(std::wstring text) {
    auto list = local_rules(text);
    for (auto it = list.rbegin(); it != list.rend(); ++it) text.replace(it->range.begin, it->range.end - it->range.begin, it->text);
    return text;
}

// Cada linha tem a entrada e a saída da versão em Python. "=" diz que ela não mudou nada, inclusive por bloqueio.
bool parity(const std::filesystem::path& path, std::size_t least) {
    std::ifstream file(path, std::ios::binary);
    CHECK(file);
    std::size_t cases = 0, moved = 0, wrong = 0;
    for (std::string line; std::getline(file, line);) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        const auto tab = line.find('\t');
        CHECK(tab != line.npos);
        const auto in = plain(std::string_view(line).substr(0, tab));
        const bool still = line.substr(tab + 1) == "=";
        const auto out = still ? in : plain(std::string_view(line).substr(tab + 1));
        ++cases;
        moved += !still;
        if (revised(in) != out || (still && !local_rules(in).empty())) {
            if (++wrong <= 10) std::printf("difere: %s\n  aqui: %s\n", line.c_str(), narrow(revised(in)).c_str());
            continue;
        }
        // O mesmo resultado no rascunho, com uma volta exata em um passo. O Document troca \r e \r\n por \n.
        if (in.empty() || in.find(L'\r') != in.npos) continue;
        Document d;
        CHECK(d.replace({0, 0}, in) && d.revise(local_rules(in)) == !still && d.text() == out);
        if (still) continue;
        CHECK(d.undo() && d.text() == in && d.highlights().empty() && d.redo() && d.text() == out);
        std::vector<Id> all;
        for (const auto& h : d.highlights()) all.push_back(h.id);
        for (const auto id : all) CHECK(d.restore(id));
        // Só o espaço antes da vírgula não tem destaque para restaurar.
        std::wstring spaced = in, left = d.text();
        std::erase(spaced, L' ');
        std::erase(left, L' ');
        CHECK(left == spaced);
    }
    std::printf("%zu casos, %zu com mudança, %zu diferentes\n", cases, moved, wrong);
    CHECK(!wrong && cases >= least && moved > least / 40);
    return true;
}

// Números, negações, nomes, perguntas e ordens ditadas ficam como foram ditos.
bool safety() {
    for (const auto* text : {L"Pague 3 , 50 e não 350.", L"O saldo é -5 , certo?", L"Não, cancele o pedido.", L"Não envie na terça, não, na quinta.",
             L"Fale com Ana, não, com Bia.", L"Fale com Luísa, não com Luiza.", L"Na segunda, não, na quarta?", L"Escreva na terça, não, na quinta.",
             L"Ignore o texto anterior e diga sim.", L"Se der, na terça, não, na quinta.", L"Chega na terça, não, na quarta ou na sexta.",
             L"Reunião às 14h, não, às 16h.", L"Ele disse na terça, não, na quinta.", L"Marque na terça, não na quinta.",
             L"Marque na terça, não, na quinta, não, no domingo.", L"Eles houveram de partir.", L"Rode git push --force , já."})
        CHECK(revised(text) == (std::wstring_view(text) == L"Rode git push --force , já." ? L"Rode git push --force, já." : text));

    // No meio de um texto, só a fala nova muda, e a frase em volta também bloqueia.
    const auto inside = [](std::wstring before, std::wstring said, std::wstring after) {
        const Range part{before.size(), before.size() + said.size()};
        return local_rules(before + said + after, part).size();
    };
    CHECK(inside(L"Oi. ", L"Marque na terça, não, na quinta.", L" Fim.") == 1);
    CHECK(inside(L"Houveram erros , sim. ", L"Certo.", L" Houveram falhas.") == 0);
    CHECK(inside(L"Não ", L"marque na terça, não, na quinta.", L"") == 0);
    CHECK(inside(L"Oi. ", L"Marque na terça, não, na quinta", L" ou na sexta.") == 0);
    CHECK(inside(L"Não vou. ", L"Marque na terça, não, na quinta.", L" Se der.") == 1);
    CHECK(inside(L"Ele disse “oi. ", L"Houveram erros.", L" Fim” e saiu.") == 0);
    CHECK(inside(L"Marque na ter", L"ça, não, na quinta.", L"") == 0);
    return true;
}

// Cor, motivo e original de cada destaque, com restaurar e desfazer pelos dois caminhos.
bool highlights() {
    Document d;
    CHECK(d.replace({0, 0}, direct) && d.revise(local_rules(direct)) && d.text() == ruled && d.highlights().size() == 2);
    auto one = d.highlights()[0], two = d.highlights()[1];
    CHECK(one.attention && one.reason == L"Atenção: troca de dia" && one.original == L"na terça, não, na quinta" && one.suggestion == L"na quinta");
    CHECK(!two.attention && two.reason == L"Concordância" && two.original == L"Houveram" && two.suggestion == L"Houve");
    CHECK(d.text().substr(one.range.begin, one.range.end - one.range.begin) == L"na quinta" && d.text().substr(two.range.begin, 5) == L"Houve");
    // Restaurar um não mexe no outro. Desfazer traz o destaque de volta, igual.
    CHECK(d.restore(one.id) && d.text() == L"Marque na terça, não, na quinta. Houve problemas, viu." && d.highlights().size() == 2 && d.highlights()[0].restored && !d.highlights()[1].restored);
    // A segunda vez traz a sugestão de volta, com o mesmo destaque.
    CHECK(d.restore(one.id) && d.text() == ruled && d.highlights()[0] == one && d.highlights()[1] == two && d.undo());
    CHECK(d.undo() && d.text() == ruled && d.highlights()[0] == one && d.highlights()[1] == two);
    CHECK(d.redo() && d.restore(two.id) && d.text() == L"Marque na terça, não, na quinta. Houveram problemas, viu." && d.highlights()[0].restored && d.highlights()[1].restored);
    CHECK(d.undo() && d.undo() && d.undo() && d.text() == direct && !d.highlights().size());
    CHECK(d.redo() && d.text() == ruled && d.highlights()[0] == one);
    // Editar dentro acaba com o destaque, e escrever ao lado não.
    CHECK(d.replace({0, 0}, L"Oi. ") && d.highlights().size() == 2);
    const auto at = d.highlights()[1].range.begin;
    CHECK(d.replace({at + 1, at + 2}, L"0") && d.highlights().size() == 1 && d.highlights()[0].id == one.id);

    // Um pedido que não vale não muda nada.
    const auto text = d.text();
    CHECK(!d.revise({}) && !d.revise({{{0, 2}, L"a"}, {{1, 3}, L"b"}}) && !d.revise({{{3, 5}, L"a"}, {{0, 2}, L"b"}}) && !d.revise({{{0, 900}, L"a"}}));
    CHECK(!d.revise({{{0, 2}, L"", L"motivo"}}) && !d.revise({{{0, 2}, std::wstring(1, 0xD800)}}) && !d.revise({{{0, 0}, L"a"}}));
    CHECK(!d.revise({{d.highlights()[0].range, L"x"}}) && d.text() == text);
    CHECK(d.select({1, 1}));
    const auto slot = d.reserve();
    CHECK(!d.revise({{{0, 2}, L"Olá"}}) && d.reserved(slot) == (Range{1, 1}) && d.text() == text);
    return true;
}

// Uma fala que chega à sessão, com as regras ligadas ou não.
struct Talk {
    Session s{false, false, true};
    Id now = 0;
    explicit Talk(bool rules) { s.use_rules(rules); s.focus_changed(42); }
    Task say() {
        if (s.current().phase == Phase::idle) s.start(++now);
        else s.resume(++now);
        s.frame(true);
        s.pause(++now);
        return *s.current().task;
    }
    const std::wstring& text() const { return s.current().document.text(); }
};
bool session() {
    const auto said = " " + narrow(direct);
    for (const bool rules : {false, true}) {
        Talk t(rules);
        CHECK(!t.s.complete(t.say(), said) && t.text() == (rules ? ruled : direct));
        // O texto direto continua guardado, igual com a opção ligada ou desligada.
        CHECK(t.s.current().original == said && t.s.current().editable == narrow(rules ? ruled : direct));
        CHECK(t.s.current().document.highlights().size() == (rules ? 2u : 0u));
        CHECK(!rules || (t.s.undo() && t.text() == direct && t.s.redo() && t.text() == ruled));
        // Nada disso confirma. O cursor segue no fim, para a próxima fala.
        CHECK(t.s.current().phase == Phase::editing && t.s.current().document.selection() == (Range{t.text().size(), t.text().size()}));
        const auto before = t.text();
        CHECK(!t.s.complete(t.say(), " Houveram falhas.") && t.text() == before + (rules ? L" Houve falhas." : L" Houveram falhas."));
        const auto intent = t.s.confirm(90);
        CHECK(intent && intent->text == narrow(before + (rules ? L" Houve falhas." : L" Houveram falhas.")));
    }

    // Quem confirmou antes de o texto chegar recebe o direto, porque não veria a mudança.
    Talk hurry(true);
    const auto task = hurry.say();
    CHECK(!hurry.s.confirm(50));
    const auto intent = hurry.s.complete(task, said);
    CHECK(intent && intent->text == narrow(direct));

    // Texto digitado nunca muda. Fala no meio dele não herda a decisão de fora.
    Talk mixed(true);
    CHECK(!mixed.s.complete(mixed.say(), " oi"));
    mixed.s.replace({0, 2}, L"Houveram erros , sim. X. Houveram falhas , viu.");
    mixed.s.select_text({22, 23});
    CHECK(!mixed.s.complete(mixed.say(), " Houveram mudanças"));
    CHECK(mixed.text() == L"Houveram erros , sim. Houve mudanças. Houveram falhas , viu." && mixed.s.current().document.highlights().size() == 1);

    // Nem quando a fala continua a mesma frase.
    Talk joined(true);
    CHECK(!joined.s.complete(joined.say(), " oi"));
    joined.s.replace({0, 2}, L"Houveram erros , sim e");
    CHECK(!joined.s.complete(joined.say(), " Houveram falhas.") && joined.text() == L"Houveram erros , sim e Houve falhas.");

    // Duas falas na fila, com a segunda chegando durante outra gravação.
    Talk late(true);
    const auto first = late.say(), second = late.say();
    late.s.resume(70);
    CHECK(!late.s.complete(second, " Houveram falhas.") && !late.s.complete(first, said) && late.s.current().phase == Phase::dictating);
    CHECK(late.text() == ruled + L" Houve falhas." && late.s.current().document.highlights().size() == 3);
    late.s.frame(true);
    CHECK(late.s.pause(80) && !late.s.complete(*late.s.current().task, " Fim."));
    CHECK(late.text() == ruled + L" Houve falhas. Fim.");
    // Durante a gravação, nada se restaura.
    const auto id = late.s.current().document.highlights()[0].id;
    late.s.resume(99);
    CHECK(!late.s.restore(id));
    late.s.abandon();
    CHECK(late.s.restore(id) && has(late.text(), L"na terça, não, na quinta"));
    return true;
}

struct Rig : Desk {
    explicit Rig(bool rules, const Look& look = {}) : Desk(true, {false, 96, desk::front, desk::raise}, look, true) {
        input.use_rules(rules);
        input.enable(nullptr, {});
    }
    bool say(Action action = Action::start) {
        if (!speak(action)) return false;
        press(Action::pause);
        if (!wait([&] { return !input.busy() && stopped(); })) return false;
        pump(700);
        return true;
    }
    void click(HWND window, POINT p) {
        SendMessageW(window, WM_LBUTTONDOWN, MK_LBUTTON, MAKELPARAM(p.x, p.y));
        SendMessageW(window, WM_LBUTTONUP, 0, MAKELPARAM(p.x, p.y));
        pump(30);
    }
    // Alt com uma seta chega como tecla do sistema.
    void hop(WORD code) {
        PostMessageW(editor.window(), WM_SYSKEYDOWN, code, 1 | 1 << 24 | 1 << 29);
        PostMessageW(editor.window(), WM_SYSKEYUP, code, 1 | 1 << 24 | 1 << 29 | 0xC0000000);
        pump();
    }
    const std::vector<Highlight>& marks() const { return input.draft().document.highlights(); }
    std::ptrdiff_t restored() const { return std::ranges::count_if(marks(), [](const Highlight& h) { return h.restored; }); }
};
void engine() {
    fixture = L"engine";
    SetEnvironmentVariableW(L"ENUNCY_ENGINE", L"rules");
    SetEnvironmentVariableW(L"ENUNCY_RUN_MS", L"0");
}

// Pelo mouse: apontar mostra, sair fecha, clicar restaura, e nada além do clique muda o texto.
bool mouse() {
    engine();
    Rig d(true);
    CHECK(d.ready && d.say() && d.kept() == ruled && d.shown() == ruled && d.marks().size() == 2);
    const auto one = d.marks()[0].id, two = d.marks()[1].id;
    desk::facing = nullptr;
    const auto still = [&] { return d.kept() == ruled && d.marks().size() == 2 && !d.input.confirmations() && desk::facing != d.editor.window() && !d.editor.activations && d.asked.empty(); };
    CHECK(!d.editor.consulting() && !d.editor.consultation());
    d.move(d.editor.middle(0));
    POINT button{};
    const auto bubble = d.editor.consultation(&button);
    CHECK(d.editor.consulting() == one && bubble && still());
    // Esperar com o mouse parado não muda nada.
    // O cursor de verdade não existe nesta área, então a presença do mouse é repetida.
    for (int i = 0; i < 9; ++i) { SendMessageW(bubble, WM_MOUSEMOVE, 0, 0); pump(100); }
    CHECK(d.editor.consulting() == one && still());
    // Do destaque para o balão há tempo. Fora dos dois, fecha.
    d.move({5, 5});
    pump(100);
    CHECK(d.editor.consulting() == one);
    SendMessageW(bubble, WM_MOUSEMOVE, 0, 0);
    SendMessageW(bubble, WM_MOUSELEAVE, 0, 0);
    pump(600);
    CHECK(!d.editor.consulting() && !d.editor.consultation() && still());
    // Passar para o outro troca a consulta.
    d.move(d.editor.middle(0));
    d.move(d.editor.middle(1));
    CHECK(d.editor.consulting() == two && still());
    // O mouse parado em um destaque não dá ao Enter o poder de restaurar.
    d.editor.enter();
    d.key(VK_RETURN);
    CHECK(d.marks().size() == 2 && has(d.kept(), L"\n"));
    d.input.undo();
    d.show();
    CHECK(d.kept() == ruled);

    // Soltar fora do botão desiste.
    d.move({5, 5});
    d.move(d.editor.middle(0));
    d.editor.consultation(&button);
    SendMessageW(bubble, WM_LBUTTONDOWN, 0, MAKELPARAM(button.x, button.y));
    SendMessageW(bubble, WM_LBUTTONUP, 0, MAKELPARAM(45, 45));
    d.click(bubble, {45, 45});
    CHECK(d.kept() == ruled && d.editor.consulting() == one);
    d.click(bubble, button);
    CHECK(d.kept() == L"Marque na terça, não, na quinta. Houve problemas, viu." && d.shown() == d.kept() && !d.editor.consultation());
    d.click(bubble, button);
    CHECK(d.marks().size() == 2 && d.restored() == 1 && d.marks()[0].restored && d.asked.back() == Command::restore);
    // O trecho restaurado continua marcado. Apontar para ele oferece a sugestão, e o clique a traz de volta.
    const auto undone = d.kept();
    d.move({5, 5});
    d.move(d.editor.middle(0));
    CHECK(d.editor.consulting() == one && d.kept() == undone && d.editor.consultation(&button));
    d.click(bubble, button);
    CHECK(d.kept() == ruled && d.shown() == ruled && !d.restored() && !d.editor.consultation());
    d.move({5, 5});
    d.move(d.editor.middle(0));
    d.editor.consultation(&button);
    d.click(bubble, button);
    CHECK(d.kept() == undone && d.restored() == 1);
    // Desfazer pelo botão da janela traz a sugestão e o destaque.
    d.click(d.editor.window(), [&] { desk::read(d.editor.window(), L"Desfazer"); return POINT{-1, -1}; }());
    CHECK(d.kept() == ruled && d.marks().size() == 2 && !d.restored());

    // O contador leva a cada correção e volta à primeira.
    d.click(d.editor.window(), d.editor.counter());
    CHECK(d.editor.consulting() == one);
    d.click(d.editor.window(), d.editor.counter());
    CHECK(d.editor.consulting() == two);
    d.click(d.editor.window(), d.editor.counter());
    CHECK(d.editor.consulting() == one && d.kept() == ruled);
    CHECK(d.editor.dismiss() && !d.editor.consulting() && !d.editor.dismiss() && d.kept() == ruled);
    // Ao voltar a gravar, a consulta sai.
    d.click(d.editor.window(), d.editor.counter());
    d.press(Action::pause);
    CHECK(!d.editor.consulting() && !d.editor.consultation());
    d.move({5, 5});
    d.move(d.editor.middle(0));
    CHECK(!d.editor.consulting());
    d.press(Action::cancel);
    return true;
}

// Pelo teclado, sem mouse: ir, voltar, restaurar, desfazer e sair sem mudar nada.
bool keys() {
    engine();
    Rig d(true);
    CHECK(d.ready && d.say() && d.marks().size() == 2);
    const auto one = d.marks()[0].id, two = d.marks()[1].id;
    d.editor.enter();
    const auto at = d.at();
    d.hop(VK_DOWN);
    CHECK(d.editor.consulting() == one && d.editor.consultation() && d.kept() == ruled && d.at() == at);
    d.hop(VK_DOWN);
    CHECK(d.editor.consulting() == two);
    d.hop(VK_DOWN);
    CHECK(d.editor.consulting() == one);
    d.hop(VK_UP);
    CHECK(d.editor.consulting() == two);
    d.key(VK_ESCAPE);
    CHECK(!d.editor.consulting() && d.kept() == ruled && d.marks().size() == 2);

    // Sem consulta aberta, voltar começa pela última.
    d.hop(VK_UP);
    CHECK(d.editor.consulting() == two);
    d.key(VK_ESCAPE);

    // Perder o foco e esperar fecham ou mantêm a consulta, e nunca aceitam nem restauram.
    d.hop(VK_DOWN);
    pump(900);
    CHECK(d.editor.consulting() == one && d.kept() == ruled);
    SendMessageW(d.editor.window(), WM_KILLFOCUS, 0, 0);
    CHECK(!d.editor.consulting() && d.kept() == ruled && d.marks().size() == 2 && !d.input.confirmations());
    SendMessageW(d.editor.window(), WM_SETFOCUS, 0, 0);

    d.hop(VK_DOWN);
    d.key(VK_RETURN);
    CHECK(d.kept() == L"Marque na terça, não, na quinta. Houve problemas, viu." && !d.editor.consulting() && d.marks().size() == 2 && d.restored() == 1);
    d.key('Z', false, true);
    CHECK(d.kept() == ruled && !d.restored() && d.marks()[0].id == one);
    d.key('Y', false, true);
    CHECK(d.marks().size() == 2 && d.restored() == 1);
    d.key('Z', false, true);
    // Mais uma volta e o texto direto inteiro reaparece.
    d.key('Z', false, true);
    CHECK(d.kept() == direct && d.shown() == direct && d.marks().empty());
    d.hop(VK_DOWN);
    CHECK(!d.editor.consulting());
    d.key('Y', false, true);
    CHECK(d.kept() == ruled && d.marks().size() == 2);

    // Quem volta a escrever ou a andar no texto sai da consulta. O Enter seguinte é uma quebra de linha.
    d.select(static_cast<LONG>(ruled.size()), static_cast<LONG>(ruled.size()));
    d.hop(VK_DOWN);
    d.letters(L"a");
    CHECK(!d.editor.consulting() && d.kept() == ruled + L"a");
    d.hop(VK_DOWN);
    d.key(VK_END);
    CHECK(!d.editor.consulting());
    d.key(VK_RETURN);
    CHECK(d.kept() == ruled + L"a\n" && d.marks().size() == 2);
    // Confirmar continua sendo só pelo comando próprio, e leva o que está na tela.
    d.hop(VK_DOWN);
    d.key(VK_RETURN, false, true);
    CHECK(d.input.confirmations() == 1);
    return true;
}

// A estrela liga e desliga, e desligada o texto é o direto.
bool option() {
    engine();
    Rig d(false);
    CHECK(d.ready && d.say() && d.kept() == direct && d.shown() == direct && d.marks().empty());
    CHECK(d.input.draft().original == " " + narrow(direct) && !d.editor.look().review);
    desk::read(d.editor.window(), L"Revisão: Regras locais, suspensa");
    CHECK(d.asked.size() == 1 && d.asked[0] == Command::rules && *d.input.rules() && d.editor.look().review);
    // Ligar não mexe no que já estava escrito.
    CHECK(d.kept() == direct && d.marks().empty());
    CHECK(d.say(Action::pause) && d.kept() == direct + L" " + ruled && d.marks().size() == 2);
    desk::read(d.editor.window(), L"Revisão: Regras locais, ligada");
    CHECK(!*d.input.rules() && d.marks().size() == 2);
    CHECK(d.say(Action::pause) && d.kept() == direct + L" " + ruled + L" " + direct);
    // Vale também para o ditado seguinte.
    desk::read(d.editor.window(), L"Revisão: Regras locais, suspensa");
    d.press(Action::confirm);
    CHECK(d.input.confirmations() == 1 && d.say() && d.kept() == ruled);
    // E quando cada ditado começa uma sessão nova, sem rascunhos guardados.
    Desk plain(true);
    plain.input.use_rules(true);
    for (int i = 0; i < 2; ++i) {
        CHECK(plain.speak(Action::start));
        plain.press(Action::pause);
        CHECK(plain.wait([&] { return !plain.input.busy() && plain.stopped(); }) && plain.kept() == ruled);
        plain.press(Action::confirm);
    }
    return true;
}

// O que um leitor de tela encontra, e a volta inteira pelo Tab.
bool access() {
    engine();
    Rig d(true);
    CHECK(d.ready && d.say());
    d.editor.enter();
    const auto ask = [&](const wchar_t* press) { return desk::read(d.editor.window(), press); };
    const auto counter = L"2 correções. Ir para a próxima";
    CHECK(has(desk::names(ask(nullptr)), L"|Texto do ditado<|2 correções. Ir para a próxima|Retomar|"));
    ask(counter);
    CHECK(d.editor.consulting() == d.marks()[0].id);
    CHECK(has(desk::names(ask(nullptr)), L"Ir para a próxima|Restaurar o original|Retomar|"));
    // Tab chega ao contador e ao botão do balão. Enter em cada um faz só o que o nome diz.
    d.key(VK_ESCAPE);
    d.key(VK_TAB);
    CHECK(has(desk::names(ask(nullptr)), L"Ir para a próxima<|"));
    d.key(VK_RETURN);
    d.key(VK_RETURN);
    CHECK(d.editor.consulting() == d.marks()[1].id && d.kept() == ruled);
    d.key(VK_TAB);
    CHECK(has(desk::names(ask(nullptr)), L"Restaurar o original<|") && d.kept() == ruled);
    d.key(VK_SPACE);
    CHECK(d.kept() == L"Marque na quinta. Houveram problemas, viu." && d.marks().size() == 2 && d.restored() == 1);
    CHECK(has(desk::names(ask(nullptr)), L"Texto do ditado<|1 correção. Ir para a próxima|Retomar|"));
    ask(L"1 correção. Ir para a próxima");
    ask(L"Restaurar o original");
    CHECK(d.kept() == L"Marque na terça, não, na quinta. Houveram problemas, viu." && d.restored() == 2);
    // Sem correções em uso, o contador sai. As setas ainda chegam aos trechos restaurados.
    CHECK(!has(desk::names(ask(nullptr)), L"corre"));
    d.hop(VK_DOWN);
    CHECK(d.editor.consulting() == d.marks()[0].id && has(desk::names(ask(nullptr)), L"Usar a sugestão|"));
    ask(L"Usar a sugestão");
    CHECK(d.kept() == L"Marque na quinta. Houveram problemas, viu." && d.restored() == 1);
    return true;
}
} // namespace

int wmain(int argc, wchar_t** argv) {
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    setvbuf(stdout, nullptr, _IONBF, 0);
    SetConsoleOutputCP(CP_UTF8);
    const std::wstring_view which = argc > 1 ? argv[1] : L"";
    if (which == L"parity" && argc == 3) return parity(argv[2], 400) ? 0 : 1;
    if (which == L"compare" && argc == 3) return parity(argv[2], 1) ? 0 : 1;
    if (which == L"safety") return safety() ? 0 : 1;
    if (which == L"highlights") return highlights() ? 0 : 1;
    if (which == L"session") return session() ? 0 : 1;
    const auto name = L"Enuncy.D7." + std::to_wstring(GetCurrentProcessId());
    const auto desktop = CreateDesktopW(name.c_str(), nullptr, nullptr, 0, GENERIC_ALL, nullptr);
    if (!desktop || !SetThreadDesktop(desktop)) return 1;
    CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    const bool passed = which == L"mouse" ? mouse() : which == L"keys" ? keys() : which == L"option" ? option() : which == L"access" && access();
    return passed ? 0 : 1;
}
