"""Pares fictícios de ditado e resposta, com o resultado do filtro v5.1, para o teste em C++.

Sem argumento, confere tests/review.txt. Com "gravar", escreve de novo. Não usa corpus pessoal, pesos ou rede.
"""
import ast
import sys
from pathlib import Path

PASTA = Path(__file__).resolve().parent
sys.path[:0] = [str(PASTA), str(PASTA.parent), str(PASTA.parent/"piloto")]
import casos_regras
import hibrida
import motor_v51
import test_v4

ARQUIVO = PASTA.parents[2]/"tests/review.txt"
NOMES = {"retificação": "correção falada", "retificação explícita": "correção falada", "edições locais": "ajuste no trecho",
         "continuação": "frase unida", "ordens": "frase separada", "separação de ordens": "frase separada",
         "grafia técnica": "nome técnico"}
# Bordas da tradução para C++: Unicode, limites, âncoras repetidas, várias mudanças e respostas inválidas.
BORDAS = (
    ("🙂 Eu eu vou.", "🙂 Eu vou."), ("Abra o docker 🙂. Houveram erros.", "Abra o Docker 🙂. Houve erros."),
    ("Houveram erros.\nHouveram erros.", "Houve erros.\nHouve erros."), ("Houveram erros. Houveram falhas.", "Houve erros. Houve falhas."),
    ("Eu eu vou.\nEu eu vou.", "Eu vou.\nEu vou."), ("Eu EU vou.", "Eu vou."), ("  Eu eu vou. ", " Eu vou.\n"),
    ("Use docker, github e python.", "Use Docker, GitHub e Python."), ("Use dockerfile.", "Use Dockerfile."),
    ("É necessário que você leia pra aprender.", "É preciso que você leia para aprender."),
    ("Eu gostaria que você lesse antes.", "Eu queria que você lesse antes."), ("Vou ter que sair.", "Vou precisar sair."),
    ("Pague na loja. Por até 20 reais.", "Pague na loja por até 20 reais."), ("Pague na loja. Por até 20 reais.", "Pague na loja, por até 20 reais."),
    ("Marque na terça, não, na quinta. Por até 20 reais.", "Marque na quinta por até 20 reais."),
    ("Marque na terça, não, na quinta.", "Marque na quinta."), ("Marque na terça, não, na quinta.", "Marque na quinta, não na terça."),
    ("Quando puder, marque na terça, não, na quinta.", "Quando puder, marque na quinta."),
    ("Leia o texto, não envie ainda. Eu eu vou.", "Leia o texto. Não envie ainda. Eu vou."),
    ("Reserve dois lugares. Corrigindo, três.", "Reserve três lugares."), ("Reunião às 9h. Corrigindo, às 10h30.", "Reunião às 10h30."),
    ("Eu queria, é... sair.", "Eu queria sair."), ("O carro, é… azul.", "O carro azul."), ("Vou, hum… sair", "Vou sair"),
    ("A gente vamos. Tu vai. As casas tá longe.", "A gente vai. Tu vais. As casas estão longe."),
    ("Nesse caso saia. Por favor volte.", "Nesse caso, saia. Por favor, volte."), ("Além disso saia.\nPor favor volte.", "Além disso, saia.\nPor favor, volte."),
    ("Oi.", "oi oi oi oi oi oi oi oi oi oi"), ("Oi.", "Olá, tudo bem?"), ("Que horas são?", "Que horas são."), ("Saia.", "```\nSaia.\n```"),
    ("Saia.", "[Saia.]"), ("Saia.", "<think>Saia."), ("Saia agora.", "Aqui está o texto."), ("Saia.", "Segue o texto."), ("Saia.", "saia"),
    ("Defina a função soma.", "def soma(a, b):"), ("Defina soma.\nFim.", "Defina soma.\n  import soma"), ("Saia já daqui, por favor.", "x"),
    ("a b c d e f g h i j k l", "a b c d e z z z z z z z"), ("a b c d e f g h i j k l", "a b c d e f z z z z z z"), ("...", "."), ("a", "a?"),
    ("Straße é rua. Houveram erros.", "STRASSE é rua. Houve erros."), ("Repita eu eu vou.", "Repita eu vou."), ("Ele disse pra sair.", "Ele disse para sair."),
    ("Vá na loja. Onde compro pão.", "Vá na loja, onde compro pão."), ("Vá de carro. Ou de trem.", "Vá de carro ou de trem."), ("Vá de carro. Ou de trem?", "Vá de carro ou de trem?"),
    ("Houveram problemas , viu.", "Houve problemas, viu."), ("Um dois , três.", "Um dois, três."), ("“Oi.” Eu eu vou.", "“Oi.” Eu vou."), ("Oi.\n\nTchau.", "Oi. Tchau."),
)


def coletar():
    pares = [(c.bruto, x) for c in hibrida.CASOS for x in (c.alvo, c.indevida, c.bruto)]
    pares += test_v4.LEXICO + test_v4.DESAFIOS + test_v4.NOVOS + BORDAS
    # Pares já versionados nos bancos e testes da triagem.
    for arquivo in (PASTA/"investigar.py", *sorted(PASTA.glob("test_v*.py"))):
        for no in ast.walk(ast.parse(arquivo.read_text(encoding="utf-8"))):
            if isinstance(no, ast.Tuple) and len(no.elts) == 2 and all(
                    isinstance(e, ast.Constant) and isinstance(e.value, str) for e in no.elts):
                pares.append(tuple(e.value for e in no.elts))
    # Vários períodos no mesmo ditado, com respostas certas, parciais e erradas.
    base = [p for p in dict.fromkeys(pares) if len(p[0]) < 160 and len(p[1]) < 200]
    for i, (a, b) in enumerate(base):
        c, d = base[(i*7+3) % len(base)]
        e, f = base[(i*13+5) % len(base)]
        junta = (" ", "\n", " ", "\n\n")[i % 4]
        pares += [(a+junta+c, b+junta+d), (a+junta+c+" "+e, b+junta+(c if i % 2 else d)+" "+f)]
    pares += [(t, t.replace("Houveram", "Houve").replace(" ,", ",")) for t in casos_regras.BORDAS]
    return list(dict.fromkeys(p for p in pares if p[0].strip() and "\r" not in p[0]+p[1]))


def motivo(trecho):
    nomes = list(dict.fromkeys(NOMES.get(x, x) for x in trecho["motivo"].split(", ")))
    if trecho["nivel"] == "simples" and nomes == ["espaço"]:
        return ""
    texto = ", ".join(nomes)
    return "Atenção: "+texto if trecho["nivel"] == "âmbar" else texto[0].upper()+texto[1:]


def montar(pares):
    # Ditado, resposta e um campo por mudança, separados por tabulação. "!" diz que a resposta inteira foi recusada.
    linhas = []
    for bruto, resposta in pares:
        t, c = bruto.strip(), resposta.strip()
        campos = [bruto, resposta]
        if not c or motor_v51.formato(t, c):
            campos.append("!")
        else:
            recuo = len(bruto)-len(bruto.lstrip())
            for x in motor_v51.avaliar(t, c)[1]["trechos"]:
                inicio, fim = (len(bruto[:recuo+x[k]].encode("utf-16-le"))//2 for k in ("inicio", "fim"))
                campos.append(f"{inicio} {fim} {motivo(x)}|{x['proposta']}")
        linhas.append("\t".join(casos_regras.escapar(x) for x in campos)+"\n")
    return "".join(linhas)


if __name__ == "__main__":
    atual = montar(coletar())
    if sys.argv[1:] == ["gravar"]:
        ARQUIVO.write_text(atual, encoding="utf-8", newline="\n")
    elif ARQUIVO.read_text(encoding="utf-8") != atual:
        raise SystemExit("tests/review.txt difere da versão em Python")
    campos = [x.split("\t") for x in atual.splitlines()]
    print(len(campos), "pares,", sum(len(x) > 2 and x[2] != "!" for x in campos), "com mudança,", sum(x[2:] == ["!"] for x in campos), "recusados")
