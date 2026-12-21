"""Controle sintético de descarga do Turbo. Executar com rede bloqueada."""
import ctypes as ct
from hashlib import sha256
import json
import os
from pathlib import Path
import subprocess
import sys
from time import monotonic, sleep

PASTA = Path(__file__).resolve().parent
BASE = PASTA.parent
sys.path.extend(map(str, [BASE, BASE/"a5", BASE/"piloto", BASE/"triagem"]))
import a3
import executor
from corpus import exigir
from integracao import Memoria, MIB, Sessao

MARCA = PASTA/"fase.tmp"


def memoria():
    m = Memoria()
    m.cb = ct.sizeof(m)
    exigir(ct.windll.psapi.GetProcessMemoryInfo(ct.c_void_p(-1), ct.byref(m), m.cb), "RAM")
    return [m.residente, m.privada]


def delta(a, b):
    return [round((fim-inicio)/MIB, 2) for inicio, fim in zip(a, b)]


def confirmar(codigo, tentativas, quadro, esperado):
    exigir(codigo == 0 and tentativas == 0, "processo ou rede")
    exigir(quadro == esperado, "entrada divergente")


def fala():
    sys.addaudithook(executor.bloquear)
    print(json.dumps(memoria()), flush=True)
    pcm = sys.stdin.buffer.read(int(sys.stdin.buffer.readline()))
    exigir(32000 <= len(pcm) <= 960000 and len(pcm) % 640 == 0, "PCM")
    inicio = monotonic()
    motor = a3.Motor(Path.home()/"AppData/Local/Enuncy-A3", "turbo16", True)
    dll = memoria()
    carga = monotonic()
    motor.carregar()
    pronto = monotonic()
    try:
        texto = b"".join(t[2] for t in motor.inferir(pcm)).decode().strip()
        exigir(texto, "controle sem fala")
        uso = memoria()
        print(json.dumps(texto), flush=True)
        exigir(sys.stdin.buffer.readline() == b"liberar\n", "rascunho")
    finally:
        motor.fechar()
    print(json.dumps(dict(dll=dll, uso=uso, livre=memoria(),
                          entrada=sha256(pcm).hexdigest(), rede=executor.tentativas,
                          dll_ms=round(1000*(carga-inicio)), carga_ms=round(1000*(pronto-carga)))),
          flush=True)
    if sys.argv[2] == "manter":
        sleep(30)
        print(json.dumps(memoria()), flush=True)
    exigir(not executor.tentativas, "rede")


def marcar(ciclo, pid, fase):
    MARCA.write_text(f"{ciclo} {os.getpid()} {pid} {fase}", encoding="ascii")


def ciclo(modo, numero, pcm, anterior):
    nome = f"{numero}-{modo}"
    host = memoria()
    inicio = monotonic()
    with subprocess.Popen([sys.executable, "-E", "-s", "-B", "-S", __file__, "fala", modo],
                          stdin=subprocess.PIPE, stdout=subprocess.PIPE) as filho:
        try:
            base = json.loads(filho.stdout.readline())
            partida = round(1000*(monotonic()-inicio))
            marcar(nome, filho.pid, "base")
            sleep(1)
            marcar(nome, filho.pid, "carga")
            filho.stdin.write(f"{len(pcm)}\n".encode()+pcm)
            filho.stdin.flush()
            texto = json.loads(filho.stdout.readline())
            sessao = Sessao(texto, pendente=False)
            exigir(not anterior or anterior == texto, "transcrição divergente")
            marcar(nome, filho.pid, "descarga")
            liberar = monotonic()
            saida, _ = filho.communicate(b"liberar\n", timeout=60)
            fim = monotonic()
            linhas = saida.splitlines()
            dados = json.loads(linhas[0])
            confirmar(filho.returncode, dados.pop("rede"), dados.pop("entrada"),
                      sha256(pcm).hexdigest())
            dados["ate_saida_ms"] = round(1000*(fim-liberar))
            if modo == "manter":
                dados["apos30"] = delta(base, json.loads(linhas[1]))
            else:
                marcar(nome, filho.pid, "encerrado")
                sleep(30)
            exigir(sessao.texto == texto, "rascunho perdido")
            dados.update(ciclo=nome, partida_ms=partida, host=delta(host, memoria()),
                         espera_ms=round(1000*(monotonic()-fim)))
            for chave in ("dll", "uso", "livre"):
                dados[chave] = delta(base, dados[chave])
            print(json.dumps(dados), flush=True)
            return sessao.texto
        finally:
            if filho.poll() is None:
                filho.kill()


def executar():
    pcm = (PASTA/"controle.tmp").read_bytes()
    pcm += bytes(-len(pcm) % 640)
    print(len(pcm)//640, sha256(pcm).hexdigest(), flush=True)
    anterior = ""
    for n in range(1, 4):
        for modo in (("manter", "sair") if n % 2 else ("sair", "manter")):
            anterior = ciclo(modo, n, pcm, anterior)
    marcar("fim", 0, "fim")


if __name__ == "__main__":
    fala() if sys.argv[1:] else executar()
