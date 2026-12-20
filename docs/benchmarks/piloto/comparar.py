"""Audita o piloto restaurado e imprime somente medidas agregadas."""
import json
import math
import statistics
import sys
from collections import Counter
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
import piloto as p
from campanha_a4 import assinatura, matriz, recuperar, tentativas
from corpus import digest, exigir, ler, raiz_local
from pessoal import permissao


def dados(pasta, arquivo):
    return json.loads(ler(pasta, arquivo))


def validar(pasta, nome, h, plano, itens):
    etapa = "medidas-"+nome
    arq = "recibos/"+etapa+".json"
    exigir(digest(ler(pasta, arq)) == h, "recibo")
    recibo = dados(pasta, arq)
    exigir("piloto-"+recibo["sessao"] == pasta.name and recibo["etapa"] == etapa, "sessão")
    for k in (etapa+".txt", etapa+"-erro.txt", "medidas/"+nome+".json", "medidas/"+nome+".jsonl"):
        exigir(digest(ler(pasta, k)) == recibo["arquivos"][k.replace("/", "\\")].lower(), "hash")
    diario = [s.partition(" ")[2] for s in ler(pasta, "monitor.txt").decode().splitlines()]
    pid = ler(pasta, etapa+".txt").decode().splitlines()[0]
    pos = diario.index(etapa+" "+pid)
    exigir(pid.startswith("PID ") and pid[4:].isdigit() and diario[-1] == "RESTAURADO"
           and "controle OK" in diario and "resumo OK" in diario
           and diario[pos+1:pos+4] == ["Saida 0", "EVENTOS "+pid[4:]+" 0 0", etapa+" OK"], "WFP")
    xs = [json.loads(s) for s in ler(pasta, "medidas/"+nome+".jsonl").splitlines()]
    carga, amostras = xs.pop(), xs.pop()
    exigir(not amostras["falha"] and carga["carga_ms"] >= 0, "coleta")
    for x, esperado in zip(xs, tentativas(itens, plano), strict=True):
        exigir(all(x[k] == v for k, v in esperado.items()) and x["fim_ms"] >= x["inicio_ms"] >= 0
               and x["config"]+"-"+x["fonte"] == nome
               and x["resultado"] in ("ok", "falha_modelo"), "medida")
        if x["resultado"] == "ok":
            exigir(x["entregue"] == x["revisao"] and (
                not x["bruto"] and not x["entregue"] or
                x["bruto"] and not p.proteger(x["bruto"], x["entregue"])), "proteção")
        else:
            exigir(x["entregue"] == x["bruto"] and x["revisao"] is None
                   and x["motivo"] in p.a4.FALHAS, "fallback")
    return xs, amostras["recursos"], carga["carga_ms"]


def tempos(xs):
    t = sorted(x["fim_ms"]-x["inicio_ms"] for x in xs)
    if not t:
        return None
    return [len(t), round(statistics.median(t)), round(t[math.ceil(.95*len(t))-1]), round(max(t))]


def agregar(lotes):
    xs = [x for lote, _, _ in lotes for x in lote if not x["aquecimento"]]
    rs = [s for _, serie, _ in lotes for s in serie]
    return dict(n=len(xs), falhas=Counter(x.get("bloqueio") or x["motivo"]
                for x in xs if x["resultado"] != "ok"),
                aquecimentos_falhos=sum(lote[0]["resultado"] != "ok" for lote, _, _ in lotes),
                alterados=sum(x["resultado"] == "ok" and x["revisao"] != x["bruto"] for x in xs),
                cotidianos=tempos([x for x in xs if x["classe"] == "cotidiano"]),
                longos=tempos([x for x in xs if x["classe"] == "longo"]),
                carga_ms=round(statistics.median(t for _, _, t in lotes)),
                mib={k: round(op(s[k] for s in rs if s["alvo"] == alvo and s[k] is not None)/2**20)
                     for alvo, op, campos in (
                         ("sistema", min, ("ram_disponivel", "vram_livre")),
                         ("processo", max, ("ram_residente", "ram_comprometida",
                                            "vram_dedicada", "vram_compartilhada")))
                     for k in campos})


def comparar(original, pasta):
    exigir(original.parent == pasta.parent and pasta.parent.name == "Tecnica"
           and pasta.name.startswith("piloto-"), "local")
    permissao(pasta.parent.parent)
    plano, base = dados(pasta, "plano.json"), dados(original, "dados.json")
    resumo = dados(pasta, "resumo.json")
    for obj in (plano, base):
        h = obj.pop("serie")
        exigir(assinatura(obj) == h and digest(ler(pasta.parent, "v2.lock")) == obj["selo"], "selo")
        obj["serie"] = h
    exigir(all(plano[k] == base[k] for k in ("casos", "selo", "ambiente", "python"))
           and plano["configs"] == list(p.CONFIGS) and plano["prompt"] == p.INSTRUCAO
           and base["camadas"]["medio"] == 99 and base["camadas"]["grande"] == 24
           and resumo["serie"] == plano["serie"]
           and assinatura(dados(pasta, "pares.json")) == resumo["pares_hash"]
           and assinatura(dados(pasta, "chave.json")["itens"]) == resumo["chave_hash"], "origem")
    progresso = raiz_local(pasta.parent/("progresso-a4-"+base["serie"]))
    elegiveis = []
    for config in p.CONFIGS:
        perfil = config.split("-")[0]
        for fontes in (("literal",), ("large", "turbo16")):
            antes, depois = [], []
            for fonte in fontes:
                nome = config+"-"+fonte
                if nome not in resumo["lotes"]:
                    print(nome, "sem medição")
                    continue
                lote = f"normal-{perfil}-pausa-{fonte}-3"
                itens = matriz()[lote]
                antes.append(recuperar(progresso, original, lote, itens, base))
                depois.append(validar(pasta, nome, resumo["lotes"][nome], plano, itens))
                elegiveis.extend(dict(x, perfil=config) for x in depois[-1][0]
                                  if x["resultado"] == "ok")
            if antes:
                print(config, fontes, "base", agregar(antes), "piloto", agregar(depois))
    chave = dados(pasta, "chave.json")
    pares, itens = zip(*p.a4.pares(elegiveis, chave["semente"]))
    exigir(list(pares) == dados(pasta, "pares.json") and list(itens) == chave["itens"], "pares")


if __name__ == "__main__":
    sys.addaudithook(p.c.executor.bloquear)
    comparar(*map(raiz_local, sys.argv[1:]))
