"""Pares consecutivos da A6. Somente as duas frases sintéticas fixadas."""
from concurrent.futures import ThreadPoolExecutor
import json
import os
import sys
from time import monotonic as agora, sleep

import prioridade as p
from descarga import PASTA, Sessao, delta, exigir, executor, memoria, sha256

ORDEM = (("continuar", False), ("continuar", True),
         ("editar", True), ("editar", False),
         ("cancelar", False), ("cancelar", True))


def sintetico(nome, esperado):
    pcm = (PASTA/nome).read_bytes()
    exigir(sha256(pcm).hexdigest() == esperado, "controle sintético divergente")
    return pcm + bytes(-len(pcm) % 640)


def revisor():
    motor = p.r.campanha_a4.Motor(p.r.preparar(), "medio", 99)
    gerar = motor.abrir()
    try:
        gerar("hoje vamos testar a revisão")
        p.r.emitir(pronto=True)
        for linha in sys.stdin.buffer:
            pedido = json.loads(linha)
            inicio = agora()
            texto, tokens = gerar(pedido["texto"])
            p.r.emitir(id=pedido["id"], versao=pedido["versao"], texto=texto,
                       tokens=tokens, inicio=inicio, fim=agora())
    finally:
        motor.fechar()


def invalidar(sessao, acao):
    if acao == "cancelar":
        sessao.cancelar()
        return Sessao("", pendente=False)
    exigir(acao in ("continuar", "editar"), "ação")
    sessao.editar(sessao.texto + (" [manual]" if acao == "editar" else ""))
    return sessao


def receber(sessao, numero, resposta, zero):
    exigir(resposta["id"] == numero and resposta["texto"], "revisão")
    exigir(resposta["inicio"] < zero < resposta["fim"], "sem revisão em curso")
    anterior = sessao.texto
    sessao.concluir(resposta["versao"], resposta["texto"])
    exigir(not sessao.pendente and not sessao.revisao and sessao.texto == anterior,
           "resposta obsoleta")
    return round((resposta["fim"]-zero)*1000)


def anexar(sessao, texto):
    exigir(not sessao.cancelada and texto, "destino")
    sessao.editar((sessao.texto+" "+texto).strip())


def ditar(pool, ia, nome, pcm, destino, anterior, revisao=None):
    zero = agora()
    captura = pool.submit(p.reproduzir, pcm, zero, len(pcm)//640)
    tipo = "fala" if len(pcm) == 413*640 else "curta"
    with p.auxiliar(tipo, __file__) as voz:
        entrada, pausa, atraso = captura.result()
        exigir(entrada == pcm, "quadros")
        voz.stdin.write(entrada)
        voz.stdin.flush()
        t = json.loads(voz.stdout.readline())
        t.update(nome=nome, zero=zero, pausa=pausa, recebido=agora(),
                 host=os.getpid(), fala=voz.pid, ia=ia.pid)
        texto = t.pop("texto")
        exigir(t.pop("hash") == sha256(pcm).hexdigest(), "PCM")
        exigir(texto and (not anterior or texto == anterior), "texto divergente")
        anexar(destino, texto)
        voz.stdin.write(b"liberar\n")
        voz.stdin.flush()
        t.update(json.loads(voz.stdout.readline()))
    t["final"] = agora()
    restante = None
    if revisao:
        sessao, numero, resposta = revisao
        restante = receber(sessao, numero, resposta.result(timeout=10), zero)
    exigir(t["pausa"] <= t["inferencia"] <= t["fim"] <= t["recebido"] <=
           t["livre"] <= t["final"], "ordem")
    p.r.emitir(ciclo=nome, pronta=round((t["pronto"]-zero)*1000),
               bruto=round((t["recebido"]-pausa)*1000),
               saida=round((t["final"]-t["recebido"])*1000),
               atraso=round(atraso*1000, 2), restante=restante,
               primeira=texto.lower().startswith("hoje" if tipo == "fala" else "agora"))
    return texto, t


def ler_resposta(ia):
    return json.loads(ia.stdout.readline())


def serie(pool, ia, cpu, longo, curto):
    registros = []
    primeiro = segundo = ""
    base = memoria()
    for n, (acao, ativa) in enumerate(ORDEM, 1):
        p.r.margem(False)
        nome = f"chrome-{n}-{acao}-" + ("ativa" if ativa else "ociosa")
        sessao = Sessao("", pendente=False)
        primeiro, a = ditar(pool, ia, nome+"-1", longo, sessao, primeiro)
        revisao = None
        if ativa:
            sessao.pendente = True
            pedido = dict(id=n, versao=sessao.versao, texto=sessao.texto)
            ia.stdin.write(json.dumps(pedido).encode()+b"\n")
            ia.stdin.flush()
            revisao = (sessao, n, pool.submit(ler_resposta, ia))
        sleep(max(0, a["final"]+.05-agora()))
        destino = invalidar(sessao, acao)
        segundo, b = ditar(pool, ia, nome+"-2", curto, destino, segundo, revisao)
        esperado = {"continuar": primeiro+" ", "editar": primeiro+" [manual] ",
                    "cancelar": ""}[acao] + segundo
        exigir(destino.texto == esperado and not destino.enviada, "rascunho")
        if acao == "cancelar":
            exigir(not sessao.enviar(True) and destino is not sessao, "cancelamento")
        exigir(cpu.poll() is None and ia.poll() is None, "fundo")
        exigir(0 <= b["zero"]-a["final"] < .1, "retomada lenta")
        p.r.emitir(par=n, intervalo=round(1000*(b["zero"]-a["final"]), 2),
                   host=delta(base, memoria()))
        b["entre_pares"] = True
        registros.extend([a,b])
        sleep(.6)
    return registros


def executar():
    longo = sintetico("controle.tmp", "f952f0d539f05be10dcf1b5840b741ef11b59ece30dd232cb49e2e755afb6619")
    curto = sintetico("curta.tmp", "7facac4c3f1df10caedc6871f41e9371879742ca3b5d8f70ce50258f833922c4")
    exigir(len(curto) == 137*640, "curto")
    p.r.margem(True)
    with p.r.MARCA.open("x", encoding="ascii") as f:
        with p.auxiliar("ia", __file__) as ia, p.auxiliar("cpu") as cpu, ThreadPoolExecutor(2) as pool:
            exigir(all(ler_resposta(proc)["pronto"] for proc in (ia, cpu)), "fundo")
            p.r.iniciar_chrome(f)
            registros = serie(pool, ia, cpu, longo, curto)
        f.write(json.dumps(registros)+"\n")


if __name__ == "__main__":
    if len(sys.argv) == 1:
        executar()
    else:
        sys.addaudithook(executor.bloquear)
        {"fala": p.falar, "curta": lambda: p.falar(137), "ia": revisor}[sys.argv[1]]()
        exigir(not executor.tentativas, "rede")
