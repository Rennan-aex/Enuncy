"""Interface privada da bancada A2 para Windows."""
import shutil
import sys
import re
import subprocess as sp
import tkinter as tk
from tkinter import messagebox as msg, ttk
from pathlib import Path
from threading import Thread

from corpus import digest, exigir, ler, pcm, raiz_local, validar_item
from gravador import ouvir
from pessoal import Campanha, PLANO, TERMO, consentir, dados, gravar, permissao, rascunho

BIN = shutil.which("ffmpeg")
FF = [BIN, "-hide_banner", "-loglevel", "error"]
SAIDA = ["-map", "0:a:0", "-ac", "1", "-ar", "16000", "-t", "181", "-f", "s16le", "-"]
OCULTO = getattr(sp, "CREATE_NO_WINDOW", 0)


def microfones():
    r = sp.run([BIN, "-hide_banner", "-list_devices", "true", "-f", "dshow",
                "-i", "dummy"], capture_output=True, creationflags=OCULTO)
    return re.findall(r'"(.+?)" \(audio\)', r.stderr.decode("utf8", "replace"))


def importar(b):
    r = sp.run(FF + ["-xerror", "-protocol_whitelist", "pipe", "-format_whitelist",
               "wav,mp3,flac,ogg,mov,matroska,aac", "-i", "pipe:0"] + SAIDA,
               input=b, capture_output=True, creationflags=OCULTO, timeout=45)
    exigir(not r.returncode and r.stdout, "Falha na conversão. Tente WAV ou FLAC.")
    return r.stdout


class Janela:
    def __init__(self, w, r):
        exigir(BIN, "FFmpeg local ausente")
        self.w, self.a = w, Campanha(r)
        self.proc = None
        self.buf = bytearray()
        w.title("Enuncy   /   Bancada pessoal A2")
        w.geometry("840x650")
        w.minsize(780, 600)
        w.option_add("*Font", "{Segoe UI} 11")
        self.titulo = ttk.Label(w, font=("Segoe UI", 16, "bold"))
        self.titulo.pack(pady=14)
        self.barra = ttk.Progressbar(w, maximum=20)
        self.barra.pack(fill="x", padx=32)
        self.guia = ttk.Label(w, foreground="#1558ac")
        self.guia.pack(pady=12)
        self.texto = tk.Text(w, height=6, wrap="word", font=("Segoe UI", 16),
                             padx=18, pady=14, relief="flat")
        self.texto.pack(fill="both", expand=True, padx=32)
        linha = ttk.Frame(w)
        linha.pack(pady=10)
        self.mic = ttk.Combobox(linha, values=microfones() if len(self.a.c)<20 else (), state="readonly", width=38)
        self.mic.pack(side="left")
        if self.mic["values"]:
            self.mic.current(0)
        self.botoes = {}
        for nome, func in [("Testar", lambda: self.iniciar(True)), ("Gravar", self.iniciar),
                           ("Parar", self.parar), ("Importar", self.arquivo),
                           ("Ouvir", self.play), ("Descartar", self.atualizar),
                           ("Aceitar e avançar", self.aceitar), ("Conferir", self.revisar)]:
            if nome == "Ouvir":
                self.nivel = ttk.Progressbar(w, maximum=32768)
                self.nivel.pack(fill="x", padx=32)
                self.info = ttk.Label(w)
                self.info.pack(pady=8)
                linha = ttk.Frame(w)
                linha.pack(pady=8)
            b = ttk.Button(linha, text=nome, command=func)
            b.pack(side="left", padx=3)
            self.botoes[nome] = b
        ttk.Label(w, text="Leia só o texto nos casos literais. Para repetir, descarte e grave de novo.").pack(pady=10)
        w.protocol("WM_DELETE_WINDOW", self.fechar)
        self.atualizar()

    def modo(self, *ativos):
        for nome, b in self.botoes.items():
            b.configure(state="normal" if nome in ativos else "disabled")

    def atualizar(self):
        a = self.a
        self.buf = bytearray()
        self.nivel["value"] = 0
        n = len(a.c)
        self.barra["value"] = n
        self.titulo["text"] = f"{a.parte.capitalize()}    ·    {n} concluídas    ·    {20-n} restantes"
        self.i = next((i for i in PLANO if i not in a.c and dados(i)[0] == a.parte), None)
        self.info["text"] = "O microfone só liga ao testar ou gravar."
        if self.i:
            guia, texto = PLANO[self.i]
            self.guia["text"] = self.i + "   /   " + guia + ("   ·   5 a 30 s" if guia.startswith("Literal") else "")
            self.modo("Gravar", "Testar", "Importar")
        elif n < 20:
            self.guia["text"] = "Fim da primeira sessão"
            texto = "Feche e abra em outro momento para gravar a reserva em uma nova sessão."
            self.modo()
        else:
            self.i = next((i for i in PLANO if a.f[i]["estado"] != "conferida"), None)
            total = sum(f["estado"] == "conferida" for f in a.f.values())
            self.titulo["text"] = f"Referências conferidas    ·    {total} de 20"
            self.barra["value"] = total
            self.guia["text"] = "Coleta completa"
            texto = "Volte à conversa para validar e congelar a campanha."
            self.modo()
            if self.i:
                texto = self.i + " · " + PLANO[self.i][1]
                self.buf = pcm(a.r, a.c[self.i])
                self.info["text"] = "Clique em Conferir para ouvir e corrigir. Se houver corte ou outra voz, pare e anote o código."
                self.modo("Ouvir", "Conferir")
        self.texto.configure(state="normal")
        self.texto.delete("1.0", "end")
        self.texto.insert("end", texto)
        self.texto.configure(state="disabled")

    def autorizar(self):
        if not (self.a.t/"autorizacoes.jsonl").exists():
            if not msg.askyesno("Uso pessoal", TERMO, default="no"):
                return False
            consentir(self.a.r)
        permissao(self.a.r)
        return True

    def iniciar(self, teste=False):
        exigir(self.mic.get(), "Conecte o microfone e reabra a ferramenta")
        if not self.autorizar():
            return
        self.teste = teste
        self.proc = sp.Popen(FF + ["-f", "dshow", "-audio_buffer_size", "50",
                             "-i", "audio="+self.mic.get()] + SAIDA,
                             stdout=sp.PIPE, stdin=sp.PIPE, stderr=sp.DEVNULL,
                             creationflags=OCULTO)
        self.modo("Parar")
        self.info["text"] = "Abrindo microfone… aguarde o indicador"
        self.leitor = Thread(target=self.ler_audio, args=(self.proc,), daemon=True)
        self.leitor.start()
        self.tick()

    def ler_audio(self, p):
        while bloco := p.stdout.read(1600):
            self.buf.extend(bloco)

    def mostrar(self):
        if self.buf:
            self.nivel["value"] = max(map(abs, memoryview(self.buf[-6400:]).cast("h")))
            self.info["text"] = f"{'Gravando' if self.proc else 'Prévia'}   ·   {len(self.buf)/32000:.1f} s"

    def tick(self):
        if not self.proc:
            return
        self.mostrar()
        if self.proc.poll() is not None:
            self.proc = None
            self.leitor.join()
            self.atualizar()
            msg.showerror("Captura interrompida", "Confira permissões, dispositivo e limite de 180 s.")
        else:
            self.timer = self.w.after(80, self.tick)

    def parar(self):
        self.w.after_cancel(self.timer)
        p = self.proc
        try:
            p.stdin.write(b"q\n")
            p.stdin.flush()
            p.wait(timeout=4)
        except (OSError, sp.TimeoutExpired):
            p.kill()
            p.wait()
        self.leitor.join()
        self.proc = None
        if p.returncode or not self.buf:
            self.atualizar()
            raise ValueError("Falha de captura. Tente novamente.")
        self.origem = digest(self.buf)
        self.mostrar()
        self.modo("Ouvir", "Descartar", "" if self.teste else "Aceitar e avançar")
        if self.teste:
            self.info["text"] += " · Teste. Ouça e descarte."

    def arquivo(self):
        if not self.autorizar():
            return
        from tkinter.filedialog import askopenfilename
        pasta = self.a.r/"Importar"
        nome = askopenfilename(initialdir=str(pasta), title="Escolha a tomada deste roteiro em Importar")
        if nome:
            exigir(Path(nome).parent == pasta, "Coloque a gravação em Importar")
            b = ler(self.a.r, "Importar/"+Path(nome).name)
            self.buf = importar(b)
            self.origem = digest(b)
            self.mostrar()
            self.modo("Ouvir", "Descartar", "Aceitar e avançar")

    def play(self):
        t = Thread(target=ouvir, args=(bytes(self.buf),), daemon=True)
        t.start()
        ativos = [k for k, b in self.botoes.items() if not b.instate(["disabled"])]
        self.modo()
        def esperar():
            if t.is_alive():
                self.w.after(100, esperar)
            else:
                self.modo(*ativos)
        esperar()

    def aceitar(self):
        self.a.salvar(self.i, bytes(self.buf), self.origem)
        self.atualizar()

    def revisar(self):
        a, i = self.a, self.i
        c, f = a.c[i].copy(), a.f[i].copy()
        d = tk.Toplevel(self.w)
        d.title(f"{i} · {c['particao']} · Confira as sugestões com o áudio")
        d.grab_set()
        sugestoes = rascunho(i)
        barra = ttk.Frame(d)
        barra.pack(pady=6)
        pos = tk.IntVar(d, 0)
        def tocar(inteiro=False):
            permissao(a.r)
            inicio = pos.get()*32000
            trecho = bytes(self.buf if inteiro else self.buf[inicio:inicio+8*32000])
            erros = []
            def reproduzir():
                try:
                    ouvir(trecho)
                except Exception:
                    erros.append("Não foi possível reproduzir. Confira a saída de áudio.")
            t = Thread(target=reproduzir, daemon=True)
            for b in [*barra.winfo_children(), aceitar]:
                b.configure(state="disabled")
            d.protocol("WM_DELETE_WINDOW", lambda: None)
            t.start()
            def aguardar():
                if t.is_alive():
                    d.after(100, aguardar)
                    return
                d.protocol("WM_DELETE_WINDOW", d.destroy)
                for b in [*barra.winfo_children(), aceitar]:
                    b.configure(state="normal")
                if erros:
                    msg.showerror("Áudio", erros[0], parent=d)
            aguardar()
        ttk.Button(barra, text="Ouvir tudo", command=lambda: tocar(True)).pack(side="left")
        if c["classe"] == "longo":
            tk.Spinbox(barra, from_=0, to=(len(self.buf)-1)//32000, width=4,
                       textvariable=pos, state="readonly").pack(side="left")
            ttk.Button(barra, text="Ouvir 8 s a partir desse segundo", command=tocar).pack(side="left")
        campos = {}
        if c["grupo"]:
            for k, label in [("literal", "Fala exata, incluindo hesitações"), ("revisao", "Revisão aceitável"),
                             ("fatos", "Fatos protegidos, um por linha"), ("retificacao", "Correção final, se houver (será incluída nos fatos)"),
                             ("primeira_silaba", "Primeira sílaba ouvida")]:
                ttk.Label(d, text=label).pack()
                x = campos[k] = tk.Text(d, height=3 if len(campos)<3 else 1, wrap="word", undo=True)
                x.insert("end", sugestoes.get(k, c.get(k) or ""))
                x.pack()
                if k == "literal" and c["classe"] == "longo":
                    def copiar():
                        if not campos["revisao"].get("1.0", "end").strip():
                            campos["revisao"].insert("1.0", campos["literal"].get("1.0", "end-1c"))
                    ttk.Button(d, text="Copiar fala para revisão vazia", command=copiar).pack()
        else:
            ttk.Label(d, text=PLANO[i][1] + " Confirme apenas se não houver fala.").pack()
        def confirmar():
            permissao(a.r)
            for k, x in campos.items():
                v = x.get("1.0", "end").strip()
                if k == "primeira_silaba":
                    f[k] = v
                else:
                    c[k] = v.splitlines() if k == "fatos" else v or None
            if c["grupo"]:
                exigir(c["literal"] and c["revisao"] and c["fatos"] and f["primeira_silaba"],
                       "Preencha fala, revisão, fatos e primeira sílaba.")
                if c["retificacao"] and c["retificacao"] not in c["fatos"]:
                    c["fatos"].append(c["retificacao"])
            f.update(estado="conferida", fatos_conferidos=True, variantes_conferidas=True)
            validar_item(c, f)
            gravar(a.t/i, [[c, f]])
            a.c[i], a.f[i] = c, f
            a.relatorio()
            d.destroy()
            self.atualizar()
        aceitar = ttk.Button(d, text="Ouvi e conferi a referência, os fatos e a ausência de variantes entre sessões",
                             command=confirmar)
        aceitar.pack(pady=10)

    def fechar(self):
        if self.proc:
            self.proc.kill()
            self.proc.wait()
        self.w.destroy()


if __name__ == "__main__":
    w = tk.Tk()
    w.report_callback_exception = lambda tipo, erro, tb: msg.showerror("Confira a tomada", str(erro))
    try:
        import msvcrt
        raiz = raiz_local(sys.argv[1])
        trava = (raiz/"Tecnica/janela.lock").open("a+b")
        trava.seek(0)
        try:
            msvcrt.locking(trava.fileno(), msvcrt.LK_NBLCK, 1)
        except OSError:
            raise ValueError("Confira se a bancada já está aberta")
        Janela(w, raiz)
        w.mainloop()
    except Exception as erro:
        msg.showerror("A2 · Não foi possível abrir", str(erro))
