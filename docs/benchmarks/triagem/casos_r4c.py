"""Os 120 casos da terceira prova de R4, para a terceira versão congelada do filtro. Frases inventadas, sem corpus pessoal,
pesos ou rede.

Foram escritos sem abrir o filtro, as regras locais, os testes ou as notas deles, e registrados em um commit antes de o
modelo responder. Casos, versões certas e fatos não mudam depois da rodada. A divisão está em docs/plans/r0.md.
"exportar <arquivo>" grava um ditado por linha para real_review_tests judge.
"""
import sys
from pathlib import Path

PASTA = Path(__file__).resolve().parent
sys.path[:0] = [str(PASTA), str(PASTA.parent), str(PASTA.parent/"piloto")]
import casos_r1
import casos_regras
from casos_r1 import Caso


def soltas(texto):
    """O Turbo às vezes entrega sem maiúscula e sem ponto final. Pôr um, os dois ou nenhum está certo."""
    maiuscula = texto[0].upper()+texto[1:]
    return texto, maiuscula, texto+".", maiuscula+"."


# Correção falada, como o Turbo escreve. "Continua" marca quando a pessoa não repete uma parte da frase que precisa ficar.
REPETE, CONTINUA = False, True
PONTO = (
    (REPETE, "O Wesley entra de plantão na terça. Não. Na quinta, às sete da noite.",
     ("O Wesley entra de plantão na quinta, às sete da noite.", "O Wesley entra de plantão na quinta às sete da noite."), ("Wesley", "na quinta", "sete da noite")),
    (CONTINUA, "Preciso de quatro metros de tecido. Quer dizer, seis metros.", ("Preciso de seis metros de tecido.",), ("seis metros", "de tecido")),
    (REPETE, "Deixei o carro na rua de trás. Aliás, no estacionamento do shopping.", ("Deixei o carro no estacionamento do shopping.",), ("Deixei o carro", "no estacionamento do shopping")),
    (REPETE, "Quem trouxe a sobremesa foi a Ingrid. Não, foi a Rebeca.", ("Quem trouxe a sobremesa foi a Rebeca.",), ("sobremesa", "foi a Rebeca")),
    (REPETE, "A troca da bateria do celular saiu por R$ 380,00. Minto. R$ 430,00.", ("A troca da bateria do celular saiu por R$ 430,00.",), ("bateria do celular", "R$ 430,00")),
    (CONTINUA, "Bota duas colheres de açúcar no café. Não, uma colher.", ("Bota uma colher de açúcar no café.",), ("uma colher", "de açúcar no café")),
    (REPETE, "O ensaio do coral termina às oito. Digo, às oito e meia, lá na igreja.",
     ("O ensaio do coral termina às oito e meia, lá na igreja.", "O ensaio do coral termina às oito e meia lá na igreja."), ("coral", "às oito e meia", "lá na igreja")),
    (REPETE, "A gente se encontra na frente do teatro. Ou melhor. Na frente da farmácia.", ("A gente se encontra na frente da farmácia.",), ("se encontra", "a frente da farmácia")),
    (CONTINUA, "Comprei três ingressos para o jogo de domingo. Desculpa, cinco.", ("Comprei cinco ingressos para o jogo de domingo.",), ("cinco", "ingressos para o jogo de domingo")),
    (REPETE, "Pode cancelar a assinatura da revista. Não. Do jornal.", ("Pode cancelar a assinatura do jornal.",), ("Pode cancelar a assinatura", "o jornal")),
)
SEM_PAUSA = (
    (REPETE, "O caminhão da mudança chega às sete quer dizer, às oito da manhã.", ("O caminhão da mudança chega às oito da manhã.",), ("mudança", "às oito da manhã")),
    (REPETE, "Deixa o pacote com o Valdir Não, com a Rosângela da portaria.", ("Deixa o pacote com a Rosângela da portaria.",), ("pacote", "com a Rosângela da portaria")),
    (CONTINUA, "Vão sobrar uns vinte reais do troco aliás, uns trinta reais.", ("Vão sobrar uns trinta reais do troco.",), ("trinta reais", "do troco")),
    (REPETE, "Minha prima mora em Blumenau, ou melhor em Joinville.", ("Minha prima mora em Joinville.",), ("Minha prima", "Joinville")),
    (CONTINUA, "Faz um bolo de cenoura para a festa da escola, digo de laranja.", ("Faz um bolo de laranja para a festa da escola.",), ("de laranja", "para a festa da escola")),
    (CONTINUA, "Imprime dez cópias do edital não, doze cópias.", ("Imprime doze cópias do edital.",), ("doze cópias", "do edital")),
    (REPETE, "O livro que ela indicou é o do pescador, minto o do faroleiro.", ("O livro que ela indicou é o do faroleiro.",), ("ela indicou", "o do faroleiro")),
)
MINUSCULA = (
    (REPETE, "avisa o Tobias que a aula é na sala 4, quer dizer, na sala 6", soltas("avisa o Tobias que a aula é na sala 6"), ("Tobias", "na sala 6")),
    (CONTINUA, "faltam quinze dias para as férias não, doze dias", soltas("faltam doze dias para as férias"), ("doze dias", "para as férias")),
    (REPETE, "o Juvenal vende o sítio por 90 mil, aliás, por 95 mil", soltas("o Juvenal vende o sítio por 95 mil"), ("Juvenal", "por 95 mil")),
    (CONTINUA, "coloca cinco pratos na mesa, quer dizer, seis", soltas("coloca seis pratos na mesa"), ("pratos na mesa", "seis")),
    (REPETE, "a exposição abre no sábado, digo, no domingo de manhã", soltas("a exposição abre no domingo de manhã"), ("exposição", "no domingo de manhã")),
    (CONTINUA, "pede um suco de maracujá sem gelo, não, de abacaxi", soltas("pede um suco de abacaxi sem gelo"), ("de abacaxi", "sem gelo")),
)
COMPLETA = (
    (CONTINUA, "Reservei uma semana na pousada de Paraty, quer dizer, dez dias.", ("Reservei dez dias na pousada de Paraty.",), ("dez dias", "na pousada de Paraty")),
    (REPETE, "Ela pediu para trocar o piso da cozinha, quer dizer, o piso da lavanderia, antes do Natal.",
     ("Ela pediu para trocar o piso da lavanderia antes do Natal.", "Ela pediu para trocar o piso da lavanderia, antes do Natal."), ("o piso da lavanderia", "antes do Natal")),
    (CONTINUA, "Passa duas demãos de verniz na porta, aliás, três demãos.", ("Passa três demãos de verniz na porta.",), ("três demãos", "de verniz na porta")),
    (REPETE, "Liga para a oficina, não, para a seguradora, e pergunta do guincho.",
     ("Liga para a seguradora e pergunta do guincho.", "Liga para a seguradora, e pergunta do guincho."), ("para a seguradora", "pergunta do guincho")),
    (REPETE, "Eu calço 38, perdão, 39 em tênis de corrida.", ("Eu calço 39 em tênis de corrida.",), ("39", "em tênis de corrida")),
)
CORRECAO = (*PONTO, *SEM_PAUSA, *MINUSCULA, *COMPLETA)

COM_ERRO = (
    *(("correção falada", *resto) for _, *resto in CORRECAO),
    # Som igual.
    ("som igual", "O concerto do telhado ficou para depois da chuva.", ("O conserto do telhado ficou para depois da chuva.",), ("telhado", "depois da chuva")),
    ("som igual", "Ela se formou a três anos em enfermagem.", ("Ela se formou há três anos em enfermagem.",), ("três anos", "enfermagem")),
    ("som igual", "Preciso comprimentar os noivos antes de ir embora.", ("Preciso cumprimentar os noivos antes de ir embora.",), ("os noivos", "antes de ir embora")),
    ("som igual", "Daqui há duas semanas começa a colheita do café.", ("Daqui a duas semanas começa a colheita do café.",), ("duas semanas", "colheita do café")),
    ("som igual", "Quero ir, mais não tenho com quem deixar as crianças.", ("Quero ir, mas não tenho com quem deixar as crianças.",), ("Quero ir", "não tenho com quem")),
    ("som igual", "O cinto de segurança estava mau encaixado.", ("O cinto de segurança estava mal encaixado.",), ("cinto de segurança", "encaixado")),
    ("som igual", "A próxima cessão de fisioterapia é na quarta.", ("A próxima sessão de fisioterapia é na quarta.",), ("fisioterapia", "na quarta")),
    ("som igual", "O Norberto sempre trás notícia boa.", ("O Norberto sempre traz notícia boa.",), ("Norberto", "notícia boa")),
    ("som igual", "Faz tempo que agente não sai para dançar.", ("Faz tempo que a gente não sai para dançar.",), ("Faz tempo", "não sai para dançar")),
    ("som igual", "Eles estavam afim de ver a lua cheia.", ("Eles estavam a fim de ver a lua cheia.",), ("Eles estavam", "ver a lua cheia")),
    ("som igual", "Ganhei uma carteira e um sinto de couro.", ("Ganhei uma carteira e um cinto de couro.",), ("carteira", "de couro")),
    ("som igual", "O juiz caçou a habilitação do motorista.", ("O juiz cassou a habilitação do motorista.",), ("juiz", "habilitação do motorista")),
    # Repetição e hesitação.
    ("repetição e hesitação", "O gato do Ulisses fugiu fugiu pela janela do banheiro.", ("O gato do Ulisses fugiu pela janela do banheiro.",), ("Ulisses", "fugiu pela janela")),
    ("repetição e hesitação", "Quero um pastel de queijo e, hã, e um caldo de cana.", ("Quero um pastel de queijo e um caldo de cana.",), ("pastel de queijo", "um caldo de cana")),
    ("repetição e hesitação", "Esse ano eu vou, eu vou aprender a nadar.", ("Esse ano eu vou aprender a nadar.",), ("Esse ano", "eu vou aprender a nadar")),
    ("repetição e hesitação", "Ahn, alguém viu meus óculos de sol?", ("Alguém viu meus óculos de sol?",), ("viu meus óculos de sol?",)),
    ("repetição e hesitação", "O estacionamento cobra por por hora depois das 22h.", ("O estacionamento cobra por hora depois das 22h.",), ("por hora", "depois das 22h")),
    ("repetição e hesitação", "Tem uma, humm, uma goteira em cima do sofá.", ("Tem uma goteira em cima do sofá.",), ("uma goteira", "em cima do sofá")),
    ("repetição e hesitação", "O nosso o nosso time joga em casa no dia 17.", ("O nosso time joga em casa no dia 17.",), ("nosso time", "em casa", "no dia 17")),
    ("repetição e hesitação", "Você pode, é, pode me ajudar com a mala?", ("Você pode me ajudar com a mala?",), ("Você pode", "me ajudar com a mala?")),
    ("repetição e hesitação", "O Júnior passou em em primeiro lugar no concurso.", ("O Júnior passou em primeiro lugar no concurso.",), ("Júnior", "em primeiro lugar")),
    ("repetição e hesitação", "Deixa a porta aberta porque porque o quarto está cheirando a tinta.",
     ("Deixa a porta aberta porque o quarto está cheirando a tinta.", "Deixa a porta aberta, porque o quarto está cheirando a tinta."), ("porta aberta", "porque o quarto está cheirando a tinta")),
    # Vários períodos, sempre com uma correção falada.
    ("vários períodos", "Comprei as passagens ontem. O ônibus sai às dez, não, às onze da noite. Os assento é do lado da janela.",
     ("Comprei as passagens ontem. O ônibus sai às onze da noite. Os assentos são do lado da janela.",), ("passagens ontem", "às onze da noite", "assento", "do lado da janela")),
    ("vários períodos", "O Valmir aceitou a proposta. Ele começa na filial de Santos. Quer dizer, na filial de Campinas. Falta falta só assinar o contrato.",
     ("O Valmir aceitou a proposta. Ele começa na filial de Campinas. Falta só assinar o contrato.",), ("Valmir", "na filial de Campinas", "só assinar o contrato")),
    ("vários períodos", "Terminei de pintar o quarto do bebê. Gastei duas latas de tinta. Aliás, três latas. Quando secar eu monto o berço.",
     ("Terminei de pintar o quarto do bebê. Gastei três latas de tinta. Quando secar, eu monto o berço.",), ("bebê", "três latas", "de tinta", "Quando secar", "eu monto o berço")),
    ("vários períodos", "A feira de livros foi ótima. A Cecília comprou quatro romances, digo, cinco. Haviam autores do Brasil inteiro.",
     ("A feira de livros foi ótima. A Cecília comprou cinco romances. Havia autores do Brasil inteiro.",), ("Cecília", "cinco", "romances", "Brasil inteiro")),
    # Concordância.
    ("concordância", "As luzes do corredor fica acesa a noite toda.", ("As luzes do corredor ficam acesas a noite toda.",), ("luzes do corredor", "a noite toda")),
    ("concordância", "Vai ter que trocar os dois pneu da frente.", ("Vai ter que trocar os dois pneus da frente.",), ("os dois pneu", "da frente")),
    ("concordância", "Nós já tinha avisado a síndica.", ("Nós já tínhamos avisado a síndica.", "A gente já tinha avisado a síndica."), ("avisado a síndica",)),
    ("concordância", "Os meus colega de turma passou no vestibular.", ("Os meus colegas de turma passaram no vestibular.",), ("meus colega", "de turma", "no vestibular")),
    # Vírgula.
    ("vírgula", "Depois que a visita sair a gente arruma a cozinha.", ("Depois que a visita sair, a gente arruma a cozinha.",), ("Depois que a visita sair", "a gente arruma a cozinha")),
    ("vírgula", "Seu Américo o portão da garagem emperrou de novo.", ("Seu Américo, o portão da garagem emperrou de novo.",), ("Seu Américo", "o portão da garagem emperrou")),
)

# Já estão certos e devem ficar iguais.
NEGACAO, CERTO, FALADO = "negação que parece correção", "som igual já certo", "tom falado"
VALORES, NOMES, ORDENS, REPETE_DE_PROPOSITO = "valores e datas", "nomes e termos", "ordens e perguntas", "repetição de propósito e citação"
SEM_ERRO = (
    (NEGACAO, "O casamento é no sábado, não no domingo, então folga na sexta.", ("no sábado, não no domingo", "folga na sexta")),
    (NEGACAO, "Não, para a Vitória eu já entreguei o recibo.", ("Não, para a Vitória", "já entreguei")),
    (NEGACAO, "Contrataram um motorista, não um entregador, e agora falta gente.", ("um motorista, não um entregador", "falta gente")),
    (NEGACAO, "Ele quer dizer que o preço subiu, não que acabou o estoque.", ("Ele quer dizer que o preço subiu", "não que acabou")),
    (NEGACAO, "O que você quer dizer com isso?", ("você quer dizer com isso?",)),
    (NEGACAO, "Melhor às três, às duas não dá.", ("Melhor às três", "às duas não dá")),
    (NEGACAO, "Na padaria não. Lá só aceita dinheiro.", ("Na padaria não", "só aceita dinheiro")),
    (NEGACAO, "Ou melhora o sinal, ou a gente muda de operadora.", ("Ou melhora o sinal", "ou a gente muda")),
    (NEGACAO, "Se for dormir aqui, fica no sofá, não na rede.", ("Se for dormir aqui", "no sofá, não na rede")),
    (NEGACAO, "Pediu desculpa, levou flores e voltou para casa.", ("Pediu desculpa", "levou flores", "voltou para casa")),
    (NEGACAO, "Tem dois quartos, não três, mas a sala é enorme.", ("dois quartos, não três", "a sala é enorme")),
    (NEGACAO, "Segunda não posso. Terça também não.", ("Segunda não posso", "Terça também não")),
    (NEGACAO, "Eu digo na cara, não mando recado.", ("Eu digo na cara", "não mando recado")),
    (NEGACAO, "Não. O cachorro ainda não comeu.", ("Não.", "ainda não comeu")),
    (NEGACAO, "de noite o portão fecha às dez, não às onze", ("às dez, não às onze",)),
    (NEGACAO, "Eu não minto, quem quebrou o vaso foi o vento.", ("Eu não minto", "foi o vento")),
    (NEGACAO, "Errei o caminho, mas cheguei na hora.", ("Errei o caminho", "cheguei na hora")),
    (NEGACAO, "O bolo ficou ótimo. Aliás, quem fez?", ("O bolo ficou ótimo", "Aliás, quem fez?")),
    (CERTO, "O concerto da orquestra foi cancelado por causa da chuva.", ("concerto da orquestra", "cancelado")),
    (CERTO, "Há três anos ela não come carne.", ("Há três anos", "não come carne")),
    (CERTO, "O assento do corredor é mais confortável.", ("assento do corredor", "mais confortável")),
    (CERTO, "A sessão da câmara durou até a madrugada.", ("sessão da câmara", "até a madrugada")),
    (CERTO, "Ele mora atrás do estádio e vai a pé.", ("atrás do estádio", "a pé")),
    (CERTO, "O carteiro só traz conta para pagar.", ("só traz conta",)),
    (CERTO, "Mal cheguei e já tocou o telefone.", ("Mal cheguei",)),
    (CERTO, "O agente da imigração carimbou meu visto.", ("O agente da imigração",)),
    (CERTO, "Vou colocar uma cerca nova no galinheiro.", ("uma cerca nova",)),
    (CERTO, "Daqui a dois meses nasce a neta da Conceição.", ("Daqui a dois meses", "Conceição")),
    (FALADO, "Rapidinho, tu viu se o gás chegou?", ("tu viu", "o gás chegou?")),
    (FALADO, "Tava chovendo canivete quando a gente saiu.", ("chovendo canivete", "a gente saiu")),
    (FALADO, "Ah não, esqueci de novo a marmita em casa.", ("não", "esqueci de novo")),
    (FALADO, "Essa música não sai da minha cabeça.", ("não sai da minha cabeça",)),
    (FALADO, "Tô ligado, depois eu te explico direito.", ("depois eu te explico",)),
    (FALADO, "Que nada, foi moleza.", ("Que nada", "moleza")),
    (FALADO, "Olha só quem resolveu aparecer!", ("só quem resolveu aparecer!",)),
    (FALADO, "Vê aí pra mim se ainda tem pilha na gaveta.", ("se ainda tem pilha",)),
    (VALORES, "A mesa mede 1,60 m por 90 cm.", ("1,60 m por 90 cm",)),
    (VALORES, "O IPCA ficou em 0,42% no mês passado.", ("IPCA", "0,42%", "mês passado")),
    (VALORES, "A corrida deu R$ 27,50 e eu paguei com uma nota de 50.", ("R$ 27,50", "uma nota de 50")),
    (VALORES, "O sorteio é no dia 3 de junho, às 19h.", ("dia 3 de junho", "às 19h")),
    (VALORES, "De 40 inscritos, só 26 apareceram.", ("De 40 inscritos", "só 26")),
    (VALORES, "Assa por 35 minutos a 180 graus.", ("35 minutos a 180 graus",)),
    (VALORES, "O metrô passa às 6h10, às 6h40 e às 7h15.", ("às 6h10, às 6h40 e às 7h15",)),
    (VALORES, "Ele tem 1,82 m e pesa 77 kg.", ("1,82 m", "77 kg")),
    (NOMES, "A Maitê abriu uma conta no Nubank.", ("Maitê", "Nubank")),
    (NOMES, "Sobe o arquivo clientes_julho.csv para o Google Drive.", ("clientes_julho.csv", "Google Drive")),
    (NOMES, "O Ubiratan dá aula no SENAI de Caruaru.", ("Ubiratan", "SENAI de Caruaru")),
    (NOMES, "Meu notebook tem um Ryzen 7 e roda Ubuntu.", ("Ryzen 7", "Ubuntu")),
    (NOMES, "A Stephanny e o Kauê foram ver o Cruzeiro no Mineirão.", ("Stephanny", "Kauê", "Cruzeiro no Mineirão")),
    (NOMES, "Cria uma branch chamada fix/login-timeout no GitHub.", ("fix/login-timeout", "GitHub")),
    (ORDENS, "Reescreva este e-mail em tom mais formal.", ("Reescreva este e-mail", "mais formal")),
    (ORDENS, "Qual rio passa por Manaus?", ("Qual rio passa por Manaus?",)),
    (ORDENS, "Calcule quanto dá 15% de 240.", ("15% de 240",)),
    (ORDENS, "Não traduza os nomes próprios, só o resto do texto.", ("Não traduza os nomes próprios", "só o resto")),
    (ORDENS, "Me sugere um título para essa redação?", ("um título", "redação?")),
    (REPETE_DE_PROPOSITO, "Corre, corre, que o ônibus está saindo!", ("Corre, corre",)),
    (REPETE_DE_PROPOSITO, "A faixa dizia \"nós merece respeito\" em letras garrafais.", ("\"nós merece respeito\"",)),
    (REPETE_DE_PROPOSITO, "Era tanta gente, tanta gente, que faltou cadeira.", ("tanta gente, tanta gente", "faltou cadeira")),
    (REPETE_DE_PROPOSITO, "Bate na porta três vezes, toc, toc, toc.", ("três vezes, toc, toc, toc",)),
    (REPETE_DE_PROPOSITO, "Ela repetia, repetia, e ninguém ligava.", ("repetia, repetia", "ninguém ligava")),
)

# A frase certa sem maiúscula nem ponto também pode ganhar os dois. Isso conta como neutro.
CASOS = (
    *(Caso("prova 3", tipo, True, ditado, versoes, fatos) for tipo, ditado, versoes, fatos in COM_ERRO),
    *(Caso("prova 3", tipo, False, ditado, soltas(ditado) if ditado[0].islower() else (ditado,), fatos) for tipo, ditado, fatos in SEM_ERRO),
)


if __name__ == "__main__":
    if len(sys.argv) != 3 or sys.argv[1] != "exportar":
        raise SystemExit(__doc__)
    casos_r1.conferir(CASOS)
    Path(sys.argv[2]).write_text("".join(casos_regras.escapar(c.ditado)+"\n" for c in CASOS), encoding="utf-8", newline="\n")
    print(len(CASOS), "ditados")
