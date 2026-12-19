"""Agregados privados sujeitos à confirmação da restauração pelo monitor."""
import os
import json
import math
import statistics
import sys
from collections import defaultdict
import executor

from a3 import plano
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


def resumir(itens):
    tempos = [i["tempos"] for i in itens]
    return dict(n=len(itens), wer=taxa(itens, "palavra"), cer=taxa(itens, "caractere"),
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


def reunir(pasta):
    monitor = (pasta/"monitor.txt").read_text(encoding="utf8").splitlines()
    aprovados = {s.split()[-2] for s in monitor if s.endswith(" OK")}
    grupos = defaultdict(list)
    selos = set()
    for fundo in ("normal", "carga"):
        for lote in plano():
            exigir(fundo+"-"+lote in aprovados, "auditoria")
            nome, modo, vad, rodada, indice = lote.split("-")
            regime = "frio" if int(indice) else "quente"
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
                if item["aquecimento"]:
                    continue
                serie = item.pop("recursos")
                for campo in ("ram_disponivel", "vram_livre"):
                    item[campo] = min((s[campo] for s in serie if s["alvo"] == "sistema"
                                       and s[campo] is not None), default=None)
                grupos["/".join((fundo, nome, modo, vad, regime, item["classe"]))].append(item)
    exigir(len(selos) == 1, "campanha")
    return {k: resumir(v) for k, v in grupos.items()}


if __name__ == "__main__":
    sys.addaudithook(executor.bloquear)
    print("PID", os.getpid(), flush=True)
    destino = raiz_local(sys.argv[1])
    tabela = reunir(destino)
    with (destino/"parcial.json").open("x", encoding="utf8") as f:
        json.dump(tabela, f, indent=2, allow_nan=False)
