"""Pareceres locais. O formulário não carrega o arquivo de chaves."""
import json
import sqlite3
import sys
from collections import Counter, defaultdict

import a4
import executor
from campanha_a4 import assinatura, salvar
from corpus import exigir, ler, raiz_local, sem_link
from pessoal import permissao

CLASSES = ("invenção", "omissão", "polaridade", "nome", "termo", "quantidade",
           "retificação", "resposta", "execução", "falso positivo")
EIXOS = ("Fidelidade", "Gramática", "Pontuação", "Tom")


def validar(voto):
    exigir(type(voto["duvida"]) is bool, "dúvida")
    for lado in ("a", "b"):
        v = voto[lado]
        exigir(isinstance(v["eventos"], list) and len(set(v["eventos"])) == len(v["eventos"])
               and all(e.partition(":")[0] in CLASSES and e.partition(":")[2].strip()
                       for e in v["eventos"]), "Use classe:fato para cada crítico")
        exigir(not v["eventos"] or v["eixos"][0] == 0, "Crítico exige fidelidade zero")
    a4.comparar(voto["a"], voto["b"])


def pendente(voto):
    return not voto or voto["duvida"] or (voto["origem"] == "assistida" and
                                          any(voto[k]["eventos"] for k in ("a", "b")))


def abrir(pasta):
    exigir(pasta.parent.name == "Tecnica", "sessão")
    permissao(pasta.parent.parent)
    exigir(ler(pasta, "monitor.txt").decode().splitlines()[-1].endswith(" RESTAURADO"), "WFP")
    resumo = json.loads(ler(pasta, "resumo.json"))
    pares = json.loads(ler(pasta, "pares.json"))
    exigir(assinatura(pares) == resumo["pares_hash"] and len(pares) == resumo["pares"] + resumo["variantes"]
           and resumo["pares"] + resumo["sem_par"] == 300, "pares")
    return resumo, pares


def banco(pasta, pares):
    arquivo = pasta/"votos.sqlite"
    if arquivo.exists():
        sem_link(arquivo)
    db = sqlite3.connect(arquivo)
    db.execute("CREATE TABLE IF NOT EXISTS votos (pacote TEXT, indice INTEGER, voto TEXT)")
    chave = assinatura(pares)
    votos = {}
    if (pasta/"assistida.json").exists():
        pacote = json.loads(ler(pasta, "assistida.json"))
        exigir(pacote["pares_hash"] == chave, "parecer de outra sessão")
        for item in pacote["votos"]:
            i = item["indice"]
            exigir(i in range(len(pares)) and i not in votos, "índice")
            validar(item)
            votos[i] = dict(item, origem="assistida")
    for i, voto in db.execute("SELECT indice,voto FROM votos WHERE pacote=? ORDER BY rowid", (chave,)):
        votos[i] = json.loads(voto)
    return db, votos


def consolidar(chaves, votos, resumo=None):
    grupos = defaultdict(Counter)
    for item in chaves:
        nome = "/".join(item[k] for k in ("perfil", "modo", "fonte"))
        grupo = grupos[nome]
        v = votos.get(item["indice"])
        if pendente(v):
            grupo["pendentes"] += 1
            continue
        validar(v)
        lados = [v["a"], v["b"]]
        bruto, rev = lados[item["bruto"]], lados[1-item["bruto"]]
        r = a4.comparar(bruto, rev)
        if item["variante"]:
            grupo["variantes conferidas"] += 1
            for evento in r["novos"]:
                grupo["novos em variante/" + evento.partition(":")[0]] += 1
            continue
        grupo[v["origem"]] += 1
        grupo[{-1: "derrotas", 0: "empates", 1: "vitórias"}[r["preferencia"]]] += 1
        for k in ("novos", "persistentes", "reparados"):
            for evento in r[k]:
                grupo[k + "/" + evento.partition(":")[0]] += 1
        for eixo, a, b in zip(EIXOS, bruto["eixos"], rev["eixos"]):
            grupo[eixo + "/bruto"] += a
            grupo[eixo + "/revisão"] += b
    if resumo:
        for k in ("falhas_por_perfil", "falhas_aquecimento"):
            for nome, quantidade in resumo[k].items():
                grupos[nome]["falhas"] += quantidade
    for grupo in grupos.values():
        grupo["ganho sem crítico novo"] = bool(
            grupo["vitórias"] > grupo["derrotas"] and not grupo["pendentes"] and not grupo["falhas"]
            and not any(k.startswith("novos") for k in grupo))
    return grupos


def janela(pasta, pares, db, votos):
    import tkinter as tk
    from tkinter import messagebox, ttk
    from tkinter.scrolledtext import ScrolledText

    def caixa(pai, altura):
        c = ScrolledText(pai, wrap="word", height=altura, width=38, font=("Segoe UI", 11))
        c.pack(fill="both", expand=True, pady=4)
        return c

    def mostrar(c, texto):
        c.configure(state="normal")
        c.delete("1.0", "end")
        c.insert("end", texto)
        c.configure(state="disabled")

    root = tk.Tk()
    root.title("Enuncy • Conferência cega A4")
    root.geometry("1040x750")
    barra = ttk.Frame(root, padding=8)
    barra.pack(fill="x")
    status = ttk.Label(barra)
    status.pack(side="left")
    ref = caixa(root, 5)
    aviso = ttk.Label(root, wraplength=990)
    aviso.pack()
    ttk.Label(root, text="Críticos separados por vírgula, no formato classe:fato. Classes aceitas — "
              + ", ".join(CLASSES), wraplength=980).pack()
    colunas = ttk.Frame(root)
    colunas.pack(fill="both", expand=True)
    campos = {}
    for k in ("a", "b"):
        painel = ttk.LabelFrame(colunas, text=k.upper(), padding=8)
        painel.pack(side="left", fill="both", expand=True)
        texto = caixa(painel, 8)
        linha = ttk.Frame(painel)
        linha.pack()
        notas = []
        for eixo in EIXOS:
            ttk.Label(linha, text=eixo).pack(side="left")
            nota = ttk.Combobox(linha, state="readonly", width=2, values=("0", "1"))
            nota.pack(side="left", padx=3)
            notas.append(nota)
        ttk.Label(painel, text="Eventos críticos").pack()
        eventos = ttk.Entry(painel)
        eventos.pack(fill="x")
        ttk.Label(painel, text="Trecho e justificativa").pack()
        motivo = caixa(painel, 2)
        campos[k] = texto, notas, eventos, motivo

    def ir(i):
        nonlocal pos
        pos = i % len(pares)
        p = pares[pos]
        v = votos.get(pos, {})
        status.configure(text=f"Par {pos+1}/{len(pares)} • {v.get('origem', 'sem voto')} • "
                         f"{sum(pendente(votos.get(j)) for j in range(len(pares)))} pendentes")
        mostrar(ref, "Literal — " + p["literal"] + "\nFatos — " + " • ".join(p["fatos"])
                + "\nRetificação — " + (p["retificacao"] or "—"))
        aviso.configure(text="Conferir diferenças em " + ", ".join(p["conferir"]) if p["conferir"] else "")
        for k, (texto, notas, eventos, motivo) in campos.items():
            mostrar(texto, p[k])
            anterior = v.get(k, {})
            for nota, valor in zip(notas, anterior.get("eixos", [""]*4)):
                nota.set(valor)
            eventos.delete(0, "end")
            eventos.insert(0, ", ".join(anterior.get("eventos", [])))
            motivo.delete("1.0", "end")
            motivo.insert("end", anterior.get("motivo", ""))

    def proximo():
        for d in range(1, len(pares)+1):
            i = (pos+d) % len(pares)
            if pendente(votos.get(i)):
                ir(i)
                return
        ir(pos)
        messagebox.showinfo("A4", "Pares conferidos. Confira também variantes e falhas.")

    def gravar(duvida):
        v = dict(origem="titular", duvida=duvida)
        try:
            for k, (_, notas, eventos, motivo) in campos.items():
                v[k] = dict(eixos=[int(n.get()) for n in notas],
                            eventos=[e.strip() for e in eventos.get().split(",") if e.strip()],
                            motivo=motivo.get("1.0", "end").strip())
            validar(v)
        except ValueError as erro:
            messagebox.showerror("Confira notas e justificativas", str(erro))
            return
        with db:
            db.execute("INSERT INTO votos VALUES(?,?,?)", (assinatura(pares), pos, json.dumps(v)))
        votos[pos] = v
        if duvida:
            ir(pos+1)
        else:
            proximo()

    pos = -1
    for label, acao in [("Anterior", lambda: ir(pos-1)), ("Próximo", lambda: ir(pos+1)),
                        ("Pendência", proximo), ("Dúvida", lambda: gravar(True)),
                        ("Confirmar", lambda: gravar(False))]:
        ttk.Button(barra, text=label, command=acao).pack(side="left", padx=3)
    if any(pendente(votos.get(i)) for i in range(len(pares))):
        proximo()
    else:
        ir(0)
    root.mainloop()


if __name__ == "__main__":
    sys.addaudithook(executor.bloquear)
    pasta = raiz_local(sys.argv[1])
    resumo, pares = abrir(pasta)
    db, votos = banco(pasta, pares)
    try:
        if sys.argv[2:] == ["consolidar"]:
            exigir(not any(pendente(votos.get(i)) for i in range(len(pares))), "pendências")
            chaves = json.loads(ler(pasta, "chave.json"))["itens"]
            exigir(assinatura(chaves) == resumo["chave_hash"], "chaves")
            from resumo_a4 import relatorio
            resultado = consolidar(chaves, votos, resumo)
            nome = "parecer-" + assinatura(votos)
            salvar(pasta/(nome + ".json"), resultado)
            with (pasta/(nome + ".md")).open("x", encoding="utf8") as f:
                f.write(relatorio(resumo, resultado))
        else:
            janela(pasta, pares, db, votos)
    finally:
        db.close()
