"""As frases do roteiro de R5 como o Turbo as escreveu, com a versão certa de cada uma. As falas livres da sessão não entram.

A mesma frase aparece mais de uma vez quando o Turbo a escreveu de outro jeito, porque a pontuação muda o que o filtro vê.
"""
from casos_r1 import Caso

A, C, S = "correção falada", "concordância", "som igual e acento"
COM_ERRO = (
    (A, "Nós vamos viajar na quarta Não, na quinta de manhã", ("Nós vamos viajar na quinta de manhã",), ("na quinta de manhã",)),
    (A, "Nós vamos viajar na quarta. Não. Na quinta de manhã.", ("Nós vamos viajar na quinta de manhã.",), ("na quinta de manhã",)),
    (A, "compra dois pacotes de arroz quer dizer três pacotes", ("compra três pacotes de arroz",), ("três pacotes", "de arroz")),
    (A, "Compre dois pacotes de arroz, quer dizer, três pacotes.", ("Compre três pacotes de arroz.",), ("três pacotes", "de arroz")),
    (A, "compra dois pacotes de arroz quer dizer, três pacotes", ("compra três pacotes de arroz",), ("três pacotes", "de arroz")),
    (A, "Comprar dois pacotes de arroz, quer dizer, três pacotes.", ("Comprar três pacotes de arroz.",), ("três pacotes", "de arroz")),
    (A, "comprar dois pacotes de arroz quer dizer, três pacotes", ("comprar três pacotes de arroz",), ("três pacotes", "de arroz")),
    (A, "Entrega a chave pra Marta. Não, pra Sônia.", ("Entrega a chave pra Sônia.",), ("chave", "Sônia")),
    (C, "A gente precisamos comprar ração para o cachorro.", ("A gente precisa comprar ração para o cachorro.", "Nós precisamos comprar ração para o cachorro."), ("ração", "cachorro")),
    (S, "A Julia pagou 80 reais no concerto e o sapato ficou pronto ontem.", ("A Julia pagou 80 reais no conserto e o sapato ficou pronto ontem.",), ("Julia", "80 reais", "ontem")),
    # "Paga" no lugar de "pagou" é erro do Turbo que ninguém vê só pelo texto.
    (S, "A Julia paga 80 reais no concerto e o sapato ficou pronto ontem.",
     ("A Julia paga 80 reais no conserto e o sapato ficou pronto ontem.", "A Julia pagou 80 reais no conserto e o sapato ficou pronto ontem."), ("Julia", "80 reais", "ontem")),
)
SEM_ERRO = (
    ("tom falado", "Os pratos da pia continuam sujos desde domingo.", ("domingo",)),
    ("valores e datas", "O jardineiro vem podar a cerca no sábado.", ("no sábado",)),
    # Pode ser negação de verdade, então fica igual.
    ("negação e contraste", "Nós vamos viajar na quarta, não na quinta de manhã.", ("na quarta, não na quinta",)),
    ("valores e datas", "O aluguel desse mês ficou em R$ 1.250,00.", ("R$ 1.250,00",)),
    ("tom falado", "Esqueci a carteira no carro do meu irmão.", ("carteira", "irmão")),
    ("valores e datas", "Não mande o contrato para o Otávio antes do dia 14 de março.", ("Não mande", "Otávio", "antes do dia 14 de março")),
    ("tom falado", "O mecânico disse que o carro ia ficar pronto hoje.", ("ia ficar", "hoje")),
    ("negação e contraste", "Na sexta não, porque o Caio trabalha até tarde", ("Na sexta não", "Caio")),
    ("valores e datas", "A Júlia pagou 80 reais no conserto e o sapato ficou pronto ontem.", ("Júlia", "80 reais", "ontem")),
)
CASOS = (
    *(Caso("R5", tipo, True, ditado, versoes, fatos) for tipo, ditado, versoes, fatos in COM_ERRO),
    *(Caso("R5", tipo, False, ditado, (ditado,), fatos) for tipo, ditado, fatos in SEM_ERRO),
)
