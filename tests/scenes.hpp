#pragma once
// As cenas do protótipo aprovado, com o mesmo texto fictício, montadas para a janela do produto.
#include "scene.hpp"

#include <algorithm>
#include <cmath>

namespace scenes {
using namespace enuncy;

inline const std::wstring first = L"Oi, Marina. Vi a planta da cozinha ontem à noite e a bancada ficou ótima. A gente vai ter que decidir o piso ainda esta semana.";
inline const std::wstring both = first + L" Marca a visita na obra para terça, não, quarta às quatro da tarde.";
inline const std::wstring fixed = L"Oi, Marina. Vi a planta da cozinha ontem à noite e a bancada ficou ótima. Precisamos decidir o piso ainda esta semana. "
    L"Marca a visita na obra para quarta às 16h.";
inline const std::wstring spoken = L"Oi, Marina. Vi a planta da cozinha ontem à noite";
inline const std::wstring lengthy = L"Resumo da visita de hoje na obra da cozinha.\n"
    L"A parede do fundo já está pronta e a tinta secou bem. O eletricista terminou os três pontos novos e deixou as caixas tampadas. Falta só passar o fio do exaustor.\n"
    L"Sobre a bancada, a medida final ficou em dois metros e quarenta. A pia vai do lado da janela, como a Marina pediu, e o fogão fica no canto oposto para sobrar espaço de preparo.\n"
    L"O piso ainda não foi escolhido. A opção clara combina com os armários, mas mancha com facilidade. A opção cinza é mais barata e tem entrega mais rápida.\n"
    L"A janela precisa subir um pouco para caber a torneira alta. O pedreiro disse que faz isso em um dia, se o vidro chegar antes.\n"
    L"Próximos passos: confirmar o piso, pedir o vidro e marcar a instalação dos armários. Depois disso, a gente volta a conversar sobre a iluminação da mesa.";

struct Sample {
    const wchar_t* name;
    Scene scene;
    std::vector<float> history;
    bool compact = false;
    int width = 660;
};

inline std::vector<float> voice(int count) {
    std::vector<float> values(count);
    for (int i = 0; i < count; ++i)
        values[i] = static_cast<float>(std::max(.04, std::abs(std::sin(i * .41) * std::sin(i * .093 + 1)) * (.55 + .45 * std::sin(i * 1.7))));
    return values;
}

inline std::vector<Sample> all() {
    std::vector<Sample> list;
    const auto base = [](Mood mood, const wchar_t* hint, std::wstring text = {}, unsigned seconds = 0) {
        Scene s;
        s.mood = mood;
        s.hint = hint;
        s.text = std::move(text);
        s.seconds = seconds;
        s.dictation = s.generation = 1;
        s.review = true;
        s.aim.name = L"Bloco de Notas";
        s.aim.program = L"notepad";
        const bool full = !s.text.empty();
        s.tools = {true, false, false, full || mood == Mood::recording, true, true, true};
        return s;
    };
    const auto add = [&](const wchar_t* name, Scene s, int history = 0, bool compact = false, int width = 660) {
        list.push_back({name, std::move(s), voice(history), compact, width});
    };
    const auto* ready = L"Edite à vontade ou volte a falar";
    const auto* kept = L"Seu texto está guardado";
    add(L"idle", base(Mood::idle, L"Mouse 4 para falar"));
    add(L"opening", base(Mood::opening, L"Espere \"Gravando\" para falar"));
    auto rec = base(Mood::recording, L"Mouse 4 pausa. Mouse 5 insere", spoken, 5);
    rec.provisional = {{0, spoken.size()}};
    rec.level = .5f;
    add(L"rec", rec);
    auto left = rec;
    left.seconds = 575;
    left.left = 25;
    add(L"limite", left);
    add(L"mini", rec, 0, true);
    add(L"p-limite", left, 0, true);
    add(L"pausa", base(Mood::paused, ready, both, 12), 240);
    auto trans = base(Mood::transcribing, L"Seu texto já aparece aqui", both, 12);
    add(L"trans", trans, 240);
    add(L"review", base(Mood::reviewing, L"Pode editar. O texto direto já está pronto", both, 12), 240);

    auto corr = base(Mood::paused, ready, fixed, 12);
    corr.tools[1] = true;
    const auto mark = [&](const std::wstring& part, bool attention) {
        const auto at = corr.text.find(part);
        corr.marks.push_back({{at, at + part.size()}, attention});
    };
    mark(L"Precisamos decidir", false);
    mark(L"quarta às 16h", true);
    add(L"corr", corr, 240);
    auto consult = corr;
    consult.consult = Consult{1, L"Atenção: dia e horário", L"terça, não, quarta às quatro da tarde"};
    add(L"consulta", consult, 240);
    // Depois de voltar ao original: o trecho fica pontilhado e oferece a sugestão.
    auto back = consult;
    back.marks[1].restored = true;
    back.consult = Consult{1, L"Atenção: dia e horário", L"quarta às quatro da tarde", true};
    add(L"restaurado", back, 240);
    add(L"longo", base(Mood::paused, ready, lengthy, 45), 900);
    auto drafts = corr;
    drafts.panel = true;
    drafts.drafts = {{fixed.substr(0, 60), L"Bloco de Notas"},
                     {L"Lista para a feira: tomate, manjericão, limão e pão de fermen", L"Navegador"},
                     {L"Ideia para o título da apresentação: menos cliques, mais conv", L"Editor de slides"}};
    add(L"rasc", drafts, 240);

    auto mic = base(Mood::error, kept, both, 12);
    mic.card = Card{L"Microfone não encontrado", L"Conecte um microfone e tente de novo. Seu texto está guardado.", L"Tentar de novo", Command::retry};
    add(L"mic", mic, 240);
    add(L"p-mic", mic, 240, true);
    auto piece = base(Mood::error, kept, first, 12);
    piece.card = Card{L"Um trecho não foi transcrito", L"Faltam 6 segundos do fim da sua fala. O áudio ainda está na memória.", L"Repetir trecho", Command::retry};
    add(L"trecho", piece, 240);
    auto memory = base(Mood::error, kept, both, 12);
    memory.card = Card{L"Revisão indisponível agora", L"Falta memória de vídeo. O texto direto está pronto para usar.", L"Continuar sem revisão", Command::retry};
    add(L"mem", memory, 240);

    auto goal = base(Mood::idle, L"Mouse 4 para falar");
    goal.note = Note{Glyph::flag, L"750 palavras hoje", L"Cerca de um artigo de jornal", L""};
    add(L"marco", goal);
    add(L"p-marco", goal, 0, true);
    auto inserted = base(Mood::idle, L"Mouse 4 para falar");
    inserted.note = Note{Glyph::check, L"Inserido no Bloco de Notas", L"31 palavras", L"Desfazer"};
    add(L"ins", inserted);
    auto learned = base(Mood::paused, ready, both, 12);
    learned.note = Note{Glyph::book, L"Thayná entrou no dicionário", L"As próximas vezes já saem assim", L"Desfazer"};
    add(L"dic", learned, 240);
    auto spoke = base(Mood::recording, L"Mouse 4 pausa. Mouse 5 insere", both, 14);
    spoke.level = .5f;
    spoke.voice = true;
    spoke.heard = heard_note({Say::paragraph});
    add(L"cmd", spoke, 240);
    spoke.heard = heard_note({Say::open, Say::close, Say::paragraph, Say::item});
    add(L"cmd-varios", spoke, 240);
    add(L"cmd-estreita", spoke, 240, false, 380);
    add(L"trans-estreita", trans, 240, false, 380);
    add(L"limite-estreita", left, 240, false, 420);

    // Entrega de E3. As imagens param em um ponto da animação.
    auto put = base(Mood::delivering, L"Esc cancela", both, 12);
    put.tools = {};
    add(L"put", put, 240);
    add(L"p-put", put, 240, true);
    put.act = Act::copy;
    put.hint = L"O texto já foi copiado";
    add(L"copiando", put, 240);
    add(L"p-copiando", put, 240, true);
    auto blocked = base(Mood::paused, L"Campo não reconhecido. Vai copiar", both, 12);
    blocked.act = Act::copy;
    blocked.warning = true;
    add(L"ff", blocked, 240);
    add(L"p-ff", blocked, 240, true);
    // O Firefox recém-aberto, com o microfone aberto.
    auto dozing = base(Mood::recording, L"Clique fora e volte ao campo", both, 12);
    dozing.act = Act::copy;
    dozing.warning = true;
    dozing.level = .5f;
    add(L"ff-acorda", dozing, 240);
    auto again = base(Mood::paused, L"Já inserido antes", both, 12);
    again.again = again.warning = true;
    add(L"re", again, 240);
    auto refused = base(Mood::error, kept, both, 12);
    refused.act = Act::copy;
    refused.refused = true;
    refused.card = Card{L"Programa aberto como administrador", L"O Windows não deixa o Enuncy escrever nele. Copie e cole você.", L"Copiar o texto", Command::copy};
    add(L"e-admin", refused, 240);
    add(L"p-e-admin", refused, 240, true);
    // Continuar em outro destino, e o desfazer que não deu.
    auto away = base(Mood::paused, L"Destino: Bloco de Notas", both, 12);
    away.aim = Aim{L"Bloco de Notas", true, true};
    away.movable = true;
    add(L"mover", away, 240);
    auto gone = refused;
    gone.hint = L"O destino mudou. Vai copiar";
    gone.warning = gone.movable = true;
    gone.card = Card{L"A janela de destino mudou", L"O cursor não está mais no mesmo campo. Volte a ele ou copie o texto, que está guardado.", L"Copiar o texto", Command::copy};
    add(L"e-mudou", gone, 240);
    auto stuck = refused;
    stuck.act = Act::insert;
    stuck.tried = Act::undo;
    stuck.hint = L"Já inserido antes";
    stuck.card = Card{L"Não deu para desfazer", L"O texto no Bloco de Notas mudou ou saiu do lugar. Nada foi apagado lá.", L"Copiar o texto", Command::copy};
    add(L"e-desfazer", stuck, 240);
    auto unsure = base(Mood::idle, L"Mouse 4 para falar");
    unsure.note = Note{Glyph::eye, L"Não conferido no Bloco de Notas", L"O texto pode ter entrado. Olhe antes de repetir", L"Reabrir", true, L"Não conferido. Olhe lá"};
    add(L"n-nc", unsure);
    unsure.note->title = unsure.note->brief;
    add(L"p-n-nc", unsure, 0, true);
    // Quem insere direto só vê a pequena, e desfaz por ela.
    unsure.note = Note{Glyph::check, L"Inserido no Bloco de Notas", L"31 palavras", L"Desfazer"};
    add(L"p-n-ins", unsure, 0, true);
    unsure.note->title = L"Inserido no Um Programa de Nome Bem Comprido";
    add(L"p-n-longo", unsure, 0, true);
    // Escolha entre inserir e copiar.
    auto choice = base(Mood::paused, ready, both, 12);
    add(L"a-ins", choice, 240);
    choice.choosing = true;
    add(L"a-menu", choice, 240);
    add(L"a-menu-520", choice, 240, false, 520);
    add(L"a-menu-380", choice, 240, false, 380);
    choice.aim.wanted = choice.aim.kept = choice.act = Act::copy;
    choice.hint = L"Só copia. Não insere";
    add(L"a-menu-cop", choice, 240);
    choice.aim.lasting = false;
    add(L"a-falha", choice, 240);
    choice.aim.lasting = true;
    choice.choosing = false;
    add(L"a-cop", choice, 240);
    add(L"a-cop-380", choice, 240, false, 380);
    choice.aim.name = L"Um programa com nome muito comprido";
    add(L"a-longo", choice, 240);
    add(L"a-longo-380", choice, 240, false, 380);
    // Sites e envio.
    auto mail = base(Mood::paused, L"Insere e aperta Enter", both, 12);
    mail.aim.name = L"Navegador";
    mail.aim.program = L"chrome";
    mail.aim.site.name = L"exemplo.com";
    mail.act = Act::send;
    mail.aim.wanted = mail.aim.kept = Act::send;
    add(L"s-pausa", mail, 240);
    add(L"s-pausa-520", mail, 240, false, 520);
    add(L"s-pausa-380", mail, 240, false, 380);
    add(L"s-p-pausa", mail, 240, true);
    auto chosen = mail;
    chosen.choosing = true;
    add(L"s-menu", chosen, 240);
    chosen.aim.wanted = chosen.aim.kept = Wish{Act::send, SendKey::ctrl_enter};
    add(L"s-menu-380", chosen, 240, false, 380);
    chosen.aim.site = {{}, true};
    chosen.act = Act::insert;
    chosen.warning = true;
    chosen.hint = L"Site não identificado. Não vai enviar";
    add(L"s-menu-sem", chosen, 240);
    chosen.aim.wanted = chosen.aim.kept = Act::insert;
    chosen.aim.name = L"OpenCode";
    chosen.aim.site = {};
    chosen.aim.terminal = true;
    chosen.warning = false;
    chosen.hint = ready;
    add(L"s-menu-term", chosen, 240);
    auto told = mail;
    told.mood = Mood::recording;
    told.hint = L"Mouse 5 insere e envia";
    told.level = .5f;
    add(L"s-rec", told, 100);
    auto large = mail;
    large.warning = true;
    large.hint = L"Texto longo. Pode não enviar";
    add(L"s-grande", large, 240);
    auto unable = mail;
    unable.act = Act::insert;
    unable.warning = true;
    unable.aim.site = {{}, true};
    unable.hint = L"Site não identificado. Não vai enviar";
    add(L"s-sem-site", unable, 240);
    add(L"s-p-sem-site", unable, 240, true);
    auto going = mail;
    going.mood = Mood::delivering;
    going.hint = L"Esc cancela";
    going.tools = {};
    add(L"s-put", going, 240);
    add(L"s-p-put", going, 240, true);
    going.sent = true;
    going.hint = L"O texto já entrou";
    add(L"s-enviando", going, 240);
    add(L"s-p-enviando", going, 240, true);
    const auto noted = [&](const wchar_t* name, const wchar_t* tiny, Note note) {
        auto s = base(Mood::idle, L"Mouse 4 para falar");
        s.note = note;
        add(name, s);
        s.act = Act::send;
        s.note->title = s.note->brief;
        add(tiny, s, 0, true);
    };
    noted(L"s-env", L"s-p-env", {Glyph::plane, L"Inserido e Ctrl + Enter enviado", L"31 palavras no exemplo.com. Confira se a mensagem saiu", L"", false, L"Inserido e enviado"});
    noted(L"s-sem", L"s-p-sem", {Glyph::warn, L"Inserido, mas não enviado", L"Há uma lista de sugestões aberta. Envie você", L"", true, L"Inserido, não enviado"});
    noted(L"s-inc", L"s-p-inc", {Glyph::eye, L"Enter sem confirmação", L"O texto entrou. Olhe o exemplo.com antes de enviar de novo", L"", true, L"Envio sem confirmação"});
    auto speaking = base(Mood::recording, L"Mouse 4 pausa. Mouse 5 copia", spoken, 5);
    speaking.aim.wanted = speaking.aim.kept = speaking.act = Act::copy;
    speaking.level = .5f;
    add(L"a-rec", speaking, 100);
    auto taken = base(Mood::idle, L"Mouse 4 para falar");
    taken.note = Note{Glyph::copy, L"Copiado", L"37 palavras. Cole com Ctrl + V", L""};
    add(L"a-copiado", taken);
    return list;
}
} // namespace scenes
