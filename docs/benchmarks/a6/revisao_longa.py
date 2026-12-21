"""Revisão de um rascunho sintético durante a segunda pausa da A6."""
from concurrent.futures import ThreadPoolExecutor
import json
import os
import sys
import tempfile
from time import monotonic as agora, sleep

import interromper as nativo
import recarga
import retomada as r
from prioridade import auxiliar, reproduzir
from descarga import PASTA, Sessao, exigir, executor, sha256, delta, memoria

MODOS = ("aguardar", "interromper", "paralelo")
ACOES = ("continuar", "editar", "cancelar")
SONDA = "hoje vamos conferir os três itens da lista"
CONTEXTO = (
    "ontem eu organizei as notas da reunião e deixei os arquivos na pasta azul "
    "a primeira ideia era entregar tudo na terça mas corrigindo a entrega ficou para quarta "
    "de manhã depois da conversa com a equipe de suporte "
    "não envie o relatório antigo porque os valores da segunda página ainda precisam de revisão "
    "na primeira seção explique como os testes foram feitos e mantenha as duas tabelas originais "
    "na segunda seção registre as diferenças encontradas durante o teste da câmera e do microfone "
    "a gravação de sexta começa com uma pausa curta e termina com barulho de chuva "
    "para a apresentação vamos separar cinco minutos para perguntas e mais dez para a demonstração "
    "o exemplo deve mostrar como salvar uma cópia local sem apagar o documento original "
    "quando terminar confira se todos os títulos continuam na mesma ordem e se as legendas "
    "estão alinhadas com as imagens eu também quero uma versão em texto simples para consultar "
    "no telefone durante a viagem antes de sair deixe uma mensagem na agenda com o endereço "
    "da sala e o horário correto do encontro "
)


def plano():
    for i, acao in enumerate(ACOES):
        for j in range(3):
            yield acao, MODOS[(i+j) % 3]


def enviar(proc, **pedido):
    proc.stdin.write(json.dumps(pedido).encode()+b"\n")
    proc.stdin.flush()


def gerar(lib, texto):
    inicio = agora()
    resultado, tokens = nativo.gerar(lib, texto)
    return dict(inicio=inicio, fim=agora(), tokens=tokens, texto=resultado)


def revisor():
    config = json.loads(sys.stdin.buffer.readline())
    motor = recarga.campanha_a4.Motor(recarga.preparar(), "medio", 99)
    curta = motor.abrir(adaptador=config["dll"])
    lib = motor.lib
    nativo.configurar(lib)
    try:
        referencia = curta(SONDA)
        recarga.emitir(pronto=True)
        with ThreadPoolExecutor(1) as pool:
            for linha in sys.stdin.buffer:
                pedido = json.loads(linha)
                lib.iniciar()
                tarefa = pool.submit(gerar, lib, pedido["texto"])
                comando = json.loads(sys.stdin.buffer.readline())
                antes = lib.progresso(int(comando["modo"] == "interromper"))
                resposta = tarefa.result(timeout=30)
                recarga.emitir(id=pedido["id"], versao=pedido["versao"], antes=antes, **resposta)
                exigir(sys.stdin.buffer.readline() == b"sonda\n", "sonda")
                lib.iniciar()
                exigir(curta(SONDA) == referencia, "contexto contaminado")
                recarga.emitir(ok=True)
    finally:
        motor.fechar()


def validar(modo, t, resp):
    exigir(resp["inicio"] < t["zero"] < t["pausa"] < resp["fim"], "revisão fora da pausa")
    exigir(0 < resp["antes"] <= resp["tokens"] < 512, "progresso")
    exigir(t["pausa"] <= t["inferencia"] <= t["fim"] <= t["recebido"] <=
           t["livre"] <= t["final"], "sequência")
    if modo == "paralelo":
        exigir(resp["fim"] > t["inferencia"], "sem concorrência")
    else:
        exigir(modo in MODOS and resp["fim"] <= t["inferencia"], "ordem")
    if modo == "interromper":
        exigir(resp["texto"] is None and resp["tokens"]-resp["antes"] <= 1, "interrupção")
    else:
        exigir(resp["texto"] and resp["tokens"] > resp["antes"], "geração incompleta")


def ensaio(pool, ia, modo, acao, numero, pcm, original, anterior):
    origem = Sessao(original)
    enviar(ia, id=numero, versao=origem.versao, texto=original)
    sleep(.05)
    destino = r.invalidar(origem, acao)
    prefixo = destino.texto
    zero = agora()
    captura = pool.submit(reproduzir, pcm, zero, 137)
    with auxiliar("curta", r.__file__) as voz:
        entrada, pausa, atraso = captura.result()
        exigir(entrada == pcm, "quadros")
        enviar(ia, modo=modo)
        resposta = pool.submit(r.ler_resposta, ia)
        if modo != "paralelo":
            resposta.result(timeout=30)
        voz.stdin.write(entrada)
        voz.stdin.flush()
        t = r.ler_resposta(voz)
        t.update(zero=zero, pausa=pausa, recebido=agora(), nome=f"chrome-{numero}-{modo}",
                 host=os.getpid(), fala=voz.pid, ia=ia.pid)
        texto = t.pop("texto")
        exigir(texto and (not anterior or texto == anterior), "texto divergente")
        exigir(t.pop("hash") == sha256(pcm).hexdigest(), "PCM")
        r.anexar(destino, texto)
        voz.stdin.write(b"liberar\n")
        voz.stdin.flush()
        t.update(r.ler_resposta(voz))
    t["final"] = agora()
    resp = resposta.result(timeout=30)
    validar(modo, t, resp)
    exigir(resp["id"] == numero and resp["versao"] == 0, "identidade")
    origem.concluir(resp["versao"], resp["texto"])
    exigir(destino.texto == (prefixo+" "+texto).strip() and not origem.revisao and
           not origem.pendente and not destino.enviada, "rascunho")
    if acao == "cancelar":
        exigir(not origem.enviar(True) and destino is not origem and not prefixo, "cancelamento")
    if acao == "editar":
        exigir(prefixo == original+" [manual]", "edição")
    ia.stdin.write(b"sonda\n")
    ia.stdin.flush()
    exigir(r.ler_resposta(ia)["ok"], "recuperação")
    t["fim_revisao"] = resp["fim"]
    recarga.emitir(ciclo=t["nome"], acao=acao, tokens=resp["tokens"], antes=resp["antes"],
                 restante=round((resp["fim"]-pausa)*1000, 1),
                 bruto=round((t["recebido"]-pausa)*1000),
                 saida=round((t["final"]-t["recebido"])*1000),
                 carga=round((t["pronto"]-zero)*1000), atraso=round(atraso*1000, 2),
                 primeira=texto.lower().startswith("agora"))
    return texto, t


def serie(pool, ia, cpu, longo, curto):
    base = memoria()
    primeiro, a = r.ditar(pool, ia, "chrome-primeiro", longo, Sessao("", pendente=False), "")
    registros = [a]
    anterior = ""
    for numero, (acao, modo) in enumerate(plano(), 1):
        recarga.margem(False)
        anterior, t = ensaio(pool, ia, modo, acao, numero, curto, CONTEXTO+primeiro, anterior)
        exigir(cpu.poll() is None and ia.poll() is None, "fundo")
        registros.append(t)
    recarga.emitir(host=delta(base, memoria()))
    return registros


def executar():
    longo = r.sintetico("controle.tmp", "f952f0d539f05be10dcf1b5840b741ef11b59ece30dd232cb49e2e755afb6619")
    curto = r.sintetico("curta.tmp", "7facac4c3f1df10caedc6871f41e9371879742ca3b5d8f70ce50258f833922c4")
    recarga.margem(True)
    with tempfile.TemporaryDirectory() as pasta, recarga.MARCA.open("x", encoding="ascii") as f:
        dll = nativo.compilar(recarga.preparar(), pasta)
        with auxiliar("ia", __file__) as ia, auxiliar("cpu") as cpu, ThreadPoolExecutor(2) as pool:
            enviar(ia, dll=str(dll))
            exigir(all(r.ler_resposta(proc)["pronto"] for proc in (ia, cpu)), "fundo")
            recarga.iniciar_chrome(f)
            registros = serie(pool, ia, cpu, longo, curto)
        f.write(json.dumps(registros)+"\n")


if __name__ == "__main__":
    if len(sys.argv) == 1:
        executar()
    else:
        sys.addaudithook(executor.bloquear)
        revisor()
        exigir(not executor.tentativas, "rede")
