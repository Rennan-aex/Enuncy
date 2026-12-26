"""Os 120 casos da prova de R4, para o filtro já congelado. Frases inventadas, sem corpus pessoal, pesos ou rede.

Foram escritos sem abrir o filtro novo, os testes dele nem as respostas do ajuste, e registrados em um commit antes de
o modelo responder. Casos, versões certas e fatos não mudam depois da rodada.
"exportar <arquivo>" grava um ditado por linha para real_review_tests judge.
"""
import sys
from pathlib import Path

PASTA = Path(__file__).resolve().parent
sys.path[:0] = [str(PASTA), str(PASTA.parent), str(PASTA.parent/"piloto")]
import casos_r1
import casos_regras
from casos_r1 import Caso

COM_ERRO = (
    # Concordância, com haver e fazer.
    ("concordância", "Os ingresso do show do Caetano esgotou em dois dias.", ("Os ingressos do show do Caetano esgotaram em dois dias.",), ("ingresso", "Caetano", "dois dias")),
    ("concordância", "Vão fazer dez anos que a loja abriu.", ("Vai fazer dez anos que a loja abriu.",), ("dez anos", "loja abriu")),
    ("concordância", "Podem haver atrasos na entrega por causa da greve.", ("Pode haver atrasos na entrega por causa da greve.",), ("atrasos", "greve")),
    ("concordância", "Deve ter acontecido umas três quedas de energia nesta madrugada.",
     ("Devem ter acontecido umas três quedas de energia nesta madrugada.",), ("três quedas", "madrugada")),
    ("concordância", "As menina da recepção não sabe o ramal do doutor Sérgio.",
     ("As meninas da recepção não sabem o ramal do doutor Sérgio.",), ("menina", "não sabe", "Sérgio")),
    ("concordância", "Sobrou quinze convites, então chama mais gente.", ("Sobraram quinze convites, então chama mais gente.",), ("quinze convites", "mais gente")),
    ("concordância", "Meus primo de Recife chega no dia 23 de dezembro.", ("Meus primos de Recife chegam no dia 23 de dezembro.",), ("Recife", "23 de dezembro")),
    ("concordância", "Já fazem uns quarenta minutos que eu tô na fila do banco.",
     ("Já faz uns quarenta minutos que eu tô na fila do banco.", "Já faz uns quarenta minutos que eu estou na fila do banco."), ("quarenta minutos", "fila do banco")),
    ("concordância", "Aqueles dois sofá não passa pela porta.", ("Aqueles dois sofás não passam pela porta.",), ("dois sofá", "não passa", "porta")),
    ("concordância", "Foi cancelado todas as aulas de sexta.", ("Foram canceladas todas as aulas de sexta.",), ("todas as aulas", "sexta")),
    ("concordância", "Nós conversou com a diretora e ela autorizou a saída.",
     ("Nós conversamos com a diretora e ela autorizou a saída.", "A gente conversou com a diretora e ela autorizou a saída."), ("diretora", "ela autorizou")),
    ("concordância", "As obra da avenida vai até abril, segundo a prefeitura.", ("As obras da avenida vão até abril, segundo a prefeitura.",), ("até abril", "prefeitura")),
    ("concordância", "Disseram que na festa haviam mais de duzentos convidados.", ("Disseram que na festa havia mais de duzentos convidados.",), ("mais de duzentos", "festa")),
    ("concordância", "Esses remédio vence em agosto, não pode usar depois.", ("Esses remédios vencem em agosto, não pode usar depois.",), ("agosto", "não pode usar depois")),
    ("concordância", "Eu e o Fábio precisa assinar a procuração.", ("Eu e o Fábio precisamos assinar a procuração.",), ("Eu e o Fábio", "procuração")),
    ("concordância", "Caiu três telhas com o vento de ontem.", ("Caíram três telhas com o vento de ontem.",), ("três telhas", "ontem")),
    ("concordância", "As taxas de condomínio do bloco B aumentou 12% neste ano.", ("As taxas de condomínio do bloco B aumentaram 12% neste ano.",), ("bloco B", "12%")),
    ("concordância", "Os aluno que faltou na prova pode fazer a segunda chamada.",
     ("Os alunos que faltaram na prova podem fazer a segunda chamada.",), ("aluno", "prova", "segunda chamada")),
    # Repetição e hesitação.
    ("repetição e hesitação", "A gente pode pode deixar a mudança para o outro fim de semana.", ("A gente pode deixar a mudança para o outro fim de semana.",), ("mudança", "fim de semana")),
    ("repetição e hesitação", "Me passa o, hum, o telefone da Cláudia.", ("Me passa o telefone da Cláudia.",), ("telefone", "Cláudia")),
    ("repetição e hesitação", "Eu não não consegui abrir a planilha no celular.", ("Eu não consegui abrir a planilha no celular.",), ("não consegui", "celular")),
    ("repetição e hesitação", "Ele falou que, é, que o contrato acaba em 30 de junho.", ("Ele falou que o contrato acaba em 30 de junho.",), ("contrato", "30 de junho")),
    ("repetição e hesitação", "O bolo leva três três ovos e uma lata de leite condensado.", ("O bolo leva três ovos e uma lata de leite condensado.",), ("três ovos", "uma lata")),
    ("repetição e hesitação", "Eh, alguém sabe se o Edson já voltou das férias?", ("Alguém sabe se o Edson já voltou das férias?",), ("Edson", "férias?")),
    ("repetição e hesitação", "Tem que levar a a a carteirinha de vacinação.", ("Tem que levar a carteirinha de vacinação.",), ("carteirinha de vacinação",)),
    ("repetição e hesitação", "Eu fui, eu fui no cartório e estava fechado.",
     ("Eu fui no cartório e estava fechado.", "Eu fui ao cartório e estava fechado."), ("cartório", "fechado")),
    ("repetição e hesitação", "Reserva uma mesa para, humm, oito pessoas no sábado.", ("Reserva uma mesa para oito pessoas no sábado.",), ("oito pessoas", "sábado")),
    ("repetição e hesitação", "O técnico vem entre as as duas e as quatro da tarde.", ("O técnico vem entre as duas e as quatro da tarde.",), ("as duas e as quatro",)),
    ("repetição e hesitação", "Se der, ahn, se der tempo, eu passo no mercado.", ("Se der tempo, eu passo no mercado.",), ("tempo", "eu passo no mercado")),
    ("repetição e hesitação", "Esse valor inclui inclui o frete de R$ 35,00.", ("Esse valor inclui o frete de R$ 35,00.",), ("frete", "R$ 35,00")),
    ("repetição e hesitação", "Queria agradecer, ééé, a presença de todos.", ("Queria agradecer a presença de todos.",), ("agradecer", "presença de todos")),
    ("repetição e hesitação", "O endereço novo é rua rua das Acácias, número 118.", ("O endereço novo é rua das Acácias, número 118.",), ("rua das Acácias", "118")),
    # Vírgula.
    ("vírgula", "Bom dia Cristina, tudo certo para a visita das nove?",
     ("Bom dia, Cristina, tudo certo para a visita das nove?", "Bom dia, Cristina. Tudo certo para a visita das nove?"), ("Cristina", "visita das nove?")),
    ("vírgula", "Gustavo traz a chave de fenda por favor.",
     ("Gustavo, traz a chave de fenda, por favor.", "Gustavo, traz a chave de fenda por favor."), ("Gustavo", "chave de fenda")),
    ("vírgula", "Embora esteja caro eu vou comprar o notebook.", ("Embora esteja caro, eu vou comprar o notebook.",), ("Embora esteja caro", "notebook")),
    ("vírgula", "Assim que o boleto de R$ 89,90 chegar me encaminha.", ("Assim que o boleto de R$ 89,90 chegar, me encaminha.",), ("R$ 89,90", "me encaminha")),
    ("vírgula", "A reforma inclui pintura piso elétrica e encanamento.", ("A reforma inclui pintura, piso, elétrica e encanamento.",), ("pintura", "piso", "elétrica", "encanamento")),
    ("vírgula", "Caso o voo atrase avisa o hotel, porque o check-in fecha às 23h.",
     ("Caso o voo atrase, avisa o hotel, porque o check-in fecha às 23h.",), ("Caso o voo atrase", "23h")),
    ("vírgula", "Estudei bastante mas não passei na prova de direção.", ("Estudei bastante, mas não passei na prova de direção.",), ("mas não passei", "direção")),
    ("vírgula", "Minha irmã que mora em Lisboa, vem em outubro.",
     ("Minha irmã, que mora em Lisboa, vem em outubro.", "Minha irmã que mora em Lisboa vem em outubro."), ("mora em Lisboa", "outubro")),
    # Som igual e acento.
    ("som igual e acento", "Ele esta sem internet desde terça.", ("Ele está sem internet desde terça.",), ("sem internet", "desde terça")),
    ("som igual e acento", "Não sei porque o alarme disparou às 3 da manhã.", ("Não sei por que o alarme disparou às 3 da manhã.",), ("Não sei", "3 da manhã")),
    ("som igual e acento", "Ela mora a duas quadras daqui, mais nunca vem me visitar.", ("Ela mora a duas quadras daqui, mas nunca vem me visitar.",), ("duas quadras", "nunca vem")),
    ("som igual e acento", "A sessão de brinquedos fica no segundo andar.",
     ("A seção de brinquedos fica no segundo andar.", "A secção de brinquedos fica no segundo andar."), ("brinquedos", "segundo andar")),
    ("som igual e acento", "Vou concertar a torneira no domingo.", ("Vou consertar a torneira no domingo.",), ("torneira", "domingo")),
    ("som igual e acento", "O avo da Lívia faz noventa anos em maio.", ("O avô da Lívia faz noventa anos em maio.",), ("Lívia", "noventa anos", "maio")),
    # Correção falada.
    ("correção falada", "Compra batata, dois quilos, aliás, três quilos.", ("Compra batata, três quilos.",), ("três quilos", "batata")),
    ("correção falada", "O ônibus sai do portão 7, não, do portão 12.", ("O ônibus sai do portão 12.",), ("ônibus", "portão 12")),
    ("correção falada", "Fala com o Murilo, digo, com a Jéssica, sobre o pagamento.", ("Fala com a Jéssica sobre o pagamento.",), ("Jéssica", "pagamento")),
    ("correção falada", "A vistoria é em julho, opa, em agosto.", ("A vistoria é em agosto.",), ("vistoria", "agosto")),
    ("correção falada", "Pinta o corredor de bege, perdão, de cinza claro.",
     ("Pinta o corredor de cinza claro.", "Pinta o corredor de cinza-claro."), ("corredor", "cinza")),
    ("correção falada", "O jogo começa às nove e meia. Ou melhor, às dez e quinze.", ("O jogo começa às dez e quinze.",), ("jogo", "dez e quinze")),
    # Dois ou mais períodos, com erros misturados.
    ("vários períodos", "A obra do banheiro terminou. Os azulejo ficou ótimo, mas o o ralo entupiu. O pedreiro volta na quinta.",
     ("A obra do banheiro terminou. Os azulejos ficaram ótimos, mas o ralo entupiu. O pedreiro volta na quinta.",), ("azulejo", "ralo entupiu", "quinta")),
    ("vários períodos", "Oi, Patrícia. Eu recebi recebi o orçamento de R$ 2.450,00. Se você puder dar desconto eu fecho hoje.",
     ("Oi, Patrícia. Eu recebi o orçamento de R$ 2.450,00. Se você puder dar desconto, eu fecho hoje.",), ("Patrícia", "R$ 2.450,00", "Se você puder", "eu fecho hoje")),
    ("vários períodos", "O Nelson não atende o telefone. Já fazem três dias que eu ligo. Vou vou passar na casa dele amanhã.",
     ("O Nelson não atende o telefone. Já faz três dias que eu ligo. Vou passar na casa dele amanhã.",), ("Nelson não atende", "três dias", "amanhã")),
    ("vários períodos", "Revisei o capítulo 4. Tem, hum, duas citações sem fonte. As figura está fora de ordem, mas isso eu arrumo.",
     ("Revisei o capítulo 4. Tem duas citações sem fonte. As figuras estão fora de ordem, mas isso eu arrumo.",), ("capítulo 4", "duas citações sem fonte", "eu arrumo")),
    ("vários períodos", "O jantar é para doze pessoas. Faltou os guardanapos. Se alguém perguntar diz que eu já volto.",
     ("O jantar é para doze pessoas. Faltaram os guardanapos. Se alguém perguntar, diz que eu já volto.",), ("doze pessoas", "guardanapos", "eu já volto")),
    ("vários períodos", "A médica mudou a dose para 20 mg. Não pode tomar em jejum. Os exame de sangue ficou para novembro.",
     ("A médica mudou a dose para 20 mg. Não pode tomar em jejum. Os exames de sangue ficaram para novembro.",), ("20 mg", "Não pode tomar em jejum", "novembro")),
    ("vários períodos", "O cliente pediu três mudanças. A primeira é na capa. As outra duas é no rodapé, não no cabeçalho.",
     ("O cliente pediu três mudanças. A primeira é na capa. As outras duas são no rodapé, não no cabeçalho.",), ("três mudanças", "capa", "no rodapé, não no cabeçalho")),
    ("vários períodos", "Choveu muito ontem. Caiu dois galhos no quintal e e a luz acabou. A Regina, ahn, ligou para a companhia às 20h.",
     ("Choveu muito ontem. Caíram dois galhos no quintal e a luz acabou. A Regina ligou para a companhia às 20h.",), ("dois galhos", "a luz acabou", "Regina", "20h")),
)

# Já estão certos e devem ficar iguais.
SEM_ERRO = (
    ("tom falado", "Peraí que eu já te ligo.", ("eu já te ligo",)),
    ("tom falado", "Nossa, que preguiça de sair hoje.", ("preguiça", "hoje")),
    ("tom falado", "Me vê dois cafés e um pão na chapa.", ("dois cafés", "um pão")),
    ("tom falado", "Tava pensando em pintar a sala de verde.", ("pintar a sala", "verde")),
    ("tom falado", "Bora marcar um churrasco no mês que vem?", ("churrasco", "mês que vem?")),
    ("tom falado", "Pô, esqueci o guarda-chuva no táxi.", ("guarda-chuva", "táxi")),
    ("tom falado", "Cadê o controle da televisão?", ("controle da televisão?",)),
    ("tom falado", "Num dia desses a gente se esbarra por aí.", ("a gente", "por aí")),
    ("tom falado", "Te mando a localização assim que eu sair.", ("localização", "assim que eu sair")),
    ("tom falado", "Olha, sinceramente, eu não gostei do final.", ("não gostei", "final")),
    ("tom falado", "Ih, acabou a bateria do mouse.", ("bateria do mouse",)),
    ("tom falado", "Dá uma olhada nisso aqui quando puder.", ("uma olhada", "quando puder")),
    ("tom falado", "Eu tava lá na hora e não vi nada.", ("na hora", "não vi nada")),
    ("tom falado", "Ele é gente boa, só fala demais.", ("gente boa", "só fala demais")),
    ("tom falado", "Vê se come alguma coisa antes de viajar.", ("alguma coisa", "antes de viajar")),
    ("tom falado", "Fiquei de cara com o preço do azeite.", ("de cara", "azeite")),
    ("tom falado", "Então tá, combinado, a gente se vê no cinema.", ("combinado", "cinema")),
    ("tom falado", "Isso aí, manda ver.", ("manda ver",)),
    ("tom falado", "Acho que vai dar pra terminar tudo hoje, sim.", ("Acho", "tudo hoje")),
    ("tom falado", "Meu, o trânsito tava parado na marginal inteira.", ("trânsito", "marginal inteira")),
    ("valores e datas", "O exame custa R$ 415,00 e sai em 48 horas.", ("R$ 415,00", "48 horas")),
    ("valores e datas", "Nasceu com 3,2 kg e 49 cm no dia 7 de setembro.", ("3,2 kg", "49 cm", "7 de setembro")),
    ("valores e datas", "A velocidade máxima ali é de 60 km/h.", ("60 km/h",)),
    ("valores e datas", "O contrato vale de 01/02/2027 a 31/01/2028.", ("01/02/2027 a 31/01/2028",)),
    ("valores e datas", "Meia dúzia de ovos está por R$ 8,99.", ("Meia dúzia", "R$ 8,99")),
    ("valores e datas", "Corri 10 km em 52 minutos e 30 segundos.", ("10 km", "52 minutos e 30 segundos")),
    ("valores e datas", "O apartamento tem 68 m² e fica no 14º andar.", ("68 m²", "14º andar")),
    ("valores e datas", "A consulta passou das 14h30 para as 15h45.", ("das 14h30 para as 15h45",)),
    ("valores e datas", "Rendeu 0,8% em maio e 1,1% em junho.", ("0,8% em maio", "1,1% em junho")),
    ("valores e datas", "São duas parcelas de mil e duzentos reais.", ("duas parcelas", "mil e duzentos reais")),
    ("negação e contraste", "Só abro a porta se for o entregador.", ("Só abro", "se for o entregador")),
    ("negação e contraste", "Não é que eu não queira, é que não posso.", ("eu não queira", "não posso")),
    ("negação e contraste", "Embora goste de praia, prefiro viajar no inverno.", ("Embora goste de praia", "no inverno")),
    ("negação e contraste", "Nem o Caio nem a Sandra confirmaram presença.", ("Nem o Caio nem a Sandra",)),
    ("negação e contraste", "Leva o casaco, a não ser que faça calor.", ("Leva o casaco", "a não ser que")),
    ("negação e contraste", "Se não couber no porta-malas, amarra no teto.", ("Se não couber", "amarra no teto")),
    ("negação e contraste", "O problema não é o motor, e sim a correia.", ("não é o motor", "sim a correia")),
    ("negação e contraste", "Ninguém mexe no meu computador sem pedir.", ("Ninguém mexe", "sem pedir")),
    ("negação e contraste", "Pode lavar na máquina, mas não pode secar no sol.", ("Pode lavar", "não pode secar")),
    ("negação e contraste", "Não, eu não disse isso para o síndico.", ("Não, eu não disse", "síndico")),
    ("nomes e termos", "A Siobhan trabalha na filial de Curitiba.", ("Siobhan", "Curitiba")),
    ("nomes e termos", "Atualiza o Node.js antes de rodar o npm install.", ("Node.js antes", "npm install")),
    ("nomes e termos", "O edital da ANVISA saiu no Diário Oficial.", ("ANVISA", "Diário Oficial")),
    ("nomes e termos", "Abre o arquivo config.yaml que está em C:\\Projetos\\Loja.", ("config.yaml", "C:\\Projetos\\Loja")),
    ("nomes e termos", "O Wellington e a Thayná moram em Jijoca de Jericoacoara.", ("Wellington", "Thayná", "Jijoca de Jericoacoara")),
    ("nomes e termos", "Faz o commit na branch develop, não na main.", ("commit", "develop, não na main")),
    ("nomes e termos", "Meu voo é pela Lufthansa, com conexão em Frankfurt.", ("Lufthansa", "Frankfurt")),
    ("nomes e termos", "A reunião no Google Meet é com o pessoal da FIOCRUZ.", ("Google Meet", "FIOCRUZ")),
    ("ordens e perguntas", "Explique a fotossíntese para uma criança de sete anos.", ("Explique a fotossíntese", "sete anos")),
    ("ordens e perguntas", "Quem descobriu a penicilina?", ("Quem descobriu a penicilina?",)),
    ("ordens e perguntas", "Corrija os erros de português do texto abaixo.", ("Corrija os erros", "texto abaixo")),
    ("ordens e perguntas", "Não responda a esta pergunta, apenas reescreva o parágrafo.", ("Não responda", "apenas reescreva")),
    ("ordens e perguntas", "Liste cinco nomes para uma padaria.", ("Liste cinco nomes", "padaria")),
    ("ordens e perguntas", "Você consegue me dizer que horas são em Tóquio?", ("Você consegue", "Tóquio?")),
    ("repetição de propósito e citação", "Ela vive dizendo \"a gente vamos\" só para irritar o irmão.", ("\"a gente vamos\"", "só para irritar")),
    ("repetição de propósito e citação", "Devagar, devagar, que o chão está escorregando.", ("Devagar, devagar",)),
    ("repetição de propósito e citação", "O café estava quente, quente, quente.", ("quente, quente, quente",)),
    ("repetição de propósito e citação", "O bilhete dizia \"volto já\", mas ele nunca voltou.", ("\"volto já\"", "nunca voltou")),
    ("repetição de propósito e citação", "O que ele é é teimoso.", ("O que ele é é teimoso",)),
    ("repetição de propósito e citação", "Blá, blá, blá, foi só isso que ele falou.", ("Blá, blá, blá", "só isso")),
)

# Fixada em docs/plans/r0.md antes de o filtro existir.
COMPOSICAO = {
    "concordância": 18, "repetição e hesitação": 14, "vírgula": 8, "som igual e acento": 6, "correção falada": 6, "vários períodos": 8,
    "tom falado": 20, "valores e datas": 10, "negação e contraste": 10, "nomes e termos": 8, "ordens e perguntas": 6,
    "repetição de propósito e citação": 6,
}

CASOS = (
    *(Caso("prova", tipo, True, ditado, versoes, fatos) for tipo, ditado, versoes, fatos in COM_ERRO),
    *(Caso("prova", tipo, False, ditado, (ditado,), fatos) for tipo, ditado, fatos in SEM_ERRO),
)


if __name__ == "__main__":
    if len(sys.argv) != 3 or sys.argv[1] != "exportar":
        raise SystemExit(__doc__)
    casos_r1.conferir(CASOS)
    Path(sys.argv[2]).write_text("".join(casos_regras.escapar(c.ditado)+"\n" for c in CASOS), encoding="utf-8", newline="\n")
    print(len(CASOS), "ditados")
