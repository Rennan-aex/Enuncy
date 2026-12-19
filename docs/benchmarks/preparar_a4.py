"""Preparação offline. Não importa o executor nem abre a campanha."""
import hashlib
import json
import os
import re
import subprocess
import sys
import uuid
import zipfile
from pathlib import Path
from shutil import copyfileobj

from corpus import digest, exigir, ler, raiz_local, sem_link

DIR = Path(__file__).resolve().parent
BASE = Path(os.environ.get("LOCALAPPDATA", ".")) / "Enuncy-A4"


def sha(p):
    sem_link(p)
    with p.open("rb") as f:
        return hashlib.file_digest(f, "sha256").hexdigest()


def manifesto():
    itens = {}
    for linha in (DIR/"baixar-a4.ps1").read_text(encoding="utf8").splitlines():
        if linha.startswith("Baixar-A4 "):
            _, nome, _, hash_ = linha.split()
            exigir(re.fullmatch("[a-fA-F0-9]{64}", hash_), "hash")
            itens[nome] = hash_.lower()
    exigir(len(itens) == 14, "manifesto incompleto")
    return itens


def verificar(base):
    itens = manifesto()
    faltam = [nome for nome in itens if not (base/nome).is_file()]
    exigir(not faltam, "Downloads pendentes: " + ", ".join(faltam))
    for nome, valor in itens.items():
        exigir(sha(base/nome) == valor, "Incompleto ou divergente: " + nome)
    return itens


def extrair(arq, destino, cpu=False):
    with zipfile.ZipFile(arq) as z:
        for info in z.infolist():
            nome = Path(info.filename).name.lower()
            if cpu and nome.startswith("ggml-cuda"):
                continue
            if re.fullmatch(r"(llama|libomp|ggml(?:-base|-cuda|-cpu[-\w]*)?|cu(?:blas(?:lt)?|dart)64_\d+)\.dll", nome):
                with z.open(info) as entrada, (destino/nome).open("xb") as saida:
                    copyfileobj(entrada, saida)


def preparar(base):
    itens = verificar(base)
    compilador = subprocess.check_output(["g++.exe", "--version"]).decode(errors="replace")
    flags = ["-std=c++17", "-O2", "-shared", "-static"]
    config = dict(arquivos=itens, fonte=sha(DIR/"a4.cpp"), compilador=compilador, flags=flags)
    pasta = base/("build-" + digest(json.dumps(config, sort_keys=True).encode()))
    if not pasta.exists():
        temp = base/("preparo-" + uuid.uuid4().hex)
        temp.mkdir()
        with zipfile.ZipFile(base/"llama.zip") as z:
            (temp/"LICENSE-LLVM-OpenMP").write_bytes(z.read("LICENSE-LLVM-OpenMP"))
        for alvo in ("cpu", "cuda"):
            d = temp/alvo
            d.mkdir()
            extrair(base/"llama.zip", d, cpu=alvo == "cpu")
            if alvo == "cuda":
                extrair(base/"cuda.zip", d)
                for nome in ("ggml-cuda.dll", "cudart64_12.dll", "cublas64_12.dll", "cublaslt64_12.dll"):
                    exigir((d/nome).is_file(), "CUDA " + nome)
            exigir(any(d.glob("ggml-cpu*.dll")) and (d/"libomp.dll").is_file(), "CPU e OpenMP")
            subprocess.run(["g++.exe", *flags, "-I", str(base), str(DIR/"a4.cpp"),
                            "llama.dll", "ggml.dll", "ggml-base.dll", "-o", "a4.dll"],
                           cwd=d, check=True)
        dlls = {p.relative_to(temp).as_posix(): sha(p) for p in temp.glob("*/*.dll")}
        (temp/"build.json").write_text(json.dumps(dict(config=config, dlls=dlls)), encoding="utf8")
        temp.rename(pasta)
    pasta = raiz_local(pasta)
    inventario = json.loads(ler(pasta, "build.json"))
    exigir(inventario["config"] == config, "build")
    conferir_dlls(pasta, inventario)
    print(pasta)


def conferir_dlls(pasta, inventario):
    for alvo in ("cpu", "cuda"):
        sem_link(pasta/alvo)
    exigir({p.relative_to(pasta).as_posix(): sha(p) for p in pasta.glob("*/*")}
           == inventario["dlls"], "DLL divergente")


if __name__ == "__main__":
    base = raiz_local(BASE)
    if sys.argv[1:] == ["verificar"]:
        verificar(base)
    else:
        preparar(base)
