"""A3 pessoal. Somente dentro de rodadas-v2, um PID por lote."""
import ctypes as ct
import json
import os
import random
import re
import sys
import time
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

import executor
from corpus import digest, exigir, ler, pcm, raiz_local, tabela, validar_item
from pessoal import dados, permissao
from recursos import Coleta

MODELOS = {"turbo8": "large-v3-turbo-q8_0", "turbo16": "large-v3-turbo",
           "large": "large-v3-q8_0", "small": "small-q8_0", "cpu": "small-q8_0"}
TOKEN = ct.CFUNCTYPE(None, ct.c_int, ct.c_int, ct.c_char_p)


def ajuste(r):
    t = r / "Tecnica"
    selo = ler(r, "Tecnica/v2.lock")
    arquivos = {k: ler(t, k + ".jsonl") for k in ("manifesto", "fichas", "autorizacoes")}
    exigir(json.dumps({k: digest(v) for k, v in arquivos.items()},
                      sort_keys=True).encode() == selo, "selo")
    permissao(r)
    # A2 grava em ordem de roteiro. Autenticar os fluxos completos, interpretar só o prefixo.
    casos, fichas = (tabela(b"\n".join(arquivos[k].splitlines()[:10]))
                     for k in ("manifesto", "fichas"))
    exigir(list(casos) == list(fichas) == [f"p{i:02}" for i in range(1, 11)], "ordem")
    for i, c in casos.items():
        exigir((c["particao"], c["classe"]) == dados(i) and c["particao"] == "ajuste"
               and re.fullmatch(f"Gravacoes/{i}-[a-f0-9]{{32}}[.]pcm", c["caminho"]), "ajuste")
        validar_item(c, fichas[i])
    return casos, digest(selo)


def janelas(n, progressiva):
    for fim in (*range(100, n, 100), n) if progressiva else (n,):
        yield max(0, fim - 500) if progressiva else 0, fim


class FalhaTranscricao(Exception):
    """Permite repetir o lote inteiro em outro processo após auditoria."""


def temporizar(tokens, duracao):
    """Interpola só intervalos ausentes ou invertidos. Não altera o texto."""
    saida = list(tokens)
    reparos = []
    i = 0
    while i < len(tokens):
        if 0 <= tokens[i][0] <= tokens[i][1]:
            i += 1
            continue
        primeiro = i
        while i < len(tokens) and not 0 <= tokens[i][0] <= tokens[i][1]:
            i += 1
        inicio = min(duracao, tokens[primeiro-1][1]) if primeiro else 0
        fim = min(duracao, tokens[i][0]) if i < len(tokens) else duracao
        if fim < inicio:
            inicio = fim = (inicio + fim) // 2
        limites = [inicio + (fim-inicio)*k//(i-primeiro) for k in range(i-primeiro+1)]
        for j, (a, b) in enumerate(zip(limites, limites[1:]), primeiro):
            reparos.append((j, *tokens[j][:2], a, b))
            saida[j] = (a, b, tokens[j][2])
    return saida, reparos


def unir(partes):
    # Congelar até o centro da interseção. Agrupar tokens BPE antes de cortar.
    palavras = []
    cortes = []
    for inicio, fim, tokens in partes:
        novos = []
        for a, b, texto in tokens:
            exigir(0 <= a <= b, "tempo de token")
            if not novos or texto.startswith(b" "):
                novos.append([inicio + a, inicio + b, texto])
            else:
                novos[-1][1] = inicio + b
                novos[-1][2] += texto
        if inicio:
            corte = (anterior + inicio) / 2
            cortes.append(corte)
            palavras = [p for p in palavras if sum(p[:2])/2 < corte]
            novos = [p for p in novos if sum(p[:2])/2 >= corte]
        else:
            palavras = []
        palavras.extend(novos)
        anterior = fim
    return b"".join(p[2] for p in palavras).decode().strip(), cortes


class Motor:
    def __init__(self, base, nome, vad):
        pasta = base / ("cpu" if nome == "cpu" else "cuda")
        self.pasta = os.add_dll_directory(str(pasta))
        self.ggml = ct.CDLL(str(pasta / "ggml.dll"))
        if nome != "cpu":
            # O carregador nativo do GGML pode ignorar add_dll_directory.
            # Resolva as dependências locais antes de registrar os backends.
            self.cuda = ct.CDLL(str(pasta / "ggml-cuda.dll"))
        self.ggml.ggml_backend_load_all_from_path.argtypes = [ct.c_char_p]
        self.ggml.ggml_backend_load_all_from_path.restype = None
        self.ggml.ggml_backend_load_all_from_path(bytes(pasta))
        if nome != "cpu":
            self.ggml.ggml_backend_dev_by_name.argtypes = [ct.c_char_p]
            self.ggml.ggml_backend_dev_by_name.restype = ct.c_void_p
            exigir(self.ggml.ggml_backend_dev_by_name(b"CUDA0"), "CUDA indisponivel")
        self.lib = ct.CDLL(str(pasta / "a3.dll"))
        self.whisper = ct.CDLL(str(pasta / "whisper.dll"))
        self.whisper.whisper_free.argtypes = [ct.c_void_p]
        self.whisper.whisper_free.restype = None
        self.lib.abrir.restype = ct.c_void_p
        self.lib.abrir.argtypes = [ct.c_char_p, ct.c_int]
        self.lib.transcrever.argtypes = [ct.c_void_p, ct.c_char_p, ct.c_int, ct.c_char_p, TOKEN]
        self.arquivo = bytes(base / ("ggml-" + MODELOS[nome] + ".bin"))
        self.gpu = nome != "cpu"
        self.vad = bytes(base / "vad.bin") if vad else None
        self.ctx = None

    def carregar(self):
        self.ctx = self.lib.abrir(self.arquivo, self.gpu)
        exigir(self.ctx, "carga")

    def inferir(self, audio):
        tokens = []
        callback = TOKEN(lambda a, b, s: tokens.append((a, b, s)))
        if self.lib.transcrever(self.ctx, audio, len(audio)//2, self.vad, callback) != 0:
            raise FalhaTranscricao("inferencia")
        return tokens

    def fechar(self):
        if self.ctx:
            self.whisper.whisper_free(self.ctx)
            self.ctx = None


def ensaio(audio, motor, progressiva, coleta, ultimo):
    n = len(audio)//640
    exigir(n > 0 and n*640 == len(audio), "quadros")
    coleta.iniciar()
    zero = time.monotonic_ns()
    tempos = dict(ativacao=0, carga_inicio=None, carga_fim=None, previa=None, tarefas=[])
    partes, quadros = [], []

    def ms():
        return (time.monotonic_ns()-zero)/1e6

    def carregar():
        coleta.fase = "carga"
        tempos["carga_inicio"] = ms()
        motor.carregar()
        tempos["carga_fim"] = ms()
        coleta.fase = "reproducao"

    def executar(a, b, entrada, lote):
        carga.result()
        inicio = ms()
        tokens, reparos = temporizar(motor.inferir(b"".join(lote)), (b-a)*20)
        partes.append((a*20, b*20, tokens))
        try:
            texto, cortes = unir(partes)
            janela = b"".join(t[2] for t in tokens).decode()
        except UnicodeDecodeError as erro:
            raise FalhaTranscricao("texto da janela") from erro
        fim = ms()
        if texto and b < n and tempos["previa"] is None:
            tempos["previa"] = fim
        tempos["tarefas"].append(dict(de=a, ate=b, entrada=entrada, inicio=inicio,
                                      fim=fim, texto=texto, tokens=len(tokens), reparos=reparos,
                                      janela=janela))
        return texto, cortes

    try:
        coleta.fase = "reproducao"
        with ThreadPoolExecutor(max_workers=1) as fila:
            residente = bool(motor.ctx)
            carga = fila.submit(lambda: None) if residente else fila.submit(carregar)
            tarefas = []
            for a, b in janelas(n, progressiva):
                while len(quadros) < b:
                    i = len(quadros)
                    time.sleep(max(0, i*20-ms())/1000)
                    quadros.append((i, ms(), audio[i*640:(i+1)*640]))
                time.sleep(max(0, b*20-ms())/1000)
                entrada = ms()
                if b == n:
                    tempos["pausa"] = entrada
                tarefas.append(fila.submit(executar, a, b, entrada, [q[2] for q in quadros[a:b]]))
            for tarefa in tarefas:
                bruto, cortes = tarefa.result()
            tempos["transcricao"] = ms()
        coleta.fase = "fim"
        exigir([q[0] for q in quadros] == list(range(n))
               and b"".join(q[2] for q in quadros) == audio, "transporte")
        tempos["primeiro_quadro"] = quadros[0][1]
        tempos["atraso_max"] = max(t-20*i for i, t, _ in quadros)
        trabalho = sum(t["fim"]-t["inicio"] for t in tempos["tarefas"])
        exigir(tempos["transcricao"]-tempos["pausa"] < 180000, "timeout")
    finally:
        if ultimo:
            motor.fechar()
        recursos = coleta.finalizar(zero)
        exigir(not coleta.falha and not executor.tentativas, "monitoramento")
    return dict(bruto=bruto, cortes=cortes, tempos=tempos, rtf=trabalho/(20*n),
                previstos=n, recebidos=len(quadros), recursos=recursos)


def triagem():
    # Uma passagem quente independente das cinco de validação.
    return [lote for lote in plano() if lote.endswith("-3-0")]


def plano():
    for rodada in range(8):
        lotes = []
        for nome in MODELOS:
            for modo in ("integral", "progressiva"):
                for vad in ("sem", "vad"):
                    for i in range(1, 11) if rodada < 3 else [0]:
                        lotes.append(f"{nome}-{modo}-{vad}-{rodada}-{i}")
        random.Random(4060 + rodada).shuffle(lotes)
        yield from lotes

def executar(base, r, destino, lote):
    exigir(lote in plano(), "lote")
    nome, modo, vad, rodada, indice = lote.split("-")
    casos, selo = ajuste(r)
    ambiente = json.loads(ler(destino, lote + ".json"))
    ordem = executor.ordem(casos, 4060, 8 if destino.name == "triagem" else int(rodada))
    ids = [f"p{int(indice):02}"] if int(indice) else [ordem[0], *ordem]
    motor = Motor(base, nome, vad == "vad")
    with (destino / (lote + ".jsonl")).open("x", encoding="utf8") as arquivo:
        for pos, i in enumerate(ids):
            caso = casos[i]
            registro = dict(lote=lote, caso=i, classe=caso["classe"], selo=selo,
                            aquecimento=not int(indice) and not pos, resultado="erro")
            try:
                coleta = Coleta(ambiente["ram_bytes"], ambiente["vram_bytes"])
                item = ensaio(pcm(r, caso), motor, modo == "progressiva", coleta, pos == len(ids)-1)
                registro.update(item)
                registro.update(executor.medir(caso["literal"], item["bruto"], ""))
                registro["resultado"] = "ok"
            except Exception as erro:
                registro["motivo"] = type(erro).__name__
                raise
            finally:
                print(json.dumps(registro, ensure_ascii=False), file=arquivo, flush=True)


if __name__ == "__main__":
    sys.addaudithook(executor.bloquear)
    if sys.argv[1:] == ["plano"]:
        print(*triagem(), sep="\n")
    else:
        print("PID", os.getpid(), flush=True)
        base = raiz_local(Path(os.environ["LOCALAPPDATA"]) / "Enuncy-A3")
        if sys.argv[1] == "prova":
            motor = Motor(base, sys.argv[2], True)
            motor.carregar()
            motor.inferir(bytes(64000))
            motor.vad = None
            motor.inferir(bytes(64000))
            motor.fechar()
            exigir(not executor.tentativas, "rede")
        elif sys.argv[1] == "ausente":
            motor = Motor(base, "cpu", False)
            motor.arquivo = bytes(base / "ausente.bin")
            exigir(not motor.lib.abrir(motor.arquivo, 0) and not executor.tentativas, "ausente")
        else:
            try:
                executar(base, raiz_local(sys.argv[1]), raiz_local(sys.argv[2]), sys.argv[3])
            except FalhaTranscricao:
                import traceback
                traceback.print_exc()
                sys.exit(42 if not executor.tentativas else 1)
