"""Retomar somente lotes com recibo, saída íntegra e evidência WFP do PID original."""
import json
import os
import re
import sys
from pathlib import Path

import executor
from a3 import ajuste, plano, triagem
from corpus import digest, exigir, ler, raiz_local


def recuperar(raiz, destino, progresso):
    permitidos = {f"{fase}-{lote}": (fase, lote)
                  for fase in ("triagem", "normal", "carga")
                  for lote in (triagem() if fase == "triagem" else plano())}
    origem = {}
    for registro in progresso.glob("*.json"):
        etapa = registro.stem
        exigir(etapa in permitidos, "recibo")
        fase, lote = permitidos[etapa]
        recibo = json.loads(ler(progresso, registro.name))
        sessao = recibo["sessao"]
        exigir(recibo["etapa"] == etapa and re.fullmatch(r"[a-f0-9-]{36}", sessao), "sessao")
        anterior = raiz_local(raiz/"Tecnica"/("auditoria-" + sessao))
        diario = ler(anterior, "monitor.txt").decode().splitlines()
        for nome in (f"{etapa}.txt", f"{etapa}-erro.txt", f"{fase}/{lote}.json", f"{fase}/{lote}.jsonl"):
            dados = ler(anterior, nome)
            exigir(digest(dados) == recibo["arquivos"][nome.replace("/", chr(92))].lower(), "integridade")
            if nome == etapa+".txt":
                pid = dados.splitlines()[0].decode()
                exigir(re.fullmatch(r"PID [1-9][0-9]*", pid), "PID")
                provas = [etapa+" "+pid, "Saida 0", "EVENTOS "+pid[4:]+" 0 0", etapa+" OK"]
                linhas = [s.partition(" ")[2] for s in diario]
                pos = linhas.index(provas[0])
                exigir(linhas[pos:pos+4] == provas, "auditoria anterior")
            elif nome.startswith(fase+"/"):
                with (destino/nome).open("xb") as f:
                    f.write(dados)
        origem[etapa] = sessao
    return origem


if __name__ == "__main__":
    sys.addaudithook(executor.bloquear)
    print("PID", os.getpid(), flush=True)
    raiz, destino, progresso = map(raiz_local, sys.argv[1:])
    ajuste(raiz)
    origem = recuperar(raiz, destino, progresso)
    with (destino/"retomados.json").open("x", encoding="utf8") as f:
        json.dump(origem, f)
