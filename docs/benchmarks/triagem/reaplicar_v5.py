"""Auditoria de uma sessão híbrida com 4B. Somente agregados do ajuste."""
import json
import sys
from collections import Counter

import resultado
import a3
import destaques as g
import executor
import triagem as t
from corpus import exigir, ler, raiz_local


def conferir(pasta):
    exigir(pasta.parent.name == "Tecnica" and pasta.name.startswith("hibrida-"), "sessão v4")
    t.p.c.permissao(pasta.parent.parent)
    refs, selo = a3.ajuste(pasta.parent.parent)
    plano, resumo, chave, pares = (json.loads(ler(pasta,n+".json"))
                                   for n in ("plano","resumo","chave","pares"))
    serie = plano.pop("serie")
    exigir(serie == t.assinatura(plano) == resumo["serie"] and selo == plano["selo"], "série")
    plano["serie"] = serie
    exigir(ler(pasta,"monitor.txt").decode().splitlines()[-1].endswith(" RESTAURADO"), "WFP")
    exigir(t.assinatura(pares) == resumo["pares_hash"] and
           t.assinatura(chave["itens"]) == resumo["chave_hash"], "pares")
    exigir(t.resumo(pasta, plano, verificar=chave["semente"]) ==
           (pares,chave["itens"],resumo["lotes"]), "recibos")
    lote = resumo["lotes"]["medio-99"]
    exigir(lote["n"] == 30 and not lote["corte"], "incompleto")
    total = Counter()
    for linha in ler(pasta,"medidas/medio-99-misto.jsonl").splitlines()[1:-2]:
        x = json.loads(linha)
        exigir(x["resultado"] == "ok", "falha anterior")
        bruto = x["bruto"]
        blocos, vetos = g.revisar(bruto,x.get("candidata",""))
        r = g.Rascunho(bruto,blocos)
        texto, marcas = r.montar()
        for i in reversed(range(len(blocos))):
            r.restaurar(i)
        exigir(r.montar() == (bruto,[]), "restauração")
        if not x["literal"]:
            exigir(texto == "", "silêncio")
        elif x["fonte"] != "literal":
            alvo = refs[x["caso"]]["revisao"]
            total["entradas"] += 1
            total["alteradas"] += bruto != texto
            total["com_veto"] += vetos > 0
            total.update(m[3] for m in marcas)
            for nome, versao in (("bruto",bruto), ("regras",g.v4.s.controle(bruto)),
                                 ("v4",x["entregue"]), ("v5",texto)):
                total[nome] += g.v4.trabalho(versao,alvo)
    print(dict(total))


if __name__ == "__main__":
    sys.addaudithook(executor.bloquear)
    conferir(raiz_local(sys.argv[1]))
    exigir(not executor.tentativas, "rede")
