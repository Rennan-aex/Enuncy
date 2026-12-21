"""A6 sintética. Fala integral e quatro revisões opcionais de outro rascunho."""
from concurrent.futures import ThreadPoolExecutor
from contextlib import contextmanager
import json
import os
import subprocess
import sys
from time import monotonic as agora, sleep

import recarga as r
from descarga import PASTA, Sessao, a3, delta, exigir, executor, memoria, sha256

ORDEM = ("paralelo", "prioridade", "prioridade", "paralelo", "paralelo", "prioridade")
QUADROS = 413
TAREFAS = 4


def falar(quadros=QUADROS):
    inicio = agora()
    motor = a3.Motor(r.LOCAL/"Enuncy-A3", "turbo16", True)
    motor.carregar()
    pronto = agora()
    try:
        pcm = sys.stdin.buffer.read(quadros*640)
        exigir(len(pcm) == quadros*640, "PCM incompleto")
        inferencia = agora()
        texto = b"".join(t[2] for t in motor.inferir(pcm)).decode().strip()
        r.emitir(texto=texto, hash=sha256(pcm).hexdigest(), inicio=inicio,
                 pronto=pronto, inferencia=inferencia, fim=agora())
        exigir(sys.stdin.buffer.readline() == b"liberar\n", "confirmação do host")
    finally:
        motor.fechar()
    r.emitir(livre=agora())


def revisar():
    motor = r.campanha_a4.Motor(r.preparar(), "medio", 99)
    gerar = motor.abrir()
    frase = "amanhã vamos revisar o relatório e conferir os três itens da lista"
    try:
        gerar(frase)
        r.emitir(pronto=True)
        for linha in sys.stdin.buffer:
            exigir(linha == b"revisar\n", "pedido")
            inicio = agora()
            tokens = [gerar(frase)[1] for _ in range(TAREFAS)]
            r.emitir(qinicio=inicio, qfim=agora(), tokens=tokens)
    finally:
        motor.fechar()


@contextmanager
def auxiliar(tipo, script=__file__):
    with subprocess.Popen([sys.executable, "-E", "-s", "-B", "-S", script, tipo],
                          stdin=subprocess.PIPE, stdout=subprocess.PIPE) as p:
        try:
            yield p
            p.communicate(timeout=20)
            exigir(p.returncode == 0, tipo)
        finally:
            if p.poll() is None:
                p.kill()


def disparar(ia):
    ia.stdin.write(b"revisar\n")
    ia.stdin.flush()


def conferir(modo, t):
    exigir(t["pausa"] <= t["inferencia"] <= t["fim"] <= t["recebido"] <=
           t["livre"] <= t["saiu"], "sequência")
    exigir(t["pausa"] <= t["qinicio"] < t["qfim"], "revisão")
    if modo == "prioridade":
        exigir(t["qinicio"] >= t["saiu"], "revisão antecipada")
    else:
        exigir(modo == "paralelo" and t["qinicio"] < t["fim"] and
               t["qfim"] > t["inferencia"], "sem concorrência")


def reproduzir(pcm, zero, quadros=QUADROS):
    blocos = []
    atraso = 0
    for i in range(quadros):
        alvo = zero+i*.02
        sleep(max(0, alvo-agora()))
        atraso = max(atraso, agora()-alvo)
        blocos.append(pcm[640*i:640*(i+1)])
    sleep(max(0, zero+quadros*.02-agora()))
    return b"".join(blocos), agora(), atraso


def ciclo(ia, modo, numero, pcm, anterior, tokens):
    r.margem(False)
    base = memoria()
    with ThreadPoolExecutor(1) as pool:
        zero = agora()
        captura = pool.submit(reproduzir, pcm, zero)
        with auxiliar("fala") as p:
            entrada, pausa, atraso = captura.result()
            exigir(entrada == pcm, "transporte")
            if modo == "paralelo":
                disparar(ia)
            p.stdin.write(entrada)
            p.stdin.flush()
            t = json.loads(p.stdout.readline())
            t.update(zero=zero, pausa=pausa, recebido=agora(), host=os.getpid(),
                     fala=p.pid, ia=ia.pid, nome=f"chrome-{numero}-{modo}")
            texto = t.pop("texto")
            exigir(t.pop("hash") == sha256(pcm).hexdigest(), "integridade")
            exigir(texto and (not anterior or texto == anterior), "texto divergente")
            rascunho = Sessao(texto, pendente=False)
            p.stdin.write(b"liberar\n")
            p.stdin.flush()
            t.update(json.loads(p.stdout.readline()))
        t["saiu"] = agora()
        if modo == "prioridade":
            disparar(ia)
        t.update(json.loads(ia.stdout.readline()))
        t["final"] = agora()
        atual = t.pop("tokens")
        exigir(len(atual) == TAREFAS and (not tokens or atual == tokens), "carga diferente")
        exigir(rascunho.texto == texto, "rascunho")
        conferir(modo, t)

    def ms(a, b):
        return round(1000*(t[b]-t[a]))

    r.emitir(ciclo=t["nome"], carga=ms("zero", "pronto"), bruto=ms("pausa", "recebido"),
             saida=ms("recebido", "saiu"), fila=ms("pausa", "qinicio"),
             revisao=ms("pausa", "qfim"), atraso=round(atraso*1000, 2),
             primeira=texto.lower().startswith("hoje"), host=delta(base, memoria()))
    return texto, atual, t


def executar():
    pcm = (PASTA/"controle.tmp").read_bytes()
    exigir(sha256(pcm).hexdigest() ==
           "f952f0d539f05be10dcf1b5840b741ef11b59ece30dd232cb49e2e755afb6619", "voz")
    r.margem(True)
    registros = []
    texto, tokens = "", []
    with r.MARCA.open("x", encoding="ascii") as f:
        with auxiliar("ia") as ia, auxiliar("cpu") as cpu:
            exigir(all(json.loads(p.stdout.readline())["pronto"] for p in (ia, cpu)), "fundo")
            r.iniciar_chrome(f)
            for numero, modo in enumerate(ORDEM, 1):
                texto, tokens, t = ciclo(ia, modo, numero, pcm, texto, tokens)
                exigir(cpu.poll() is None, "CPU")
                registros.append(t)
        sleep(1)
        f.write(json.dumps(registros)+"\n")


if __name__ == "__main__":
    if not sys.argv[1:]:
        executar()
    else:
        sys.addaudithook(executor.bloquear)
        {"cpu": lambda: r.fundo("cpu"), "fala": falar, "ia": revisar}[sys.argv[1]]()
        exigir(not executor.tentativas, "rede")
