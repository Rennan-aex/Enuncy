// A segunda camada do filtro do revisor. As frases são inventadas e não vêm da prova.
#include "changes.hpp"
#include "letters.hpp"
#include "scheduler.hpp"
#include "session.hpp"

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <map>
#include <random>
#include <set>

using namespace enuncy;
#define CHECK(expr) do { if (!(expr)) { \
    std::fprintf(stderr, "falha na linha %d: %s\n", __LINE__, #expr); return __LINE__; } } while (false)

namespace {
using List = std::vector<Revision>;

std::wstring applied(std::wstring text, const List& list) {
    for (auto it = list.rbegin(); it != list.rend(); ++it) text.replace(it->range.begin, it->range.end - it->range.begin, it->text);
    return text;
}
std::vector<std::wstring> fields(std::string_view line) {
    if (line.ends_with('\r')) line.remove_suffix(1);
    std::vector<std::wstring> found;
    std::string now;
    for (std::size_t i = 0; i < line.size(); ++i) {
        if (line[i] == '\t') { found.push_back(widen(now)); now.clear(); }
        else if (line[i] != '\\') now += line[i];
        else { const char c = line[++i]; now += c == 'n' ? '\n' : c == 'r' ? '\r' : c == 't' ? '\t' : c == '0' ? '\0' : c; }
    }
    found.push_back(widen(now));
    return found;
}
std::vector<std::vector<std::wstring>> read(const char* path) {
    std::ifstream file(path, std::ios::binary);
    std::vector<std::vector<std::wstring>> rows;
    for (std::string line; std::getline(file, line);) rows.push_back(fields(line));
    return rows;
}

// O ditado, a resposta do modelo, o texto esperado e os motivos na ordem. Sem texto esperado, nada muda.
struct Case { const wchar_t *text, *answer, *result = nullptr, *reasons = L""; };
int check(const std::vector<Case>& cases) {
    int wrong = 0;
    for (const auto& c : cases) {
        const auto list = accepted_changes(c.text, c.answer);
        std::wstring reasons;
        if (list) for (const auto& r : *list) (reasons += reasons.empty() ? L"" : L"|") += r.reason;
        const auto got = list ? applied(c.text, *list) : L"!";
        if (got == (c.result ? c.result : c.text) && reasons == c.reasons) continue;
        ++wrong;
        std::fprintf(stderr, "ditado   [%s]\n  resposta [%s]\n  veio     [%s] %s\n  esperado [%s] %s\n", narrow(c.text).c_str(), narrow(c.answer).c_str(),
            narrow(got).c_str(), narrow(reasons).c_str(), narrow(c.result ? c.result : c.text).c_str(), narrow(c.reasons).c_str());
    }
    std::printf("%zu frases, %d diferentes\n", cases.size(), wrong);
    return wrong;
}

int kinds() {
    const std::vector<Case> cases{
        // Concordância de número, no mesmo tempo verbal.
        {L"Os gato dorme no sofá da sala.", L"Os gatos dormem no sofá da sala.", L"Os gatos dormem no sofá da sala.", L"Concordância"},
        {L"Aqueles pneu da moto furou de novo ontem.", L"Aqueles pneus da moto furaram de novo ontem.", L"Aqueles pneus da moto furaram de novo ontem.", L"Concordância|Concordância"},
        {L"Elas não sabe onde fica o hotel.", L"Elas não sabem onde fica o hotel.", L"Elas não sabem onde fica o hotel.", L"Concordância"},
        {L"As janelas do quarto está aberta desde cedo.", L"As janelas do quarto estão abertas desde cedo.", L"As janelas do quarto estão abertas desde cedo.", L"Concordância"},
        {L"Nós comprou o bolo na feira.", L"Nós compramos o bolo na feira.", L"Nós compramos o bolo na feira.", L"Concordância"},
        {L"A gente perdemos o ônibus e voltamos a pé.", L"A gente perdeu o ônibus e voltou a pé.", L"A gente perdeu o ônibus e voltou a pé.", L"Concordância|Concordância"},
        {L"Sumiu os parafusos da estante nova.", L"Sumiram os parafusos da estante nova.", L"Sumiram os parafusos da estante nova.", L"Concordância"},
        {L"O valor das passagens subiram bastante este mês.", L"O valor das passagens subiu bastante este mês.", L"O valor das passagens subiu bastante este mês.", L"Concordância"},
        {L"Tem dois pão na cesta da cozinha.", L"Tem dois pães na cesta da cozinha.", L"Tem dois pães na cesta da cozinha.", L"Concordância"},
        {L"Os vidros caiu da mesa do escritório.", L"Os vidros caíram da mesa do escritório.", L"Os vidros caíram da mesa do escritório.", L"Concordância"},
        {L"Faltou duas cadeiras na sala de reunião.", L"Faltavam duas cadeiras na sala de reunião."},
        {L"As porta ficou aberta a noite toda.", L"A porta ficou aberta a noite toda."},
        {L"Os alunos chegou cedo na escola hoje.", L"Os alunos chegavam cedo na escola hoje."},
        {L"Quando viu os filhos chorou de alegria.", L"Quando viu os filhos choraram de alegria."},
        {L"Os livros o professor levou para casa.", L"Os livros o professor levaram para casa."},
        {L"Muitas vezes chove aqui no verão.", L"Muitas vezes chovem aqui no verão."},
        {L"O pai e a mãe foram ao mercado.", L"O pai e a mãe foi ao mercado."},
        {L"Chegou as três da tarde no aeroporto.", L"Chegaram as três da tarde no aeroporto."},
        {L"O gato dorme no sofá da sala.", L"O gatos dorme no sofá da sala."},
        // Haver e fazer sem sujeito.
        {L"Houveram muitas dúvidas na aula de hoje.", L"Houve muitas dúvidas na aula de hoje.", L"Houve muitas dúvidas na aula de hoje.", L"Concordância"},
        {L"Fazem quatro meses que ele mudou.", L"Faz quatro meses que ele mudou.", L"Faz quatro meses que ele mudou.", L"Concordância"},
        {L"Vão haver outras turmas em breve.", L"Vai haver outras turmas em breve.", L"Vai haver outras turmas em breve.", L"Concordância"},
        {L"Houveram muitas dúvidas na aula de hoje.", L"Existiram muitas dúvidas na aula de hoje."},
        {L"Haviam chegado os convidados da festa.", L"Havia chegado os convidados da festa."},
        {L"As gêmeas fazem quatro anos no sábado.", L"As gêmeas faz quatro anos no sábado."},
        // Palavra repetida.
        {L"Guarda a chave na na gaveta da mesa.", L"Guarda a chave na gaveta da mesa.", L"Guarda a chave na gaveta da mesa.", L"Repetição"},
        {L"Comprei comprei comprei pão para o café.", L"Comprei pão para o café.", L"Comprei pão para o café.", L"Repetição"},
        {L"Deixa deixa a porta aberta para o gato.", L"Deixa a porta aberta para o gato.", L"Deixa a porta aberta para o gato.", L"Repetição"},
        {L"A ata da reuniao reuniao ficou na mesa.", L"A ata da reuniao reunião ficou na mesa.", L"A ata da reuniao ficou na mesa.", L"Repetição"},
        {L"Fui para para casa do meu irmão.", L"Fui para casa do meu irmão."},
        {L"Volto já já com o seu pedido.", L"Volto já com o seu pedido."},
        {L"O caminho foi longo longo, sem fim.", L"O caminho foi longo, sem fim."},
        {L"Estava frio, frio de verdade na serra.", L"Estava frio de verdade na serra."},
        {L"Muito, muito obrigado pela ajuda.", L"Muito obrigado pela ajuda."},
        {L"O que que você quer comer hoje?", L"O que você quer comer hoje?"},
        // Hesitação.
        {L"A loja da esquina, hum, abre mais cedo.", L"A loja da esquina abre mais cedo.", L"A loja da esquina abre mais cedo.", L"Hesitação"},
        {L"Bom, ahn, vamos começar a aula.", L"Bom vamos começar a aula.", L"Bom, vamos começar a aula.", L"Hesitação"},
        {L"Ele mora em, é... em uma casa azul.", L"Ele mora em uma casa azul."},
        {L"Hum... acho que vai chover mais tarde.", L"Acho que vai chover mais tarde.", L"Acho que vai chover mais tarde.", L"Hesitação"},
        {L"A resposta certa, é... três caixas.", L"A resposta certa três caixas."},
        {L"O problema, é, o preço do aluguel.", L"O problema o preço do aluguel."},
        {L"Eu quero, é, o preço do aluguel.", L"Eu quero o preço do aluguel."},
        {L"Tipo assim, a porta não fecha direito.", L"A porta não fecha direito."},
        {L"Então, a porta não fecha direito.", L"A porta não fecha direito."},
        // Vírgula que falta.
        {L"Enquanto a massa descansa prepara o molho.", L"Enquanto a massa descansa, prepara o molho.", L"Enquanto a massa descansa, prepara o molho.", L"Vírgula"},
        {L"Na verdade o conserto ficou barato.", L"Na verdade, o conserto ficou barato.", L"Na verdade, o conserto ficou barato.", L"Vírgula"},
        {L"Quando os primos chegar avisa a tia.", L"Quando os primos chegarem, avisa a tia.", L"Quando os primos chegarem, avisa a tia.", L"Concordância, vírgula"},
        {L"O cachorro latiu, e o gato fugiu.", L"O cachorro latiu e o gato fugiu."},
        {L"O gerente da loja saiu cedo.", L"O gerente, da loja saiu cedo."},
        {L"Quando a aula termina cedo?", L"Quando a aula termina, cedo?"},
        // Acento.
        {L"O carro fica na garagem do escritorio.", L"O carro fica na garagem do escritório.", L"O carro fica na garagem do escritório.", L"Acento"},
        {L"Acho que voce esqueceu a reuniao.", L"Acho que você esqueceu a reunião.", L"Acho que você esqueceu a reunião.", L"Acento|Acento"},
        {L"A casa e grande e bonita.", L"A casa é grande e bonita."},
        {L"O livro esta na estante.", L"O livro está na estante."},
        {L"Os pais mandaram lembranças.", L"Os país mandaram lembranças."},
        {L"Eu medico os cães do abrigo.", L"Eu médico os cães do abrigo."},
        // Som igual, sempre em laranja.
        {L"O pedreiro vai pintar acerca amanhã.", L"O pedreiro vai pintar a cerca amanhã.", L"O pedreiro vai pintar a cerca amanhã.", L"Atenção: palavra parecida"},
        {L"O show começa daqui há pouco.", L"O show começa daqui a pouco.", L"O show começa daqui a pouco.", L"Atenção: palavra parecida"},
        {L"Conversamos acerca do contrato novo.", L"Conversamos a cerca do contrato novo."},
        {L"A sessão começa mais cedo hoje.", L"A seção começa mais cedo hoje."},
        // O resto é recusado: sinônimo, tom, ordem, frases juntas e pergunta.
        {L"Manda o recibo pra mim, tá?", L"Envie o recibo para mim, está?"},
        {L"Cheguei cedo. O portão estava fechado.", L"Cheguei cedo, mas o portão estava fechado."},
        {L"O almoço ficou pronto cedo.", L"Cedo o almoço ficou pronto."},
        {L"Você vem jantar aqui.", L"Você vem jantar aqui?"},
        // Mais de um terço da frase, citação e pedido ao pé da letra.
        {L"Os menino caiu ontem.", L"Os meninos caíram ontem."},
        {L"Na placa diz \"os gato dorme\" em azul.", L"Na placa diz \"os gatos dormem\" em azul."},
        {L"Repita comigo: os gato dorme no sofá.", L"Repita comigo: os gatos dormem no sofá."},
        {L"Veja https://exemplo.test e guarda na na pasta.", L"Veja https://exemplo.test e guarda na pasta."},
    };
    CHECK(!check(cases));
    CHECK(!accepted_changes(L"Os gato dorme no sofá.", L"") && !accepted_changes(L"Os gato dorme no sofá.", L"```Os gatos dormem no sofá."));
    CHECK(accepted_changes(L"", L"Oi.") && accepted_changes(L"", L"Oi.")->empty());
    return 0;
}

int guard() {
    // Cada item vai no começo, no meio e no fim, em minúscula e maiúscula. A resposta tira, troca, repete e move o item, e a
    // troca boa ao lado precisa entrar mesmo assim.
    const std::vector<std::wstring> items{L"7", L"302", L"50", L"duas", L"três", L"mil", L"cem", L"reais", L"kg", L"horas", L"minutos", L"terça", L"sábado", L"março",
        L"dezembro", L"dia", L"semana", L"não", L"nunca", L"nem", L"sem", L"se", L"só", L"apenas", L"exceto", L"ou", L"antes", L"depois", L"até", L"mais", L"menos",
        L"talvez", L"eu", L"tu", L"você", L"ele", L"ela", L"nós", L"eles", L"elas", L"vocês", L"a gente", L"Marina", L"IRPF", L"nota_v2.pdf", L"e-CAC", L"B12", L"api/v1"};
    const std::wstring before = L"guarda a caixa na na estante", after = L"os prato fica no armário da copa";
    const std::wstring before_ok = L"guarda a caixa na estante", after_ok = L"os pratos ficam no armário da copa";
    int cases = 0;
    for (auto item : items)
        for (const bool capital : {false, true}) {
            if (capital) CharUpperBuffW(item.data(), 1);
            const auto swapped = item == L"7" ? L"8" : L"outro";
            for (int place = 0; place < 3; ++place) {
                const auto join = [&](const std::wstring& x, const std::wstring& a, const std::wstring& b) {
                    const auto gap = x.empty() ? L"" : L" ";
                    return place == 0 ? x + gap + a + L" e " + b + L"." : place == 1 ? a + L" " + x + gap + L"e " + b + L"." : a + L" e " + b + gap + x + L".";
                };
                const auto text = join(item, before, after);
                for (const auto& other : {std::wstring(), std::wstring(swapped), item + L" " + item, L"x " + item, item + L","}) {
                    const auto list = accepted_changes(text, join(other, before_ok, after_ok));
                    CHECK(list);
                    const auto got = applied(text, *list);
                    // O que vem antes do item pode ser o sujeito, então só o texto do item é exigido.
                    const bool kept = got.starts_with(place == 0 ? item + L" guarda" : L"guarda") &&
                        (place != 1 || got.find(L"estante " + item + L" e ") != got.npos) && (place != 2 || got.ends_with(L"copa " + item + L"."));
                    if (!kept || got.find(L"na na") != got.npos || got.find(L"pratos ficam") == got.npos)
                        std::fprintf(stderr, "[%s] virou [%s]\n", narrow(text).c_str(), narrow(got).c_str());
                    CHECK(kept && got.find(L"na na") == got.npos && got.find(L"pratos ficam") != got.npos);
                    ++cases;
                }
            }
        }
    std::printf("%d respostas\n", cases);
    // Vírgula ao lado de item protegido, repetição dele, correção falada e nome que parece plural ou erro de acento.
    CHECK(!check({
        {L"Se chover não vou ao parque.", L"Se chover, não vou ao parque."},
        {L"Quando a chuva parar eu saio de casa.", L"Quando a chuva parar, eu saio de casa."},
        {L"Quando chegar Marina abre a porta.", L"Quando chegar, Marina abre a porta."},
        {L"Se a conta passar de 30 avisa o dono.", L"Se a conta passar de 30, avisa o dono."},
        {L"Não, pode vender a mesa velha.", L"Não pode vender a mesa velha."},
        {L"Não, hum, pode vender a mesa velha.", L"Não pode vender a mesa velha."},
        {L"Pode, hum, não, deixa a mesa velha.", L"Pode não, deixa a mesa velha."},
        {L"Acho que não não vai dar certo.", L"Acho que não vai dar certo."},
        {L"Quero cinco, ah, seis caixas de leite.", L"Quero cinco seis caixas de leite."},
        {L"Chama o Pedro, hum, Paulo da portaria.", L"Chama o Pedro Paulo da portaria."},
        {L"Chama a prima, ah, a tia da portaria.", L"Chama a prima a tia da portaria."},
        {L"Liga no ramal um um dois agora.", L"Liga no ramal um dois agora."},
        {L"Os irmãos Costa e Lima saiu cedo.", L"Os irmãos Costas e Limas saiu cedo."},
        {L"Ele mora na rua Sao Joao, perto do mar.", L"Ele mora na rua São João, perto do mar."},
        {L"Custa dois real e cinquenta na feira.", L"Custa dois reais e cinquenta na feira."},
        {L"Comprei dois porta-copo na loja da praia.", L"Comprei dois portas-copo na loja da praia."},
        {L"O arquivo dos-gato está na pasta azul.", L"O arquivo dos-gatos está na pasta azul."},
    }));
    return 0;
}

int separate() {
    CHECK(!check({
        {L"Vou mandar o o recibo por mensagem.", L"Vou enviar o recibo por mensagem.", L"Vou mandar o recibo por mensagem.", L"Repetição"},
        {L"Os copo fica na prateleira de cima, tá?", L"Os copos ficam na estante de cima, está?", L"Os copos ficam na prateleira de cima, tá?", L"Concordância"},
        {L"Se der tempo passa na padaria do seu Zé.", L"Se der tempo, passe na padaria do senhor Zé.", L"Se der tempo, passa na padaria do seu Zé.", L"Vírgula"},
        {L"Os carro parou. A Bia, hum, chegou às 9h.", L"O carro parou. A Bia chegou às 9h.", L"Os carro parou. A Bia chegou às 9h.", L"Hesitação"},
        {L"As luz da rua apagou de novo. Comprei duas lâmpadas. Guarda na na caixa.", L"As luzes da rua apagaram de novo. Comprei três lâmpadas. Guarda na caixa.",
            L"As luzes da rua apagaram de novo. Comprei duas lâmpadas. Guarda na caixa.", L"Concordância|Concordância|Repetição"},
        // Uma frase além de um terço não segura a outra.
        {L"Os menino caiu ontem. Deixa a a porta aberta.", L"Os meninos caíram ontem. Deixa a porta aberta.", L"Os menino caiu ontem. Deixa a porta aberta.", L"Repetição"},
    }));
    // O programa usa as duas camadas: a sugestão que chega ao editor já traz a mudança da segunda.
    Scheduler scheduler([](Task task, const std::string&, std::stop_token, unsigned, const Audio&) {
        return Response{Failure::none, task.engine == Engine::speech ? "Os copo fica na prateleira da sala. " : "Os copos ficam na estante da sala."};
    });
    Session s{false, true};
    s.focus_changed(7);
    s.start(10);
    s.frame(true);
    s.pause(20);
    const auto end = std::chrono::steady_clock::now() + std::chrono::seconds(30);
    while (s.current().phase != Phase::editing && std::chrono::steady_clock::now() < end) {
        scheduler.sync(s);
        scheduler.poll(s);
        Sleep(1);
    }
    CHECK(s.current().phase == Phase::editing && s.current().editable == "Os copos ficam na prateleira da sala. " && s.current().document.highlights().size() == 1);
    return 0;
}

// Cada mudança do catálogo continua lá, igual, e a segunda camada não encosta nela.
int catalog(const char* pairs, const char* answers) {
    int cases = 0, kept = 0, more = 0;
    for (const auto path : {pairs, answers})
        for (const auto& row : read(path)) {
            CHECK(row.size() >= 2);
            const auto old = review_changes(row[0], row[1]), now = accepted_changes(row[0], row[1]);
            CHECK(bool(old) == bool(now));
            ++cases;
            if (!old) continue;
            for (const auto& r : *old) {
                CHECK(std::ranges::count(*now, r) == 1);
                ++kept;
            }
            for (const auto& r : *now) {
                if (std::ranges::count(*old, r)) continue;
                ++more;
                for (const auto& x : *old) CHECK(r.range.end < x.range.begin || x.range.end < r.range.begin);
            }
        }
    std::printf("%d pares, %d mudanças do catálogo e %d da segunda camada\n", cases, kept, more);
    CHECK(cases == 570 + 128 && kept > 100 && more > 30);
    // As duas camadas reconhecem estas. Vale o intervalo do catálogo.
    for (const auto& [text, answer] : {std::pair{L"Houveram problemas na entrega do do pedido da minha mãe.", L"Houve problemas na entrega do pedido da minha mãe."},
             {L"Por favor feche a janela pequena da sala da da frente.", L"Por favor, feche a janela pequena da sala da frente."}, {L"Eu queria, hum... sair mais cedo.", L"Eu queria sair mais cedo."}}) {
        const auto old = review_changes(text, answer), now = accepted_changes(text, answer);
        CHECK(old && now && old->size() == 1);
        if (now->front() != old->front()) std::fprintf(stderr, "[%s] [%s]\n", narrow(old->front().text).c_str(), narrow(now->front().text).c_str());
        CHECK(now->front() == old->front());
    }
    return 0;
}

// Itens protegidos em ordem, escritos aqui de novo para não confiar na lista do filtro.
const std::set<std::wstring> guarded{L"não", L"nunca", L"nem", L"sem", L"se", L"só", L"apenas", L"exceto", L"ou", L"antes", L"depois", L"até", L"mais", L"menos",
    L"talvez", L"eu", L"tu", L"você", L"ele", L"ela", L"nós", L"eles", L"elas", L"vocês", L"dois", L"duas", L"três", L"quatro", L"cinco", L"dez", L"vinte", L"cem",
    L"mil", L"reais", L"kg", L"horas", L"minutos", L"dia", L"dias", L"semana", L"segunda", L"terça", L"quarta", L"quinta", L"sexta", L"sábado", L"domingo", L"março",
    L"abril", L"dezembro", L"ontem", L"amanhã", L"hoje"};
struct Piece { std::wstring low; bool word, name, guarded; };
std::vector<Piece> pieces(const std::wstring& text, const std::set<std::wstring>& names) {
    std::vector<Piece> found;
    bool start = true;
    for (std::size_t i = 0; i < text.size();) {
        if (text[i] == L' ' || text[i] == L'\n') { ++i; continue; }
        auto end = i + 1;
        const bool word = IsCharAlphaNumericW(text[i]);
        if (word) while (end < text.size() && IsCharAlphaNumericW(text[end])) ++end;
        auto low = text.substr(i, end - i);
        const bool capital = IsCharUpperW(low[0]);
        CharLowerBuffW(low.data(), static_cast<DWORD>(low.size()));
        // Só o acento de "voce" pode mudar, como diz a tabela do plano.
        if (low == L"voce") low = L"você";
        Piece piece{low, word, word && capital && !start, false};
        piece.guarded = word && (guarded.contains(low) || names.contains(low) || iswdigit(low[0]) || (low == L"gente" && !found.empty() && found.back().low == L"a"));
        found.push_back(piece);
        start = word ? false : start || low == L"." || low == L"!" || low == L"?" || low == L"…";
        i = end;
    }
    return found;
}
std::vector<std::wstring> facts(const std::wstring& text, const std::set<std::wstring>& names) {
    std::vector<std::wstring> found;
    const auto all = pieces(text, names);
    for (std::size_t i = 0; i < all.size(); ++i)
        if (all[i].guarded) found.push_back(all[i].low + (all[i].low == L"não" && i + 1 < all.size() && all[i + 1].low == L"," ? L"," : L""));
    return found;
}

int random(const char* answers) {
    std::mt19937 dice(20261226);
    const auto roll = [&](std::size_t n) { return static_cast<std::size_t>(dice() % n); };
    std::vector<std::pair<std::wstring, std::wstring>> bases;
    for (const auto& row : read(answers)) bases.emplace_back(row[0], row[1]);
    CHECK(bases.size() == 128);
    // Pedaços que se juntam em ditados com erros e itens protegidos lado a lado, com a forma corrigida.
    const std::vector<std::pair<std::wstring, std::wstring>> parts{{L"os copo", L"os copos"}, {L"ficou", L"ficaram"}, {L"está certo", L"estão certos"}, {L"na na", L"na"},
        {L"eu eu", L"eu"}, {L"não não", L"não"}, {L", hum,", L""}, {L", ah,", L","}, {L"não", L"não,"}, {L"Marina", L"Marinas"}, {L"três", L"três,"}, {L"cinco", L"seis"},
        {L"na terça", L"na terça,"}, {L"voce", L"você"}, {L"eles foi", L"eles foram"}, {L"se der tempo", L"se der tempo,"}, {L"quando parar", L"quando parar,"},
        {L"a gente vamos", L"a gente vai"}, {L"duas caixa", L"duas caixas"}, {L"só", L""}, {L"dois dois", L"dois"}, {L"o medico", L"o médico"}, {L"passa", L"passa"},
        {L"do Paulo", L"do Paulos"}, {L"50 kg", L"50 kgs"}, {L"mais", L"mas"}, {L"da casa", L"da casa"}, {L"haviam três", L"havia três"}, {L"ou", L""}};
    const std::vector<std::wstring> words{L"não", L"nunca", L"três", L"cinco", L"terça", L"você", L"Marina", L"copos", L"estão", L"foram", L"a", L"e", L",", L".", L"na", L"mais"};
    int accepted = 0, touched = 0;
    for (int n = 0; n < 10000; ++n) {
        std::wstring text, answer;
        if (n % 2) std::tie(text, answer) = bases[roll(bases.size())];
        else {
            const auto opening = roll(4);
            text = answer = opening == 0 ? L"Quando" : opening == 1 ? L"Se" : opening == 2 ? L"Os livro" : L"Acho que";
            if (opening == 2) answer = L"Os livros";
            for (std::size_t k = 0, count = 3 + roll(6); k < count; ++k) {
                const auto& [a, b] = parts[roll(parts.size())];
                text += (a[0] == L',' ? L"" : L" ") + a;
                answer += (b.empty() || b[0] == L',' ? L"" : L" ") + (roll(5) ? b : a);
            }
            text += L" agora.";
            answer += L" agora.";
        }
        // Estraga a resposta: tira, repete, troca, move ou acrescenta palavras.
        std::vector<std::wstring> list;
        for (std::size_t i = 0; i < answer.size();) {
            const auto end = (std::min)(answer.find(L' ', i), answer.size());
            list.push_back(answer.substr(i, end - i));
            i = end + 1;
        }
        for (auto k = roll(4); k-- && list.size() > 1;) {
            const auto at = roll(list.size());
            switch (roll(6)) {
            case 0: list.erase(list.begin() + at); break;
            case 1: list.insert(list.begin() + at, list[at]); break;
            case 2: list[at] = words[roll(words.size())]; break;
            case 3: std::swap(list[at], list[roll(list.size())]); break;
            case 4: list.insert(list.begin() + at, words[roll(words.size())]); break;
            default: list[at] += L",";
            }
        }
        answer.clear();
        for (const auto& word : list) answer += (answer.empty() ? L"" : L" ") + word;

        const auto old = review_changes(text, answer), now = accepted_changes(text, answer);
        CHECK(bool(old) == bool(now));
        if (!now) continue;
        ++accepted;
        std::size_t last = 0;
        List second;
        for (const auto& r : *now) {
            CHECK(r.range.begin >= last && r.range.begin < r.range.end && r.range.end <= text.size() && !r.text.empty());
            CHECK(r.attention == r.reason.starts_with(L"Atenção: "));
            last = r.range.end;
            if (!std::ranges::count(*old, r)) second.push_back(r);
        }
        if (second.empty()) continue;
        ++touched;
        std::set<std::wstring> names;
        for (const auto& piece : pieces(text, {})) if (piece.name) names.insert(piece.low);
        const auto result = applied(text, second);
        bool good = facts(text, names) == facts(result, names);
        // Uma vírgula nova nunca encosta em um item protegido.
        for (const auto& r : second) {
            const auto commas = [](const std::wstring& x) { return std::ranges::count(x, L','); };
            const auto shown = text.substr(r.range.begin, r.range.end - r.range.begin);
            if (commas(r.text) <= commas(shown)) continue;
            const auto a = pieces(text.substr(0, r.range.end), names), b = pieces(text.substr(r.range.end), names);
            good = good && !a.back().guarded && !b.empty() && !b.front().guarded;
        }
        if (!good) std::fprintf(stderr, "[%s]\n[%s]\n[%s]\n", narrow(text).c_str(), narrow(answer).c_str(), narrow(result).c_str());
        CHECK(good);
    }
    std::printf("10000 respostas, %d válidas, %d com mudança da segunda camada\n", accepted, touched);
    CHECK(accepted > 5000 && touched > 2000);
    return 0;
}

int restore(const char* answers) {
    auto rows = read(answers);
    rows.push_back({L"🙂 Os café está na mesa da sala. 🙂\n\nA avó, hum, chegou à tarde.\nVou pintar acerca no fim da rua. 🎉",
        L"🙂 Os cafés estão na mesa da sala. 🙂\n\nA avó chegou à tarde.\nVou pintar a cerca no fim da rua. 🎉"});
    int marks = 0;
    for (const auto& row : rows) {
        const auto& text = row[0];
        const auto list = accepted_changes(text, row[1]);
        if (!list || list->empty()) continue;
        for (const bool backwards : {false, true}) {
            Document d;
            d.replace({0, 0}, text);
            CHECK(d.revise(*list) && d.text() == applied(text, *list));
            const auto shown = d.highlights();
            CHECK(std::ranges::count_if(*list, [](const Revision& r) { return !r.reason.empty(); }) == std::ptrdiff_t(shown.size()));
            for (std::size_t i = 0; i < shown.size(); ++i) CHECK(d.restore(shown[backwards ? shown.size() - 1 - i : i].id));
            // O espaço antes da vírgula sai sem destaque, como antes.
            if (shown.size() == list->size()) CHECK(d.text() == text);
            for (std::size_t i = 0; i < shown.size(); ++i) CHECK(d.undo());
            CHECK(d.text() == applied(text, *list) && d.undo() && d.text() == text);
            marks += static_cast<int>(shown.size());
        }
    }
    const auto last = accepted_changes(rows.back()[0], rows.back()[1]);
    CHECK(last->size() == 3 && (*last)[2].attention && applied(rows.back()[0], *last) == rows.back()[1]);
    std::printf("%d destaques restaurados\n", marks);
    CHECK(marks > 80);
    return 0;
}

int speed() {
    // Perto de 1.800 letras é o maior trecho que o revisor aceita. Aqui há folga.
    std::wstring text, answer;
    while (text.size() < 2400) {
        text += L"Os documento da loja está em cima da mesa. Se der tempo passa na na padaria. A tia, hum, chegou bem cedo. ";
        answer += L"Os documentos da loja estão em cima da mesa. Se der tempo, passe na padaria. A tia chegou muito cedo. ";
    }
    std::vector<double> times;
    std::size_t changes = 0;
    for (int i = 0; i < 9; ++i) {
        const auto begin = std::chrono::steady_clock::now();
        const auto list = accepted_changes(text, answer);
        times.push_back(std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - begin).count());
        CHECK(list);
        changes = list->size();
    }
    std::ranges::sort(times);
    std::printf("%zu letras, %zu mudanças: mediana %.1f ms, máximo %.1f ms\n", text.size(), changes, times[4], times.back());
    CHECK(changes > 60);
    char* server = nullptr;
    std::size_t size = 0;
    _dupenv_s(&server, &size, "CI");
    const bool remote = server != nullptr;
    std::free(server);
#ifdef NDEBUG
    if (!remote) CHECK(times[4] < 50);
#else
    (void)remote;
#endif
    return 0;
}

// A contagem do ajuste registrada em docs/plans/r0.md. medida_r1.py separa parciais e erros nas mesmas mudanças.
int adjust(const char* answers, const char* versions) {
    std::map<std::wstring, std::set<std::wstring>> right;
    for (const auto& row : read(versions)) right[row[0]] = {row.begin() + 1, row.end()};
    int wrong = 0, hits = 0, incomplete = 0, spoiled = 0, same = 0, refused = 0, old = 0;
    std::map<std::wstring, int> reasons;
    for (const auto& row : read(answers)) {
        const auto& good = right.at(row[0]);
        const bool clean = good.contains(row[0]);
        wrong += !clean;
        const auto list = accepted_changes(row[0], row[1]);
        if (!list) { ++refused; continue; }
        for (const auto& r : *list) ++reasons[r.reason];
        const auto result = applied(row[0], *list);
        if (result == row[0]) ++same;
        else if (clean) ++spoiled;
        else if (good.contains(result)) ++hits;
        else ++incomplete;
        old += !clean && good.contains(applied(row[0], review_changes(row[0], row[1]).value()));
    }
    std::printf("%d acertos em %d, %d incompletos, %d certos mudados, %d sem mudança, %d recusadas. Catálogo sozinho: %d\n", hits, wrong, incomplete, spoiled, same, refused, old);
    for (const auto& [reason, count] : reasons) std::printf("  %d %s\n", count, reason.empty() ? "espaço" : narrow(reason).c_str());
    CHECK(right.size() == 128 && wrong == 68 && hits == 39 && incomplete == 3 && !spoiled && same == 84 && refused == 2 && old == 6);
    return 0;
}
} // namespace

int main(int argc, char** argv) {
    SetConsoleOutputCP(CP_UTF8);
    const std::string_view mode = argc > 1 ? argv[1] : "";
    if (mode == "kinds") return kinds() ? 1 : 0;
    if (mode == "protected") return guard() ? 1 : 0;
    if (mode == "split") return separate() ? 1 : 0;
    if (mode == "catalog" && argc == 4) return catalog(argv[2], argv[3]) ? 1 : 0;
    if (mode == "random" && argc == 3) return random(argv[2]) ? 1 : 0;
    if (mode == "restore" && argc == 3) return restore(argv[2]) ? 1 : 0;
    if (mode == "speed") return speed() ? 1 : 0;
    if (mode == "adjust" && argc == 4) return adjust(argv[2], argv[3]) ? 1 : 0;
    return 1;
}
