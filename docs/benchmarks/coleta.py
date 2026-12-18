"""Preparação restrita da campanha A2. Nenhuma captura automática."""
import json
import os
import sys
import wave
from collections import Counter
from datetime import date
from pathlib import Path

from corpus import (FORMATO, autorizar, digest, exigir, ler, objeto, particoes,
                    raiz_local, tabela, validar_item)
from executor import bloquear
from gravador import capturar, converter, ouvir


def plano():
    linhas = Path(__file__).with_name("roteiros.txt").read_text(encoding="utf8").splitlines()
    exigir(len(linhas) == 60, "plano")
    casos = {}
    for n, linha in enumerate(linhas, 1):
        vaga, uso, local, marcas, guia = linha.split("|")
        grupo = None if vaga == "---" else vaga
        parte = "ajuste" if n <= 10 or n in (51, 52) else "reserva"
        classe = ("longo" if "longo" in marcas else "cotidiano") if grupo else uso
        i = f"c{n:03}"
        casos[i] = dict(id=i, grupo=grupo, particao=parte, classe=classe,
                        roteiro=f"r{n:03}", guia=guia, cenarios=[uso, local, *marcas.split()])
    return casos


def salvar(raiz, nome, linhas):
    raiz_local(raiz)
    destino = raiz / nome
    raiz_local(destino.parent)
    exigir(destino.parent.resolve().is_relative_to(raiz), "destino")
    with destino.open("xb") as f:
        f.write(linhas)


def jsonl(itens):
    return "".join(json.dumps(x, ensure_ascii=False) + "\n" for x in itens).encode()


def iniciar(raiz, casos):
    salvar(raiz, "plano.jsonl", jsonl(casos.values()))
    modelos = []
    for vaga in dict.fromkeys(c["grupo"] for c in casos.values()):
        ids = [i for i, c in casos.items() if c["grupo"] == vaga]
        modelos.append(dict(id=None, casos=ids, fontes=[], avaliadores=[], responsavel=None,
                            retirada=None, data=None, validade=None, finalidade="avaliacao-offline",
                            estado=None, derivados=False, distribuicao=False))
    salvar(raiz, "modelo.jsonl", jsonl(modelos))


def permissao(raiz, i):
    registros = tabela(ler(raiz, "autorizacoes.jsonl"))
    vinculos = [a for a in registros.values() if i in a["casos"]]
    exigir(len(vinculos) == 1, "vinculo")
    a = vinculos[0]
    autorizar(a, i, date.today())
    return a["id"]


def preparar_audio(dados, classe):
    exigir(len(dados) % 2 == 0, "amostra incompleta")
    minimo, maximo = {"cotidiano": (5, 30), "longo": (60, 180)}.get(classe, (0.02, 180))
    exigir(minimo*32000 <= len(dados) <= maximo*32000, "duracao")
    # Alinhar por silêncio final, preservando todas as amostras de origem.
    return dados + bytes(-len(dados) % 640)


def tomar(raiz, c, modo):
    i = c["id"]
    vinculo = permissao(raiz, i)
    destino = f"pcm/{i}.pcm"
    ficha = f"revisoes/{i}.json"
    for nome in (destino, ficha):
        raiz_local((raiz / nome).parent)
        exigir(not (raiz / nome).exists(), "ja existe")
    print(c["classe"], *c["cenarios"], c["guia"])
    exigir(input("Permissões e fontes conferidas, ambiente privado? Digite SIM: ") == "SIM",
           "cancelado")
    if modo == "gravar":
        exigir(input("Digite GRAVAR para ligar o microfone: ") == "GRAVAR", "cancelado")
        exigir(permissao(raiz, i) == vinculo, "vinculo")
        dados = capturar(31 if c["classe"] == "cotidiano" else 181)
    else:
        exigir(modo == "importar", "modo")
        dados = converter(ler(raiz, f"entrada/{i}.wav"))
    pcm = preparar_audio(dados, c["classe"])
    exigir(permissao(raiz, i) == vinculo, "vinculo")
    ouvir(pcm)
    exigir(input("Tomada completa, sem terceiros? Digite SALVAR: ") == "SALVAR", "cancelado")
    exigir(permissao(raiz, i) == vinculo, "vinculo")
    revisao = dict(id=i, autorizacao=vinculo, sha256=digest(pcm), duracao_ms=len(pcm)//32,
                   preenchimento_bytes=len(pcm)-len(dados), formato_origem=FORMATO,
                   fatos_conferidos=False, variantes_conferidas=False, cenarios=c["cenarios"],
                   literal=None, revisao=None, fatos=None, retificacao=None)
    if c["grupo"]:
        revisao.update(primeira_silaba=None, regiao=None, ritmo=None)
    salvar(raiz, destino, pcm)
    salvar(raiz, ficha, json.dumps(revisao, indent=2, ensure_ascii=False).encode())


def ler_tomada(raiz, i):
    vinculo = permissao(raiz, i)
    r = json.loads(ler(raiz, f"revisoes/{i}.json"), object_pairs_hook=objeto)
    caminho = f"pcm/{i}.pcm"
    pcm = ler(raiz, caminho)
    exigir(r["id"] == i and r["autorizacao"] == vinculo and r["sha256"] == digest(pcm)
           and r["duracao_ms"] * 32 == len(pcm) and len(pcm) % 640 == 0, "integridade")
    return r, caminho, pcm


def consolidar(raiz, casos):
    manifesto, fichas = [], []
    for i, c in casos.items():
        r, caminho, _ = ler_tomada(raiz, i)
        item = {k: c[k] for k in ("id", "grupo", "particao", "classe", "roteiro")}
        item.update(tipo="audio", formato=FORMATO, caminho=caminho)
        for k in ("autorizacao", "sha256", "duracao_ms", "literal", "revisao", "fatos", "retificacao"):
            item[k] = r[k]
        campos = ["id", "formato_origem", "fatos_conferidos", "variantes_conferidas", "cenarios"]
        if c["grupo"]:
            campos.extend(["primeira_silaba", "regiao", "ritmo"])
        ficha = {k: r[k] for k in campos}
        validar_item(item, ficha)
        manifesto.append(item)
        fichas.append(ficha)
    particoes(manifesto)
    for parte in ("ajuste", "reserva"):
        pares = [(m, f) for m, f in zip(manifesto, fichas) if m["particao"] == parte]
        print(parte, "vozes", len({m["grupo"] for m, _ in pares} - {None}))
        for campo in ("regiao", "ritmo"):
            print(campo, sorted(Counter(f[campo] for m, f in pares if m["grupo"]).values()))
        marcas = Counter(k for _, f in pares for k in set(f["cenarios"]))
        for marca in sorted({k for c in casos.values() for k in c["cenarios"]}):
            print(marca, marcas[marca])
    exigir(not (raiz / "fichas.jsonl").exists(), "fichas existentes")
    salvar(raiz, "manifesto.jsonl", jsonl(manifesto))
    salvar(raiz, "fichas.jsonl", jsonl(fichas))


def main(args):
    raiz = raiz_local(os.environ["ENUNCY_V1"])
    exigir(not (raiz / "v1.lock").exists(), "congelado")
    casos = plano()
    if args == ["iniciar"]:
        iniciar(raiz, casos)
    elif args == ["ambiente"]:
        dados = json.loads(os.environ["ENUNCY_INVENTARIO"], object_pairs_hook=objeto)
        salvar(raiz, "ambiente.json", json.dumps(dados, indent=2, ensure_ascii=False).encode())
    else:
        exigir(tabela(ler(raiz, "plano.jsonl")) == casos, "plano alterado")
        if args == ["consolidar"]:
            consolidar(raiz, casos)
        else:
            modo, i = args
            caso = casos[i]
            if modo == "ouvir":
                ouvir(ler_tomada(raiz, i)[2])
            else:
                exigir(modo in ("gravar", "importar"), "modo")
                tomar(raiz, caso, modo)


if __name__ == "__main__":
    sys.addaudithook(bloquear)
    print("PID", os.getpid(), flush=True)
    try:
        main(sys.argv[1:])
        print("OK")
    except (OSError, KeyError, TypeError, ValueError, RuntimeError, EOFError, KeyboardInterrupt,
            wave.Error, AttributeError):
        sys.exit("Interrompido. Confira comando, pasta, permissões, áudio e fichas localmente.")
