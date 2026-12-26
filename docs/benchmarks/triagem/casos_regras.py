"""Casos fictícios das regras locais, com a saída de seletiva.controle, para o teste em C++.

Sem argumento, confere tests/rules.txt. Com "gravar", escreve de novo. Não usa corpus pessoal, pesos ou rede.
"""
import ast
import sys
from pathlib import Path

PASTA = Path(__file__).resolve().parent
sys.path[:0] = [str(PASTA), str(PASTA.parent), str(PASTA.parent/"piloto")]
import hibrida
import seletiva

ARQUIVO = PASTA.parents[2]/"tests/rules.txt"
# Bordas da tradução para C++: Unicode, limites, citações, espaços e maiúsculas.
BORDAS = (
    "Marque na terça , não, na quinta.", "Marque na terça,  não,\t na quinta-feira às 8h.", "NO SÁBADO, NÃO, NO DOMINGO.",
    "Marque na terça-feira. Não, no domingo.", "Marque na terça, não, na quintal.", "Marque ona terça, não, na quinta.",
    "Marque na terça,\nnão, na quinta.", "Marque na terça, não, na quinta.\nObrigado.", "Marque na terça, não, na quinta-feirazinha.",
    "Marque na terça, não, na quinta. Não esqueça.", "Marque na terça, não, na quinta. Leve o 🙂 também.",
    "Veja https://exemplo.test na terça, não, na quinta.", "Marque na terça, não, na quinta <| ok.",
    "Use `na terça, não, na quinta`.", "“Oi.” Marque na terça, não, na quinta.", "Houveram erros e houveram falhas.",
    "Ele disse “sim. Houveram erros.”", "Houveram erros. “Houveram falhas.” Houveram mudanças.", "Houveram problemáticos.",
    "Houveram  erros.", "HOUVERAM erros.", "xHouveram erros.", "Pois , é , sim ,não , 3 , a.", "já , é", "É , sim", "à , a", "Um... Houveram erros",
    "Houveram erros " + "a"*625 + ".", "Houveram erros " + "a"*624 + ".", "Houveram erros " + "🙂"*624 + ".", "Houveram erros " + "🙂"*625 + ".",
    'Ele falou "oi" e houveram erros.', 'Ele falou "oi". Houveram erros.', "Tom de d'água , sim. Houveram erros.",
    "\u00a0Houveram erros , sim.", "Marque na terça,\u00a0não,\u2003na quinta.", "Marque na ſexta, não, na quinta.", "1Houveram erros", "½Houveram erros", "Ele disse “oi. Houveram erros. Fim” e saiu.", "_na terça, não, na quinta",
)


def coletar():
    textos = [t for c in hibrida.CASOS for t in (c.bruto, c.alvo, c.indevida)]
    # Todo texto fictício já versionado nos bancos e testes da triagem e do piloto.
    for arquivo in (PASTA/"hibrida.py", PASTA/"investigar.py", *sorted(PASTA.glob("test_*.py")),
                    PASTA.parent/"piloto/test_piloto.py"):
        if arquivo.name in ("test_regras.py", "test_r1.py", "test_r4.py", "test_r4b.py", "test_r4c.py", "test_ajuste.py", "test_rodada3.py"):
            continue
        for no in ast.walk(ast.parse(arquivo.read_text(encoding="utf-8"))):
            if isinstance(no, ast.Constant) and isinstance(no.value, str):
                textos.append(no.value)
    return list(dict.fromkeys(textos + list(BORDAS)))


def escapar(texto):
    for de, para in (("\\", "\\\\"), ("\n", "\\n"), ("\r", "\\r"), ("\t", "\\t"), ("\0", "\\0")):
        texto = texto.replace(de, para)
    return texto


def montar(textos):
    # Entrada, tabulação e saída. Um sinal de igual sozinho diz que nada muda.
    linhas = []
    for texto in textos:
        saida = seletiva.controle(texto)
        linhas.append(escapar(texto) + "\t" + ("=" if saida == texto else escapar(saida)) + "\n")
    return "".join(linhas)


if __name__ == "__main__":
    atual = montar(coletar())
    if sys.argv[1:] == ["gravar"]:
        ARQUIVO.write_text(atual, encoding="utf-8", newline="\n")
    elif ARQUIVO.read_text(encoding="utf-8") != atual:
        raise SystemExit("tests/rules.txt difere da versão em Python")
    print(len(atual.splitlines()), "casos,", sum(not x.endswith("\t=") for x in atual.splitlines()), "com mudança")
