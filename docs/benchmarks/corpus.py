"""Pré-validação privada, sem reprodução ou descoberta de fontes."""
import hashlib
import json
import os
import re
import stat
import unicodedata
from collections import Counter
from datetime import date
from pathlib import Path, PureWindowsPath

from validar import CAMPOS, exigir, objeto, opaco, texto, referencias

FORMATO = "pcm_s16le_16000_mono"
REPO = Path(__file__).resolve().parents[2]


def normalizar(s):
    s = unicodedata.normalize("NFC", s).lower()
    return " ".join("".join(" " if unicodedata.category(c).startswith("P") else c
                            for c in s).split())


def raiz_local(nome):
    p = Path(nome)
    exigir(p.is_absolute() and ".." not in p.parts, "raiz absoluta")
    if os.name == "nt":
        import ctypes
        exigir(len(p.drive) == 2 and ctypes.windll.kernel32.GetDriveTypeW(p.anchor) == 3,
               "disco local")
    for parte in reversed([p, *p.parents]):
        sem_link(parte)
    p = p.resolve(strict=True)
    exigir(p.is_dir() and not p.is_relative_to(REPO) and not REPO.is_relative_to(p),
           "fora do checkout")
    exigir(not any((d / ".git").exists() for d in (p, *p.parents)), "checkout")
    return p


def sem_link(p):
    info = p.lstat()
    exigir(not stat.S_ISLNK(info.st_mode)
           and not getattr(info, "st_file_attributes", 0) & stat.FILE_ATTRIBUTE_REPARSE_POINT,
           "link")


def ler(raiz, nome):
    exigir(texto(nome) and not PureWindowsPath(nome).anchor and ":" not in nome, "caminho")
    p = raiz
    for parte in nome.replace("\\", "/").split("/"):
        exigir(parte not in ("", ".", "..") and not parte.endswith((" ", "."))
               and not re.match(r"(?i)^(con|prn|aux|nul|com[0-9¹²³]|lpt[0-9¹²³]) *(\.|$)", parte),
               "componente")
        p /= parte
        sem_link(p)
    exigir(p.resolve(strict=True).is_relative_to(raiz) and p.is_file()
           and p.stat().st_nlink == 1, "arquivo local")
    return p.read_bytes()


def digest(b):
    return hashlib.sha256(b).hexdigest()


def tabela(dados):
    itens = {}
    for linha in dados.decode("utf-8").removesuffix("\n").split("\n"):
        item = json.loads(linha, object_pairs_hook=objeto)
        exigir(isinstance(item, dict) and opaco(item.get("id")) and item["id"] not in itens,
               "id ausente ou repetido")
        itens[item["id"]] = item
    exigir(itens, "tabela vazia")
    return itens


def autorizar(a, caso, hoje):
    exigir(a["estado"] == "ativo" and a["finalidade"] == "avaliacao-offline"
           and a["derivados"] is True and type(a["distribuicao"]) is bool
           and date.fromisoformat(a["data"]) <= hoje < date.fromisoformat(a["validade"])
           and texto(a["responsavel"]) and texto(a["retirada"]), "autorizacao")
    for k in ("fontes", "avaliadores", "casos"):
        exigir(isinstance(a[k], list) and a[k] and all(map(texto, a[k])), k)
    exigir(caso in a["casos"], "fora do escopo")


def particoes(casos):
    origens = {}
    for c in casos:
        for k in ("grupo", "roteiro", "sha256"):
            v = c[k]
            if v is not None:
                exigir(origens.setdefault((k, v), c["particao"]) == c["particao"], "vazamento")
    exigir(len({c["sha256"] for c in casos}) == len(casos), "audio repetido")
    for parte, n in (("ajuste", 2), ("reserva", 8)):
        itens = [c for c in casos if c["particao"] == parte]
        classes = Counter(c["classe"] for c in itens)
        exigir(len(itens) == 6*n and classes["cotidiano"] == 4*n and classes["longo"] == n
               and classes["silencio"] + classes["ruido"] == n, "cotas")
        exigir(len({c["grupo"] for c in itens} - {None}) >= (2 if n == 2 else 4), "vozes")


def validar_item(c, ficha):
    exigir(c.keys() == CAMPOS and c["tipo"] == "audio" and opaco(c["autorizacao"])
           and texto(c["sha256"]) and re.fullmatch("[a-f0-9]{64}", c["sha256"]), "audio")
    referencias(c)
    ms = c["duracao_ms"]
    exigir(type(ms) is int and ms > 0 and ms % 20 == 0, "duracao")
    if c["grupo"]:
        minimo, maximo = (5000, 30000) if c["classe"] == "cotidiano" else (60000, 180000)
        exigir(minimo <= ms <= maximo and normalizar(c["literal"]), "fala")
        exigir(all(texto(ficha[k]) for k in ("primeira_silaba", "regiao", "ritmo")), "voz")
    exigir(c["formato"] == ficha["formato_origem"] == FORMATO
           and ficha["fatos_conferidos"] is True and ficha["variantes_conferidas"] is True
           and isinstance(ficha["cenarios"], list) and ficha["cenarios"]
           and all(map(texto, ficha["cenarios"])), "ficha")


def pcm(raiz, c):
    dados = ler(raiz, c["caminho"])
    exigir(len(dados) == 32*c["duracao_ms"], "tamanho")
    exigir(digest(dados) == c["sha256"], "hash")
    return dados


def preparar(raiz, congelar=False, pessoal=False):
    pasta = raiz / "Tecnica" if pessoal else raiz
    if pessoal:
        from pessoal import conferir, permissao, avaliar
        sem_link(pasta)
        permissao(raiz)
    lock = "v2.lock" if pessoal else "v1.lock"
    arquivos = {k: ler(pasta, k + ".jsonl") for k in ("manifesto", "fichas", "autorizacoes")}
    casos, fichas, permissoes = map(tabela, arquivos.values())
    exigir(casos.keys() == fichas.keys(), "fichas")
    for i, c in casos.items():
        validar_item(c, fichas[i])
        autorizar(permissoes[c["autorizacao"]], i, date.today())
    if pessoal:
        conferir(casos, fichas)
    else:
        particoes(list(casos.values()))
    for c in casos.values():
        b = pcm(raiz, c)
        if pessoal:
            exigir(avaliar(c["id"], b) == b, "PCM v2")
    selo = json.dumps({k: digest(v) for k, v in arquivos.items()}, sort_keys=True).encode()
    if congelar:
        with (pasta / lock).open("xb") as f:
            f.write(selo)
    exigir(ler(pasta, lock) == selo, "congelamento")
    return [c for c in casos.values() if c["particao"] == "ajuste"], digest(selo)
