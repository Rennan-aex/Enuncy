"""A2. Apenas respostas simuladas, sem motores ou pesos."""
import sys

tentativas = 0


def bloquear(evento, args):
    global tentativas
    if evento.startswith(("socket.", "subprocess.", "os.system")):
        tentativas += 1
        raise PermissionError("offline")


if __name__ == "__main__":
    sys.addaudithook(bloquear)

import json
import random
import time
import uuid
from pathlib import Path
from queue import Queue, Full
from threading import Thread

from corpus import (digest, exigir, ler, normalizar, objeto, pcm, preparar,
                    raiz_local, texto)
from recursos import Coleta, cobertura


def erros(ref, saida):
    if ref == saida:
        return dict(S=0, D=0, I=0, N=len(ref))
    # Custo, S, D, I. min estável mantém a prioridade da diagonal.
    linha = [(i, 0, 0, i) for i in range(len(saida)+1)]
    for j, a in enumerate(ref, 1):
        nova = [(j, 0, j, 0)]
        for i, b in enumerate(saida, 1):
            c, s, d, ins = linha[i-1]
            diag = (c+(a != b), s+(a != b), d, ins)
            c, s, d, ins = linha[i]
            excluir = (c+1, s, d+1, ins)
            c, s, d, ins = nova[-1]
            inserir = (c+1, s, d, ins+1)
            nova.append(min(diag, excluir, inserir, key=lambda t: t[0]))
        linha = nova
    _, s, d, i = linha[-1]
    return dict(S=s, D=d, I=i, N=len(ref))


def medir(literal, bruto, revisado):
    a, b = normalizar(literal), normalizar(bruto) if literal else ""
    return dict(palavra=erros(a.split(), b.split()), caractere=erros(a, b),
                fp_bruto=int(not literal and bool(bruto.strip())),
                fp_revisado=int(not literal and bool(revisado.strip())))


def ordem(ids, semente, rodada):
    lista = sorted(ids)
    random.Random(semente + rodada).shuffle(lista)
    return lista


def reproduzir(dados, tempos, cont, coleta, atraso_ms=0, capacidade=100):
    fila = Queue(capacidade)
    recebidos = []
    zero = time.monotonic_ns()

    def ms():
        return (time.monotonic_ns() - zero) / 1e6

    def esperar(alvo):
        restante = alvo - ms()
        if restante > 0:
            time.sleep(restante / 1000)

    def consumir():
        tempos["carga_inicio"] = ms()
        time.sleep(atraso_ms / 1000)
        tempos["carga_fim"] = ms()
        while (item := fila.get()) is not None:
            i, entrada, bloco = item
            inicio = ms()
            recebidos.append((i, bloco))
            tempos["tarefas"].append(dict(quadro=i, entrada=entrada, inicio=inicio, fim=ms()))

    coleta.fase = "carga"
    worker = Thread(target=consumir)
    worker.start()
    try:
        for i in range(cont["previstos"]):
            esperar(i*20)
            entrada = ms()
            if i == 0:
                tempos["primeiro_quadro"] = entrada
            if tempos["carga_fim"] is not None:
                coleta.fase = "reproducao"
            try:
                fila.put_nowait((i, entrada, dados[i*640:(i+1)*640]))
            except Full:
                cont["perdidos"] += 1
        esperar(cont["previstos"]*20)
        tempos["pausa"] = ms()
        coleta.fase = "fim"
    finally:
        fila.put(None)
        worker.join()
    indices = [i for i, _ in recebidos]
    cont["recebidos"] = len(indices)
    cont["duplicados"] = len(indices) - len(set(indices))
    return zero, (indices == list(range(cont["previstos"]))
                  and b"".join(b for _, b in recebidos) == dados)


def tentativa(c, carregar, resposta, coleta, timeout, atraso=0, capacidade=100):
    tempos = dict(ativacao=0, primeiro_quadro=None, previa=None, carga_inicio=None,
                  carga_fim=None, pausa=None, transcricao=None, revisao=None, tarefas=[])
    cont = dict(previstos=c["duracao_ms"]//20, recebidos=0, duplicados=0, perdidos=0,
                truncamentos=0, tokens_entrada=0, tokens_saida=0,
                **medir("", "", ""))
    registro = dict(versao=1, caso=c["id"], execucao=uuid.uuid4().hex, tempos=tempos,
                    contadores=cont, notas=[], resultado="erro", bruto=None, revisado=None,
                    recursos=[], motivo="preparacao")
    zero = time.monotonic_ns()
    iniciada = False
    try:
        dados = carregar()
        coleta.iniciar()
        iniciada = True
        zero, correto = reproduzir(dados, tempos, cont, coleta, atraso, capacidade)
        exigir(correto, "quadros")
        registro["bruto"] = resposta[0]
        tempos["transcricao"] = (time.monotonic_ns()-zero)/1e6
        registro["revisado"] = resposta[1]
        tempos["revisao"] = (time.monotonic_ns()-zero)/1e6
        cont.update(medir(c["literal"], *resposta))
        tempos["pausa_ate_revisao"] = tempos["revisao"] - tempos["pausa"]
        exigir(0 <= tempos["primeiro_quadro"] <= tempos["pausa"] <= tempos["transcricao"]
               <= tempos["revisao"] and all(0 <= q["entrada"] <= q["inicio"] <= q["fim"]
                                          for q in tempos["tarefas"]), "intervalos")
        registro.update(resultado="ok", motivo="simulacao sem previa, tokens, alocador ou "
                        "avaliadores; contadores inaplicaveis ou indisponiveis nulos")
        if tempos["revisao"] > timeout:
            registro.update(resultado="timeout", motivo="limite total excedido")
    except (ValueError, OSError) as exc:
        registro["motivo"] = "quadros" if str(exc) == "quadros" else "falha local"
    finally:
        if iniciada:
            registro["recursos"] = coleta.finalizar(zero)
            if coleta.falha or not registro["recursos"]:
                registro.update(resultado="erro", motivo="coleta incompleta")
        cont["tentativas_rede"] = tentativas
        if tentativas:
            registro.update(resultado="erro", motivo="rede")
    return registro


def sondar():
    """Exercita PDH sem abrir campanha nem supor capacidades de memória."""
    controle = dict(id="ctl", duracao_ms=2000, literal="")
    r = tentativa(controle, lambda: bytes(64000), ("", ""), Coleta(None, None),
                  timeout=5000, atraso=300)
    exigir(r["resultado"] == "ok", "sonda")
    return cobertura(r["recursos"])


def conferir_log(raiz, nome, itens, cfg, config, rodada, sequencia):
    linhas = ler(raiz, nome).decode("utf8").splitlines()
    exigir(len(linhas) == len(sequencia)+1, "serie incompleta")
    ids = set()
    for n, (linha, i) in enumerate(zip(linhas, [sequencia[0], *sequencia])):
        r = json.loads(linha, object_pairs_hook=objeto)
        exigir(r["execucao"] not in ids and r["caso"] == i and r["versao"] == 1
               and r["ordem"] == max(1, n) and r["repeticao"] == rodada
               and r["aquecimento"] is (n == 0) and r["regime"] == "quente"
               and r["configuracao"] == digest(config) and r["resultado"] == "ok", "serie")
        ids.add(r["execucao"])
        exigir(digest(ler(raiz, r["ambiente"] + ".json")) == r["ambiente"], "ambiente")
        c = itens[i]
        t, cont = r["tempos"], r["contadores"]
        total = c["duracao_ms"]//20
        exigir(cont["previstos"] == cont["recebidos"] == total
               and [q["quadro"] for q in t["tarefas"]] == list(range(total))
               and t["revisao"] <= cfg["timeout_ms"] and t["pausa"] >= c["duracao_ms"]
               and cont["perdidos"] == cont["duplicados"] == cont["tentativas_rede"] == 0,
               "reproducao")
        exigir((r["bruto"], r["revisado"]) == (c["literal"], c["revisao"])
               and medir(c["literal"], c["literal"], c["revisao"]).items() <= cont.items(),
               "resposta")


def executar(raiz, rodada, pessoal=False):
    fonte = raiz
    casos, selo = preparar(raiz, pessoal=pessoal)
    if pessoal:
        raiz = raiz / "Tecnica"
    ambiente = ler(raiz, "ambiente.json")
    a = json.loads(ambiente, object_pairs_hook=objeto)
    exigir(all(texto(a[k]) for k in ("gpu", "cpu", "disco", "windows", "driver", "cuda",
                                      "energia", "fundo", "ram", "python")), "ambiente")
    exigir(all(type(a[k]) is int and a[k] > 0 for k in
               ("nucleos", "ram_bytes", "vram_bytes")), "capacidades")
    exigir(type(a["reinicio"]) is bool, "reinicio")
    cfg = dict(protocolo="pessoal-v2" if pessoal else "e712cb187edf903f7aaba58c845a15f8e3b366b1", selo=selo,
               manifesto=digest(ler(raiz, "manifesto.jsonl")), semente=4060,
               timeout_ms=200000, backend="simulado", threads=1, fila=100,
               executor={p: digest(Path(__file__).with_name(p).read_bytes())
                         for p in ("executor.py", "corpus.py", "recursos.py", "validar.py")})
    if pessoal:
        for p in ("pessoal.py", "pessoal.txt"):
            cfg["executor"][p] = digest(Path(__file__).with_name(p).read_bytes())
    config = json.dumps(cfg, sort_keys=True).encode()
    for dados in (config, ambiente):
        p = raiz / (digest(dados) + ".json")
        if not p.exists():
            with p.open("xb") as f:
                f.write(dados)
        exigir(ler(raiz, p.name) == dados, "tabela")
    itens = {c["id"]: c for c in casos}
    sequencia = ordem(itens, cfg["semente"], rodada)
    aquecimento = itens[sequencia[0]]
    nome = uuid.uuid4().hex + ".jsonl"
    with (raiz / nome).open("x", encoding="utf8") as log:
        for n, i in enumerate([aquecimento["id"], *sequencia]):
            c = itens[i]
            coleta = Coleta(a["ram_bytes"], a["vram_bytes"])
            r = tentativa(c, lambda: pcm(fonte, c), (c["literal"], c["revisao"]),
                          coleta, cfg["timeout_ms"])
            r.update(ambiente=digest(ambiente), configuracao=digest(config), regime="quente",
                     repeticao=rodada, ordem=max(1, n), reinicio=a["reinicio"] and n == 0,
                     aquecimento=n == 0)
            print(json.dumps(r), file=log, flush=True)
            exigir(r["resultado"] == "ok", "tentativa")
            print(json.dumps(cobertura(r["recursos"])))
    conferir_log(raiz, nome, itens, cfg, config, rodada, sequencia)


if __name__ == "__main__":
    import os
    print("PID", os.getpid(), flush=True)
    try:
        if sys.argv[1:] == ["sondar"]:
            print(json.dumps(sondar()))
            sys.exit(0)
        pessoal = sys.argv[1:2] == ["v2"]
        modo, nome = sys.argv[2 if pessoal else 1:]
        raiz = raiz_local(nome)
        if modo == "congelar":
            preparar(raiz, True, pessoal)
        else:
            exigir(modo in ("1", "2"), "rodada")
            executar(raiz, int(modo), pessoal)
        print("OK", modo)
    except (OSError, ValueError, KeyError, TypeError, AttributeError):
        sys.exit("ERRO local: confira campanha, selo, ambiente e registros privados")
