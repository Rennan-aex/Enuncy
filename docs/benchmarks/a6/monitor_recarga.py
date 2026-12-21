"""Observador PDH independente e página local em perfil descartável."""
import ctypes as ct
import json
from pathlib import Path
import subprocess
import tempfile
from time import monotonic as agora, sleep
from urllib.parse import quote

from recarga import MARCA, CHROME, d
from recursos import Coleta
from observar import dedicada


PAGINA = """<body><canvas width=1280 height=720></canvas><script>
const ctx=document.querySelector('canvas').getContext('2d');
const fim=performance.now()+100000;
let n=0;
while(performance.now()<fim){
  ctx.fillStyle='#eef';ctx.fillRect(0,0,1280,720);
  ctx.fillStyle='#124';ctx.font='20px Arial';
  for(let i=0;i<32;i++)ctx.fillText('Relatório local '+(i+n),20,i*22);
  ctx.getImageData(0,0,1,1);
  n++;
}
document.body.textContent='quadros='+n;
</script></body>"""


def navegador(perfil):
    exe = Path("C:/Program Files/Google/Chrome/Application/chrome.exe")
    return subprocess.Popen([str(exe), "--headless", "--no-first-run", "--disable-extensions",
                             "--disable-background-networking", "--host-resolver-rules=MAP * ~NOTFOUND",
                             "--user-data-dir="+perfil, "--dump-dom", "data:text/html,"+quote(PAGINA)],
                            stdout=subprocess.PIPE, stderr=subprocess.DEVNULL)


def mib(valores, func=max):
    v = [x for x in valores if x is not None]
    return round(func(v)/d.MIB, 2) if v else None


def fim_janela(t):
    fim = t["final"] if "pausa" in t else t["livre"]
    return max(fim, t.get("fim_revisao", fim))


def resumir(t, serie):
    fim = fim_janela(t)
    carga = [s for s in serie if t["zero"] <= s["instante"] <= fim]
    repouso = [s for s in serie if t["livre"]+30 <= s["instante"] <= t["final"]]
    d.exigir(carga, "sem amostras")

    def uso(linhas, alvo, chave="gpu"):
        return mib(dedicada(s[chave], t[alvo]) for s in linhas) if t[alvo] else None

    dados = dict(n=len(carga), ram=mib((s["ram"] for s in carga), min),
                total=mib(s["total"] for s in carga), fala=uso(carga,"fala"),
                compartilhada=uso(carga,"fala","comp"), host=uso(carga,"host"),
                qwen=uso(carga,"ia"), chrome=mib(s["chrome"] for s in carga),
                n30=len(repouso), fala30=uso(repouso,"fala"), qwen30=uso(repouso,"ia"))
    if t.get("entre_pares"):
        intervalo = [s for s in serie if .2 <= s["instante"]-fim < .6]
        d.exigir(intervalo, "intervalo ausente")
        dados.update(intervalo=mib(s["total"] for s in intervalo),
                     qwen_intervalo=uso(intervalo, "ia"))
    return dados


def descendentes(raiz, pais):
    grupo = {raiz}
    while True:
        novos = {pid for pid, pai in pais.items() if pai in grupo} - grupo
        if not novos:
            return grupo
        grupo.update(novos)


class Processo(ct.Structure):
    # PROCESSENTRY32W, Windows x64
    _fields_ = [("tamanho", ct.c_uint32), ("uso", ct.c_uint32), ("pid", ct.c_uint32),
                ("heap", ct.c_size_t), ("modulo", ct.c_uint32), ("threads", ct.c_uint32),
                ("pai", ct.c_uint32), ("prioridade", ct.c_long), ("flags", ct.c_uint32),
                ("exe", ct.c_wchar*260)]


def grupo_chrome(raiz):
    k = ct.windll.kernel32
    k.CreateToolhelp32Snapshot.restype = ct.c_void_p
    h = ct.c_void_p(k.CreateToolhelp32Snapshot(2, 0))
    d.exigir(h.value != ct.c_void_p(-1).value, "snapshot")
    p = Processo()
    p.tamanho = ct.sizeof(p)
    pais = {}
    try:
        ok = k.Process32FirstW(h, ct.byref(p))
        while ok:
            if p.exe.lower() == "chrome.exe":
                pais[p.pid] = p.pai
            ok = k.Process32NextW(h, ct.byref(p))
    finally:
        k.CloseHandle(h)
    return descendentes(raiz, pais)


def amostra(c, chrome):
    d.exigir(not c.pdh.PdhCollectQueryData(c.query), "PDH")
    gpu = c.valores("dedicada_proc")
    total = c.valores("dedicada")
    pids = grupo_chrome(chrome.pid) if chrome else set()
    valores = [dedicada(gpu, pid) for pid in pids]
    return dict(instante=agora(), gpu=gpu, comp=c.valores("compartilhada_proc"),
                ram=c.valores("disponivel").get("total"), total=sum(total.values()) if total else None,
                chrome=sum(x for x in valores if x is not None)
                if any(x is not None for x in valores) else None)


def observar(perfil):
    d.exigir(not MARCA.exists() and not CHROME.exists(), "temporários presentes")
    c = Coleta(None, None)
    inicio = agora()
    chrome = None
    serie = []
    try:
        while agora()-inicio < 480:
            zero = agora()
            serie.append(amostra(c, chrome))
            try:
                linhas = MARCA.read_text(encoding="ascii").splitlines()
            except (FileNotFoundError, PermissionError):
                linhas = []
            if linhas and linhas[0] == "chrome" and chrome is None:
                chrome = navegador(perfil)
                abriu = agora()
            if chrome and agora()-abriu > 3 and not CHROME.exists():
                d.exigir(chrome.poll() is None, "Chrome")
                CHROME.touch(exist_ok=False)
            if len(linhas) == 2 and linhas[1].endswith("]"):
                for t in json.loads(linhas[1]):
                    print(t["nome"], json.dumps(resumir(t, serie)), flush=True)
                    if t["nome"].startswith(("chrome", "dupla", "frio")):
                        fim = fim_janela(t)
                        d.exigir(abriu+3 <= t["zero"] < fim <= abriu+100, "janela Chrome")
                return
            sleep(max(0, .1-(agora()-zero)))
        raise TimeoutError("série incompleta")
    finally:
        c.pdh.PdhCloseQuery(c.query)
        if chrome:
            saida, _ = chrome.communicate(timeout=120)
            d.exigir(chrome.returncode == 0 and b"quadros=" in saida, "página incompleta")
            print(saida.decode().split("quadros=")[1].split("<")[0], "iterações")


if __name__ == "__main__":
    with tempfile.TemporaryDirectory(prefix="enuncy-chrome-") as perfil:
        observar(perfil)
