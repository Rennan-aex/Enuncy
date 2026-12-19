"""Revisão local A3 v3. Não inicia motores nem grava áudio em disco."""
import ctypes
import difflib
import io
import json
import msvcrt
import re
import sqlite3
import sys
import time
import tkinter as tk
import wave
from concurrent.futures import ThreadPoolExecutor
from tkinter import messagebox, ttk

import executor
from conferir_a3 import preparar
from corpus import digest, exigir, ler, pcm, raiz_local, sem_link

BG, CARD, FG, SUB = "#101720", "#1b2735", "#f2f6fa", "#aec1d3"
MINT, RED = "#70e1c4", "#ffaca1"
CLASSES = ("Invenção", "Omissão factual", "Negação", "Nome", "Termo técnico",
           "Quantidade", "Retificação", "Resposta a ordem", "Pontuação", "Início",
           "Duplicação", "Perda na junção", "Falso positivo", "Outro")
VOTOS = ("Fiel", "Erro leve", "Erro crítico", "Dúvida")


def carregar(sessao):
    sessao = raiz_local(sessao)
    casos, grupos, janelas = preparar(sessao)
    raiz = sessao.parent.parent
    audios = {i: pcm(raiz, c) for i, c in casos.items()}
    itens = [(i, texto, sorted(perfis), None) for (i, texto), perfis in sorted(grupos.items())]
    itens.extend((i, t["janela"], [perfil], t) for perfil, i, t in janelas)
    exigir((len(casos), len(grupos), len(janelas)) == (10, 55, 10), "campanha")
    chave = digest(ler(raiz, "Tecnica/v2.lock") + json.dumps(itens, sort_keys=True).encode())
    return casos, audios, itens, chave


class Diario:
    def __init__(self, pasta, chave):
        pasta.mkdir(exist_ok=True)
        sem_link(pasta)
        self.trava = (pasta / "aberto.lock").open("a+b")
        self.trava.seek(0)
        msvcrt.locking(self.trava.fileno(), msvcrt.LK_NBLCK, 1)
        db = pasta / "pareceres.sqlite"
        if db.exists():
            sem_link(db)
        self.db = sqlite3.connect(db)
        self.db.execute("CREATE TABLE IF NOT EXISTS sessao(chave TEXT PRIMARY KEY, pos INTEGER)")
        self.db.execute("""CREATE TABLE IF NOT EXISTS parecer(
            item INTEGER PRIMARY KEY, caso TEXT, perfis TEXT, janela INTEGER,
            voto TEXT, classes TEXT, nota TEXT, confirmado INTEGER)""")
        with self.db:
            self.db.execute("INSERT INTO sessao SELECT ?,0 WHERE NOT EXISTS (SELECT 1 FROM sessao)", (chave,))
        self.pos, = self.db.execute("SELECT pos FROM sessao WHERE chave=?", (chave,)).fetchone()
        self.analises = {}
        if (pasta / "assistida.json").exists():
            dados = json.loads(ler(pasta, "assistida.json"))
            if dados["sessao"] == chave:
                for indice, (voto, classes, nota) in dados["itens"].items():
                    exigir(voto in VOTOS and set(classes) <= set(CLASSES) and nota, "parecer")
                    self.analises[int(indice)-1] = (voto, classes, nota)
        # A avaliação local, inclusive um rascunho, sempre tem prioridade.
        for pos, voto, classes, nota, ok in self.db.execute(
                "SELECT item,voto,classes,nota,confirmado FROM parecer"):
            if voto or json.loads(classes) or nota or ok:
                self.analises.pop(pos, None)
        if self.assistido(self.pos):
            self.pos = next((n for n in sorted(self.analises)
                             if not self.assistido(n)), self.pos)

    def assistido(self, pos):
        return pos in self.analises and self.analises[pos][0] != "Dúvida"

    def ler(self, pos):
        if pos in self.analises:
            return (*self.analises[pos], False)
        r = self.db.execute("SELECT voto,classes,nota,confirmado FROM parecer WHERE item=?", (pos,)).fetchone()
        return (r[0], json.loads(r[1]), r[2], bool(r[3])) if r else ("", [], "", False)

    def salvar(self, pos, item, voto, classes, nota, ok):
        caso, _, perfis, janela = item
        with self.db:
            self.db.execute("REPLACE INTO parecer VALUES(?,?,?,?,?,?,?,?)",
                            (pos, caso, json.dumps(perfis), janela["de"] if janela else None,
                             voto, json.dumps(classes), nota, ok))
        self.analises.pop(pos, None)

    def mover(self, pos):
        with self.db:
            self.db.execute("UPDATE sessao SET pos=?", (pos,))
        self.pos = pos

    def fechar(self):
        self.db.close()
        self.trava.close()


def diferencas(a, b):
    x, y = (re.findall(r"\w+|[^\w\s]|\s+", s) for s in (a, b))
    for tipo, i, j, u, v in difflib.SequenceMatcher(None, x, y, autojunk=False).get_opcodes():
        yield "".join(x[i:j]), "".join(y[u:v]), tipo != "equal"


def onda(dados):
    buf = io.BytesIO()
    with wave.open(buf, "wb") as w:
        w.setparams((1, 2, 16000, 0, "NONE", ""))
        w.writeframes(dados)
    return buf.getvalue()


class Player:
    def __init__(self):
        self.play = ctypes.WinDLL("winmm").PlaySoundW
        self.play.argtypes = (ctypes.c_void_p, ctypes.c_void_p, ctypes.c_uint)
        self.inicio = None

    def parar(self):
        if self.inicio is not None:
            self.play(None, None, 0)
            self.inicio = None

    def tocar(self, dados, pos):
        self.parar()
        self.buf = ctypes.create_string_buffer(onda(dados[int(pos*16000)*2:]))
        # SND_MEMORY | SND_ASYNC | SND_NODEFAULT. Manter o buffer até parar.
        exigir(self.play(self.buf, None, 7), "áudio")
        self.inicio = time.monotonic() - pos


def rotulo(p, texto, cor=FG, tamanho=10, peso="normal"):
    return tk.Label(p, text=texto, fg=cor, bg=p["bg"], anchor="w",
                    font=("Segoe UI", tamanho, peso))


def botao(p, texto, acao, ativo=False):
    return tk.Button(p, text=texto, command=acao, bg=MINT if ativo else "#2b4056",
                     fg=BG if ativo else FG, activebackground="#91ead6", activeforeground=BG,
                     font=("Segoe UI", 10, "bold"), relief="flat", padx=10, pady=5,
                     cursor="hand2", bd=0)


def linha(p):
    f = tk.Frame(p, bg=p["bg"])
    f.pack(fill="x", pady=4)
    return f


def painel(p, altura):
    f = tk.Frame(p, bg=CARD)
    f.pack(side="left", fill="both", expand=True, padx=3)
    t = tk.Text(f, bg=CARD, fg=FG, wrap="word", height=altura, width=1, bd=0,
                padx=12, pady=7, font=("Segoe UI", 11), spacing2=3)
    barra = ttk.Scrollbar(f, command=t.yview)
    barra.pack(side="right", fill="y")
    t.configure(yscrollcommand=barra.set)
    t.pack(fill="both", expand=True)
    return t


def tempo(t):
    return f"{int(t)//60}:{int(t)%60:02}"


class Revisao:
    def __init__(self, root, dados, diario):
        self.root, self.diario = root, diario
        self.casos, self.audios, self.itens, _ = dados
        self.player = Player()
        self.mudando = True
        self.p = tk.Frame(root, bg=BG, padx=18, pady=10)
        self.p.pack(fill="both", expand=True)
        topo = linha(self.p)
        rotulo(topo, "ENUNCY   /   REVISÃO A3", MINT, 12, "bold").pack(side="left")
        self.progresso = rotulo(topo, "", FG, 11, "bold")
        self.progresso.pack(side="right")
        self.barra = ttk.Progressbar(self.p, maximum=len(self.itens))
        self.barra.pack(fill="x")
        nav = linha(self.p)
        self.lista = ttk.Combobox(nav, state="readonly", width=34, font=("Segoe UI", 10))
        self.lista.pack(side="left", pady=4)
        self.lista.bind("<<ComboboxSelected>>", lambda e: self.ir(self.lista.current()))
        botao(nav, "Anterior", lambda: self.ir(self.pos-1)).pack(side="left", padx=6)
        botao(nav, "Próximo", lambda: self.ir(self.pos+1)).pack(side="left")
        botao(nav, "Ir à pendência", self.pendente).pack(side="right")
        som = linha(self.p)
        self.play = botao(som, "▶  Ouvir", self.ouvir, True)
        self.play.pack(side="left")
        botao(som, "Do início", self.reiniciar).pack(side="left", padx=6)
        self.relogio = rotulo(som, "", SUB)
        self.relogio.pack(side="right")
        self.cursor = tk.DoubleVar()
        self.slider = ttk.Scale(som, from_=0, variable=self.cursor, command=self.buscar)
        self.slider.pack(side="left", fill="x", expand=True, padx=10)
        self.info = rotulo(self.p, "", SUB)
        self.info.pack(fill="x")
        self.fatos = painel(linha(self.p), 2)
        tit = linha(self.p)
        self.esq = rotulo(tit, "", RED, 11, "bold")
        self.dir = rotulo(tit, "", MINT, 11, "bold")
        for t, x in ((self.esq, 0), (self.dir, 1)):
            tit.columnconfigure(x, weight=1, uniform="a")
            t.grid(row=0, column=x, sticky="ew", padx=5)
        # Reservar o rodapé antes de expandir os dois textos.
        rodape = tk.Frame(self.p, bg=BG)
        rodape.pack(side="bottom", fill="x")
        area = tk.Frame(self.p, bg=BG)
        area.pack(fill="both", expand=True)
        self.a, self.b = painel(area, 5), painel(area, 5)
        for t, cor in ((self.a, "#663a42"), (self.b, "#175849")):
            t.tag_configure("diff", background=cor, foreground="white")
        votos = linha(rodape)
        rotulo(votos, "Parecer", FG, 10, "bold").pack(side="left", padx=5)
        self.voto = tk.StringVar()
        for v in VOTOS:
            tk.Radiobutton(votos, text=v, variable=self.voto, value=v, command=self.editar,
                           bg=BG, fg=FG, selectcolor="#206154", activebackground=CARD,
                           activeforeground=MINT, font=("Segoe UI", 10), indicatoron=False,
                           bd=1, padx=12, pady=4).pack(side="left", padx=3)
        self.flags = {}
        grade = linha(rodape)
        for n, nome in enumerate(CLASSES):
            var = self.flags[nome] = tk.BooleanVar()
            grade.columnconfigure(n%5, weight=1)
            tk.Checkbutton(grade, text=nome, variable=var, command=self.editar,
                           bg=BG, fg=FG, selectcolor=CARD, activebackground=BG,
                           activeforeground=MINT, font=("Segoe UI", 10)).grid(
                               row=n//5, column=n%5, sticky="w")
        rotulo(rodape, "Anotação privada  ·  Para erros, indique o trecho e o motivo. Dúvidas ficam pendentes.", SUB).pack(fill="x")
        self.nota = painel(linha(rodape), 2)
        self.nota.configure(insertbackground=MINT, undo=False)
        self.nota.bind("<<Modified>>", self.anotar)
        fim = linha(rodape)
        self.status = rotulo(fim, "", MINT)
        self.status.pack(side="left")
        botao(fim, "Confirmar e avançar", self.confirmar, True).pack(side="right")
        botao(fim, "Salvar e sair", self.sair).pack(side="right", padx=8)
        root.protocol("WM_DELETE_WINDOW", self.sair)
        self.abrir(diario.pos)
        self.tick()

    def atualizar(self):
        lista = []
        total = assistidos = 0
        for n, (i, _, _, t) in enumerate(self.itens):
            voto, _, _, ok = self.diario.ler(n)
            total += ok
            assistidos += self.diario.assistido(n)
            tipo = "Junção" if t else self.casos[i]["classe"].capitalize()
            estado = "OK" if ok else voto or "Pendente"
            if n in self.diario.analises:
                estado = "IA · " + voto
            lista.append(f"{n+1:02}   ·   {i}   ·   {tipo}   ·   {estado}")
        self.lista.configure(values=lista)
        self.lista.current(self.pos)
        self.barra["value"] = total + assistidos
        faltam = len(lista) - total - assistidos
        self.progresso["text"] = f"{total} seus   ·   {assistidos} assistidos   ·   {faltam} pendentes"

    def abrir(self, n):
        self.mudando = True
        self.pausar()
        self.pos = n
        i, texto, perfis, t = self.itens[n]
        c = self.casos[i]
        self.audio = self.audios[i]
        self.a.configure(state="normal")
        self.b.configure(state="normal")
        self.a.delete("1.0", "end")
        self.b.delete("1.0", "end")
        self.esq["text"] = "Referência  ·  faltou ou mudou"
        self.dir["text"] = "Transcrição  ·  entrou ou mudou"
        self.info["text"] = (f"Item {n+1}   /   {c['classe']}   ·   "
                             "Compare sentido, fatos e início. Se o erro mudar o sentido, marque Erro crítico.")
        fatos = "   •   ".join(c["fatos"]) or "Sem fala. Qualquer texto, inclusive pontuação, é falso positivo."
        if c["retificacao"]:
            fatos += "   |   Retificação final: " + c["retificacao"]
        if t:
            a, b = t["de"], t["ate"]
            self.audio = self.audio[a*640:b*640]
            self.info["text"] = (f"Junção   ·   áudio de {a*.02:.2f} a {b*.02:.2f} s   ·   "
                                 "Confira perdas e repetições no acumulado. O áudio toca só a janela.")
            self.esq["text"] = "Janela original do motor"
            self.dir["text"] = "Texto acumulado até este ponto"
            fatos = "Tempos estimados na janela (ms): " + ", ".join(
                f"{r[-2]}–{r[-1]}" for r in t["reparos"]) + "\nReferência completa: " + c["literal"]
            self.a.insert("end", texto)
            self.b.insert("end", t["texto"])
            self.b.see("end")
        else:
            for a, b, mudou in diferencas(c["literal"], texto):
                self.a.insert("end", a, "diff" if mudou else ())
                self.b.insert("end", b, "diff" if mudou else ())
            for campo, original in ((self.a, c["literal"]), (self.b, texto)):
                if not original.strip():
                    campo.insert("end", "〔Sem texto〕")
                campo.yview_moveto(0)
        self.fatos.configure(state="normal")
        self.fatos.delete("1.0", "end")
        self.fatos.insert("end", fatos)
        self.fatos.yview_moveto(0)
        for campo in (self.a, self.b, self.fatos):
            campo.configure(state="disabled")
        self.duracao = len(self.audio)/32000
        self.slider.configure(to=self.duracao)
        self.slider.set(0)
        voto, classes, nota, self.ok = self.diario.ler(n)
        self.voto.set(voto)
        for k, var in self.flags.items():
            var.set(k in classes)
        self.nota.delete("1.0", "end")
        self.nota.insert("end", nota)
        self.nota.edit_modified(False)
        self.mudando = False
        self.status["text"] = "Confirmado" if self.ok else "Rascunho automático neste computador"
        if n in self.diario.analises:
            self.status["text"] = "Análise textual por IA  ·  Edite para substituir."
        self.atualizar()

    def anotar(self, event):
        if self.nota.edit_modified():
            self.nota.edit_modified(False)
            self.editar()

    def editar(self):
        if not self.mudando:
            self.ok = False
            self.gravar()

    def gravar(self, confirmar=False):
        voto = self.voto.get()
        classes = [k for k, v in self.flags.items() if v.get()]
        nota = self.nota.get("1.0", "end-1c")
        if not confirmar and self.diario.analises.get(self.pos) == (voto, classes, nota):
            return True
        if confirmar:
            i, texto, _, janela = self.itens[self.pos]
            falso = not janela and not self.casos[i]["literal"] and texto.strip()
            if falso and voto != "Dúvida" and "Falso positivo" not in classes:
                self.status["text"] = "Há texto sem fala. Marque Falso positivo."
                return False
            if not voto or voto == "Dúvida":
                self.status["text"] = "Escolha um parecer ou use Próximo para deixar pendente."
                return False
            if voto != "Fiel" and (not classes or not nota.strip()):
                self.status["text"] = "Marque a classe e anote o trecho e o motivo."
                return False
            if voto == "Fiel" and classes:
                self.status["text"] = "Desmarque os erros ou altere o parecer."
                return False
        try:
            self.diario.salvar(self.pos, self.itens[self.pos], voto, classes, nota, confirmar or self.ok)
        except sqlite3.Error:
            self.status["text"] = "Falha ao salvar. Confira o disco antes de sair."
            return False
        self.ok = confirmar or self.ok
        self.status["text"] = "Confirmado" if self.ok else "Rascunho salvo localmente"
        self.atualizar()
        return True

    def ir(self, n):
        if 0 <= n < len(self.itens) and self.gravar():
            try:
                self.diario.mover(n)
            except sqlite3.Error:
                self.status["text"] = "Não foi possível salvar a posição. Confira o disco."
                return
            self.abrir(n)

    def pendente(self):
        for offset in range(1, len(self.itens)+1):
            n = (self.pos+offset) % len(self.itens)
            if not self.diario.ler(n)[3] and not self.diario.assistido(n):
                self.ir(n)
                return
        self.status["text"] = "Sem pendências. Pareceres salvos neste computador."

    def confirmar(self):
        self.pausar()
        if self.gravar(True):
            self.pendente()

    def pausar(self):
        self.player.parar()
        self.play["text"] = "▶  Ouvir"

    def buscar(self, valor):
        self.pausar()

    def reiniciar(self):
        self.pausar()
        self.slider.set(0)
        self.ouvir()

    def ouvir(self):
        if self.player.inicio is not None:
            self.pausar()
            return
        if self.slider.get() >= self.duracao-.01:
            self.slider.set(0)
        try:
            self.player.tocar(self.audio, self.slider.get())
            self.play["text"] = "Ⅱ  Pausar"
        except (OSError, ValueError):
            self.status["text"] = "Não foi possível tocar. Confira a saída de áudio."

    def tick(self):
        if self.player.inicio is not None:
            pos = time.monotonic()-self.player.inicio
            self.cursor.set(min(pos, self.duracao))
            if pos >= self.duracao:
                self.pausar()
        self.relogio["text"] = tempo(self.slider.get()) + "  /  " + tempo(self.duracao)
        self.root.after(100, self.tick)

    def sair(self):
        self.pausar()
        if self.gravar():
            self.diario.fechar()
            self.root.destroy()


def iniciar(sessao):
    root = tk.Tk()
    root.title("Enuncy   ·   Revisão A3")
    root.configure(bg=BG)
    root.geometry("1120x820")
    root.state("zoomed")
    ttk.Style(root).theme_use("clam")
    espera = rotulo(root, "Conferindo o ajuste e os registros locais…", MINT, 16, "bold")
    espera.pack(expand=True)
    pool = ThreadPoolExecutor(max_workers=1)
    tarefa = pool.submit(carregar, sessao)

    def concluir():
        if not tarefa.done():
            root.after(100, concluir)
            return
        pool.shutdown()
        try:
            dados = tarefa.result()
            pasta = raiz_local(sessao).parent.parent / "Revisao-A3"
            diario = Diario(pasta, dados[-1])
            espera.destroy()
            Revisao(root, dados, diario)
        except Exception:
            messagebox.showerror("Revisão A3", "Não foi possível abrir. Confira se a revisão já está "
                                 "aberta, a autorização, os dados da sessão e a permissão de escrita.")
            root.destroy()

    root.after(100, concluir)
    root.mainloop()


if __name__ == "__main__":
    sys.addaudithook(executor.bloquear)
    iniciar(sys.argv[1])
