"""A5 pessoal. Dois processos dedicados, um canal local sem servidor."""
import ctypes as ct
import json
import os
from pathlib import Path
import subprocess
import sys
import time
from concurrent.futures import ThreadPoolExecutor
from dataclasses import dataclass

import a3
import a4
import campanha_a4 as campanha
import executor
import motor_v51
import seletiva
from corpus import exigir, pcm, raiz_local
from recursos import Coleta

agora = time.monotonic_ns
MIB = 2**20


class Memoria(ct.Structure):
    # PROCESS_MEMORY_COUNTERS_EX no Windows x64.
    _fields_ = [("cb", ct.c_uint32), ("falhas", ct.c_uint32)] + [
        (k, ct.c_size_t) for k in ("pico", "residente", "pp", "p", "np", "n",
                                   "pagina", "pico_pagina", "privada")]


class Amostrador(Coleta):
    def amostra(self):
        super().amostra()
        # Instâncias homônimas de python podem colidir nas tabelas PDH.
        for linha, handle in zip(self.serie[-2:], (-1, self.handle)):
            m = Memoria()
            m.cb = ct.sizeof(m)
            if ct.windll.psapi.GetProcessMemoryInfo(ct.c_void_p(handle), ct.byref(m), m.cb):
                linha.update(ram_residente=m.residente, ram_comprometida=m.privada)


@dataclass
class Sessao:
    original: str
    versao: int = 0
    pendente: bool = True
    cancelada: bool = False
    confirmar: bool = False
    enviada: bool = False
    revisao: str = ""

    def __post_init__(self):
        self.texto = self.original

    def editar(self, texto):
        self.versao += 1
        self.texto = texto
        self.confirmar = False

    def cancelar(self):
        self.editar(self.texto)
        self.cancelada = True

    def concluir(self, versao, resultado):
        if not self.pendente:
            return
        self.pendente = False
        if self.versao == versao and not self.cancelada and self.original.strip() and resultado:
            self.revisao = self.texto = resultado

    def enviar(self, foco):
        if self.cancelada or self.enviada or not foco or not self.texto.strip():
            self.confirmar = False
            return False
        self.confirmar = self.pendente
        self.enviada = not self.pendente
        return self.enviada

    def liberar(self, segundos, manual=False):
        return not self.pendente and (manual or segundos >= 300)


def margem(serie):
    sistema = [s for s in serie if s["alvo"] == "sistema"]
    return all(any(s[k] is not None for s in sistema) and
               min(s[k] for s in sistema if s[k] is not None) >= limite*MIB
               for k, limite in (("ram_disponivel", 2048), ("vram_livre", 1024)))


def ids(lote):
    if lote.startswith(("ciclo", "serial")):
        return ["p01"]
    if lote.startswith(("cpu", "parcial")):
        return ["p01", "p09", "p01", "p02"]
    return ["p01", *executor.ordem([f"p{i:02}" for i in range(1, 11)], 4060, 5)]


def responder(obj):
    print(json.dumps(obj), flush=True)


def revisar(build, lote):
    sys.addaudithook(executor.bloquear)
    cpu = lote.startswith("cpu")
    motor = campanha.Motor(build, "cpu" if cpu else "medio",
                           0 if cpu else 24 if lote.startswith("parcial") else 99)
    estado = {}
    for linha in sys.stdin:
        comando, texto = json.loads(linha)
        inicio = agora()
        if comando == "abrir":
            gerar = motor.abrir()
            motor.lib.limitar.argtypes = [ct.c_char_p]
            responder(dict(inicio=inicio, fim=agora()))
        elif comando == "fechar":
            motor.fechar()
            exigir(not executor.tentativas, "rede")
            responder(dict(fim=agora()))
            return
        else:
            exigir(comando == "revisar" and texto.strip(), "entrada")
            detalhe = {}
            try:
                if cpu:
                    saida, n = gerar(texto)
                else:
                    saida, n = motor_v51.gerar(motor.lib, texto, "medio", detalhe, estado)
                responder(dict(texto=saida, tokens=n, detalhe=detalhe, inicio=inicio, fim=agora()))
            except a4.FalhaSaida:
                responder(dict(texto=None, falha=True, detalhe=detalhe, inicio=inicio, fim=agora()))


def medir(audio, motor, pedir, carga, evento, quente, serial):
    n = len(audio)//640
    exigir(0 < n <= 9000 and len(audio) == 640*n, "capacidade")
    quadros = []
    t = {}
    zero = agora()

    def abrir():
        t["whisper_inicio"] = agora()
        motor.carregar()
        t["whisper_fim"] = agora()

    with ThreadPoolExecutor(2) as fila:
        if not quente:
            if not serial:
                carga.append(fila.submit(pedir, "abrir"))
            fala = fila.submit(abrir)
        for i in range(n):
            time.sleep(max(0, .02*i - (agora()-zero)/1e9))
            quadros.append((i, agora(), audio[i*640:(i+1)*640]))
        time.sleep(max(0, .02*n - (agora()-zero)/1e9))
        pausa = agora()
        if not quente:
            fala.result()
        entrada = b"".join(q[2] for q in quadros)
        exigir(entrada == audio and all(q[0] == i for i,q in enumerate(quadros)), "transporte")
        inicio = agora()
        bruto = b"".join(x[2] for x in motor.inferir(entrada)).decode().strip()
        direto = agora()
        regras = seletiva.regras(bruto)
        local = agora()
        sessao = Sessao(bruto)
        if serial:
            motor.fechar()
            carga.append(fila.submit(pedir, "abrir"))
        abertura = carga[0].result()
        if not quente:
            t.update(qwen_inicio=abertura["inicio"], qwen_fim=abertura["fim"])
        resposta = {}
        if bruto:
            futuro = fila.submit(pedir, "revisar", bruto)
            if evento == "editar":
                sessao.editar("edição manual")
            elif evento == "cancelar":
                sessao.cancelar()
            resposta = futuro.result()
            t.update(revisor_inicio=resposta["inicio"], revisor_fim=resposta["fim"])
        sessao.concluir(0, resposta.get("texto"))
        fim = agora()
        if evento == "editar":
            exigir(sessao.texto == "edição manual", "edição")
        if evento == "cancelar":
            exigir(not sessao.enviar(True) and sessao.texto == bruto, "cancelamento")
    t.update(ativacao=zero, primeiro=quadros[0][1], pausa=pausa, inferencia=inicio,
             direto=direto, regras=local, fim=fim)
    return dict(tempos={k:(v-zero)/1e6 for k,v in t.items()}, ns=zero, quadros=n,
                atraso=max((q[1]-zero)/1e6-20*q[0] for q in quadros), bruto=bruto,
                regras=regras, resposta=resposta, entregue=sessao.texto, evento=evento)


def executar(pasta, build, lote):
    # Único filho permitido. Antes de ler o corpus ou carregar qualquer DLL.
    with subprocess.Popen([sys.executable, "-E", "-s", "-B", "-S", __file__,
                           "revisor", str(build), lote], stdin=subprocess.PIPE,
                          stdout=subprocess.PIPE, text=True, encoding="ascii") as filho:
        sys.addaudithook(executor.bloquear)
        print("REVISOR", filho.pid, flush=True)

        def pedir(comando, texto=""):
            print(json.dumps([comando, texto]), file=filho.stdin, flush=True)
            return json.loads(filho.stdout.readline())

        raiz = pasta.parent.parent
        casos, selo = a3.ajuste(raiz)
        ambiente = json.loads((pasta/(lote+".json")).read_bytes())
        base = raiz_local(Path(os.environ["LOCALAPPDATA"])/"Enuncy-A3")
        nome = "cpu" if lote.startswith("cpu") else "large" if "large" in lote else "turbo16"
        coleta = Amostrador(ambiente["ram_bytes"], ambiente["vram_bytes"])
        coleta.auxiliar = filho.pid
        coleta.handle = int(filho._handle)
        zero = agora()
        coleta.iniciar()
        registros, carga = [], []
        corte = None
        try:
            motor = a3.Motor(base, nome, True)
            ordem = ids(lote)
            for pos, i in enumerate(ordem):
                evento = {"ciclo2":"editar", "ciclo3":"cancelar"}.get(lote)
                coleta.fase = i
                item = medir(pcm(raiz, casos[i]), motor, pedir, carga, evento,
                             pos > 0, lote.startswith("serial"))
                item.update(caso=i, classe=casos[i]["classe"], aquecimento=len(ordem)>1 and pos==0)
                registros.append(item)
                if not margem(coleta.serie):
                    corte = "memoria"
                elif i in ("p09","p10") and item["bruto"]:
                    corte = "controle"
                elif item["resposta"].get("falha"):
                    corte = "revisao"
                if corte:
                    break
            coleta.fase = "descarga"
            inicio = agora()
            motor.fechar()
            pedir("fechar")
            exigir(filho.wait(timeout=15) == 0, "revisor")
            descarga = (agora()-inicio)/1e6
            coleta.fase = "repouso_final"
            if lote.startswith("ciclo"):
                time.sleep(30)
        finally:
            serie = coleta.finalizar(zero)
        exigir(not coleta.falha and not executor.tentativas, "monitor")
        campanha.salvar(pasta/(lote+".dados"), dict(selo=selo, lote=lote, zero=zero,
                        registros=registros, recursos=serie, descarga=descarga, corte=corte))


if __name__ == "__main__":
    acao, caminho, lote = sys.argv[1:]
    if acao == "revisor":
        revisar(raiz_local(caminho), lote)
    else:
        print("PID", os.getpid(), flush=True)
        executar(raiz_local(acao), raiz_local(caminho), lote)
