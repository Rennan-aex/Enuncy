"""Adaptador temporário da A6. A build e as fontes da A4 permanecem intactas."""
import ctypes as ct
from pathlib import Path
import subprocess

import recarga as r
import a4
from corpus import exigir


CONTROLE = """
#include <atomic>
static std::atomic<int> emitidos{0};
static std::atomic<bool> parar{false};
extern "C" __declspec(dllexport) void iniciar() {
    emitidos.store(0);
    parar.store(false);
}
extern "C" __declspec(dllexport) int progresso(int cancelar) {
    int n = emitidos.load();
    if (cancelar) parar.store(true);
    return n;
}
"""


def instrumentar(fonte):
    # A4 identifica o adaptador original pelo hash. Instrumentar só a cópia em memória.
    ponto = "auto t = llama_sampler_sample(s, ctx, -1);"
    exigir(fonte.count(ponto) == 1, "laço da A4 divergente")
    return CONTROLE + fonte.replace(ponto, """
        emitidos.store(i);
        if (parar.load()) {
            saida[0] = 0;
            resultado = -4;
            break;
        }
        """ + ponto)


def compilar(build, pasta):
    fonte = (r.d.BASE/"a4.cpp").read_text(encoding="utf8")
    dll = Path(pasta)/"interromper.dll"
    subprocess.run(["g++.exe", "-std=c++17", "-O2", "-shared", "-static",
                    "-I", str(build.parent), "-x", "c++", "-", "-x", "none",
                    "llama.dll", "ggml.dll", "ggml-base.dll", "-o", str(dll)],
                   input=instrumentar(fonte).encode(), cwd=build/"cuda", check=True)
    return dll


def configurar(lib):
    lib.iniciar.argtypes = []
    lib.iniciar.restype = None
    lib.progresso.argtypes = [ct.c_int]
    lib.progresso.restype = ct.c_int


def gerar(lib, texto):
    buf = ct.create_string_buffer(131072)
    n = lib.gerar(a4.prompt(texto, "medio").encode(), buf, len(buf))
    if n == -4:
        exigir(not buf.value, "parcial exposta")
        return None, lib.progresso(0)
    exigir(0 < n < 512 and buf.value.strip(), "falha ou truncamento")
    return buf.value.decode().strip(), n
