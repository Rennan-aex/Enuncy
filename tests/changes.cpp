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

// O ditado, a resposta do modelo, o texto esperado e os motivos na ordem. Sem resposta, o modelo devolveu o ditado igual. Sem texto esperado, nada muda.
struct Case { const wchar_t *text, *answer, *result = nullptr, *reasons = L""; };
int check(const std::vector<Case>& cases) {
    int wrong = 0;
    for (const auto& c : cases) {
        const auto list = accepted_changes(c.text, c.answer ? c.answer : c.text);
        std::wstring reasons;
        if (list) for (const auto& r : *list) (reasons += reasons.empty() ? L"" : L"|") += r.reason;
        const auto got = list ? applied(c.text, *list) : L"!";
        if (got == (c.result ? c.result : c.text) && reasons == c.reasons) continue;
        ++wrong;
        std::fprintf(stderr, "ditado   [%s]\n  resposta [%s]\n  veio     [%s] %s\n  esperado [%s] %s\n", narrow(c.text).c_str(), narrow(c.answer ? c.answer : L"igual").c_str(),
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
        // O tempo do verbo e o plural são os do ditado, mesmo que o modelo tenha proposto outros.
        {L"Faltou duas cadeiras na sala de reunião.", L"Faltavam duas cadeiras na sala de reunião.", L"Faltaram duas cadeiras na sala de reunião.", L"Concordância"},
        {L"As porta ficou aberta a noite toda.", L"A porta ficou aberta a noite toda.", L"As portas ficaram abertas a noite toda.", L"Concordância"},
        {L"Os alunos chegou cedo na escola hoje.", L"Os alunos chegavam cedo na escola hoje.", L"Os alunos chegaram cedo na escola hoje.", L"Concordância"},
        {L"O grupo de alunos chegaram cedo.", nullptr},
        {L"Os clientes que comprou na loja vai voltar.", L"Os clientes que compraram na loja vão voltar.", L"Os clientes que compraram na loja vão voltar.", L"Concordância|Concordância"},
        {L"Eu e a Bruna vai buscar as crianças.", L"Eu e a Bruna vamos buscar as crianças.", L"Eu e a Bruna vamos buscar as crianças.", L"Concordância"},
        {L"Foi vendido os últimos ingressos ontem.", nullptr, L"Foram vendidos os últimos ingressos ontem.", L"Concordância"},
        {L"Vai chegar duas encomendas para mim hoje.", nullptr, L"Vão chegar duas encomendas para mim hoje.", L"Concordância"},
        {L"Os motorista do ônibus parou na esquina.", nullptr, L"Os motoristas do ônibus pararam na esquina.", L"Concordância|Concordância"},
        {L"As duas da tarde começa o filme.", nullptr},
        {L"O que os vizinhos querem é silêncio.", nullptr},
        {L"Quantos ovos leva a receita?", nullptr},
        {L"Quantos documentos tem a pasta azul?", nullptr},
        {L"As contas o contador já pagou.", nullptr},
        {L"O teste C10.3 aprovou a versão nova.", nullptr},
        {L"O limite de 4.096 letras vale para todos.", nullptr},
        {L"Uma de vinte e cinco leituras saiu errada.", nullptr},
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
        {L"Houveram muitas dúvidas na aula de hoje.", L"Existiram muitas dúvidas na aula de hoje.", L"Houve muitas dúvidas na aula de hoje.", L"Concordância"},
        {L"Poderiam haver mais mesas na varanda.", nullptr, L"Poderia haver mais mesas na varanda.", L"Concordância"},
        {L"Já fazem uns dez dias que chove.", nullptr, L"Já faz uns dez dias que chove.", L"Concordância"},
        {L"Haviam cerca de vinte carros na rua.", nullptr, L"Havia cerca de vinte carros na rua.", L"Concordância"},
        {L"Fazem dois bolos por dia naquela padaria.", nullptr},
        {L"Eles vão fazer dez anos de casados.", nullptr},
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
        {L"Ele mora em, é... em uma casa azul.", L"Ele mora em uma casa azul.", L"Ele mora em uma casa azul.", L"Repetição"},
        {L"O contrato, hum, o contrato vence em abril.", nullptr, L"O contrato vence em abril.", L"Repetição"},
        {L"Eu queria, eu queria saber o preço.", L"Eu queria saber o preço.", L"Eu queria saber o preço.", L"Repetição"},
        {L"Eu te amo, eu te amo, eu te amo.", nullptr},
        {L"Foi lindo demais, foi lindo demais mesmo.", nullptr},
        {L"Fica na na, ah, na na sala do fundo.", nullptr, L"Fica na sala do fundo.", L"Repetição"},
        {L"Traz o, o carregador do celular.", nullptr, L"Traz o carregador do celular.", L"Repetição"},
        {L"Eu eu acho que ele não vem hoje.", L"Eu acho que ele não vem hoje.", L"Eu acho que ele não vem hoje.", L"Repetição"},
        {L"Ela não não atendeu o telefone ontem.", L"Ela não atendeu o telefone ontem.", L"Ela não atendeu o telefone ontem.", L"Repetição"},
        {L"Comprei quatro quatro pilhas na loja.", L"Comprei quatro pilhas na loja.", L"Comprei quatro pilhas na loja.", L"Repetição"},
        {L"O que ele é é teimoso.", nullptr},
        {L"Inicie com COM no começo do nome.", nullptr},
        {L"Preciso de, hum, três caixas grandes.", nullptr, L"Preciso de três caixas grandes.", L"Hesitação"},
        {L"Eh, alguém viu a minha chave?", nullptr, L"Alguém viu a minha chave?", L"Hesitação"},
        {L"Hum, que delícia!", nullptr},
        {L"É... pode ser.", nullptr},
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
        {L"Se chover não vou ao parque.", L"Se chover, não vou ao parque.", L"Se chover, não vou ao parque.", L"Vírgula"},
        {L"Gostei muito do apartamento mas o preço é alto.", nullptr, L"Gostei muito do apartamento, mas o preço é alto.", L"Vírgula"},
        {L"Lento mas seguro.", nullptr},
        {L"Boa tarde Renata, o pedido já saiu.", L"Boa tarde, Renata, o pedido já saiu.", L"Boa tarde, Renata, o pedido já saiu.", L"Vírgula"},
        {L"Marcos me passa o sal por favor.", L"Marcos, me passa o sal, por favor.", L"Marcos, me passa o sal, por favor.", L"Vírgula|Vírgula"},
        {L"Marcos me passa o sal.", L"Marcos, me passa o sal."},
        {L"Levei casaco luva cachecol e bota.", L"Levei casaco, luva, cachecol e bota.", L"Levei casaco, luva, cachecol e bota.", L"Vírgula|Vírgula"},
        {L"Chamei Ana Paula e Bia.", L"Chamei Ana, Paula e Bia."},
        {L"Quando a Ana Paula vier abre a porta.", L"Quando a Ana, Paula vier abre a porta."},
        {L"Arruma mesa sala dez e cozinha.", L"Arruma mesa, sala, dez e cozinha."},
        {L"Meu primo que é dentista, mudou de cidade.", L"Meu primo, que é dentista, mudou de cidade.", L"Meu primo, que é dentista, mudou de cidade.", L"Vírgula"},
        {L"O cachorro latiu, e o gato fugiu.", L"O cachorro latiu e o gato fugiu."},
        {L"O gerente da loja saiu cedo.", L"O gerente, da loja saiu cedo."},
        {L"Quando a aula termina cedo?", L"Quando a aula termina, cedo?"},
        // Acento.
        {L"O carro fica na garagem do escritorio.", L"O carro fica na garagem do escritório.", L"O carro fica na garagem do escritório.", L"Acento"},
        {L"Acho que voce esqueceu a reuniao.", L"Acho que você esqueceu a reunião.", L"Acho que você esqueceu a reunião.", L"Acento|Acento"},
        {L"A casa e grande e bonita.", L"A casa é grande e bonita."},
        {L"O livro esta na estante.", L"O livro está na estante.", L"O livro está na estante.", L"Acento"},
        {L"Ela esta de férias.", nullptr, L"Ela está de férias.", L"Acento"},
        {L"Ela esta manhã saiu cedo.", nullptr},
        {L"O meu avo nasceu longe daqui.", nullptr, L"O meu avô nasceu longe daqui.", L"Acento"},
        {L"Os pais mandaram lembranças.", L"Os país mandaram lembranças."},
        {L"Eu medico os cães do abrigo.", L"Eu médico os cães do abrigo."},
        // Som igual, sempre em laranja.
        {L"O pedreiro vai pintar acerca amanhã.", L"O pedreiro vai pintar a cerca amanhã.", L"O pedreiro vai pintar a cerca amanhã.", L"Atenção: palavra parecida"},
        {L"O show começa daqui há pouco.", L"O show começa daqui a pouco.", L"O show começa daqui a pouco.", L"Atenção: palavra parecida"},
        {L"Leva o relógio para concertar.", nullptr, L"Leva o relógio para consertar.", L"Atenção: palavra parecida"},
        {L"A sessão de roupas mudou de andar.", nullptr, L"A seção de roupas mudou de andar.", L"Atenção: palavra parecida"},
        {L"A sessão da tarde foi boa.", nullptr},
        {L"Porque você não me avisou antes?", nullptr, L"Por que você não me avisou antes?", L"Atenção: palavra parecida"},
        {L"Não fui porque choveu.", nullptr},
        {L"Queria ir, mais não tenho dinheiro.", L"Queria ir, mas não tenho dinheiro.", L"Queria ir, mas não tenho dinheiro.", L"Atenção: palavra parecida"},
        {L"Mora perto, mais perto ainda que eu.", nullptr},
        {L"Agente vai sair mais cedo hoje.", nullptr, L"A gente vai sair mais cedo hoje.", L"Atenção: palavra parecida"},
        {L"O agente vai abrir o portão.", nullptr},
        {L"Vou por o casaco na mala.", nullptr, L"Vou pôr o casaco na mala.", L"Atenção: palavra parecida"},
        {L"Vou por um caminho mais curto.", nullptr},
        {L"Conversamos acerca do contrato novo.", L"Conversamos a cerca do contrato novo."},
        {L"A sessão começa mais cedo hoje.", L"A seção começa mais cedo hoje."},
        // O resto é recusado: sinônimo, tom, ordem, frases juntas e pergunta.
        {L"Manda o recibo pra mim, tá?", L"Envie o recibo para mim, está?"},
        {L"Cheguei cedo. O portão estava fechado.", L"Cheguei cedo, mas o portão estava fechado."},
        {L"O almoço ficou pronto cedo.", L"Cedo o almoço ficou pronto."},
        {L"Você vem jantar aqui.", L"Você vem jantar aqui?"},
        // Mais de um terço da frase, citação e pedido ao pé da letra.
        {L"Deixa a a a porta porta aberta aberta.", L"Deixa a porta aberta."},
        // A concordância não conta no limite, porque cada palavra é conferida.
        {L"Os menino caiu ontem.", L"Os meninos caíram ontem.", L"Os meninos caíram ontem.", L"Concordância"},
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
        {L"Se der cinco caixas eu levo.", L"Se der cinco, caixas eu levo."},
        {L"Se não vier me avisa.", L"Se não, vier me avisa."},
        {L"Não, pode vender a mesa velha.", L"Não pode vender a mesa velha."},
        {L"Não, hum, pode vender a mesa velha.", L"Não pode vender a mesa velha."},
        {L"Pode, hum, não, deixa a mesa velha.", L"Pode não, deixa a mesa velha."},
        {L"Acho que não não vai dar certo.", L"Acho que não vai dar certo."},
        {L"Quero cinco, ah, seis caixas de leite.", L"Quero cinco seis caixas de leite."},
        {L"Chama o Pedro, hum, Paulo da portaria.", L"Chama o Pedro Paulo da portaria."},
        {L"Chama a prima, ah, a tia da portaria.", L"Chama a prima a tia da portaria."},
        {L"Liga no ramal um um dois agora.", L"Liga no ramal um dois agora."},
        {L"Liga no ramal dois dois agora.", L"Liga no ramal dois agora."},
        {L"Os irmãos Costa e Lima saiu cedo.", L"Os irmãos Costas e Limas saiu cedo."},
        {L"Ele mora na rua Sao Joao, perto do mar.", L"Ele mora na rua São João, perto do mar."},
        {L"Custa dois real e cinquenta na feira.", L"Custa dois reais e cinquenta na feira."},
        {L"Comprei dois porta-copo na loja da praia.", L"Comprei dois portas-copo na loja da praia."},
        {L"O arquivo dos-gato está na pasta azul.", L"O arquivo dos-gatos está na pasta azul."},
    }));
    return 0;
}

// Correção falada: fica o que veio por último. Na dúvida entre corrigir e comparar, nada muda.
int spoken() {
    const auto* why = L"Atenção: correção falada";
    CHECK(!check({
        {L"Nós vamos amanhã, não, quinta.", nullptr, L"Nós vamos quinta.", why},
        {L"A gente se encontra na segunda, não, na terça.", nullptr, L"A gente se encontra na terça.", why},
        {L"Vou no sábado, não, sexta.", nullptr, L"Vou na sexta.", why},
        {L"Vou na sexta, não, amanhã.", nullptr, L"Vou amanhã.", why},
        {L"Eu te ligo hoje à noite, quer dizer, amanhã à noite.", nullptr, L"Eu te ligo amanhã à noite.", why},
        {L"Vou na sexta-feira, não, na quinta-feira.", nullptr, L"Vou na quinta-feira.", why},
        {L"A festa é em maio, digo, junho.", nullptr, L"A festa é em junho.", why},
        {L"O voo é dia 5 de junho, não, dia 6.", nullptr, L"O voo é dia 6 de junho.", why},
        {L"A consulta é às três da tarde, não, às quatro.", nullptr, L"A consulta é às quatro da tarde.", why},
        {L"O encontro é às 9h. Não, às 10h.", nullptr, L"O encontro é às 10h.", why},
        {L"Sai ao meio-dia, não, à uma.", nullptr, L"Sai à uma.", why},
        {L"Custou vinte reais, quer dizer, trinta.", nullptr, L"Custou trinta reais.", why},
        {L"Paga R$ 50,00, digo, R$ 60,00 para o motoboy.", nullptr, L"Paga R$ 60,00 para o motoboy.", why},
        {L"Compra cinco pães, não, seis pães.", nullptr, L"Compra seis pães.", why},
        {L"Manda duas caixas, digo, uma caixa de luvas.", nullptr, L"Manda uma caixa de luvas.", why},
        {L"O código é 8812, não, 8821.", nullptr, L"O código é 8821.", why},
        {L"A dose é 5 ml, digo, 10 ml.", nullptr, L"A dose é 10 ml.", why},
        {L"Fala com a Marina, não, com a Mariana.", nullptr, L"Fala com a Mariana.", why},
        {L"O nome dela é Carla, digo, Clara.", nullptr, L"O nome dela é Clara.", why},
        {L"Chama o Pedro, digo, Ana.", nullptr},
        {L"Me encontra no shopping, desculpa, no mercado.", nullptr, L"Me encontra no mercado.", why},
        {L"A parede é verde, digo, azul.", nullptr, L"A parede é azul.", why},
        {L"O caderno vermelho, não, o preto, sumiu.", nullptr, L"O caderno preto, sumiu.", why},
        {L"A reunião das nove, não, das dez foi adiada.", nullptr, L"A reunião das dez foi adiada.", why},
        {L"Ele vem na quarta, não, desculpa, na quinta.", nullptr, L"Ele vem na quinta.", why},
        {L"Fala com o Caio, digo, com a Bia, sobre a nota.", nullptr, L"Fala com a Bia sobre a nota.", why},
        {L"Não esquece. Vou na terça, não, na quarta.", nullptr, L"Não esquece. Vou na quarta.", why},
        // O que o Turbo escreveu em R5: com ponto, sem uma das pausas e em minúscula.
        {L"Nós vamos viajar na quarta. Não. Na quinta de manhã.", L"Nós vamos viajar na quinta-feira de manhã.", L"Nós vamos viajar na quinta de manhã.", why},
        {L"Nós vamos viajar na quarta Não, na quinta de manhã", L"Nós vamos viajar na quinta-feira de manhã.", L"Nós vamos viajar na quinta de manhã", why},
        {L"Nós vamos viajar na quarta, não na quinta de manhã.", L"Nós vamos viajar na quarta, não na quinta pela manhã.", nullptr},
        {L"Compre dois pacotes de arroz, quer dizer, três pacotes.", L"Compre dois pacotes de arroz, ou seja, três pacotes.", L"Compre três pacotes de arroz.", why},
        {L"compra dois pacotes de arroz quer dizer, três pacotes", L"Comprar dois pacotes de arroz quer dizer três pacotes.", L"compra três pacotes de arroz", why},
        // O que o modelo escreveu não muda a escolha.
        {L"Marca na terça, não, na quinta.", L"Marca na terça.", L"Marca na quinta.", why},
        {L"Compra cinco pães, não, seis pães.", L"Compra onze pães.", L"Compra seis pães.", why},
        // Contraste, negação, lista, pergunta, aposto e oração nova.
        {L"O teste deu negativo, não positivo.", nullptr},
        {L"O exame deu negativo, não, positivo não deu.", nullptr},
        {L"Vou na terça, não na quarta.", nullptr},
        {L"Não vou na terça, não, na quarta eu também não posso.", nullptr},
        {L"Não quero ir na praia, não, na serra faz frio.", nullptr},
        {L"Você vai na terça? Não, na quarta.", nullptr},
        {L"Vou na terça, não, na quarta, sim.", nullptr},
        {L"Hoje não, amanhã.", nullptr},
        {L"Não marca na terça, não, na quarta.", nullptr},
        {L"Marca na terça, digo, na quarta não.", nullptr},
        {L"Vou na terça, na quarta e na quinta.", nullptr},
        {L"São dez, não onze.", nullptr},
        {L"Vou no sábado, não, no domingo eu trabalho.", nullptr},
        {L"Comprei o livro, aliás, o livro é ótimo.", nullptr},
        {L"O carro quebrou, quer dizer, o motor fundiu.", nullptr},
        {L"Cheguei tarde, desculpa, o trânsito estava parado.", nullptr},
        {L"Comi maçã, pera, uva e banana.", nullptr},
        {L"Pega na sala, digo, às três.", nullptr},
        {L"Não, na quarta eu trabalho até tarde.", nullptr},
        {L"Quando eu disser na sexta, não, no sábado, escreva tudo.", nullptr},
        {L"O bilhete diz \"na terça, não, na quarta\" em azul.", nullptr},
    }));
    return 0;
}

// As frases de tests/changes.txt, com o modelo calado: o ditado e o texto que deve ficar.
int phrases(const char* file) {
    int all = 0, wrong = 0;
    for (const auto& row : read(file)) {
        ++all;
        const auto list = accepted_changes(row[0], row[0]);
        const auto result = list ? applied(row[0], *list) : row[0];
        if (result == row[1]) continue;
        ++wrong;
        std::fprintf(stderr, "ditado   [%s]\nveio     [%s]\nesperado [%s]\n", narrow(row[0]).c_str(), narrow(result).c_str(), narrow(row[1]).c_str());
    }
    std::printf("%d frases, %d diferentes\n", all, wrong);
    CHECK(all > 400 && !wrong);
    return 0;
}

int separate() {
    CHECK(!check({
        {L"Vou mandar o o recibo por mensagem.", L"Vou enviar o recibo por mensagem.", L"Vou mandar o recibo por mensagem.", L"Repetição"},
        {L"Os copo fica na prateleira de cima, tá?", L"Os copos ficam na estante de cima, está?", L"Os copos ficam na prateleira de cima, tá?", L"Concordância"},
        {L"Se der tempo passa na padaria do seu Zé.", L"Se der tempo, passe na padaria do senhor Zé.", L"Se der tempo, passa na padaria do seu Zé.", L"Vírgula"},
        {L"Os carro parou. A Bia, hum, chegou às 9h.", L"O carro parou. A Bia chegou às 9h.", L"Os carros pararam. A Bia chegou às 9h.", L"Concordância|Hesitação"},
        {L"As luz da rua apagou de novo. Comprei duas lâmpadas. Guarda na na caixa.", L"As luzes da rua apagaram de novo. Comprei três lâmpadas. Guarda na caixa.",
            L"As luzes da rua apagaram de novo. Comprei duas lâmpadas. Guarda na caixa.", L"Concordância|Concordância|Repetição"},
        // Concordância e repetição em frases diferentes.
        {L"Os menino caiu ontem. Deixa a a porta aberta.", L"Os meninos caíram ontem. Deixa a porta aberta.", L"Os meninos caíram ontem. Deixa a porta aberta.", L"Concordância|Repetição"},
    }));
    // O programa usa as duas camadas: a sugestão que chega ao editor já traz a mudança da segunda, mesmo com a resposta igual ao ditado.
    const auto shown = [](const char* said, const char* answer) {
        Scheduler scheduler([=](Task task, const std::string&, std::stop_token, unsigned, const Audio&) {
            return Response{Failure::none, task.engine == Engine::speech ? said : answer};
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
        return s.current().phase == Phase::editing && s.current().document.highlights().size() == 1 ? s.current().editable : std::string("sem um destaque");
    };
    CHECK(shown("Os copo fica na prateleira da sala. ", "Os copos ficam na estante da sala.") == "Os copos ficam na prateleira da sala. ");
    CHECK(shown("Nós vamos amanhã, não, quinta. ", "Nós vamos amanhã, não, quinta.") == "Nós vamos quinta. ");
    return 0;
}

// Cada mudança do catálogo continua lá, igual, e a segunda camada não encosta nela.
int catalog(const char* pairs, const char* answers) {
    int cases = 0, kept = 0, more = 0;
    for (const auto path : {pairs, answers})
        for (const auto& row : read(path)) {
            CHECK(row.size() >= 2);
            const auto old = review_changes(row[0], row[1]), now = accepted_changes(row[0], row[1]);
            CHECK(!old || now);
            ++cases;
            // Com a resposta recusada, só entra o que não depende dela.
            if (!old) CHECK(!now || !now->empty());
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
        if (low == L"nao") low = L"não";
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
        // "Não não" conta uma vez.
        if (all[i].guarded && !(i && all[i - 1].low == all[i].low)) found.push_back(all[i].low + (all[i].low == L"não" && i + 1 < all.size() && all[i + 1].low == L"," ? L"," : L""));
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
        {L"do Paulo", L"do Paulos"}, {L"50 kg", L"50 kgs"}, {L"mais", L"mas"}, {L"na terça, não, na quinta", L"na quinta"}, {L"três, digo, cinco", L"três"}, {L"dois copos de vidro na mesa, digo, três copos", L"três copos"}, {L"na terça Não. Na quinta", L"na quinta"}, {L"do Paulo às três, não, da Marina", L"da Marina"}, {L"concerto do carro", L"conserto do carro"}, {L"com o Paulo, não, com a Marina", L"com a Marina"}, {L", mais ela", L", mas ela"}, {L"da casa", L"da casa"}, {L"haviam três", L"havia três"}, {L"ou", L""}};
    const std::vector<std::wstring> words{L"não", L"nunca", L"três", L"cinco", L"terça", L"você", L"Marina", L"copos", L"estão", L"foram", L"a", L"e", L",", L".", L"na", L"mais"};
    int accepted = 0, touched = 0, repairs = 0;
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
        CHECK(!old || now);
        if (!now) continue;
        const List known = old ? *old : List{};
        ++accepted;
        std::size_t last = 0;
        List second;
        for (const auto& r : *now) {
            CHECK(r.range.begin >= last && r.range.begin < r.range.end && r.range.end <= text.size() && !r.text.empty());
            CHECK(r.attention == r.reason.starts_with(L"Atenção: "));
            last = r.range.end;
            if (!std::ranges::count(known, r)) second.push_back(r);
        }
        if (second.empty()) continue;
        ++touched;
        std::set<std::wstring> names;
        for (const auto& piece : pieces(text, {})) if (piece.name) names.insert(piece.low);
        const auto result = applied(text, second);
        const auto has = [](const Revision& r, const wchar_t* part) { return r.reason.find(part) != std::wstring::npos; };
        // "Do Paulo do Paulo": sai só a segunda vez, e o que fica é igual ao que saiu.
        const auto twice = [&](const Revision& r) {
            const auto cut = facts(text.substr(r.range.begin, r.range.end - r.range.begin), names), left = facts(r.text, names);
            return has(r, L"epetição") && cut.size() == 2 * left.size() && std::equal(left.begin(), left.end(), cut.begin()) &&
                std::equal(left.begin(), left.end(), std::next(cut.begin(), static_cast<std::ptrdiff_t>(left.size())));
        };
        // Sem as correções faladas e os recomeços, todos os itens protegidos ficam, na mesma ordem.
        List plain;
        for (const auto& r : second)
            if (!has(r, L"orreção falada") && !twice(r) && !(has(r, L"epetição") && text.substr(r.range.begin, r.range.end - r.range.begin).find_first_of(L",.…") != std::wstring::npos)) plain.push_back(r);
        const auto before = facts(text, names), after = facts(applied(text, plain), names);
        bool good = before == after;
        // "Mais" no lugar de "mas" é a única palavra protegida que o som pode trocar.
        if (!good && std::ranges::any_of(plain, [&](const Revision& r) { return has(r, L"palavra parecida"); })) {
            auto x = before, y = after;
            std::erase(x, L"mais");
            std::erase(y, L"mais");
            good = x == y;
        }
        // Uma correção falada só tira: nenhum item protegido novo aparece. O que ela não troca pode ficar depois do pedaço novo.
        for (const auto& r : second) {
            auto cut = facts(text.substr(r.range.begin, r.range.end - r.range.begin), names);
            for (const auto& fact : facts(r.text, names)) {
                if (has(r, L"palavra parecida")) break;
                const auto at = std::find(cut.begin(), cut.end(), fact);
                good = good && at != cut.end();
                if (at != cut.end()) cut.erase(at);
            }
            repairs += has(r, L"orreção falada");
        }
        // Uma vírgula nova nunca vem depois de "não" nem entre as partes de um nome.
        for (const auto& r : second) {
            const auto commas = [](const std::wstring& x) { return std::ranges::count(x, L','); };
            const auto shown = text.substr(r.range.begin, r.range.end - r.range.begin);
            if (commas(r.text) <= commas(shown)) continue;
            const auto a = pieces(text.substr(0, r.range.end), names), b = pieces(text.substr(r.range.end), names);
            good = good && a.back().low != L"não" && !b.empty() && !(a.back().name && b.front().name);
        }
        if (!good) std::fprintf(stderr, "[%s]\n[%s]\n[%s]\n", narrow(text).c_str(), narrow(answer).c_str(), narrow(result).c_str());
        CHECK(good);
    }
    std::printf("10000 respostas, %d válidas, %d com mudança da segunda camada e %d correções faladas\n", accepted, touched, repairs);
    CHECK(accepted > 5000 && touched > 2000 && repairs > 300);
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
    CHECK(marks > 150);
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

// A contagem do ajuste registrada em docs/plans/r0.md, sobre as respostas de R1 ou da prova. medida_ajuste.py separa parciais e erros nas mesmas mudanças.
int adjust(const char* answers, const char* versions, std::size_t cases, int errors, int right_now, int partial) {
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
        old += !clean && good.contains(applied(row[0], review_changes(row[0], row[1]).value_or(List{})));
    }
    std::printf("%d acertos em %d, %d incompletos, %d certos mudados, %d sem mudança, %d recusadas. Catálogo sozinho: %d\n", hits, wrong, incomplete, spoiled, same, refused, old);
    for (const auto& [reason, count] : reasons) std::printf("  %d %s\n", count, reason.empty() ? "espaço" : narrow(reason).c_str());
    CHECK(right.size() == cases && wrong == errors && hits == right_now && incomplete == partial && !spoiled && same + refused == static_cast<int>(cases) - hits - partial);
    return 0;
}
} // namespace

int main(int argc, char** argv) {
    SetConsoleOutputCP(CP_UTF8);
    const std::string_view mode = argc > 1 ? argv[1] : "";
    if (mode == "kinds") return kinds() ? 1 : 0;
    if (mode == "protected") return guard() ? 1 : 0;
    if (mode == "spoken") return spoken() ? 1 : 0;
    if (mode == "phrases" && argc == 3) return phrases(argv[2]) ? 1 : 0;
    if (mode == "split") return separate() ? 1 : 0;
    if (mode == "catalog" && argc == 4) return catalog(argv[2], argv[3]) ? 1 : 0;
    if (mode == "random" && argc == 3) return random(argv[2]) ? 1 : 0;
    if (mode == "restore" && argc == 3) return restore(argv[2]) ? 1 : 0;
    if (mode == "speed") return speed() ? 1 : 0;
    if (mode == "adjust" && argc == 8) return adjust(argv[2], argv[3], std::atoi(argv[4]), std::atoi(argv[5]), std::atoi(argv[6]), std::atoi(argv[7])) ? 1 : 0;
    return 1;
}
