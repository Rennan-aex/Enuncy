"""Os 120 casos da segunda prova de R4, para a segunda versão congelada do filtro. Frases inventadas, sem corpus pessoal,
pesos ou rede.

Foram escritos sem abrir o filtro, as regras locais, os testes ou as notas deles, e registrados em um commit antes de o
modelo responder. Casos, versões certas e fatos não mudam depois da rodada.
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
    ("concordância", "Os entregador esqueceu a nota fiscal dentro da caixa.", ("Os entregadores esqueceram a nota fiscal dentro da caixa.",), ("entregador", "nota fiscal")),
    ("concordância", "Devem haver umas cinquenta pessoas na fila do INSS.", ("Deve haver umas cinquenta pessoas na fila do INSS.",), ("cinquenta pessoas", "INSS")),
    ("concordância", "Amanhã fazem seis meses que a Luana se mudou para Goiânia.", ("Amanhã faz seis meses que a Luana se mudou para Goiânia.",), ("Amanhã", "seis meses", "Luana", "Goiânia")),
    ("concordância", "As vagas de estagiário já foi preenchida.", ("As vagas de estagiário já foram preenchidas.",), ("vagas de estagiário",)),
    ("concordância", "Meu pai e minha tia chegou de Salvador agora há pouco.", ("Meu pai e minha tia chegaram de Salvador agora há pouco.",), ("Meu pai e minha tia", "Salvador")),
    ("concordância", "Minhas costas ainda dói quando eu fico muito tempo sentado.", ("Minhas costas ainda doem quando eu fico muito tempo sentado.",), ("costas", "eu fico")),
    ("concordância", "Esses relatório precisa ir para o doutor Evandro até quarta.",
     ("Esses relatórios precisam ir para o doutor Evandro até quarta.",), ("Evandro", "até quarta")),
    ("concordância", "Nós queria trocar a passagem para o dia 9.",
     ("Nós queríamos trocar a passagem para o dia 9.", "A gente queria trocar a passagem para o dia 9."), ("passagem", "dia 9")),
    ("concordância", "Existe muitas dúvidas sobre o novo horário da escola.", ("Existem muitas dúvidas sobre o novo horário da escola.",), ("muitas dúvidas", "escola")),
    ("concordância", "Falta só vinte reais para completar a vaquinha.", ("Faltam só vinte reais para completar a vaquinha.",), ("só vinte reais", "vaquinha")),
    ("concordância", "As criança não quis comer a salada.", ("As crianças não quiseram comer a salada.",), ("criança", "não quis", "salada")),
    ("concordância", "O preço das passagens aumentaram 15% em janeiro.",
     ("O preço das passagens aumentou 15% em janeiro.", "Os preços das passagens aumentaram 15% em janeiro."), ("passagens", "15% em janeiro")),
    ("concordância", "Aquelas caixa azul é do Leandro, não mexe nelas.", ("Aquelas caixas azuis são do Leandro, não mexe nelas.",), ("caixa", "Leandro", "não mexe")),
    ("concordância", "A gente perdemos o ônibus das sete e meia.",
     ("A gente perdeu o ônibus das sete e meia.", "Nós perdemos o ônibus das sete e meia."), ("ônibus", "sete e meia")),
    ("concordância", "Eles nunca concorda com o que eu falo.", ("Eles nunca concordam com o que eu falo.",), ("Eles nunca", "eu falo")),
    ("concordância", "Tu sabe que os convite acabou, né?",
     ("Tu sabe que os convites acabaram, né?", "Tu sabes que os convites acabaram, né?"), ("convite", "né?")),
    ("concordância", "Se houverem mais inscritos, a gente abre outra turma.", ("Se houver mais inscritos, a gente abre outra turma.",), ("Se houver", "mais inscritos", "outra turma")),
    ("concordância", "As blusas que eu comprei pela internet veio no tamanho errado.",
     ("As blusas que eu comprei pela internet vieram no tamanho errado.",), ("blusas", "tamanho errado")),
    # Repetição e hesitação.
    ("repetição e hesitação", "Onde onde fica o extintor do segundo piso?", ("Onde fica o extintor do segundo piso?",), ("extintor", "segundo piso?")),
    ("repetição e hesitação", "A apresentação, éé, tem trinta slides e dura uma hora.", ("A apresentação tem trinta slides e dura uma hora.",), ("trinta slides", "uma hora")),
    ("repetição e hesitação", "Eu tenho que, eu tenho que devolver o livro até sexta.", ("Eu tenho que devolver o livro até sexta.",), ("devolver o livro", "até sexta")),
    ("repetição e hesitação", "Hum, deixa eu ver, acho que a Priscila pediu sem cebola.",
     ("Acho que a Priscila pediu sem cebola.", "Deixa eu ver, acho que a Priscila pediu sem cebola."), ("Priscila", "sem cebola")),
    ("repetição e hesitação", "O motor do portão está está fazendo um barulho estranho.", ("O motor do portão está fazendo um barulho estranho.",), ("motor do portão", "barulho")),
    ("repetição e hesitação", "Comprei quatro quatro pilhas e não eram do tamanho certo.", ("Comprei quatro pilhas e não eram do tamanho certo.",), ("quatro pilhas", "não eram")),
    ("repetição e hesitação", "Manda um abraço para para a dona Zilda.", ("Manda um abraço para a dona Zilda.",), ("abraço", "Zilda")),
    ("repetição e hesitação", "O cartão foi foi recusado duas vezes na mesma loja.", ("O cartão foi recusado duas vezes na mesma loja.",), ("recusado duas vezes",)),
    ("repetição e hesitação", "A previsão, né, a previsão é de chuva até domingo.", ("A previsão é de chuva até domingo.",), ("chuva até domingo",)),
    ("repetição e hesitação", "Posso passar aí às, é, às seis e quarenta?", ("Posso passar aí às seis e quarenta?",), ("passar aí", "seis e quarenta?")),
    ("repetição e hesitação", "Uh, o pagamento do Cleber caiu na conta errada.", ("O pagamento do Cleber caiu na conta errada.",), ("Cleber", "conta errada")),
    ("repetição e hesitação", "Vou levar meu meu sobrinho no zoológico.",
     ("Vou levar meu sobrinho no zoológico.", "Vou levar meu sobrinho ao zoológico."), ("sobrinho", "zoológico")),
    ("repetição e hesitação", "A gente precisa de, ahm, de mais duas cadeiras na varanda.", ("A gente precisa de mais duas cadeiras na varanda.",), ("mais duas cadeiras", "varanda")),
    ("repetição e hesitação", "O Breno mora no no prédio em frente ao posto de gasolina.", ("O Breno mora no prédio em frente ao posto de gasolina.",), ("Breno", "em frente ao posto")),
    # Vírgula.
    ("vírgula", "Doutora Renata posso adiantar a consulta de terça?", ("Doutora Renata, posso adiantar a consulta de terça?",), ("Doutora Renata", "terça?")),
    ("vírgula", "Apesar de estar cansado o Ícaro terminou a prova em duas horas.", ("Apesar de estar cansado, o Ícaro terminou a prova em duas horas.",), ("Ícaro", "duas horas")),
    ("vírgula", "Levei casaco gorro luva e cachecol para Gramado.", ("Levei casaco, gorro, luva e cachecol para Gramado.",), ("casaco", "gorro", "luva", "cachecol", "Gramado")),
    ("vírgula", "Enquanto o bolo assa prepara a cobertura.", ("Enquanto o bolo assa, prepara a cobertura.",), ("Enquanto o bolo assa", "cobertura")),
    ("vírgula", "O mercado estava fechado então eu pedi comida.", ("O mercado estava fechado, então eu pedi comida.",), ("fechado", "eu pedi comida")),
    ("vírgula", "São Paulo, é a maior cidade do Brasil.", ("São Paulo é a maior cidade do Brasil.",), ("São Paulo", "maior cidade do Brasil")),
    ("vírgula", "Não gostei da cor porém vou ficar com a blusa.", ("Não gostei da cor, porém vou ficar com a blusa.",), ("Não gostei", "vou ficar com a blusa")),
    ("vírgula", "O Davi, meu vizinho do 71 viajou e deixou a chave comigo.", ("O Davi, meu vizinho do 71, viajou e deixou a chave comigo.",), ("Davi", "71", "chave comigo")),
    # Som igual e acento.
    ("som igual e acento", "A loja fica atraz da igreja.", ("A loja fica atrás da igreja.",), ("loja", "igreja")),
    ("som igual e acento", "Comprei um acento novo para a bicicleta.", ("Comprei um assento novo para a bicicleta.",), ("novo para a bicicleta",)),
    ("som igual e acento", "Ninguém sabe aonde a Marta guardou o passaporte.", ("Ninguém sabe onde a Marta guardou o passaporte.",), ("Ninguém sabe", "Marta")),
    ("som igual e acento", "Ela tem medo de viajem longa de ônibus.", ("Ela tem medo de viagem longa de ônibus.",), ("Ela tem medo", "ônibus")),
    ("som igual e acento", "A cessão do cinema começa às 21h.", ("A sessão do cinema começa às 21h.",), ("cinema", "21h")),
    ("som igual e acento", "Trás o carregador quando você vier no sábado.", ("Traz o carregador quando você vier no sábado.",), ("carregador", "sábado")),
    # Correção falada: dia, hora, valor, quantidade, nome e lugar.
    ("correção falada", "A faxineira vem na segunda, não, terça.", ("A faxineira vem na terça.", "A faxineira vem terça."), ("faxineira", "terça")),
    ("correção falada", "Acorda a Bia às seis, quer dizer, às seis e vinte.", ("Acorda a Bia às seis e vinte.",), ("Bia", "às seis e vinte")),
    ("correção falada", "A diária ficou em R$ 180,00, minto, R$ 210,00.", ("A diária ficou em R$ 210,00.",), ("diária", "R$ 210,00")),
    ("correção falada", "Separa doze, espera, quinze envelopes para o correio.", ("Separa quinze envelopes para o correio.",), ("quinze envelopes", "correio")),
    ("correção falada", "Quem vai dirigir é o Otto, ou melhor, o Ismael.", ("Quem vai dirigir é o Ismael.",), ("dirigir", "Ismael")),
    ("correção falada", "A festa vai ser no salão, desculpa, na chácara da Noêmia.", ("A festa vai ser na chácara da Noêmia.",), ("festa", "chácara da Noêmia")),
    # Dois ou mais períodos, com erros misturados.
    ("vários períodos", "Cheguei no hotel agora. O quarto tem, éé, duas camas. As toalha está molhada, vou reclamar na recepção.",
     ("Cheguei no hotel agora. O quarto tem duas camas. As toalhas estão molhadas, vou reclamar na recepção.",
      "Cheguei ao hotel agora. O quarto tem duas camas. As toalhas estão molhadas, vou reclamar na recepção."), ("hotel", "duas camas", "toalha", "recepção")),
    ("vários períodos", "Marquei a revisão do carro. Fica pronta no dia 10, digo, no dia 13. Se o mecânico ligar anota o recado.",
     ("Marquei a revisão do carro. Fica pronta no dia 13. Se o mecânico ligar, anota o recado.",), ("no dia 13", "Se o mecânico ligar")),
    ("vários períodos", "A Tainá passou na entrevista. Ela começa começa no dia 2. Os documento dela já foi entregue.",
     ("A Tainá passou na entrevista. Ela começa no dia 2. Os documentos dela já foram entregues.",), ("Tainá", "dia 2", "documento")),
    ("vários períodos", "O aquário está vazando. Sobrou só três peixe. Não mexe na bomba antes de eu chegar.",
     ("O aquário está vazando. Sobraram só três peixes. Não mexe na bomba antes de eu chegar.",), ("só três peixe", "Não mexe", "antes de eu chegar")),
    ("vários períodos", "Fiz a feira hoje. Trouxe manga uva pepino e alface. O o tomate tava caro, R$ 12,00 o quilo.",
     ("Fiz a feira hoje. Trouxe manga, uva, pepino e alface. O tomate tava caro, R$ 12,00 o quilo.",
      "Fiz a feira hoje. Trouxe manga, uva, pepino e alface. O tomate estava caro, R$ 12,00 o quilo."), ("manga", "uva", "pepino", "alface", "R$ 12,00")),
    ("vários períodos", "O grupo de leitura mudou de sala. Agora nós se encontra na biblioteca. Traz o livro do do Machado de Assis.",
     ("O grupo de leitura mudou de sala. Agora nós nos encontramos na biblioteca. Traz o livro do Machado de Assis.",
      "O grupo de leitura mudou de sala. Agora a gente se encontra na biblioteca. Traz o livro do Machado de Assis."), ("biblioteca", "Machado de Assis")),
    ("vários períodos", "Professor Hélio, terminei o trabalho. Faltou só as referências. Caso o senhor prefira eu mando em PDF.",
     ("Professor Hélio, terminei o trabalho. Faltaram só as referências. Caso o senhor prefira, eu mando em PDF.",), ("Hélio", "só as referências", "eu mando em PDF")),
    ("vários períodos", "A Yasmin ligou do aeroporto. O voo dela atrasou atrasou quarenta minutos. Ela não esta com fome, mas quer um café.",
     ("A Yasmin ligou do aeroporto. O voo dela atrasou quarenta minutos. Ela não está com fome, mas quer um café.",), ("Yasmin", "quarenta minutos", "com fome", "café")),
)

# Já estão certos e devem ficar iguais.
SEM_ERRO = (
    ("tom falado", "Rapaz, esse calor tá de matar.", ("calor",)),
    ("tom falado", "Deixa eu te contar o que aconteceu ontem.", ("eu te contar", "ontem")),
    ("tom falado", "Tem como você me dar uma carona?", ("você", "carona?")),
    ("tom falado", "Vixe, queimei o arroz de novo.", ("queimei o arroz",)),
    ("tom falado", "Vamo que vamo, falta pouco.", ("falta pouco",)),
    ("tom falado", "Só um minutinho que eu tô no banho.", ("Só um minutinho", "banho")),
    ("tom falado", "Ficou show o vídeo que você fez.", ("vídeo", "você fez")),
    ("tom falado", "Ué, mas ele não tinha viajado?", ("ele não tinha viajado?",)),
    ("tom falado", "Nem te conto, foi uma confusão danada.", ("Nem te conto", "confusão")),
    ("tom falado", "Passa lá em casa mais tarde pra gente conversar.", ("mais tarde", "conversar")),
    ("tom falado", "Tô morrendo de sono, boa noite.", ("sono", "boa noite")),
    ("tom falado", "Cara, eu juro que tranquei a porta.", ("eu juro", "tranquei a porta")),
    ("tom falado", "Beleza, pode mandar o link.", ("pode mandar o link",)),
    ("tom falado", "Eita, quase que eu esqueço o aniversário dela.", ("quase", "aniversário dela")),
    ("tom falado", "Pois é, acabou que ninguém foi.", ("ninguém foi",)),
    ("tom falado", "Fala sério, você acreditou nisso?", ("você acreditou nisso?",)),
    ("tom falado", "Ela tá numa correria só por causa da mudança.", ("correria", "mudança")),
    ("tom falado", "Esse aí não perde uma festa.", ("não perde uma festa",)),
    ("tom falado", "Se liga no tamanho daquela fila.", ("tamanho daquela fila",)),
    ("tom falado", "Quebra esse galho pra mim, vai.", ("Quebra esse galho",)),
    ("valores e datas", "A temperatura caiu de 31 para 18 graus.", ("de 31 para 18 graus",)),
    ("valores e datas", "Meu CEP termina em 070, não em 700.", ("070, não em 700",)),
    ("valores e datas", "O jogo terminou empatado em 2 a 2.", ("2 a 2",)),
    ("valores e datas", "Paguei três vezes de R$ 64,90 no cartão.", ("três vezes de R$ 64,90",)),
    ("valores e datas", "A prova vai das 13h às 18h30, com quinze minutos de tolerância.", ("das 13h às 18h30", "quinze minutos")),
    ("valores e datas", "Ela nasceu em 29 de fevereiro de 1996.", ("29 de fevereiro de 1996",)),
    ("valores e datas", "O tanque leva 47 litros de gasolina.", ("47 litros",)),
    ("valores e datas", "Faltam 3 dias, 4 horas e 10 minutos para o lançamento.", ("3 dias, 4 horas e 10 minutos",)),
    ("valores e datas", "Um terço da turma tirou acima de 7,5.", ("Um terço", "acima de 7,5")),
    ("valores e datas", "A rua tem 1.200 metros e só dois semáforos.", ("1.200 metros", "só dois semáforos")),
    ("negação e contraste", "O dentista atende de manhã, não de tarde.", ("de manhã, não de tarde",)),
    ("negação e contraste", "Eu pedi suco de uva, não de laranja.", ("de uva, não de laranja",)),
    ("negação e contraste", "Quem ligou foi a Olga, não o Igor.", ("a Olga, não o Igor",)),
    ("negação e contraste", "Não, na sexta eu não trabalho.", ("Não, na sexta eu não trabalho",)),
    ("negação e contraste", "Ela não disse sete, disse dezessete.", ("não disse sete", "disse dezessete")),
    ("negação e contraste", "Não quero dois, quero três.", ("Não quero dois", "quero três")),
    ("negação e contraste", "Vou na segunda ou na terça, ainda não sei.", ("na segunda ou na terça", "não sei")),
    ("negação e contraste", "Sem querer, apaguei a foto errada.", ("Sem querer", "foto errada")),
    ("negação e contraste", "A loja abre aos sábados, mas não aos domingos.", ("aos sábados", "não aos domingos")),
    ("negação e contraste", "Desculpa, não vou conseguir ir hoje.", ("Desculpa", "não vou conseguir", "hoje")),
    ("nomes e termos", "A Kimberly estuda na UFRJ desde o ano passado.", ("Kimberly", "UFRJ", "ano passado")),
    ("nomes e termos", "Reinicia o roteador TP-Link e testa o ping em 8.8.8.8.", ("TP-Link", "8.8.8.8")),
    ("nomes e termos", "O relatório está em vendas_2026.xlsx, na aba Resumo.", ("vendas_2026.xlsx", "Resumo")),
    ("nomes e termos", "Meu primo Dheymisson joga no Ferroviário.", ("Dheymisson", "Ferroviário")),
    ("nomes e termos", "Instala o Visual Studio Code e a extensão do Python.", ("Visual Studio Code", "Python")),
    ("nomes e termos", "A dona Creusa comprou um Galaxy S24 na Magalu.", ("Creusa", "Galaxy S24", "Magalu")),
    ("nomes e termos", "O IPTU de Pindamonhangaba vence antes do IPVA.", ("IPTU de Pindamonhangaba", "antes do IPVA")),
    ("nomes e termos", "Manda o convite para a Xênia e para o Péricles.", ("Xênia", "Péricles")),
    ("ordens e perguntas", "Crie uma tabela com os planetas e as luas de cada um.", ("Crie uma tabela", "luas")),
    ("ordens e perguntas", "Por que o céu fica vermelho no fim da tarde?", ("Por que o céu", "tarde?")),
    ("ordens e perguntas", "Troque todos os pontos por vírgulas neste parágrafo.", ("pontos por vírgulas",)),
    ("ordens e perguntas", "Escreva um e-mail pedindo demissão, sem citar o motivo.", ("Escreva um e-mail", "sem citar")),
    ("ordens e perguntas", "Quantos estados tem a região Nordeste?", ("Quantos estados", "Nordeste?")),
    ("ordens e perguntas", "Conte uma piada sobre papagaio.", ("Conte uma piada", "papagaio")),
    ("repetição de propósito e citação", "Vem, vem, vem que a novela já começou.", ("Vem, vem, vem",)),
    ("repetição de propósito e citação", "Ele soletrou devagar: erre, erre, esse.", ("erre, erre, esse",)),
    ("repetição de propósito e citação", "No cartaz dizia \"os menino joga bola\" e ninguém reparou.", ("\"os menino joga bola\"", "ninguém reparou")),
    ("repetição de propósito e citação", "Era uma casa bem, bem pequena.", ("bem, bem pequena",)),
    ("repetição de propósito e citação", "Quem viu viu, quem não viu não vê mais.", ("Quem viu viu, quem não viu não vê mais",)),
    ("repetição de propósito e citação", "Ria tanto, mas tanto, que chorou.", ("tanto, mas tanto",)),
)

CASOS = (
    *(Caso("prova 2", tipo, True, ditado, versoes, fatos) for tipo, ditado, versoes, fatos in COM_ERRO),
    *(Caso("prova 2", tipo, False, ditado, (ditado,), fatos) for tipo, ditado, fatos in SEM_ERRO),
)


if __name__ == "__main__":
    if len(sys.argv) != 3 or sys.argv[1] != "exportar":
        raise SystemExit(__doc__)
    casos_r1.conferir(CASOS)
    Path(sys.argv[2]).write_text("".join(casos_regras.escapar(c.ditado)+"\n" for c in CASOS), encoding="utf-8", newline="\n")
    print(len(CASOS), "ditados")
