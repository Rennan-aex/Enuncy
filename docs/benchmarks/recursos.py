"""Contadores PDH locais do Windows x64. Ausência nunca equivale a zero."""
import ctypes as ct
import os
import time
from threading import Event, Thread

U32 = ct.c_uint32
PTR = ct.c_void_p


class Valor(ct.Structure):
    _fields_ = [("status", U32), ("numero", ct.c_double)]


class Item(ct.Structure):
    _fields_ = [("nome", ct.c_wchar_p), ("valor", Valor)]


CONTADORES = {
    "cpu": r"\Processor(_Total)\% Processor Time",
    "disponivel": r"\Memory\Available Bytes",
    "commit": r"\Memory\Committed Bytes",
    "paginas": r"\Memory\Pages/sec",
    "pid": r"\Process(*)\ID Process",
    "cpu_proc": r"\Process(*)\% Processor Time",
    "residente": r"\Process(*)\Working Set",
    "privada": r"\Process(*)\Private Bytes",
    "gpu": r"\GPU Engine(*)\Utilization Percentage",
    "dedicada": r"\GPU Adapter Memory(*)\Dedicated Usage",
    "compartilhada": r"\GPU Adapter Memory(*)\Shared Usage",
    "dedicada_proc": r"\GPU Process Memory(*)\Dedicated Usage",
    "compartilhada_proc": r"\GPU Process Memory(*)\Shared Usage",
}


def cobertura(serie):
    """Contagens por alvo sem expor valores, caminhos ou identificadores."""
    resumo = {}
    for alvo in ("processo", "sistema"):
        linhas = [s for s in serie if s["alvo"] == alvo]
        intervalos = [b["ms"] - a["ms"] for a, b in zip(linhas, linhas[1:])]
        campos = ["cpu", "gpu", "ram_residente", "ram_comprometida", "ram_disponivel",
                  "vram_dedicada", "vram_compartilhada"]
        if alvo == "sistema":
            campos.extend(["vram_livre", "paginacao"])
        resumo[alvo] = dict(
            amostras=len(linhas),
            maior_intervalo_ms=max(intervalos, default=None),
            fases={fase: sum(s["fase"] == fase for s in linhas)
                   for fase in ("repouso", "carga", "reproducao", "fim", "liberacao")},
            presentes={k: sum(s.get(k) is not None for s in linhas) for k in campos})
    return resumo


class Coleta:
    def __init__(self, ram, vram):
        self.ram, self.vram = ram, vram
        self.serie = []
        self.fase = "repouso"
        self.parar = Event()
        self.pdh = ct.WinDLL("pdh")
        self.query = PTR()
        if self.pdh.PdhOpenQueryW(None, 0, ct.byref(self.query)):
            raise ValueError("PDH")
        self.handles = {}
        for k, caminho in CONTADORES.items():
            h = PTR()
            if not self.pdh.PdhAddEnglishCounterW(self.query, caminho, 0, ct.byref(h)):
                self.handles[k] = h
        self.pdh.PdhCollectQueryData(self.query)

    def valores(self, k):
        if k not in self.handles:
            return {}
        h = self.handles[k]
        if "*" not in CONTADORES[k]:
            v = Valor()
            if not self.pdh.PdhGetFormattedCounterValue(h, 0x8200, None, ct.byref(v)):
                if v.status <= 1:
                    return {"total": v.numero}
            return {}
        tamanho, n = U32(), U32()
        args = h, 0x8200, ct.byref(tamanho), ct.byref(n)
        self.pdh.PdhGetFormattedCounterArrayW(*args, None)
        if not tamanho.value:
            return {}
        buf = ct.create_string_buffer(tamanho.value)
        if self.pdh.PdhGetFormattedCounterArrayW(*args, buf):
            return {}
        itens = ct.cast(buf, ct.POINTER(Item))
        return {i.nome: i.valor.numero for i in itens[:n.value] if i.valor.status <= 1}

    def amostra(self):
        marca = time.monotonic_ns()
        fase = self.fase
        if self.pdh.PdhCollectQueryData(self.query):
            raise ValueError("coleta")
        dados = {k: self.valores(k) for k in CONTADORES}
        nome = next((k for k, v in dados["pid"].items() if v == os.getpid()), None)
        prefixo = f"pid_{os.getpid()}_"
        externos = {}
        for chave, uso in dados["gpu"].items():
            if chave.startswith("pid_") and not chave.startswith(prefixo):
                motor = chave.partition("_luid_")[2]
                externos[motor] = externos.get(motor, 0) + uso
        for proc in (False, True):
            def memoria(k):
                valores = dados[k + ("_proc" if proc else "")]
                usados = [v for chave, v in valores.items() if not proc or chave.startswith(prefixo)]
                return int(sum(usados)) if usados else None

            motores = {}
            for chave, uso in dados["gpu"].items():
                if not proc or chave.startswith(prefixo):
                    motor = chave.partition("_luid_")[2]
                    motores[motor] = motores.get(motor, 0) + uso
            cpu = dados["cpu_proc"].get(nome) if proc else dados["cpu"].get("total")
            livre = dados["disponivel"].get("total")
            dedicada = memoria("dedicada")
            paginas = dados["paginas"].get("total")
            self.serie.append(dict(
                ns=marca, fase=fase, alvo="processo" if proc else "sistema",
                cpu=cpu / (os.cpu_count() if proc else 1) if cpu is not None else None,
                gpu=min(100, max(motores.values())) if motores else None,
                gpu_externa=min(100, max(externos.values())) if externos and not proc else None,
                ram_residente=dados["residente"].get(nome) if proc else
                (self.ram - livre if self.ram is not None and livre is not None else None),
                ram_comprometida=dados["privada"].get(nome) if proc else dados["commit"].get("total"),
                ram_disponivel=livre, vram_dedicada=dedicada,
                vram_livre=self.vram - dedicada if not proc and self.vram is not None
                and dedicada is not None else None,
                vram_compartilhada=memoria("compartilhada"),
                paginacao=None if proc or paginas is None else paginas * 4096, pico_alocador=None))

    def ciclo(self):
        alvo = time.monotonic()
        try:
            while not self.parar.wait(max(0, alvo - time.monotonic())):
                self.amostra()
                alvo += .1
        except Exception:
            self.falha = True

    def iniciar(self):
        self.falha = False
        time.sleep(.1)
        self.thread = Thread(target=self.ciclo)
        self.thread.start()
        time.sleep(.12)

    def finalizar(self, zero):
        time.sleep(.12)
        self.fase = "liberacao"
        time.sleep(.12)
        self.parar.set()
        self.thread.join()
        self.pdh.PdhCloseQuery(self.query)
        for s in self.serie:
            s["ms"] = (s.pop("ns") - zero) / 1e6
        return self.serie
