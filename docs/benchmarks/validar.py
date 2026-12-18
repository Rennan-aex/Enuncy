"""Contrato v1 dos exemplos públicos. Não abre áudio nem autorizações privadas."""
import json
import re
import sys
from pathlib import Path

CAMPOS = set("""
tipo id particao grupo roteiro classe duracao_ms formato caminho sha256
literal revisao fatos retificacao autorizacao
""".split())


def exigir(condicao, motivo):
    if not condicao:
        raise ValueError(motivo)


def objeto(pares):
    resultado = dict(pares)
    exigir(len(pares) == len(resultado), "chave repetida")
    return resultado


def texto(valor):
    return isinstance(valor, str) and bool(valor.strip())


def opaco(valor):
    return texto(valor) and re.fullmatch("[a-z0-9]{3,32}", valor)


def validar(caso):
    exigir(isinstance(caso, dict), "objeto esperado")
    exigir(caso.get("autorizacao") == "ficcao-v1", "autorizacao")
    exigir(caso.keys() == CAMPOS, "campos")
    exigir(caso["tipo"] == "sintetico", "tipo")
    exigir(all(caso[k] is None for k in ("duracao_ms", "formato", "caminho", "sha256")), "audio")
    referencias(caso)


def referencias(caso):
    exigir(opaco(caso["id"]) and opaco(caso["roteiro"]), "identificador")
    exigir(caso["particao"] in ("ajuste", "reserva"), "particao")
    exigir(caso["classe"] in ("cotidiano", "longo", "silencio", "ruido"), "classe")
    fatos = caso["fatos"]
    final = caso["retificacao"]
    if caso["classe"] in ("silencio", "ruido"):
        exigir(caso["grupo"] is None and caso["literal"] == caso["revisao"] == ""
               and fatos == [] and final is None, "sem fala")
    else:
        exigir(opaco(caso["grupo"]), "grupo")
        exigir(texto(caso["literal"]) and texto(caso["revisao"]), "referencias")
        exigir(isinstance(fatos, list) and all(map(texto, fatos)), "fatos")
        exigir(final is None or (texto(final) and final in fatos), "retificacao")


def conferir(arquivo):
    ids = set()
    origens = {}
    numero = 0
    with arquivo.open(encoding="utf-8") as linhas:
        for numero, linha in enumerate(linhas, 1):
            try:
                caso = json.loads(linha, object_pairs_hook=objeto)
                validar(caso)
                exigir(caso["id"] not in ids, "id repetido")
                ids.add(caso["id"])
                for chave in ("grupo", "roteiro"):
                    valor = caso[chave]
                    if valor is not None:
                        parte = caso["particao"]
                        exigir(origens.setdefault((chave, valor), parte) == parte,
                               chave + " entre particoes")
            except ValueError as erro:
                raise ValueError(f"linha {numero}: {erro}") from erro
    exigir(numero, "arquivo vazio")
    return numero


if __name__ == "__main__":
    if len(sys.argv) != 2:
        sys.exit("uso: python validar.py arquivo.jsonl")
    try:
        print(f"OK {conferir(Path(sys.argv[1]))} sinteticos, 0 elegiveis")
    except (OSError, ValueError) as erro:
        sys.exit(f"ERRO {erro}")
