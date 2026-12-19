"""Conferência privada do ajuste A3 v3 no terminal do titular."""
import json
import sys
from collections import defaultdict

import a3
import executor
import resumo_a3
from corpus import exigir, ler, raiz_local


def preparar(pasta):
    pasta = raiz_local(pasta)
    exigir(pasta.parent.name == "Tecnica", "sessão")
    casos, selo = a3.ajuste(raiz_local(pasta.parent.parent))
    exigir(ler(pasta, "monitor.txt").decode().splitlines()[-1].endswith(" RESTAURADO"),
           "restauração")
    exigir(json.loads(ler(pasta, "resumo.json")) == resumo_a3.reunir(pasta), "resumo")
    plano = resumo_a3.selecionar(pasta)
    grupos = defaultdict(set)
    janelas = []
    fases = [("triagem", a3.triagem()), ("normal", plano), ("carga", plano)]
    for fase, lote, linhas in resumo_a3.auditar(pasta, fases):
        perfil = lote.rsplit("-", 2)[0]
        for item in linhas:
            caso = item["caso"]
            exigir(caso in casos and item["selo"] == selo, "ajuste")
            grupos[caso, item["bruto"]].add(perfil)
            for tarefa in item["tempos"]["tarefas"]:
                if tarefa.get("reparos"):
                    janelas.append((perfil, caso, tarefa))
    return casos, grupos, janelas


def mostrar(casos, grupos, janelas):
    for (caso, bruto), perfis in sorted(grupos.items()):
        ref = casos[caso]
        print(caso, ref["classe"], sorted(perfis))
        print("Literal", ref["literal"])
        print("Fatos", ref["fatos"], "Retificação", ref["retificacao"])
        print("Hipótese", repr(bruto))
        if input("Enter avança, q encerra > ").strip().lower() == "q":
            return
    for perfil, caso, tarefa in janelas:
        print(perfil, caso, "Quadros", tarefa["de"], tarefa["ate"])
        print("Reparos", tarefa["reparos"])
        print("Janela", repr(tarefa["janela"]))
        print("Acumulado", repr(tarefa["texto"]))
        if input("Enter avança, q encerra > ").strip().lower() == "q":
            return


if __name__ == "__main__":
    sys.addaudithook(executor.bloquear)
    exigir(sys.stdin.isatty() and sys.stdout.isatty(), "use um terminal privado")
    mostrar(*preparar(sys.argv[1]))
