#include "learning.hpp"
#include "letters.hpp"

#include <algorithm>
#include <set>
#include <sstream>

namespace enuncy {
namespace {
using View = std::wstring_view;
constexpr std::size_t ledger_limit = 2000;

bool upper(wchar_t c) { return IsCharUpperW(c) != FALSE; }
bool vowel(wchar_t c) { return View(L"aeiouy").find(c) != View::npos; }
// Minúsculas, sem acento. O ç continua, porque muda o som.
std::wstring plain(View text) {
    std::wstring wide(text.size() * 3 + 1, L'\0');
    wide.resize(text.empty() ? 0 : FoldStringW(MAP_COMPOSITE, text.data(), static_cast<int>(text.size()), wide.data(), static_cast<int>(wide.size())));
    std::wstring out;
    for (const auto c : wide) {
        if (c == 0x327 && !out.empty() && out.back() == L'c') out.back() = L'ç';
        else if (c < 0x300 || c > 0x36F) out += static_cast<wchar_t>(reinterpret_cast<std::uintptr_t>(CharLowerW(reinterpret_cast<LPWSTR>(static_cast<std::uintptr_t>(c)))));
    }
    return out;
}
std::set<std::wstring, std::less<>> listed(View text) {
    std::set<std::wstring, std::less<>> set;
    std::wstringstream in{std::wstring(text)};
    for (std::wstring word; in >> word;) set.insert(plain(word));
    return set;
}
// Trocar uma destas é outra informação, e nunca uma grafia.
const auto& facts() {
    static const auto set = listed(
        L"não nunca jamais nem sem sim nada ninguém nenhum nenhuma sempre com "
        L"zero um uma dois duas três quatro cinco seis meia sete oito nove dez onze doze treze quatorze catorze quinze dezesseis dezessete dezoito dezenove "
        L"vinte trinta quarenta cinquenta sessenta setenta oitenta noventa cem cento duzentos duzentas trezentos trezentas quatrocentos quatrocentas quinhentos quinhentas "
        L"seiscentos seiscentas setecentos setecentas oitocentos oitocentas novecentos novecentas mil milhão milhões bilhão bilhões metade dobro triplo dúzia "
        L"primeiro primeira segundo segunda terceiro terceira quarto quarta quinto quinta sexto sexta sétimo sétima oitavo oitava nono nona décimo décima "
        L"terça sábado domingo segunda-feira terça-feira quarta-feira quinta-feira sexta-feira "
        L"janeiro fevereiro março abril maio junho julho agosto setembro outubro novembro dezembro "
        L"hoje ontem amanhã anteontem agora antes depois cedo tarde manhã noite madrugada meio-dia meia-noite "
        L"real reais dólar dólares euro euros centavo centavos ");
    return set;
}
// Palavras comuns que também são nome, ou que ganham maiúscula em título, cargo e setor. Trocar uma delas em todo texto estragaria os outros usos.
const auto& common() {
    static const auto set = listed(
        // Nomes que são palavras.
        L"clara claro rosa rosas flor flores vitória vitórias aurora luz luzes sol lua estrela estela bela belo linda lindo branca branco preta preto morena moreno "
        L"franco franca justo justa leal feliz pura puro serena sereno amada amado bento benta santo santa santos cruz reis rei rainha leão lobo cordeiro coelho carneiro "
        L"pinto galo falcão águia pomba pires prata ouro ferro ferreira ferreiro machado martelo guerra paz glória graça graças esperança fé consolação conceição "
        L"assunção ascensão anunciação encarnação ressurreição natal páscoa íris jasmim margarida violeta hortência dália camélia magnólia oliveira oliva pereira macieira "
        L"nogueira figueira moreira laranjeira carvalho pinheiro pinho palma palmeira ramos ramo silva selva mata matos campo campos costa praia rocha pedra pedras "
        L"ribeiro ribeira rios rio lago lagoa mar marina marinha maré serra monte montes vale vales vila villa casa castelo torre torres ponte pontes porto portos "
        L"fonte fontes barros barro areia neves neve chagas dias mendes marques duque conde barão príncipe marquês mestre abade monge frade cardoso peixe peixoto "
        L"sardinha camarão teles amaral lima limão melo mel melão salgado salgueiro sales sá brito leite rangel cabral valente bravo forte maior menor velho velha "
        L"novo nova novos novas alegria alma anjo ângelo angélica celeste vera verão primavera pilar socorro dores remédios penha guia piedade "
        L"lira viola pérola jade rubi esmeralda ágata cristal safira diana ariel gaia ísis juno vênus marte júpiter mercúrio saturno terra "
        // Setores, cargos, documentos e lugares.
        L"secretaria secretária secretário diretoria diretora diretor gerência gerente presidência presidente vice coordenação coordenador coordenadora chefia chefe "
        L"supervisão supervisor supervisora administração administrador recepção recepcionista portaria porteiro financeiro financeira contabilidade contador contadora "
        L"jurídico jurídica comercial vendas compras marketing suporte atendimento atendente logística produção qualidade engenharia engenheiro engenheira tecnologia "
        L"informática sistemas sistema projeto projetos programa programas plano planos equipe time grupo setor área departamento divisão seção sessão cessão unidade "
        L"filial matriz sede loja empresa companhia associação sindicato cooperativa federação confederação conselho concelho comissão comitê câmara senado assembleia "
        L"ministério ministro ministra governo governador prefeitura prefeito prefeita estado estados município cidade bairro país países nação república tribunal juiz "
        L"juíza justiça vara fórum promotor promotora procurador procuradora defensoria advogado advogada polícia delegacia delegado delegada bombeiros exército aeronáutica "
        L"escola colégio faculdade universidade instituto centro academia biblioteca museu teatro cinema igreja paróquia capela hospital clínica posto farmácia laboratório "
        L"hotel pousada restaurante padaria mercado supermercado shopping banco agência caixa correio correios aeroporto rodoviária estação terminal "
        L"rua avenida travessa alameda praça rodovia estrada viela largo edifício prédio bloco torre apartamento sala andar térreo garagem condomínio residencial jardim parque bosque "
        L"contrato anexo anexos termo termos aditivo cláusula parágrafo artigo inciso lei decreto portaria resolução ofício ata edital licitação processo petição sentença "
        L"acordo proposta orçamento pedido nota fatura boleto recibo relatório laudo parecer certidão certificado declaração procuração atestado formulário cadastro ficha "
        L"manual guia tabela planilha gráfico figura imagem capítulo título introdução conclusão resumo índice sumário referência referências apêndice glossário "
        L"assunto objetivo prazo data valor total subtotal desconto multa juros imposto taxa tarifa conta contas pagamento cobrança saldo crédito débito "
        L"senhor senhora senhorita dona dom doutor doutora professor professora mestre mestra padre pastor irmão irmã pai mãe filho filha tio tia avô avó primo prima neto neta "
        L"cliente clientes fornecedor fornecedores funcionário funcionária colaborador colaboradora sócio sócia dono parceiro parceira aluno aluna paciente médico médica "
        L"enfermeiro enfermeira dentista psicólogo psicóloga arquiteto arquiteta analista técnico técnica assistente auxiliar estagiário estagiária consultor consultora vendedor vendedora "
        L"deus nossa nosso senhor virgem espírito céu inferno bíblia evangelho papa bispo "
        L"português portuguesa inglês inglesa espanhol espanhola francês francesa italiano italiana alemão alemã brasileiro brasileira japonês chinês russo grego latim "
        L"norte sul leste oeste nordeste noroeste sudeste sudoeste oriente ocidente "
        L"história geografia matemática física química biologia filosofia sociologia direito medicina enfermagem economia arte artes música literatura gramática redação "
        L"reunião reuniões encontro evento congresso seminário palestra curso aula aulas prova exame teste festa casamento aniversário formatura jantar almoço "
        L"internet site página arquivo pasta documento documentos texto mensagem email e-mail telefone celular computador tela teclado mouse aplicativo "
        // Palavras de uso geral, muito trocadas por outra de som igual.
        L"mas mais más mal mau traz trás está esta estar este isto isso essa esse aquela aquele há a à ah ao aos as às o os e é ou em por pôr para pra pelo pela que quê porque porquê "
        L"onde aonde quando como quanto quem qual cujo se si sob sobre só sós já lá cá aqui aí ali até também tão muito muita muitos muitas pouco pouca todo toda tudo cada "
        L"eu tu ele ela nós vós eles elas você vocês meu minha seu sua dele dela me te lhe nos vos num numa desse dessa deste desta nele nela "
        L"ser estar ter haver ir vir ver vê vem veem têm tem vou vai vão foi fui era são sou seja for fora fazer faz fez feito dizer diz disse dar dá deu dado pode pôde poder "
        L"quer quis querer sabe saber soube deve dever devia ficar fica ficou chegar chega chegou mandar manda mandou passar passa passou "
        L"gira girar tira vira para pára pára leva traga pega pede peça fala fale liga ligue compra comprar vende vender paga pagar abre abrir fecha fechar "
        L"acento assento censo senso conserto concerto cumprimento comprimento cela sela cesta sesta cervo cervos servo servos caçar cassar coser cozer cheque xeque tacha tachar taxar "
        L"mandado mandato descrição discrição eminente iminente emigrar imigrar flagrante fragrante fragrância infringir infligir ratificar retificar tráfego tráfico "
        L"eminência iminência absolver absorver deferir diferir estrato extrato espiar expiar esperto experto incipiente insipiente intenção intensão paço passo russo ruço viagem viajem "
        L"bom boa bem melhor pior grande pequeno pequena alto alta baixo baixa longo longa curto curta cheio vazio aberto fechado certo certa errado errada "
        L"mundo vida morte amor ódio verdade mentira tempo hora horas minuto dia dias semana mês meses ano anos coisa coisas gente pessoa pessoas homem mulher criança menino menina "
        L"água fogo ar vento chuva céu árvore planta animal cachorro gato cavalo boi vaca porco galinha peixe pão café leite açúcar sal arroz feijão carne fruta verdura vinho cerveja "
        L"carro moto ônibus trem avião navio barco bicicleta caminhão chave porta janela mesa cadeira cama sofá parede chão teto quarto cozinha banheiro ");
    return set;
}
bool has(const std::set<std::wstring, std::less<>>& set, View word) { return set.contains(plain(word)); }

std::size_t apart(View a, View b) {
    std::vector<std::size_t> row(b.size() + 1);
    for (std::size_t j = 0; j <= b.size(); ++j) row[j] = j;
    for (std::size_t i = 1; i <= a.size(); ++i) {
        auto corner = std::exchange(row[0], i);
        for (std::size_t j = 1; j <= b.size(); ++j) corner = std::exchange(row[j], std::min({row[j] + 1, row[j - 1] + 1, corner + (a[i - 1] != b[j - 1])}));
    }
    return row.back();
}
bool close(View a, View b) {
    const auto longest = std::max(a.size(), b.size());
    return longest > 1 && apart(a, b) <= std::max<std::size_t>(1, (longest + 1) / 3);
}
// Masculino por feminino, ou o contrário.
bool regendered(View a, View b) {
    auto x = plain(a), y = plain(b);
    if (x.ends_with(L's') && y.ends_with(L's')) x.pop_back(), y.pop_back();
    if (x.size() > y.size()) std::swap(x, y);
    if (x.size() + 1 == y.size()) return y.back() == L'a' && y.starts_with(x);
    return x.size() == y.size() && x.size() > 2 && x != y && View(x).substr(0, x.size() - 1) == View(y).substr(0, y.size() - 1) &&
        View(L"ao").find(x.back()) != View::npos && View(L"ao").find(y.back()) != View::npos;
}
// Começo do texto, de uma linha, de uma frase ou de uma fala. Ali a maiúscula não diz nada.
bool opening(View text, std::size_t at) {
    while (at && !is_word(text[at - 1])) {
        if (View(L"\n.!?\u2026:\"\u201C\u00AB").find(text[at - 1]) != View::npos) return true;
        --at;
    }
    return !at;
}
// Dentro de um endereço ou de um caminho.
bool addressed(View text, Range range) {
    constexpr View glue = L"@#\\/&_";
    const auto odd = [&](std::size_t at, bool before) {
        if (glue.find(text[at]) != View::npos) return true;
        return text[at] == L'.' && (before ? at && is_word(text[at - 1]) : at + 1 < text.size() && is_word(text[at + 1]));
    };
    return (range.begin && odd(range.begin - 1, true)) || (range.end < text.size() && odd(range.end, false));
}
} // namespace

std::wstring sound_of(View word) {
    std::wstring in;
    for (const auto c : plain(word)) if (is_word(c)) in += c;
    std::wstring out;
    const auto at = [&](std::size_t i) { return i < in.size() ? in[i] : L'\0'; };
    // Estefany e Stephany começam igual.
    if (at(0) == L's' && at(1) && !vowel(at(1)) && at(1) != L'h') in.insert(0, 1, L'e');
    for (std::size_t i = 0; i < in.size(); ++i) {
        const auto c = in[i], next = at(i + 1);
        const auto soft = [](wchar_t n) { return n == L'e' || n == L'i' || n == L'y'; };
        const bool edge = i + 1 == in.size() || (i + 2 == in.size() && next == L's');
        if (c == next && c != L's') continue;
        switch (c) {
        case L'h': break;
        case L'y': out += L'i'; break;
        case L'w': out += i + 1 < in.size() ? L'v' : L'u'; break;
        case L'u': out += !i && vowel(next) ? L'v' : L'u'; break;
        case L'p': if (next == L'h') out += L'f'; else out += L'p'; break;
        case L'k': out += L'k'; break;
        case L'q': out += L'k'; if (next == L'u') ++i; break;
        case L'ç': out += L's'; break;
        case L'c':
            if (next == L'h' && at(i + 2) != L'r') out += L'x', ++i;
            else if (next == L'h' || next == L'k') out += L'k', ++i;
            else if (next == L't' || next == L'q') break;
            else out += soft(next) ? L's' : L'k';
            break;
        case L's':
            if (next == L'h') out += L'x', ++i;
            else if (next == L's' || (next == L'c' && soft(at(i + 2)))) out += L's', ++i;
            else out += i && vowel(at(i - 1)) && vowel(next) ? L'z' : L's';
            break;
        case L'z': out += edge && i + 1 == in.size() ? L's' : L'z'; break;
        case L'g':
            if (soft(next)) out += L'j';
            else { out += L'g'; if (next == L'u' && soft(at(i + 2))) ++i; }
            break;
        case L'm': out += edge || (next && !vowel(next) && next != L'h') ? L'n' : L'm'; break;
        case L'l': out += edge || (next && !vowel(next) && next != L'h') ? L'u' : L'l'; break;
        case L'e':
            // Teixeira e Texeira soam igual.
            if (next == L'i' && (at(i + 2) == L'x' || at(i + 2) == L'j' || at(i + 2) == L'r')) out += L'e', ++i;
            else out += edge || next == L'a' || next == L'o' ? L'i' : L'e';
            break;
        case L'o': out += edge ? L'u' : L'o'; break;
        default: out += c;
        }
    }
    return out;
}

Verdict judge(View text, const Correction& one) {
    const View said = one.said, fixed = one.fixed;
    if (said == fixed || said.size() > term_letters || fixed.size() > term_letters) return Verdict::none;
    if (std::ranges::any_of(one.said + one.fixed, [](wchar_t c) { return c == L'_' || (c != L'-' && c != L'\'' && c != L'\u2019' && !IsCharAlphaW(c)); })) return Verdict::none;
    if (has(facts(), said) || has(facts(), fixed) || addressed(text, one.range)) return Verdict::none;
    const bool first = opening(text, one.range.begin), proper = upper(said.front()) && upper(fixed.front());
    const auto capitals = std::ranges::count_if(fixed, upper);
    const bool shouted = capitals > 1 && std::ranges::none_of(fixed, [](wchar_t c) { return IsCharLowerW(c); });
    const bool usual = has(common(), said) || has(common(), fixed);
    if (word_key(said) == word_key(fixed)) {
        // Só maiúsculas mudaram. No começo da frase, ou para minúsculas, é pontuação.
        if (capitals < 2) return first || !capitals || upper(said.front()) ? Verdict::none : Verdict::ask;
        return !usual && (shouted ? proper && !first : true) ? Verdict::learn : Verdict::ask;
    }
    if (regendered(said, fixed)) return Verdict::none;
    const auto a = sound_of(said), b = sound_of(fixed);
    if (a == b && !usual && proper && !first) return Verdict::learn;
    if (a == b || close(a, b) || close(plain(said), plain(fixed))) return Verdict::ask;
    return Verdict::none;
}

// ---------- dicionário ----------

Admitted admit(Words& list, const Pair& pair, int day) {
    const auto key = word_key(pair.said);
    const bool same = key == word_key(pair.fixed);
    if (const auto at = list.find(pair.fixed)) {
        auto next = list.list()[*at];
        if (same || next.spelling != pair.fixed || next.paused || !next.program.empty() || std::ranges::any_of(next.heard, [&](const auto& h) { return word_key(h) == key; })) return Admitted::no;
        next.heard.push_back(pair.said);
        return list.put(at, std::move(next)) == Words::Flaw::none ? Admitted::variant : Admitted::no;
    }
    Term term{.spelling = pair.fixed, .learned = std::max(day, 1)};
    if (!same) term.heard = {pair.said};
    return list.put({}, std::move(term)) == Words::Flaw::none ? Admitted::term : Admitted::no;
}
bool expel(Words& list, const Pair& pair, bool whole) {
    const auto at = list.find(pair.fixed);
    if (!at || list.list()[*at].spelling != pair.fixed) return false;
    auto next = list.list()[*at];
    const auto key = word_key(pair.said);
    const auto heard = std::ranges::find_if(next.heard, [&](const auto& h) { return word_key(h) == key; });
    const bool same = key == word_key(pair.fixed);
    if (!same && heard == next.heard.end()) return false;
    // A pessoa pode ter posto outras variantes nele depois. Então ele fica.
    if (whole && next.heard.size() == (same ? 0u : 1u)) {
        list.remove(*at);
        return true;
    }
    if (same) {
        if (next.paused) return false;
        next.paused = true;
    } else next.heard.erase(heard);
    return list.put(at, std::move(next)) == Words::Flaw::none;
}
bool readmit(Words& list, const Pair& pair) {
    const auto at = list.find(pair.fixed);
    if (!at || list.list()[*at].spelling != pair.fixed) return false;
    auto next = list.list()[*at];
    if (word_key(pair.said) == word_key(pair.fixed)) next.paused = false;
    else next.heard.push_back(pair.said);
    return next != list.list()[*at] && list.put(at, std::move(next)) == Words::Flaw::none;
}

// ---------- contagem ----------

Ledger::Ledger(const std::vector<Stowed>& list) {
    for (const auto& one : list) {
        std::vector<std::wstring> parts{L""};
        for (const auto c : one.text) if (c == L'\t') parts.emplace_back(); else parts.back() += c;
        if (parts.size() != 4 || parts[0].size() != 1 || parts[2].empty() || parts[3].empty()) continue;
        const auto what = static_cast<What>(parts[0].front());
        if (what != What::corrected && what != What::restored && what != What::refused) continue;
        const auto times = std::wcstoul(parts[1].c_str(), nullptr, 10);
        Pair pair{parts[2], parts[3]};
        if (find(what, pair) == items_.end()) items_.push_back({what, std::move(pair), static_cast<unsigned>(std::clamp(times, 1ul, 1000ul)), one.id, one.count});
    }
}
std::vector<Stowed> Ledger::list() const {
    std::vector<Stowed> list;
    for (const auto& one : items_) list.push_back({one.id, one.day, std::wstring(1, static_cast<wchar_t>(one.what)) + L'\t' + std::to_wstring(one.times) + L'\t' + one.pair.said + L'\t' + one.pair.fixed});
    return list;
}
std::vector<Ledger::Item>::iterator Ledger::find(What what, const Pair& pair) {
    const auto key = word_key(pair.said);
    return std::ranges::find_if(items_, [&](const Item& i) { return i.what == what && i.pair.fixed == pair.fixed && word_key(i.pair.said) == key; });
}
unsigned Ledger::add(What what, const Pair& pair, Id today) {
    auto it = find(what, pair);
    if (it == items_.end()) {
        // Cheio, sai o mais antigo.
        if (items_.size() >= ledger_limit) items_.erase(std::ranges::min_element(items_, {}, &Item::day));
        items_.push_back({what, pair, 0, fresh_id(), today});
        it = std::prev(items_.end());
    }
    it->day = today;
    return ++it->times;
}
void Ledger::refuse(const Pair& pair, Id today) {
    forget(What::corrected, pair);
    if (!refused(pair)) add(What::refused, pair, today);
}
bool Ledger::refused(const Pair& pair) const { return const_cast<Ledger*>(this)->find(What::refused, pair) != items_.end(); }
void Ledger::forget(What what, const Pair& pair) { if (const auto it = find(what, pair); it != items_.end()) items_.erase(it); }
bool Ledger::expire(Id today) { return std::erase_if(items_, [&](const Item& i) { return i.what != What::refused && today >= i.day + count_term; }) > 0; }
} // namespace enuncy
