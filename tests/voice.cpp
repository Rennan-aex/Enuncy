// Comandos de voz, com texto fictício. A janela fica em uma área de trabalho própria, fora da tela em uso.
// Sem microfone nem motor real. "count <arquivo>" confere outra lista de falas, sem limite,
// e "heard <arquivo>" faz o mesmo com as de "literalmente".
#include "desk.hpp"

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
bool has(const std::wstring& text, std::wstring_view part) { return text.find(part) != text.npos; }
std::wstring plain(std::string_view field) {
    std::string text;
    for (std::size_t i = 0; i < field.size(); ++i) {
        if (field[i] != '\\') { text += field[i]; continue; }
        text += field[++i] == 'n' ? '\n' : field[i];
    }
    return widen(text);
}
std::string names(const std::vector<Say>& list) {
    constexpr const char* all[]{"line", "paragraph", "open", "close", "item", "erase", "undo", "all"};
    std::string text;
    for (const auto say : list) text += (text.empty() ? "" : ",") + std::string(all[static_cast<int>(say)]);
    return text.empty() ? "-" : text;
}

// Uma sessão como a da janela, com vários rascunhos.
struct Talk {
    Session s{false, false, true};
    Id now = 0;
    explicit Talk(bool on = true, bool rules = false) {
        if (on) s.use_commands(Phrases::standard());
        s.use_rules(rules);
        s.focus_changed(42);
    }
    Task say() {
        if (s.current().phase == Phase::idle) s.start(++now);
        else s.resume(++now);
        s.frame(true);
        s.pause(++now);
        return *s.current().task;
    }
    // A fala chega inteira, com o espaço que o motor põe na frente. Nada pode confirmar.
    bool hear(std::string_view text) { return !s.complete(say(), " " + std::string(text)); }
    const std::wstring& text() const { return s.current().document.text(); }
    Range at() const { return s.current().document.selection(); }
    std::vector<Say> take() {
        const auto& echo = s.current().echo;
        return echo.number > seen ? (seen = echo.number, echo.list) : std::vector<Say>{};
    }
    Id seen = 0;
};

// As falas escritas antes do código. Uma execução em fala comum é defeito. Um comando não reconhecido só é contado.
bool phrases(const std::filesystem::path& path, bool strict) {
    std::ifstream file(path, std::ios::binary);
    CHECK(file);
    std::size_t common = 0, wanted = 0, met = 0, wrong = 0, missed = 0;
    for (std::string line; std::getline(file, line);) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        std::vector<std::string> field;
        std::istringstream cut(line);
        for (std::string part; std::getline(cut, part, '\t');) field.push_back(part);
        CHECK(field.size() == 4 && (field[0] == "quer" || field[0] == "comum"));
        const auto said = plain(field[1]), out = field[2] == "=" ? said : plain(field[2]);
        const bool usual = field[0] == "comum", alone = field[2] == "*";
        const std::wstring old = L"Uma frase. Outra frase.";
        Talk t, off(false);
        // Os que só valem sozinhos precisam de algo para mudar.
        const bool ready = alone || has(said, L"apagar") || has(said, L"desfazer") || has(said, L"selecionar") || has(said, L"Apagar") || has(said, L"Desfazer") || has(said, L"Selecionar");
        for (auto* talk : {&t, &off}) if (ready) CHECK(talk->hear(narrow(old)) && talk->s.replace({0, talk->text().size()}, old, false));
        const auto before = ready ? old + L" " : L"";
        CHECK(t.hear(field[1]) && off.hear(field[1]) && off.text() == before + said && off.take().empty());
        const auto list = names(t.take());
        // Reconhecidos na ordem em que foram pedidos.
        std::size_t asked = usual || field[3] == "-" ? 0 : 1 + std::ranges::count(field[3], ','), found = 0;
        if (asked && list != "-") {
            std::istringstream want(field[3]), got(list);
            std::string a, b;
            bool left = static_cast<bool>(std::getline(got, b, ','));
            while (left && std::getline(want, a, ',')) if (a == b) { ++found; left = static_cast<bool>(std::getline(got, b, ',')); }
        }
        const std::size_t ran = list == "-" ? 0 : 1 + std::ranges::count(list, ',');
        bool bad = ran > found;
        // Na transcrição de um áudio, "~" confere só os comandos.
        if (field[2] == "~") bad |= false;
        else if (usual) bad |= t.text() != before + out;
        else if (found == asked && !alone) bad |= t.text() != before + out;
        else if (found == asked) bad |= list == "all" ? t.text() != old || t.at() != Range{0, old.size()} : list == "erase" ? t.text() != L"Uma frase. " : false;
        common += usual;
        wanted += asked;
        met += found;
        wrong += bad;
        missed += asked != found;
        if (bad) std::printf("indevido: \"%s\"\n  virou \"%s\" com %s\n", field[1].c_str(), narrow(t.text()).c_str(), list.c_str());
        else if (asked != found) std::printf("não reconhecido: \"%s\" (%zu de %zu)\n", field[1].c_str(), found, asked);
    }
    std::printf("%zu falas comuns. %zu comandos, %zu reconhecidos, %zu não. %zu falas com perda. %zu indevidas\n", common, wanted, met, wanted - met, missed, wrong);
    CHECK(!wrong);
    CHECK(!strict || (common >= 40 && wanted >= 60 && met >= 51));
    return true;
}

// "Literalmente" no meio da frase, com as falas escritas antes da regra. Nada executa, e o uso comum não perde a palavra.
// "~" é a transcrição de um áudio: basta a palavra ter saído.
bool literal(const std::filesystem::path& path, bool strict) {
    std::ifstream file(path, std::ios::binary);
    CHECK(file);
    std::size_t common = 0, wanted = 0, met = 0, ran = 0, lost = 0;
    for (std::string line; std::getline(file, line);) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        std::vector<std::string> field;
        std::istringstream cut(line);
        for (std::string part; std::getline(cut, part, '\t');) field.push_back(part);
        CHECK(field.size() == 4 && (field[0] == "quer" || field[0] == "comum") && field[3] == "-");
        const auto said = plain(field[1]);
        const bool usual = field[0] == "comum";
        Talk t;
        CHECK(t.hear(field[1]));
        const auto list = names(t.take());
        const bool fine = field[2] == "~" ? !has(t.text(), L"iteralmente") : t.text() == (field[2] == "=" ? said : plain(field[2]));
        ++(usual ? common : wanted);
        ran += list != "-";
        lost += usual && t.text() != said;
        met += !usual && fine && list == "-";
        if (list != "-" || !fine) std::printf("%s: \"%s\"\n  virou \"%s\" com %s\n", field[0].c_str(), field[1].c_str(), narrow(t.text()).c_str(), list.c_str());
    }
    std::printf("%zu pedidos, %zu atendidos. %zu falas comuns, %zu mudadas. %zu com comando executado\n", wanted, met, common, lost, ran);
    CHECK(!ran && !lost);
    CHECK(!strict || (common >= 30 && wanted >= 30 && met == wanted));
    if (!strict) return true;

    // Os limites da regra. À esquerda o que foi dito, à direita o que fica.
    for (const auto& [heard, left] : {std::pair{"Foi um desastre literalmente. Nova linha.", "="}, {"É, literalmente, nova linha.", "="}, {"Ele falou literalmente nova linha!", "="},
                                      {"Ele falou literalmente nova linha?", "="}, {"Diga literalmente nova linha: é fácil.", "="}, {"Diga literalmente nova linha - é fácil.", "="},
                                      {"Diga literalmente… nova linha.", "="}, {"Diga literalmente selecionar tudo.", "="}, {"Diga literalmente nova linha,sem espaço.", "="},
                                      {"Diga, literalmente nova linha.", "Diga, nova linha."}, {"Diga LITERALMENTE Nova Linha.", "Diga Nova Linha."}, {"Diga literalmente nova linha  ", "Diga nova linha  "}}) {
        Talk t;
        CHECK(t.hear(heard));
        const auto kept = widen(*left == '=' ? heard : left);
        if (t.text() != kept || names(t.take()) != "-") { std::printf("\"%s\" virou \"%s\"\n", heard, narrow(t.text()).c_str()); return false; }
    }
    // Um comando de verdade na mesma fala continua valendo, antes e depois.
    Talk both;
    CHECK(both.hear("Um. Nova linha. O nome é literalmente novo item. Nova linha. Dois.") && both.text() == L"Um.\nO nome é novo item.\nDois." && names(both.take()) == "line,line");
    // Desfazer devolve a palavra, e Refazer a tira de novo.
    Talk back;
    CHECK(back.hear("O nome é literalmente nova linha.") && back.text() == L"O nome é nova linha." && back.s.undo() && back.text() == L"O nome é literalmente nova linha." && back.s.redo() && back.text() == L"O nome é nova linha.");
    // Desligados, a palavra fica. Uma frase da pessoa vale como as do programa.
    Talk off(false);
    CHECK(off.hear("O nome é literalmente nova linha.") && off.text() == L"O nome é literalmente nova linha.");
    Phrases own;
    CHECK(own.add(L"pula linha", Say::line) == Phrases::Flaw::none);
    Talk other;
    other.s.use_commands(own);
    CHECK(other.hear("O nome é literalmente pula linha. Não é literalmente nova linha.") && other.text() == L"O nome é pula linha. Não é literalmente nova linha." && other.take().empty());
    return true;
}

// Cada comando em um passo, com volta exata, sem levar junto a fala nem as regras.
bool session() {
    Talk t;
    CHECK(t.hear("Comprei arroz. Nova linha. Comprei feijão. Novo parágrafo. Fim."));
    CHECK(t.text() == L"Comprei arroz.\nComprei feijão.\n\nFim." && names(t.take()) == "line,paragraph" && t.s.current().phase == Phase::editing);
    CHECK(t.at() == (Range{t.text().size(), t.text().size()}));
    // O texto direto continua guardado.
    CHECK(t.s.current().original == " Comprei arroz. Nova linha. Comprei feijão. Novo parágrafo. Fim.");
    CHECK(t.s.undo() && t.text() == L"Comprei arroz.\nComprei feijão. Novo parágrafo. Fim.");
    CHECK(t.s.undo() && t.text() == L"Comprei arroz. Nova linha. Comprei feijão. Novo parágrafo. Fim.");
    CHECK(t.s.undo() && t.text().empty() && !t.s.undo());
    CHECK(t.s.redo() && t.s.redo() && t.s.redo() && t.text() == L"Comprei arroz.\nComprei feijão.\n\nFim.");

    // A fala seguinte continua na linha nova.
    Talk line;
    CHECK(line.hear("Primeira.") && line.hear("Nova linha.") && line.text() == L"Primeira.\n" && line.hear("Segunda.") && line.text() == L"Primeira.\nSegunda.");
    CHECK(line.s.undo() && line.s.undo() && line.text() == L"Primeira. Nova linha." && line.s.undo() && line.text() == L"Primeira.");

    // "Literalmente" escreve a frase, sem aviso, e a volta mostra a palavra.
    Talk literal;
    CHECK(literal.hear("O botão se chama. Literalmente nova linha. E fica embaixo.") && literal.text() == L"O botão se chama. Nova linha. E fica embaixo." && literal.take().empty());
    CHECK(literal.s.undo() && has(literal.text(), L"Literalmente nova linha"));

    // No meio de um texto, só a fala nova é lida.
    Talk middle;
    CHECK(middle.hear("oi") && middle.s.replace({0, 2}, L"Nova linha. Um. Dois. Nova linha.", false) && middle.s.select_text({16, 16}));
    CHECK(middle.hear("Meio. Nova linha.") && middle.text() == L"Nova linha. Um. Meio.\nDois. Nova linha." && names(middle.take()) == "line");

    // Antes de um espaço que já estava lá, a linha nova não começa com ele.
    Talk ahead;
    CHECK(ahead.hear("oi") && ahead.s.replace({0, 2}, L"Um. Dois.", false) && ahead.s.select_text({3, 3}) && ahead.hear("Meio. Nova linha.") && ahead.text() == L"Um. Meio.\nDois.");
    // Com outro ditado esperando naquele ponto, o espaço fica, e o comando vale assim mesmo.
    Talk pending;
    CHECK(pending.hear("oi") && pending.s.replace({0, 2}, L"Um. Dois.", false) && pending.s.select_text({3, 3}));
    const auto before = pending.say(), next = pending.say();
    CHECK(!pending.s.complete(before, " Meio. Nova linha.") && pending.text() == L"Um. Meio.\n Dois." && names(pending.take()) == "line");
    CHECK(!pending.s.complete(next, " Fim.") && pending.text() == L"Um. Meio.\nFim. Dois.");
    Document wide;
    CHECK(wide.replace({0, 0}, L"abcd") && wide.select({2, 2}));
    const auto place = wide.reserve();
    CHECK(!wide.command({1, 3}, L"x") && wide.text() == L"abcd" && wide.reserved(place) == (Range{2, 2}) && !wide.command({1, 1}, L"x") && !wide.command({3, 9}, L"x") && wide.command({3, 4}, L"x") && wide.text() == L"abcx");

    // As aspas também precisam de separação dos dois lados. Entre vírgulas, só com o par.
    for (const auto& [said, left] : {std::pair{"Abre aspas. Vou amanhã fecha aspas. Fim.", L"\"Vou amanhã fecha aspas. Fim."}, {"Abre aspas. Vou. Fecha aspas e saiu.", L"\"Vou. Fecha aspas e saiu."},
                                     {"O botão abre aspas, Salvar, fecha aspas, sumiu.", L"O botão abre aspas, Salvar, fecha aspas, sumiu."},
                                     {"Depois, abre aspas, e siga.", L"Depois, abre aspas, e siga."}, {"Depois, abre aspas, Vou, fecha aspas com calma.", L"Depois, abre aspas, Vou, fecha aspas com calma."}}) {
        Talk quote;
        CHECK(quote.hear(said) && quote.text() == left);
    }

    // Duas falas na fila, em qualquer ordem, durante outra gravação. O espaço ao lado de um lugar reservado não atrapalha.
    for (const bool swapped : {false, true}) {
        Talk late;
        const auto one = late.say(), two = late.say();
        late.s.resume(++late.now);
        for (const bool second : {swapped, !swapped}) CHECK(!late.s.complete(second ? two : one, second ? " Nova linha. Fim." : " Começo. Nova linha."));
        CHECK(late.s.current().phase == Phase::dictating && names(late.s.current().echo.list) == "line" && late.s.current().echo.number == 2);
        CHECK(std::ranges::count(late.text(), L'\n') == 2 && late.text().starts_with(L"Começo.\n") && late.text().ends_with(L"\nFim."));
        CHECK(!has(late.text(), L"linha"));
    }

    // Com a confirmação esperando a fala, a quebra vale e a pessoa confirmou uma vez só.
    Talk hurry;
    const auto task = hurry.say();
    CHECK(!hurry.s.confirm(++hurry.now));
    const auto intent = hurry.s.complete(task, " Um. Nova linha. Dois.");
    CHECK(intent && intent->text == "Um.\nDois.");

    // Regras e comandos juntos. A citação ditada fica como foi dita.
    Talk both(true, true);
    CHECK(both.hear("Houveram erros , sim. Nova linha. Houveram falhas.") && both.text() == L"Houve erros, sim.\nHouve falhas." && both.s.current().document.highlights().size() == 2);
    Talk quoted(true, true);
    CHECK(quoted.hear("Ele disse. Abre aspas. Houveram erros. Fecha aspas.") && quoted.text() == L"Ele disse. \"Houveram erros.\"" && quoted.s.current().document.highlights().empty());

    // Só quebras não têm o que confirmar.
    Talk empty;
    CHECK(empty.hear("Nova linha.") && empty.text() == L"\n");

    // Desligados no meio, valem para a fala seguinte.
    Talk off;
    CHECK(off.hear("Um. Nova linha."));
    off.s.use_commands({});
    CHECK(off.hear("Dois. Nova linha.") && off.text() == L"Um.\nDois. Nova linha." && off.s.current().echo.number == 1);
    return true;
}

// Apagar frase, desfazer e selecionar tudo.
bool lone() {
    const auto start = [](Talk& t, std::wstring_view text) { return t.hear("oi") && t.s.replace({0, t.text().size()}, text, false) && t.s.select_text({text.size(), text.size()}); };
    const std::wstring old = L"Uma frase. Outra frase.";
    {
        Talk t;
        CHECK(start(t, old) && t.hear("Apagar frase.") && t.text() == L"Uma frase. " && names(t.take()) == "erase");
        CHECK(t.s.undo() && t.text() == old + L" Apagar frase." && t.s.undo() && t.text() == old && t.s.redo() && t.s.redo() && t.text() == L"Uma frase. ");
        CHECK(t.hear("Apagar frase.") && t.text().empty());
        // Sem nada para apagar, são palavras.
        CHECK(t.hear("Apagar frase.") && t.text() == L"Apagar frase.");
    }
    {
        // Só a frase antes do cursor. Com uma seleção, só ela.
        Talk t;
        CHECK(start(t, L"Uma. Duas.\nTrês. Quatro.") && t.s.select_text({16, 16}) && t.hear("Apagar frase.") && t.text() == L"Uma. Duas.\n Quatro.");
        Talk picked;
        CHECK(start(picked, old) && picked.s.select_text({4, 9}) && picked.hear("Apagar frase.") && picked.text() == L"Uma . Outra frase.");
    }
    {
        // Desfazer volta o último passo sem deixar as palavras, e Refazer o traz de novo.
        Talk t;
        CHECK(start(t, old) && t.hear("Mais uma. Nova linha.") && t.text() == old + L" Mais uma.\n");
        CHECK(t.hear("Desfazer.") && t.text() == old + L" Mais uma. Nova linha." && names(t.take()) == "undo");
        CHECK(t.hear("desfazer") && t.text() == old && t.s.redo() && t.text() == old + L" Mais uma. Nova linha.");
        Talk none;
        CHECK(none.hear("Desfazer.") && none.text() == L"Desfazer." && none.take().empty());
    }
    {
        // Selecionar tudo não apaga uma seleção, e a próxima fala troca o texto todo.
        Talk t;
        CHECK(start(t, old) && t.s.select_text({0, 3}) && t.hear("Selecionar tudo.") && t.text() == old && t.at() == (Range{0, old.size()}));
        CHECK(t.hear("Texto novo.") && t.text() == L"Texto novo." && t.s.undo() && t.text() == old);
    }
    // Com mais alguma palavra, ou perguntando, é texto.
    for (const auto* said : {"Apagar frase por frase.", "Quero desfazer.", "Desfazer?", "Apagar frase. Nova linha.", "Um. Apagar frase.", "Selecionar tudo e copiar."}) {
        Talk t;
        CHECK(start(t, old) && t.hear(said) && t.text().starts_with(old) && t.text().size() > old.size());
    }
    {
        Talk t;
        CHECK(start(t, old) && t.hear("Literalmente desfazer.") && t.text() == old + L" Desfazer.");
    }
    // A pessoa ainda não viu o que mudou, então a confirmação que esperava cai, e só ela confirma de novo.
    for (const auto* said : {" Apagar frase.", " Desfazer.", " Selecionar tudo."}) {
        Talk t;
        CHECK(start(t, old));
        const auto task = t.say();
        CHECK(!t.s.confirm(++t.now) && t.s.current().phase == Phase::pending && !t.s.complete(task, said) && t.s.current().phase != Phase::pending);
        CHECK(t.s.confirm(++t.now));
    }
    {
        // Quem mexeu no texto durante a espera não o perde. As palavras entram como texto.
        for (const auto* said : {" Apagar frase.", " Desfazer.", " Selecionar tudo."}) {
            Talk t;
            CHECK(start(t, old));
            const auto task = t.say();
            CHECK(t.s.replace({0, 3}, L"Minha", false) && !t.s.complete(task, said) && t.text().starts_with(L"Minha frase. Outra frase.") && t.take().empty() && t.text().size() > old.size() + 5);
        }
        // Nem a fala que veio depois e chegou antes.
        Talk t;
        CHECK(start(t, old));
        const auto first = t.say(), second = t.say();
        CHECK(!t.s.complete(second, " Depois.") && !t.s.complete(first, " Apagar frase.") && t.text() == old + L" Apagar frase. Depois.");
    }
    return true;
}

// Frases da lista: sem acento nem maiúscula, sem vazia nem repetida, e só o que está nela vale.
bool list() {
    using Flaw = Phrases::Flaw;
    auto p = Phrases::standard();
    CHECK(p.all().size() == 8 && p.example() == L"novo parágrafo");
    CHECK(p.add(L"", Say::line) == Flaw::empty && p.add(L" \t ", Say::line) == Flaw::empty && p.add(L"NOVA  Linha", Say::undo) == Flaw::repeated && p.add(L"novo paragrafo", Say::paragraph) == Flaw::repeated);
    CHECK(p.add(L"linha.", Say::line) == Flaw::unreadable && p.add(L"literalmente", Say::line) == Flaw::reserved && p.add(L"Literalmente já", Say::line) == Flaw::reserved && p.all().size() == 8);
    // Entre duas que começam igual, vale a mais longa.
    CHECK(p.add(L"nova linha dupla", Say::paragraph) == Flaw::none);
    Talk t;
    t.s.use_commands(p);
    CHECK(t.hear("Um. Nova linha dupla. Dois. Nova linha. Três.") && t.text() == L"Um.\n\nDois.\nTrês.");
    // Uma lista sem a frase antiga deixa de atender a ela.
    Phrases own;
    CHECK(own.add(L"pula linha", Say::line) == Flaw::none);
    Talk other;
    other.s.use_commands(own);
    CHECK(other.hear("Um. Nova linha. Dois. Pula linha. Três.") && other.text() == L"Um. Nova linha. Dois.\nTrês.");
    return true;
}

struct Rig : Desk {
    // Uma fala por gravação, separadas por barra. A última se repete. O motor falso abre com cada uma.
    std::wstring rest;
    explicit Rig(const wchar_t* said, const Look& look = {}, bool on = true) : Desk(true, {false, 96, desk::front, desk::raise, [] { return false; }}, look, true) {
        fixture = L"engine";
        SetEnvironmentVariableW(L"ENUNCY_ENGINE", L"voice");
        SetEnvironmentVariableW(L"ENUNCY_RUN_MS", L"0");
        rest = said;
        input.use_commands(on ? std::optional(Phrases::standard()) : std::nullopt);
        editor.voice(on);
        input.enable(nullptr, {});
    }
    bool talk(Action action) {
        const auto cut = rest.find(L'|');
        SetEnvironmentVariableW(L"ENUNCY_SAID", rest.substr(0, cut).c_str());
        if (cut != rest.npos) rest.erase(0, cut + 1);
        return speak(action);
    }
    bool say(Action action = Action::pause) {
        if (!talk(action)) return false;
        press(Action::pause);
        return wait([&] { return !input.busy() && stopped(); });
    }
    std::wstring told() const { return editor.remark() ? editor.remark()->title : L""; }
};

// A fala inteira pela janela, com o motor falso. Nada confirma, insere nem envia.
bool window() {
    Rig d(L"Comprei arroz. Nova linha. Comprei feijão.|Novo parágrafo.|Apagar frase.|Desfazer.|Selecionar tudo.|Enviar. Confirmar. Inserir. Mouse 5.");
    desk::Script target;
    d.input.use_target(target);
    d.clocked = true;
    CHECK(d.ready && d.say(Action::start) && d.kept() == L"Comprei arroz.\nComprei feijão." && d.shown() == d.kept() && d.told() == L"Nova linha" && d.editor.remarked());
    d.editor.enter();
    d.key('Z', false, true);
    CHECK(d.kept() == L"Comprei arroz. Nova linha. Comprei feijão." && d.shown() == d.kept());
    d.key('Y', false, true);
    CHECK(d.say() && d.kept() == L"Comprei arroz.\nComprei feijão.\n\n" && d.told() == L"Novo parágrafo");
    CHECK(d.say() && d.kept() == L"Comprei arroz.\n" && d.told() == L"Apagar frase");
    CHECK(d.say() && d.kept() == L"Comprei arroz.\nComprei feijão.\n\nApagar frase." && d.told() == L"Desfazer");
    CHECK(d.say() && d.kept() == L"Comprei arroz.\nComprei feijão.\n\nApagar frase." && d.at() == (Range{0, d.kept().size()}) && d.told() == L"Selecionar tudo");
    CHECK(d.say() && d.kept() == L"Enviar. Confirmar. Inserir. Mouse 5.");
    CHECK(!d.input.confirmations() && target.written.empty() && !target.undos && !d.input.conclusion());

    // Mouse 5 antes de o texto chegar: um comando que mexe no que já estava lá derruba o pedido.
    Rig held(L"Uma frase. Outra frase.|Apagar frase.");
    desk::Script place;
    held.input.use_target(place);
    held.clocked = true;
    CHECK(held.say(Action::start) && held.talk(Action::pause));
    held.press(Action::confirm);
    CHECK(held.wait([&] { return !held.input.busy() && held.stopped(); }));
    CHECK(held.kept() == L"Uma frase. " && !held.input.confirming() && !held.input.confirmations() && place.written.empty() && held.told() == L"Apagar frase");
    held.press(Action::confirm);
    CHECK(held.wait([&] { return held.input.confirmations() == 1; }) && place.written == std::vector<std::string>{"Uma frase."});
    return true;
}

// A nota aparece uma vez por fala, também durante a gravação, e sai sozinha.
bool notes() {
    Rig d(L"Um. Nova linha. Dois.|Sem comando.|Um. Nova linha. Dois. Novo item. Três. Novo parágrafo. Quatro. Abre aspas. Cinco. Fecha aspas. Fim.|Quatro. Novo parágrafo.");
    CHECK(d.ready && d.say(Action::start));
    CHECK(d.editor.remark() && *d.editor.remark() == (Note{Glyph::voice, L"Nova linha", L"Comando de voz reconhecido", L""}) && d.editor.remarked());
    // Outra coisa mudar na cena não a mostra de novo.
    d.editor.tell(L"Outro aviso");
    CHECK(!d.editor.remark() && !d.editor.remarked());
    d.show();
    CHECK(d.say() && !d.editor.remark());
    CHECK(d.say() && d.editor.remark() && d.editor.remark()->title == L"Nova linha, novo item, novo parágrafo e mais 2" && d.editor.remark()->detail == L"5 comandos de voz reconhecidos");
    // Voltar a gravar não tira a nota nem interrompe o fio.
    d.press(Action::pause);
    CHECK(d.wait([&] { return d.input.capture() && d.editor.remarked(); }));
    d.press(Action::pause);
    CHECK(d.wait([&] { return !d.input.busy() && d.stopped(); }));
    // Sozinha, ela sai.
    CHECK(d.wait([&] { return !d.editor.remark(); }) && !d.editor.remarked());

    // O texto do comando de voz de outro rascunho não volta com ele.
    d.input.add_draft(d.focus);
    d.show();
    CHECK(!d.editor.remark());

    // No modo pequeno a nota também aparece, embaixo da janela, e o fio continua.
    Look look;
    look.compact = true;
    Rig mini(L"Um. Nova linha. Dois.", look);
    CHECK(mini.say(Action::start) && mini.kept() == L"Um.\nDois." && mini.editor.remark() && mini.editor.remarked());

    // Sem rascunhos guardados, cada ditado começa outra sessão, e a nota ainda aparece.
    Desk plain(true, {false, 96, desk::front, desk::raise, [] { return false; }});
    plain.input.use_commands(Phrases::standard());
    SetEnvironmentVariableW(L"ENUNCY_SAID", L"Um. Nova linha. Dois.");
    for (int i = 0; i < 2; ++i) {
        CHECK(plain.speak(Action::start));
        plain.press(Action::pause);
        CHECK(plain.wait([&] { return !plain.input.busy() && plain.stopped(); }) && plain.editor.remark());
        plain.press(Action::confirm);
        CHECK(plain.wait([&] { return !plain.editor.remark(); }));
    }

    CHECK(heard_note({Say::line, Say::line}).title == L"Nova linha" && heard_note({Say::line, Say::line}).detail == L"2 comandos de voz reconhecidos");
    CHECK(heard_note({Say::open, Say::close}).title == L"Abre aspas e fecha aspas" && heard_note({Say::open, Say::close, Say::item}).title == L"Abre aspas, fecha aspas e novo item");
    return true;
}

// A chave fica ao lado da revisão, começa desligada, e o texto sai igual ao de antes.
bool tools() {
    const auto* said = L"Um. Nova linha. Dois.";
    Rig d(said, {}, false);
    CHECK(d.ready && d.say(Action::start) && d.kept() == said && d.shown() == said && !d.editor.remark() && !d.editor.look().voice);
    const auto ask = [&](const wchar_t* press) { return desk::names(desk::read(d.editor.window(), press)); };
    CHECK(has(ask(L"Comandos de voz, desligados"), L"Revisão automática*|Comandos de voz, desligados|Desfazer|"));
    CHECK(d.asked.size() == 1 && d.asked[0] == Command::voice && *d.input.commands() && d.editor.look().voice);
    // Ligar não mexe no que já estava escrito.
    CHECK(d.kept() == said && d.say() && d.kept() == std::wstring(said) + L" Um.\nDois." && d.told() == L"Nova linha");
    // Pelo teclado, vem logo depois da revisão. A revisão não foi oferecida aqui, então é o primeiro.
    d.editor.enter();
    d.key(VK_TAB, true);
    std::wstring at;
    for (int i = 0; i < 12 && !has(at, L"Comandos"); ++i) {
        d.key(VK_TAB);
        for (const auto& s : desk::read(d.editor.window(), nullptr)) if (s.focus) at = s.name;
    }
    CHECK(at == L"Comandos de voz, ligados");
    d.key(VK_RETURN);
    CHECK(!*d.input.commands() && d.say() && d.kept().ends_with(L" Um. Nova linha. Dois."));

    // Sem ser oferecida, aparece desligada e não responde.
    Desk plain;
    CHECK(plain.begin(L"uma frase") && !plain.input.commands());
    CHECK(has(desk::names(desk::read(plain.editor.window(), L"Comandos de voz")), L"|Comandos de voz*|") && plain.asked.empty());
    return true;
}
} // namespace

int wmain(int argc, wchar_t** argv) {
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    setvbuf(stdout, nullptr, _IONBF, 0);
    SetConsoleOutputCP(CP_UTF8);
    const std::wstring_view which = argc > 1 ? argv[1] : L"";
    if ((which == L"phrases" || which == L"count") && argc == 3) return phrases(argv[2], which == L"phrases") ? 0 : 1;
    if ((which == L"literal" || which == L"heard") && argc == 3) return literal(argv[2], which == L"literal") ? 0 : 1;
    if (which == L"session") return session() ? 0 : 1;
    if (which == L"lone") return lone() ? 0 : 1;
    if (which == L"list") return list() ? 0 : 1;
    const auto name = L"Enuncy.E9." + std::to_wstring(GetCurrentProcessId());
    const auto desktop = CreateDesktopW(name.c_str(), nullptr, nullptr, 0, GENERIC_ALL, nullptr);
    if (!desktop || !SetThreadDesktop(desktop)) return 1;
    CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    const bool passed = which == L"window" ? window() : which == L"notes" ? notes() : which == L"tools" && tools();
    return passed ? 0 : 1;
}
