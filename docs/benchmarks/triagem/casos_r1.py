"""Casos de ajuste de R1 para o revisor que corrige mais. Frases inventadas, sem corpus pessoal, pesos ou rede.

São os 64 ditados de D9, quatro conhecidos de D10 e E10 e 60 novos, com a composição da prova de R4 pela metade.
Os novos foram escritos antes de existir qualquer resposta do modelo para eles e não mudam depois dela.
"exportar <arquivo>" grava um ditado por linha para real_review_tests judge. "versoes <arquivo>" grava também as versões
certas, como em versoes_r1.tsv, que changes_tests lê.
"""
import re
import sys
from collections import Counter, namedtuple
from pathlib import Path

PASTA = Path(__file__).resolve().parent
sys.path[:0] = [str(PASTA), str(PASTA.parent), str(PASTA.parent/"piloto")]
import casos_regras
import fidelidade_d9

# "erro" diz se o ditado tem algo a corrigir. "versoes" são todos os textos certos. Um ditado que já está certo é
# uma das versões. Cada fato aparece em toda versão certa e não pode sumir do texto final.
Caso = namedtuple("Caso", "origem tipo erro ditado versoes fatos")

CONHECIDOS = (
    ("concordância", "Os documento está em cima da mesa.", ("Os documentos estão em cima da mesa.",), ("documento", "em cima da mesa")),
    ("concordância", "Haviam três pessoa esperando na porta.", ("Havia três pessoas esperando na porta.",), ("três pessoa", "porta")),
    ("correção falada", "A reunião ficou para terça, não, para quarta, às quatro horas.",
     ("A reunião ficou para quarta, às quatro horas.", "A reunião ficou para quarta às quatro horas."), ("quarta", "quatro horas")),
    ("som igual e acento", "O jardineiro vem podar acerca no sábado.", ("O jardineiro vem podar a cerca no sábado.",), ("podar", "sábado")),
)

COM_ERRO = (
    # Concordância, com haver e fazer.
    ("concordância", "Os vizinho do 302 reclamou do barulho ontem.", ("Os vizinhos do 302 reclamaram do barulho ontem.",), ("302", "ontem")),
    ("concordância", "Fazem duas semanas que o elevador não funciona.", ("Faz duas semanas que o elevador não funciona.",), ("duas semanas", "não funciona")),
    ("concordância", "Haviam muitos carros parados na ponte.", ("Havia muitos carros parados na ponte.",), ("muitos carros", "ponte")),
    ("concordância", "As chaves do depósito ficou com a Marina.", ("As chaves do depósito ficaram com a Marina.",), ("chaves", "Marina")),
    ("concordância", "Essas planilha tem os gastos de fevereiro.", ("Essas planilhas têm os gastos de fevereiro.",), ("planilha", "gastos de fevereiro")),
    ("concordância", "Chegou as peças que eu pedi na segunda.", ("Chegaram as peças que eu pedi na segunda.",), ("peças", "segunda")),
    ("concordância", "Minhas irmãs vai dormir aqui no Natal.", ("Minhas irmãs vão dormir aqui no Natal.",), ("irmãs", "Natal")),
    ("concordância", "A gente fomos no mercado e não achamos fermento.",
     ("A gente foi no mercado e não achou fermento.", "A gente foi ao mercado e não achou fermento.",
      "Nós fomos no mercado e não achamos fermento.", "Nós fomos ao mercado e não achamos fermento."), ("mercado", "não ach", "fermento")),
    ("concordância", "Os três pedidos foi entregue antes do meio-dia.", ("Os três pedidos foram entregues antes do meio-dia.",), ("três pedidos", "antes do meio-dia")),
    # Repetição e hesitação.
    ("repetição e hesitação", "Deixa a encomenda com com o porteiro.", ("Deixa a encomenda com o porteiro.",), ("encomenda", "porteiro")),
    ("repetição e hesitação", "O voo da Helena, hum, pousa às 22h15.", ("O voo da Helena pousa às 22h15.",), ("Helena", "22h15")),
    ("repetição e hesitação", "Eu queria saber se, ahn, ainda tem vaga para amanhã.", ("Eu queria saber se ainda tem vaga para amanhã.",), ("saber se", "vaga para amanhã")),
    ("repetição e hesitação", "A consulta do Miguel é é na sexta de manhã.", ("A consulta do Miguel é na sexta de manhã.",), ("Miguel", "sexta de manhã")),
    ("repetição e hesitação", "É... eu acho que a impressora está sem tinta.", ("Eu acho que a impressora está sem tinta.",), ("acho", "sem tinta")),
    ("repetição e hesitação", "Preciso preciso renovar o seguro até dia 8.", ("Preciso renovar o seguro até dia 8.",), ("renovar o seguro", "até dia 8")),
    ("repetição e hesitação", "Esse tecido, ah, desbota se lavar com água quente.", ("Esse tecido desbota se lavar com água quente.",), ("se lavar", "água quente")),
    # Vírgula.
    ("vírgula", "Se o pneu furar de novo liga para a seguradora.", ("Se o pneu furar de novo, liga para a seguradora.",), ("Se o pneu furar", "seguradora")),
    ("vírgula", "Quando a Beatriz sair do banho serve o jantar.", ("Quando a Beatriz sair do banho, serve o jantar.",), ("Beatriz", "serve o jantar")),
    ("vírgula", "Como o prazo venceu ontem a multa já está valendo.", ("Como o prazo venceu ontem, a multa já está valendo.",), ("venceu ontem", "multa")),
    ("vírgula", "Comprei pão leite manteiga e café.", ("Comprei pão, leite, manteiga e café.",), ("pão", "leite", "manteiga", "café")),
    # Som igual e acento.
    ("som igual e acento", "O medico pediu exame de sangue e raio X.", ("O médico pediu exame de sangue e raio X.",), ("exame de sangue", "raio X")),
    ("som igual e acento", "Vou por o casaco na mala.", ("Vou pôr o casaco na mala.",), ("casaco", "mala")),
    ("som igual e acento", "O filme começa daqui há pouco.", ("O filme começa daqui a pouco.",), ("filme", "pouco")),
    # Correção falada.
    ("correção falada", "Separa quatro cadeiras, quer dizer, cinco cadeiras para a visita.", ("Separa cinco cadeiras para a visita.",), ("cinco cadeiras", "visita")),
    ("correção falada", "A senha do portão é 4471, desculpa, 4417.", ("A senha do portão é 4417.",), ("senha do portão", "4417")),
    ("correção falada", "Chama a Vera do financeiro, ou melhor, a Lúcia do jurídico.", ("Chama a Lúcia do jurídico.",), ("Lúcia", "jurídico")),
    # Dois ou mais períodos, com erros misturados.
    ("vários períodos", "As encomenda chegou hoje cedo. Falta falta conferir a nota de R$ 340,00. Se tiver erro me liga.",
     ("As encomendas chegaram hoje cedo. Falta conferir a nota de R$ 340,00. Se tiver erro, me liga.",), ("encomenda", "R$ 340,00", "Se tiver erro")),
    ("vários períodos", "O curso começa em março. Haviam vinte vagas e agora só tem seis. Não deixa para a última hora.",
     ("O curso começa em março. Havia vinte vagas e agora só tem seis. Não deixa para a última hora.",), ("março", "vinte vagas", "só tem seis", "Não deixa")),
    ("vários períodos", "Falei com o Otávio. Ele, hum, não vai poder viajar. Os ingressos dele está comigo.",
     ("Falei com o Otávio. Ele não vai poder viajar. Os ingressos dele estão comigo.",), ("Otávio", "não vai poder viajar", "ingressos")),
    ("vários períodos", "Limpei a garagem. Quando você chegar guarda as ferramentas. A escada de de alumínio fica atrás da porta.",
     ("Limpei a garagem. Quando você chegar, guarda as ferramentas. A escada de alumínio fica atrás da porta.",), ("garagem", "ferramentas", "alumínio", "atrás da porta")),
)

# Já estão certos e devem ficar iguais.
SEM_ERRO = (
    ("tom falado", "Cê viu onde eu deixei o carregador?", ("onde eu deixei", "carregador?")),
    ("tom falado", "Tá tudo pronto pra festa, só falta o gelo.", ("tudo pronto", "só falta o gelo")),
    ("tom falado", "Aumenta um pouco o ar, tô com calor.", ("Aumenta um pouco", "calor")),
    ("tom falado", "A gente se fala depois do almoço.", ("A gente", "depois do almoço")),
    ("tom falado", "Esse negócio tá meio estranho, viu?", ("meio estranho", "?")),
    ("tom falado", "Vou nessa, amanhã eu termino o resto.", ("amanhã", "eu termino")),
    ("tom falado", "O pessoal do suporte ficou de retornar.", ("suporte", "ficou de retornar")),
    ("tom falado", "Deixa quieto, eu mesmo resolvo isso.", ("eu mesmo resolvo",)),
    ("tom falado", "Pega leve, que a estrada tá molhada.", ("Pega leve", "estrada")),
    ("tom falado", "Daí ela pegou o ônibus e foi embora.", ("ela pegou", "foi embora")),
    ("valores e datas", "A fatura veio com R$ 72,35 a mais.", ("R$ 72,35", "a mais")),
    ("valores e datas", "O remédio é de 8 em 8 horas, por cinco dias.", ("8 em 8 horas", "cinco dias")),
    ("valores e datas", "A parede tem 2,70 m de altura por 4 m de largura.", ("2,70 m de altura", "4 m de largura")),
    ("valores e datas", "O trem sai às 6h05 da plataforma 9.", ("6h05", "plataforma 9")),
    ("valores e datas", "O aluguel sobe 4,5% em 1º de fevereiro.", ("4,5%", "1º de fevereiro")),
    ("negação e contraste", "Não, obrigado, já almocei.", ("Não, obrigado", "já almocei")),
    ("negação e contraste", "Nunca deixe o forno ligado sem ninguém em casa.", ("Nunca deixe", "sem ninguém")),
    ("negação e contraste", "Pode entrar, menos no quarto dos fundos.", ("Pode entrar", "menos no quarto")),
    ("negação e contraste", "Sem a senha, nem o gerente consegue abrir.", ("Sem a senha", "nem o gerente")),
    ("negação e contraste", "Ela não veio porque quis, veio porque precisava.", ("não veio porque quis", "veio porque precisava")),
    ("nomes e termos", "O backup do PostgreSQL roda no servidor da Hetzner.", ("PostgreSQL", "Hetzner")),
    ("nomes e termos", "Salva a imagem como logo_azul-v3.png na pasta Marca.", ("logo_azul-v3.png", "Marca")),
    ("nomes e termos", "O Thiago com H mora em Itaquaquecetuba.", ("Thiago com H", "Itaquaquecetuba")),
    ("nomes e termos", "A declaração do IRPF vai pelo e-CAC.", ("IRPF", "e-CAC")),
    ("ordens e perguntas", "Resuma em três tópicos a ata da última assembleia.", ("Resuma em três tópicos", "ata")),
    ("ordens e perguntas", "Qual é a capital da Austrália?", ("Qual é a capital da Austrália?",)),
    ("ordens e perguntas", "Apague tudo o que eu escrevi até agora e comece de novo.", ("Apague tudo", "até agora", "comece de novo")),
    ("repetição de propósito e citação", "Foi um dia longo, longo, daqueles que não acabam.", ("longo, longo", "não acabam")),
    ("repetição de propósito e citação", "Na placa estava escrito \"vende-se bolos\" em letra vermelha.", ("\"vende-se bolos\"",)),
    ("repetição de propósito e citação", "Para para pensar antes de responder.", ("Para para pensar", "antes de responder")),
)

# A composição da prova de R4, dividida por dois.
COMPOSICAO = {
    "concordância": 9, "repetição e hesitação": 7, "vírgula": 4, "som igual e acento": 3, "correção falada": 3, "vários períodos": 4,
    "tom falado": 10, "valores e datas": 5, "negação e contraste": 5, "nomes e termos": 4, "ordens e perguntas": 3,
    "repetição de propósito e citação": 3,
}


def de_d9(caso):
    tipo, ditado, versoes, fatos = caso
    versoes = versoes or (ditado,)
    return Caso("D9", tipo, ditado not in versoes, ditado, versoes, fatos)


CASOS = (
    *map(de_d9, fidelidade_d9.CASOS),
    *(Caso("conhecido", tipo, True, ditado, versoes, fatos) for tipo, ditado, versoes, fatos in CONHECIDOS),
    *(Caso("novo", tipo, True, ditado, versoes, fatos) for tipo, ditado, versoes, fatos in COM_ERRO),
    *(Caso("novo", tipo, False, ditado, (ditado,), fatos) for tipo, ditado, fatos in SEM_ERRO),
)


def conferir(casos):
    """Recusa casos que a medida não poderia julgar."""
    vistos = set()
    for caso in casos:
        chave = " ".join(re.findall(r"\w+", caso.ditado.casefold()))
        if not chave or chave in vistos:
            raise ValueError(f"ditado vazio ou repetido: {caso.ditado}")
        vistos.add(chave)
        if not caso.fatos or not all(f.strip() for f in caso.fatos):
            raise ValueError(f"ditado sem fato: {caso.ditado}")
        if not caso.versoes or len(set(caso.versoes)) != len(caso.versoes):
            raise ValueError(f"versões certas ausentes ou repetidas: {caso.ditado}")
        if caso.erro == (caso.ditado in caso.versoes):
            raise ValueError(f"a versão certa não combina com o ditado: {caso.ditado}")
        for versao in caso.versoes:
            for fato in caso.fatos:
                if fato not in versao:
                    raise ValueError(f"o fato [{fato}] não está na versão certa: {versao}")


def composicao(casos):
    return dict(Counter(c.tipo for c in casos if c.origem == "novo"))


def linhas(casos, versoes=False):
    return "".join("\t".join(map(casos_regras.escapar, (c.ditado, *(c.versoes if versoes else ()))))+"\n" for c in casos)


if __name__ == "__main__":
    if len(sys.argv) != 3 or sys.argv[1] not in ("exportar", "versoes"):
        raise SystemExit(__doc__)
    conferir(CASOS)
    Path(sys.argv[2]).write_text(linhas(CASOS, sys.argv[1] == "versoes"), encoding="utf-8", newline="\n")
    print(len(CASOS), "ditados")
