"""Análise exploratória A4 v3. Sem geração, gravação ou uso das chaves para roteamento."""
import json
import re
import sys
from collections import Counter

import resultado
import a3
import executor
import triagem as t
import seletiva
from corpus import exigir, ler, normalizar, raiz_local

DIA = r"(?:segunda|terça|quarta|quinta|sexta|sábado|domingo)(?:-feira)?"
TROCA = re.compile(rf"\b(?:na|no) {DIA}[,.]\s+não,\s+(?=(?:na|no) {DIA}\b)", re.I)
CONTROLES = (
    ("Não, envie o relatório.", "Não envie o relatório."),
    ("Saldo de -5 reais.", "Saldo de 5 reais."),
    ("Preço de R$ 30.", "Preço de R$ 300."),
    ("Execute git pull.", "Execute git push."),
    ("Fale com Ana.", "Fale com Bia."),
    ("A taxa é < 1%.", "A taxa é > 1%."),
    ("Use a chave API_KEY.", "Use a chave api_key."),
    ("Traga maçãs, não peras.", "Traga maçãs não, peras."),
)


CONTRAPROVAS = (
    ("Não! Espere.", "Não espere."),
    ("A > B e C < D", "A B > e C < D"),
    ("Mande para US.", "Mande para us."),
    ("A opção é X ou Y.", "A opção é X ou Y?"),
    ("Desative --force.", "Desative force."),
    ("Ele disse: “Não.”", "Ele disse: “Não!”"),
)


def regra(s):
    # Hipótese de bancada. O padrão pode ocorrer em citações ou fala ambígua.
    return TROCA.sub("", s, count=1) if len(TROCA.findall(s)) == 1 else s


def sinais(s):
    return bool(re.search(r"\b(?:é|hum|ahn)\s*(?:\.{3}|…)|\b(?:corrigindo|retifico|quer dizer|"
                          r"na verdade)\b|[,.]\s+não,", s, re.I))


def marcas(s):
    padrao = r"[+\-−<>!=*/%#$@&|^~]|\d+(?:[.:,]\d+)*|\bnão\b[,.:;?!]?"
    return re.findall(padrao, t.normalizar(regra(s))), re.findall(r"\b\w*_\w+\b", s)


def controles(itens):
    passam = [(a, b) for a, b in itens if not t.proteger_refino(a, b)]
    return len(itens), len(passam), sum(marcas(a) == marcas(b) for a, b in passam)


def distancia(ref, texto):
    e = executor.erros(normalizar(ref).split(), normalizar(texto).split())
    return e["S"] + e["D"] + e["I"]


def analisar(triagem, refino):
    exigir(triagem.parent == refino.parent and triagem.name.startswith("triagem-")
           and refino.name.startswith("refinamento-"), "origem")
    resultado.conferir(refino, resultado.conferir(triagem, None))
    refs, selo = a3.ajuste(triagem.parent.parent)
    print("Referências idênticas com fala", sum(bool(r["literal"]) and
          r["literal"] == r["revisao"] for r in refs.values()))
    for pasta in (triagem, refino):
        plano = json.loads(ler(pasta, "plano.json"))
        exigir(selo == plano["selo"], "selo")
        for config in t.CONFIGS:
            arquivo = "medidas/"+config+"-misto.jsonl"
            linhas = ler(pasta, arquivo).splitlines()[1:-2]
            contagem = Counter()
            for linha in linhas:
                x = json.loads(linha)
                if x["modo"] != "pausa" or not x["literal"]:
                    continue
                s = x["bruto"]
                r = seletiva.reaplicar(s, x["candidata"])
                contagem["v3_encaminhados"] += bool(r["votos"])
                contagem["v3_decisoes"] += len(r["votos"])
                contagem["v3_recuperadas"] += len(r["aceitas"])
                if x["fonte"] == "literal":
                    continue
                base = sinais(s)
                rotas = dict(todos=True, sinais=base, com_virgula=base or bool(
                    re.search(r",\s*não\b", s, re.I)), com_longos=base or len(s.split()) >= 80)
                for rota, ativa in rotas.items():
                    if ativa:
                        contagem[rota] += 1
                        contagem[rota+"_ms"] += x["fim_ms"]-x["inicio_ms"]
                if x["resultado"] == "ok":
                    contagem["aceitas"] += 1
                    contagem["vetos_extras"] += int(marcas(s) != marcas(x["entregue"]))
                ref = refs[x["caso"]]["revisao"]
                if x["classe"] == "cotidiano":
                    contagem["distancia_bruto"] += distancia(ref, s)
                    contagem["distancia_regra"] += distancia(ref, regra(s))
                else:
                    contagem["distancia_longo_bruto"] += distancia(ref, s)
                    contagem["distancia_longo_candidata"] += distancia(ref, x["candidata"])
            print(pasta.name.split("-")[0], config, {k: round(v) for k, v in contagem.items()})


if __name__ == "__main__":
    sys.addaudithook(executor.bloquear)
    print("Controles, passam v2, passam v2 com marcas", controles(CONTROLES))
    print("Contraprovas, passam v2, passam v2 com marcas", controles(CONTRAPROVAS))
    if len(sys.argv) > 1:
        analisar(*map(raiz_local, sys.argv[1:]))
