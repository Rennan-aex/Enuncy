"""Conferência local após RESTAURADO. Imprime apenas agregados."""
import json
from math import ceil
from pathlib import Path
import re
from statistics import median
import sys

base = Path(__file__).resolve().parents[1]
sys.path.extend(map(str, [base, base/"piloto", base/"triagem"]))
from integracao import MIB, ids, margem, seletiva
import a3
import campanha_a4
from corpus import exigir, digest, ler, raiz_local
import executor


def tempos(valores):
    return [round(x, 2) for x in (median(valores), sorted(valores)[ceil(len(valores)*.95)-1],
                                  max(valores))]


def recursos(serie):
    exigir(len(serie) % 3 == 0 and serie, "amostras")
    sistema = serie[::3]
    resultado = {}
    for chave in ("ram_residente", "ram_comprometida", "vram_dedicada", "vram_compartilhada",
                  "cpu", "gpu", "paginacao", "vram_livre", "ram_disponivel"):
        escala = 1 if chave in ("cpu", "gpu") else MIB
        v = [s[chave] for s in sistema if s[chave] is not None]
        if v:
            extremo = min if chave in ("ram_disponivel","vram_livre") else max
            resultado[chave] = round(extremo(v)/escala, 2)
        if chave in ("ram_residente","ram_comprometida","vram_dedicada","vram_compartilhada","cpu"):
            pares = [(a[chave],b[chave]) for a,b in zip(serie[1::3],serie[2::3])
                     if a[chave] is not None and b[chave] is not None]
            if pares:
                resultado["par_"+chave] = round(max(a+b for a,b in pares)/escala, 2)
    resultado["intervalo_max"] = round(max(b["ms"]-a["ms"] for a,b in zip(sistema,sistema[1:])))
    for chave in ("ram_residente","vram_dedicada"):
        for alvo in ("processo","revisor"):
            linhas = [s for s in serie if s["alvo"] == alvo]
            anterior = linhas[0][chave]
            fim = linhas[-1][chave]
            if anterior is not None and fim is not None:
                resultado[f"delta_{alvo}_{chave}"] = round((fim-anterior)/MIB, 2)
            if fim is not None:
                resultado[f"fim_{alvo}_{chave}"] = round(fim/MIB, 2)
    return resultado


def resumir(dados, casos, antigos):
    lote = dados["lote"]
    itens = dados["registros"]
    plano = ids(lote)
    exigir(itens and [x["caso"] for x in itens] == plano[:len(itens)], "ordem")
    exigir(len(itens) == len(plano) or dados["corte"], "incompleto")
    exigir(margem(dados["recursos"]) or dados["corte"] == "memoria", "margem")
    r = dict(corte=dados["corte"], recursos=recursos(dados["recursos"]),
             descarga=round(dados["descarga"]), quadros=sum(x["quadros"] for x in itens),
             primeiro=max(x["tempos"]["primeiro"] for x in itens),
             atraso=max(x["atraso"] for x in itens))
    t = itens[0]["tempos"]
    for k in ("whisper","qwen"):
        r[k] = round(t[k+"_fim"]-t[k+"_inicio"])
    for pos,x in enumerate(itens):
        c = casos[x["caso"]]
        exigir(c["duracao_ms"] == x["quadros"]*20 and c["classe"] == x["classe"], "quadros")
        exigir(x["aquecimento"] == (len(plano)>1 and pos==0), "aquecimento")
        evento = {"ciclo2":"editar", "ciclo3":"cancelar"}.get(lote)
        exigir(x["evento"] == evento, "evento")
        if evento:
            exigir(x["resposta"].get("texto") and
                   x["entregue"] == ("edição manual" if evento == "editar" else x["bruto"]),
                   "resposta tardia")
        if lote.startswith("ciclo"):
            repouso = [s["ms"] for s in dados["recursos"] if s["fase"] == "repouso_final"]
            exigir(repouso and dados["recursos"][-1]["ms"]-repouso[0] >= 30000, "repouso")
    for classe in ("cotidiano","longo","silencio","ruido"):
        grupo = [x for x in itens if x["classe"] == classe and not x["aquecimento"]]
        if not grupo:
            continue
        a = dict(n=len(grupo), falhas=sum(bool(x["resposta"].get("falha")) for x in grupo))
        for chave in ("direto","regras","fim"):
            a[chave] = tempos([x["tempos"][chave]-x["tempos"]["pausa"] for x in grupo])
        if classe in ("silencio","ruido"):
            a["fp"] = sum(bool(x["bruto"] or x["entregue"]) for x in grupo)
        else:
            if lote != "cpu":
                fonte = "large" if "large" in lote else "turbo16"
                a["divergencias_a3"] = sum(x["bruto"] != antigos[x["caso"]]["textos"][fonte]
                                           for x in grupo)
            a["complementos"] = sum(seletiva.controle(x["entregue"]) != x["entregue"]
                                     for x in grupo if not x["evento"])
            ts = [x["tempos"] for x in grupo if "revisor_inicio" in x["tempos"]]
            if ts:
                for k, inicio, fim in (("fila","pausa","inferencia"),("fala","inferencia","direto"),
                                       ("espera","direto","revisor_inicio"),
                                       ("revisao","revisor_inicio","revisor_fim")):
                    a[k] = tempos([t[fim]-t[inicio] for t in ts])
        r[classe] = a
    return r


def auditar(diario, lote):
    prefixo = "par-"+lote
    linhas = [s.split(" ",1)[1] for s in diario.splitlines()]
    fim = linhas.index(prefixo+" OK")
    bloco = linhas[fim-5:fim]
    pids = []
    for i, tipo in ((0,"PID"), (2,"REVISOR")):
        exigir(re.fullmatch(prefixo+" "+tipo+r" \d+", bloco[i]), "PID")
        pids.append(bloco[i].split()[-1])
    exigir(pids[0] != pids[1] and bloco[1] == "Saida 0" and
           bloco[3:] == [f"EVENTOS {pid} 0 0" for pid in pids], "auditoria")


def main(raiz):
    casos, selo = a3.ajuste(raiz)
    anterior, antigos = campanha_a4.origem(raiz/"Tecnica")
    exigir(anterior == selo, "origem")
    vistos = set()
    for pasta in sorted((raiz/"Tecnica").glob("a5-*")):
        diario = ler(pasta,"monitor.txt").decode()
        exigir(diario.rstrip().endswith(" RESTAURADO"), "monitor")
        exigir(" controle OK" in diario and " ausenteWhisper OK" in diario and
               " ausenteQwen OK" in diario, "controles")
        resumo = json.loads(ler(pasta,"resumo.json"))
        for lote, recibo in resumo.items():
            exigir(re.fullmatch(r"[a-z0-9-]+",lote), "lote")
            if recibo in ("sem-margem","corte-anterior"):
                print(lote, recibo)
                continue
            exigir(lote not in vistos, "lote repetido")
            vistos.add(lote)
            auditar(diario,lote)
            bruto = ler(pasta,lote+".dados")
            exigir(digest(bruto).lower() == recibo.lower(), "recibo")
            dados = json.loads(bruto)
            exigir(dados["selo"] == selo and dados["lote"] == lote, "serie")
            print(lote, json.dumps(resumir(dados, casos, antigos)))
    exigir(vistos == {"turbo","large","cpu","serial","parcial","carga-turbo","carga-large",
                      "ciclo1","ciclo2","ciclo3"}, "matriz incompleta")


if __name__ == "__main__":
    sys.addaudithook(executor.bloquear)
    main(raiz_local(sys.argv[1]))
