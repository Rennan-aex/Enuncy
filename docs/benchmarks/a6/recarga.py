"""Recarga do Turbo em processos novos. Apenas o controle de voz sintética da A6."""
import json
import os
from pathlib import Path
import subprocess
import sys
from threading import Event, Thread
from time import monotonic as agora, sleep

import descarga as d
import campanha_a4
import preparar_a4

MARCA = d.PASTA/"recarga.tmp"
CHROME = d.PASTA/"chrome.tmp"
LOCAL = Path.home()/"AppData/Local"


def emitir(**dados):
    print(json.dumps(dados), flush=True)


def fala():
    base = d.memoria()
    emitir(base=agora())
    pcm = sys.stdin.buffer.read(413*640)
    d.exigir(len(pcm) == 413*640, "entrada")
    inicio = agora()
    motor = d.a3.Motor(LOCAL/"Enuncy-A3", "turbo16", True)
    dll = agora()
    motor.carregar()
    carga = agora()
    try:
        texto = b"".join(t[2] for t in motor.inferir(pcm)).decode().strip()
        emitir(texto=texto, hash=d.sha256(pcm).hexdigest(), inicio=inicio,
               dll=dll, carga=carga, fim=agora())
        d.exigir(sys.stdin.buffer.readline() == b"liberar\n", "rascunho")
    finally:
        motor.fechar()
    livre = agora()
    if sys.argv[2] == "manter":
        sleep(31)
    emitir(livre=livre, final=agora(), ram=d.delta(base, d.memoria()))


def preparar():
    base = LOCAL/"Enuncy-A4"
    fonte = preparar_a4.sha(d.BASE/"a4.cpp")
    for pasta in base.glob("build-*"):
        inv = json.loads((pasta/"build.json").read_bytes())
        if inv["config"]["fonte"] == fonte:
            preparar_a4.conferir_dlls(pasta, inv)
            d.exigir(preparar_a4.sha(base/"medio.gguf") ==
                     preparar_a4.manifesto()["medio.gguf"], "peso")
            return pasta
    raise ValueError("build da A4")


def fundo(tipo):
    if tipo == "frio":
        motor = campanha_a4.Motor(preparar(), "medio", 99)
        emitir(pronto=True)
        if sys.stdin.buffer.read(1) != b"x":
            return
        inicio = agora()
        gerar = motor.abrir()
        carga = agora()
        try:
            gerar("amanhã vamos revisar o relatório e conferir os três itens da lista")
            emitir(qinicio=inicio, qcarga=carga, qfim=agora())
            sys.stdin.buffer.read(1)
        finally:
            motor.fechar()
        return
    fim = Event()

    def aguardar():
        sys.stdin.buffer.read(1)
        fim.set()

    Thread(target=aguardar, daemon=True).start()
    if tipo == "cpu":
        emitir(pronto=True)
        while not fim.is_set():
            pass
        return
    motor = campanha_a4.Motor(preparar(), "medio", 99)
    gerar = motor.abrir()
    frase = "amanhã vamos revisar o relatório e conferir os três itens da lista"
    try:
        gerar(frase)
        emitir(pronto=True)
        chamadas = []
        while not fim.is_set():
            inicio = agora()
            _, n = gerar(frase)
            chamadas.append([inicio, agora(), n])
        emitir(chamadas=chamadas)
    finally:
        motor.fechar()


def processo(*args):
    return subprocess.Popen([sys.executable, "-E", "-s", "-B", "-S", __file__, *args],
                            stdin=subprocess.PIPE, stdout=subprocess.PIPE)


def margem(dupla):
    memoria = (d.ct.c_ulonglong*8)()
    memoria[0] = 64
    d.exigir(d.ct.windll.kernel32.GlobalMemoryStatusEx(memoria), "RAM")
    livre = int(subprocess.check_output(["nvidia-smi.exe", "--query-gpu=memory.free",
                                         "--format=csv,noheader,nounits"]))
    d.exigir(memoria[2] >= (6144 if dupla else 4096)*d.MIB and
             livre >= (6080 if dupla else 3072), "sem margem para carregar")


def tempos(t):
    pares = [("partida", "zero", "base"), ("dll", "inicio", "dll"),
             ("carga", "dll", "carga"), ("inferencia", "carga", "fim"),
             ("bruto", "zero", "recebido")]
    return {nome: round(1000*(t[b]-t[a])) for nome, a, b in pares}


def sobreposicoes(t, chamadas):
    n = sum(a < t["fim"] and b > t["zero"] for a, b, _ in chamadas)
    d.exigir(n, "sem concorrência")
    return n


def ciclo(nome, pcm, anterior, outro, manter, frio=None):
    margem(frio is not None)
    zero = agora()
    with processo("fala", "manter" if manter else "sair") as p:
        try:
            t = dict(zero=zero, **json.loads(p.stdout.readline()))
            if frio:
                frio.stdin.write(b"x")
                frio.stdin.flush()
            p.stdin.write(pcm)
            p.stdin.flush()
            resposta = json.loads(p.stdout.readline())
            t["recebido"] = agora()
            texto = resposta.pop("texto")
            d.exigir(texto and (not anterior or texto == anterior), "texto")
            rascunho = d.Sessao(texto, pendente=False)
            d.exigir(resposta.pop("hash") == d.sha256(pcm).hexdigest(), "PCM")
            t.update(resposta)
            if frio:
                t.update(json.loads(frio.stdout.readline()))
                d.exigir(t["qinicio"] < t["carga"] and t["inicio"] < t["qcarga"], "sobreposição")
                emitir(qwen_ms=round(1000*(t["qcarga"]-t["qinicio"])),
                       par_ms=round(1000*(max(t["recebido"], t["qfim"])-zero)))
            saida, _ = p.communicate(b"liberar\n", timeout=60)
            d.exigir(p.returncode == 0 and rascunho.texto == texto, "descarga")
            t.update(json.loads(saida))
            t.update(nome=nome, host=os.getpid(), fala=p.pid, ia=outro, saiu=agora())
            emitir(ciclo=nome, ms=tempos(t), ram=t.pop("ram"))
            return texto, t
        finally:
            if p.poll() is None:
                p.kill()


def iniciar_chrome(f):
    f.write("chrome\n")
    f.flush()
    limite = agora()+45
    while not CHROME.exists() and agora() < limite:
        sleep(.1)
    d.exigir(CHROME.exists(), "observador ausente")


def simultanea(f, pcm):
    registros = []
    texto = ""
    iniciar_chrome(f)
    with processo("cpu") as cpu:
        try:
            d.exigir(json.loads(cpu.stdout.readline())["pronto"], "CPU")
            for n in range(3):
                with processo("frio") as ia:
                    try:
                        d.exigir(json.loads(ia.stdout.readline())["pronto"], "IA")
                        texto, t = ciclo(f"frio{n+1}", pcm, texto, ia.pid, False, ia)
                        registros.append(t)
                    finally:
                        ia.communicate(timeout=20)
                d.exigir(ia.returncode == 0 and cpu.poll() is None, "fundo")
        finally:
            cpu.communicate(timeout=20)
    d.exigir(cpu.returncode == 0, "CPU")
    f.write(json.dumps(registros)+"\n")


def executar(frio=False):
    pcm = (d.PASTA/"controle.tmp").read_bytes()
    d.exigir(d.sha256(pcm).hexdigest() ==
             "f952f0d539f05be10dcf1b5840b741ef11b59ece30dd232cb49e2e755afb6619", "voz")
    anterior, registros = "", []
    with MARCA.open("x", encoding="ascii") as f:
        if frio:
            return simultanea(f, pcm)
        for tipo in ("base", "cpu", "chrome", "dupla"):
            if tipo == "chrome":
                iniciar_chrome(f)
            auxiliar = None
            try:
                if tipo in ("cpu", "dupla"):
                    margem(tipo == "dupla")
                    auxiliar = processo(tipo)
                    d.exigir(json.loads(auxiliar.stdout.readline())["pronto"], "fundo")
                for n in range(3):
                    ia = auxiliar.pid if tipo == "dupla" else 0
                    anterior, t = ciclo(tipo+str(n+1), pcm, anterior, ia, ia and n == 2)
                    registros.append(t)
                    if auxiliar:
                        d.exigir(auxiliar.poll() is None, "fundo interrompido")
            finally:
                if auxiliar:
                    try:
                        saida, _ = auxiliar.communicate(b"x", timeout=20)
                        d.exigir(auxiliar.returncode == 0, "controle")
                    finally:
                        if auxiliar.poll() is None:
                            auxiliar.kill()
                            auxiliar.wait()
            if tipo == "dupla":
                chamadas = json.loads(saida)["chamadas"]
                for t in registros[-3:]:
                    emitir(ciclo=t["nome"], chamadas=sobreposicoes(t, chamadas))
        sleep(1)
        f.write(json.dumps(registros)+"\n")


if __name__ == "__main__":
    if sys.argv[1:] in ([], ["--simultanea"]):
        executar(len(sys.argv) > 1)
    else:
        sys.addaudithook(d.executor.bloquear)
        fala() if sys.argv[1] == "fala" else fundo(sys.argv[1])
        d.exigir(not d.executor.tentativas, "rede")
