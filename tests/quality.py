"""C9.4: qualidade do adaptador nos dez casos de ajuste. Só lê, imprime só agregados e não grava textos.

Uso: python -B tests/quality.py <raiz privada v2> <measure_tests.exe> turbo|large
ENUNCY_ENGINE_DIR deve apontar para a pasta do motor.
"""
import os
import re
import statistics
import subprocess
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "docs/benchmarks"))
import a3
import campanha_a4
from corpus import exigir, normalizar, pcm, raiz_local
from executor import medir
from resumo_a3 import taxa

NUMEROS = set("zero um uma dois duas três quatro cinco seis sete oito nove dez onze doze treze quatorze catorze quinze "
              "dezesseis dezessete dezoito dezenove vinte trinta quarenta cinquenta sessenta setenta oitenta noventa "
              "cem cento mil".split())


def numeros(texto):
    return [p for p in normalizar(texto).split() if p in NUMEROS or any(c.isdigit() for c in p)]


def negacoes(texto):
    return sum(p in ("não", "nunca", "sem", "nem") for p in normalizar(texto).split())


def repeticoes(texto):
    # Mesma sequência de três a doze palavras, uma logo após a outra.
    return len(re.findall(r"\b((?:\S+ ){2,11}\S+) \1\b", normalizar(texto)))


def comparar(caso, antigo, novo):
    a, b = normalizar(antigo), normalizar(novo)
    presente = lambda f, t: f" {normalizar(f)} " in f" {t} "
    return dict(igual=antigo == novo, palavras=a == b,
                fatos=sum(presente(f, a) and not presente(f, b) for f in caso["fatos"]),
                recuperados=sum(presente(f, b) and not presente(f, a) for f in caso["fatos"]),
                numeros=numeros(antigo) != numeros(novo), negacoes=negacoes(antigo) != negacoes(novo),
                retificacao=bool(caso["retificacao"]) and presente(caso["retificacao"], a)
                and not presente(caso["retificacao"], b),
                repeticoes=repeticoes(novo) - repeticoes(antigo))


def main():
    exigir(len(sys.argv) == 4 and sys.argv[3] in ("turbo", "large"), "uso")
    raiz = raiz_local(sys.argv[1])
    casos, selo = a3.ajuste(raiz)
    origem, antigos = campanha_a4.origem(raiz / "Tecnica")
    exigir(origem == selo, "origem")
    for caso in casos.values():
        pcm(raiz, caso)
    fonte = "large" if sys.argv[3] == "large" else "turbo16"
    entrada = "".join(str(raiz / c["caminho"]) + "\n" for c in casos.values())
    saida = subprocess.run([str(Path(sys.argv[2]).resolve()), "quality"], input=entrada.encode(), stdout=subprocess.PIPE,
                           env=os.environ | {"ENUNCY_MODEL": sys.argv[3]}).stdout.decode()
    linhas = [linha.split("\t") for linha in saida.splitlines() if linha.count("\t") == 5]
    ids = list(casos)
    for modo in ("lote-corte", "lote-inteiro", "real-corte", "real-inteiro"):
        itens = {ids[int(x[0])]: x for x in linhas if x[1] == modo}
        exigir(len(itens) == 10, f"casos em {modo}")
        medidas, difs = {}, {}
        for i, x in itens.items():
            medidas[i] = medir(antigos[i]["literal"], x[5], "")
            difs[i] = comparar(antigos[i], antigos[i]["textos"][fonte], x[5])
        fala = [i for i in ids if antigos[i]["literal"]]
        curtos = [i for i in fala if antigos[i]["classe"] == "cotidiano"]
        longo = [i for i in fala if antigos[i]["classe"] == "longo"]
        wer = lambda grupo: f"{100 * taxa([medidas[i] for i in grupo], 'palavra'):.2f}"
        cer = lambda grupo: f"{100 * taxa([medidas[i] for i in grupo], 'caractere'):.2f}"
        print(f"\n{sys.argv[3]} {modo}: falhas {sum(x[2] != '1' for x in itens.values())}, "
              f"texto sem fala {sum(medidas[i]['fp_bruto'] for i in ids)}")
        print(f"  WER/CER falas {wer(fala)}/{cer(fala)}, cotidianos {wer(curtos)}/{cer(curtos)}, "
              f"longo {wer(longo)}/{cer(longo)}, S/D/I do longo "
              + "/".join(str(medidas[longo[0]]["palavra"][k]) for k in "SDI"))
        print("  contra a A3: iguais {igual}, mesmas palavras {palavras}, fatos perdidos {fatos}, fatos recuperados "
              "{recuperados}, números {numeros}, negações {negacoes}, retificações {retificacao}, repetições novas "
              "{repeticoes}".format(**{k: sum(d[k] for d in difs.values()) for k in difs["p01"]}))
        print("  casos com palavras diferentes:", " ".join(i for i in ids if not difs[i]["palavras"]) or "nenhum")
        pausas = [float(itens[i][4]) for i in curtos]
        print(f"  até o bruto, cotidianos mediana {statistics.median(pausas):.0f}, máximo {max(pausas):.0f} ms, "
              f"longo {float(itens[longo[0]][4]):.0f} ms")
        if modo.startswith("real"):
            print("  prévia em", sum(float(itens[i][3]) >= 0 for i in fala), "de", len(fala), "falas e",
                  sum(float(itens[i][3]) >= 0 for i in ids if i not in fala), "controles")


if __name__ == "__main__":
    main()
