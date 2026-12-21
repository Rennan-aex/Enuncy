"""Leitura PDH separada, sem acesso ao áudio ou aos modelos."""
import json
from time import monotonic, sleep
from descarga import MARCA, MIB
from recursos import Coleta


def dedicada(valores, pid):
    usos = [v for k, v in valores.items() if k.startswith(f"pid_{pid}_")]
    return sum(usos) if usos else None


def resumo(linhas):
    saida = {}
    for i, chave in enumerate(("ram_livre", "gpu_total", "host", "fala"), 1):
        serie = [x[i] for x in linhas]
        presentes = [v for v in serie if v is not None]
        if presentes:
            saida[chave] = [None if v is None else round(v/MIB, 2)
                            for v in (serie[0], min(presentes), max(presentes), serie[-1])]
    return saida


def observar():
    c = Coleta(None, None)
    limite = monotonic()+540
    atual = None
    linhas = []
    try:
        while monotonic() < limite:
            sleep(.1)
            try:
                nome, host, fala, fase = MARCA.read_text(encoding="ascii").split()
            except (FileNotFoundError, ValueError, PermissionError):
                continue
            if nome != atual:
                if linhas:
                    print(atual, json.dumps(resumo(linhas)), flush=True)
                if nome == "fim":
                    return
                atual, linhas = nome, []
            if c.pdh.PdhCollectQueryData(c.query):
                raise ValueError("PDH")
            gpu = c.valores("dedicada_proc")
            sistema = c.valores("dedicada")
            linhas.append((fase, c.valores("disponivel").get("total"),
                           sum(sistema.values()) if sistema else None,
                           dedicada(gpu, host), dedicada(gpu, fala)))
        raise TimeoutError("série incompleta")
    finally:
        c.pdh.PdhCloseQuery(c.query)


if __name__ == "__main__":
    observar()
