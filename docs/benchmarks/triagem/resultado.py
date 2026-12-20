"""Reconfere sessões completas da A4 v2 sem carregar modelos ou imprimir textos."""
import json
import sys
from collections import Counter, defaultdict
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
sys.path.insert(0, str(Path(__file__).resolve().parents[1]/"piloto"))
import comparar
import triagem as t
import votos_a4 as v
from corpus import exigir, ler, raiz_local


def avaliar(grupo):
    return (grupo["vitorias"] > grupo["derrotas"] and not any(grupo[k] for k in
            ("bloqueios", "aquecimentos_falhos", "novos", "pendentes", "falsos", "cortes")))


def conferir(pasta, origem):
    exigir(pasta.parent.name == "Tecnica", "local")
    t.p.c.permissao(pasta.parent.parent)

    def abrir(nome):
        return json.loads(ler(pasta, nome+".json"))

    plano, resumo = abrir("plano"), abrir("resumo")
    serie = plano.pop("serie")
    exigir(t.assinatura(plano) == serie == resumo["serie"] and
           t.p.c.sha(pasta.parent/"v2.lock") == plano["selo"], "série")
    plano["serie"] = serie
    exigir(ler(pasta, "monitor.txt").decode().splitlines()[-1].endswith(" RESTAURADO"), "WFP")
    exigir(set(resumo["lotes"]) == set(t.CONFIGS), "sessão incompleta")
    if origem:
        exigir(abrir("origem") == origem, "triagem divergente")
    pares, chave, notas = abrir("pares"), abrir("chave"), abrir("assistida")
    exigir(t.assinatura(pares) == notas["pares_hash"] == resumo["pares_hash"]
           and t.assinatura(chave["itens"]) == resumo["chave_hash"], "pacote")
    grupos = defaultdict(Counter)
    tempos = defaultdict(list)
    exigir(t.resumo(pasta, plano, verificar=chave["semente"]) ==
           (pares, chave["itens"], resumo["lotes"]), "recibos e pares")
    for config in t.CONFIGS:
        nome = config+"-misto"
        lote = resumo["lotes"][config]
        arq = "medidas-"+nome
        exigir(t.p.c.digest(ler(pasta, "recibos/"+arq+".json")) == lote["hash"], "recibo")
        itens = list(t.casos(config.split("-")[0], plano, {}, bool(origem)))
        exigir(not lote["corte"] and lote["n"] == len(itens)-1, "corte antecipado")
        xs = [json.loads(s) for s in ler(pasta, "medidas/"+nome+".jsonl").splitlines()][:-2]
        for x in xs[1:]:
            key = config, x["modo"], x["fonte"]
            g = grupos[key]
            g["aquecimentos_falhos"] = int(xs[0]["resultado"] != "ok")
            tempos[key, x["classe"]].append(x)
            if x["resultado"] != "ok":
                g["bloqueios"] += 1
            else:
                exigir(x["resultado"] == "ok" and x["revisao"] == x["entregue"], "entrega")
            if not x["literal"]:
                g["falsos"] += int(bool(x["entregue"].strip()))
    for item, voto in zip(chave["itens"], notas["votos"], strict=True):
        exigir(item["indice"] == voto["indice"], "índice")
        v.validar(voto)
        g = grupos[item["perfil"], item["modo"], item["fonte"]]
        if not pares[item["indice"]]["literal"]:
            continue
        g["pendentes"] += int(bool(v.pendente(dict(voto, origem="assistida"))))
        r = t.p.a4.comparar(*[voto[k] for k in ("ba" if item["bruto"] else "ab")])
        g[("derrotas", "empates", "vitorias")[1+r["preferencia"]]] += 1
        for k in ("novos", "persistentes", "reparados"):
            g[k] += len(r[k])
    for key, g in sorted(grupos.items()):
        print(*key, dict(g), "ganho textual confirmado", avaliar(g))
        for classe in ("cotidiano", "longo"):
            print(classe, comparar.tempos(tempos[key, classe]))
    return dict(serie=serie, resumo=t.assinatura(resumo))


if __name__ == "__main__":
    sys.addaudithook(t.p.c.executor.bloquear)
    a, b = map(raiz_local, sys.argv[1:])
    exigir(a.parent == b.parent and a.name.startswith("triagem-") and
           b.name.startswith("refinamento-"), "sessões")
    conferir(b, conferir(a, None))
