"""Agregados privados sujeitos à confirmação da restauração pelo monitor."""
import os
import json
import math
import statistics
import sys
from collections import defaultdict
import executor

from a3 import plano, triagem
from corpus import exigir, raiz_local


def estatistica(valores):
    v = sorted(x for x in valores if x is not None)
    if not v:
        return None
    return dict(n=len(v), mediana=statistics.median(v), p95=v[math.ceil(.95*len(v))-1], maximo=v[-1])


def taxa(itens, medida):
    total = sum(x[medida]["N"] for x in itens)
    erros = sum(x[medida][k] for x in itens for k in ("S", "D", "I"))
    return erros / total if total else None


def interferencia(serie):
    sistema = [x for x in serie if x["alvo"] == "sistema"]
    processos = {x["ms"]: x["cpu"] for x in serie if x["alvo"] == "processo"}
    altas = validas = 0
    for x in sistema:
        cpu = processos.get(x["ms"])
        gpu = x.get("gpu_externa")
        if cpu is None or x["cpu"] is None or gpu is None:
            continue
        validas += 1
        altas += gpu >= 45 or x["cpu"] - cpu >= 65
    if not validas or validas < .9 * len(sistema):
        return "incompleta"
    return "alta" if altas >= .1 * validas else "normal"


def resumir(itens):
    tempos = [i["tempos"] for i in itens]
    return dict(n=len(itens),
                intervalos_estimados=sum(len(a.get("reparos", [])) for t in tempos for a in t["tarefas"]),
                carga_alta=sum(i["interferencia"] == "alta" for i in itens),
                cobertura_insuficiente=sum(i["interferencia"] == "incompleta" for i in itens),
                wer=taxa(itens, "palavra"), cer=taxa(itens, "caractere"),
                falsos=sum(i["fp_bruto"] for i in itens),
                quadros=sum(i["recebidos"] for i in itens),
                rtf=estatistica(i["rtf"] for i in itens),
                pausa_ms=estatistica(t["transcricao"]-t["pausa"] for t in tempos),
                previa_ms=estatistica(t["previa"] for t in tempos),
                carga_ms=estatistica(t["carga_fim"]-t["carga_inicio"] for t in tempos
                                     if t["carga_inicio"] is not None),
                fila_ms=estatistica(sum(a["inicio"]-a["entrada"] for a in t["tarefas"])
                                    for t in tempos),
                inferencia_ms=estatistica(sum(a["fim"]-a["inicio"] for a in t["tarefas"])
                                          for t in tempos),
                ram_livre_min=min((i["ram_disponivel"] for i in itens
                                   if i["ram_disponivel"] is not None), default=None),
                vram_livre_min=min((i["vram_livre"] for i in itens
                                    if i["vram_livre"] is not None), default=None))


def auditar(pasta, etapas):
    monitor = (pasta/"monitor.txt").read_text(encoding="utf8").splitlines()
    aprovados = {s.split()[-2] for s in monitor if s.endswith(" OK")}
    if "retomar" in aprovados:
        aprovados.update(json.loads((pasta/"retomados.json").read_text(encoding="utf8")))
    selos = set()
    for fundo, lotes in etapas:
        for lote in lotes:
            exigir(fundo+"-"+lote in aprovados, "auditoria")
            indice = lote.split("-")[-1]
            with (pasta/fundo/(lote+".jsonl")).open(encoding="utf8") as f:
                linhas = [json.loads(linha) for linha in f]
            esperados = {f"p{int(indice):02}"} if int(indice) else {f"p{i:02}" for i in range(1, 11)}
            exigir(len(linhas) == (1 if int(indice) else 11) and
                   {x["caso"] for x in linhas if not x["aquecimento"]} == esperados, "casos")
            for pos, item in enumerate(linhas):
                exigir(item["resultado"] == "ok" and item["lote"] == lote and
                       item["previstos"] == item["recebidos"] and
                       item["aquecimento"] == (not int(indice) and pos == 0), "tentativa")
                selos.add(item["selo"])
            exigir(len(selos) == 1, "campanha")
            yield fundo, lote, [x for x in linhas if not x["aquecimento"]]


def escolher(resultados):
    # Melhor variante por modelo. Desempate determinístico sem usar latência de triagem.
    melhores = {}
    for lote, itens in resultados.items():
        nome, modo = lote.split("-")[:2]
        wer, cer = taxa(itens, "palavra"), taxa(itens, "caractere")
        exigir(wer is not None and cer is not None, "sem fala")
        chave = (wer, sum(x["fp_bruto"] for x in itens), cer, nome, modo)
        melhores[nome] = min(chave, melhores.get(nome, chave))
    gpu = sorted(v for k, v in melhores.items() if k != "cpu")
    exigir(len(gpu) == 4 and "cpu" in melhores, "triagem incompleta")
    pares = {v[-2:] for v in [*gpu[:2], melhores["cpu"]]}
    return [l for l in plano() if tuple(l.split("-")[:2]) in pares]


def selecionar(pasta):
    itens = {}
    for _, lote, linhas in auditar(pasta, [("triagem", triagem())]):
        itens[lote] = [{k: x[k] for k in ("palavra", "caractere", "fp_bruto")} for x in linhas]
    return escolher(itens)


def reunir(pasta):
    lotes = selecionar(pasta)
    exigir((pasta/"plano.txt").read_text(encoding="utf8").splitlines() == lotes, "plano")
    grupos = defaultdict(list)
    etapas = [("triagem", triagem()), ("normal", lotes), ("carga", lotes)]
    for fundo, lote, linhas in auditar(pasta, etapas):
        nome, modo, vad, rodada, indice = lote.split("-")
        regime = "frio" if int(indice) else "quente"
        for item in linhas:
            serie = item.pop("recursos")
            item["interferencia"] = interferencia(serie)
            for campo in ("ram_disponivel", "vram_livre"):
                item[campo] = min((s[campo] for s in serie if s["alvo"] == "sistema"
                                   and s[campo] is not None), default=None)
            grupos["/".join((fundo, nome, modo, vad, regime, item["classe"]))].append(item)
    return {k: resumir(v) for k, v in grupos.items()}


if __name__ == "__main__":
    sys.addaudithook(executor.bloquear)
    print("PID", os.getpid(), flush=True)
    destino = raiz_local(sys.argv[1])
    if sys.argv[2:] == ["selecionar"]:
        lotes = selecionar(destino)
        with (destino/"plano.txt").open("x", encoding="utf8") as f:
            print(*lotes, sep="\n", file=f)
        sys.exit(0)
    tabela = reunir(destino)
    with (destino/"parcial.json").open("x", encoding="utf8") as f:
        json.dump(tabela, f, indent=2, allow_nan=False)
