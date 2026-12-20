"""Agregados e pacotes privados. Nenhum texto entra nas tabelas de desempenho."""
import json
import re
from collections import Counter, defaultdict

import a4
from campanha_a4 import assinatura, matriz, recuperar, salvar
from corpus import exigir, ler, raiz_local
from resumo_a3 import estatistica, interferencia


def alertas(texto):
    # Indicadores para inspeção, nunca veredictos automáticos.
    padroes = {
        "valores": r"\d+(?:[.,:/-]\d+)*",
        "polaridade": r"(?i)\b(?:não|nunca|jamais|sem|nem)\b",
        "nomes e termos": r"\b[A-ZÁ-Ú][\w.-]*\b",
        "datas": r"(?i)\b(?:hoje|amanhã|ontem|segunda|terça|quarta|quinta|sexta|sábado|domingo)\b",
    }
    return {k: Counter(re.findall(p, texto)) for k, p in padroes.items()}


def medir(linhas, recursos, carga):
    frio = linhas[0]["rodada"] < 3
    ruido = interferencia(recursos)
    for x in linhas:
        if x["aquecimento"]:
            continue
        amostras = [s for s in recursos if frio or x["inicio_ms"] <= s["ms"] <= x["fim_ms"]]
        falha = x["resultado"] == "falha_modelo"
        item = dict(falha=x["motivo"] if falha else None, fila_ms=x["fila_ms"],
                    pausa_ms=x["pausa_ms"], total_ms=x["fim_ms"]-x["inicio_ms"],
                    carga_ms=carga if frio else None,
                    inferencia_ms=None if falha else sum(t["ms"] for t in x["tarefas"]),
                    interferencia=ruido, amostras=len(amostras)//2,
                    falso=not falha and x["classe"] in ("silencio", "ruido") and bool(x["revisao"].strip()))
        for campo in ("ram_disponivel", "vram_livre", "ram_residente", "ram_comprometida",
                      "vram_dedicada", "vram_compartilhada", "cpu", "gpu", "paginacao"):
            sistema = campo in ("ram_disponivel", "vram_livre", "paginacao")
            valores = [s[campo] for s in amostras if (s["alvo"] == "sistema") == sistema
                       and s.get(campo) is not None]
            op = min if campo in ("ram_disponivel", "vram_livre") else max
            item[campo] = op(valores, default=None)
        yield x, item


def resumir(itens):
    motivos = Counter(i["falha"] for i in itens if i["falha"])
    r = dict(n=len(itens), falhas=sum(motivos.values()), motivos=motivos, falsos=sum(i["falso"] for i in itens),
             sem_amostra=sum(not i["amostras"] for i in itens),
             interferencia=Counter(i["interferencia"] for i in itens))
    for k in itens[0]:
        if k.endswith("_ms"):
            r[k] = estatistica(i[k] for i in itens)
        elif k not in ("interferencia", "amostras", "falso", "falha"):
            op = min if k in ("ram_disponivel", "vram_livre") else max
            r[k] = op((i[k] for i in itens if i[k] is not None), default=None)
    return r


def agregar(lotes, semente):
    grupos = defaultdict(list)
    primeiros, variantes = {}, defaultdict(set)
    cargas = defaultdict(list)
    falhas = Counter()
    aquecimentos = Counter()
    picos = defaultdict(dict)
    falsos = defaultdict(set)
    for linhas, recursos, carga in lotes:
        for x, medida in medir(linhas, recursos, carga):
            perfil = (x["perfil"], x["modo"], x["fonte"])
            regime = "frio" if x["rodada"] < 3 else "quente"
            grupo = "/".join((*perfil, x["fundo"], regime, x["classe"]))
            grupos[grupo].append(medida)
            if medida["falso"]:
                falsos[grupo].add(x["caso"])
            chave = (*perfil, x["caso"])
            if medida["falha"]:
                falhas["/".join(perfil)] += 1
            else:
                variantes[chave].add(x["revisao"])
            if x["rodada"] == 3 and x["fundo"] == "normal":
                exigir(chave not in primeiros, "par repetido")
                primeiros[chave] = x
        # Cobrir também a carga quente, o aquecimento e a liberação.
        lote = linhas[0]
        nome = "/".join((lote["perfil"], lote["fundo"], "quente" if lote["aquecimento"] else "frio"))
        for s in recursos:
            sistema = s["alvo"] == "sistema"
            campos = ("ram_disponivel", "vram_livre") if sistema else (
                "ram_residente", "ram_comprometida", "vram_dedicada", "vram_compartilhada")
            for k in campos:
                if s.get(k) is not None:
                    picos[nome][k] = (min if sistema else max)(picos[nome].get(k, s[k]), s[k])
        if lote["aquecimento"] and lote["resultado"] != "ok":
            aquecimentos["/".join((lote["perfil"], lote["modo"], lote["fonte"]))] += 1
        if linhas[0]["aquecimento"]:
            cargas["/".join((linhas[0]["perfil"], linhas[0]["fundo"]))].append(carga)
    exigir(len(primeiros) == 300 and sum(map(len, grupos.values())) == 4800, "matriz")
    formularios, chaves = [], []
    candidatos = [x for x in primeiros.values() if x["resultado"] == "ok"]
    principais = len(candidatos)
    for k, x in primeiros.items():
        for texto in sorted(variantes[k] - {x["revisao"]}):
            candidatos.append(dict(x, revisao=texto, variante=True))
    for par, chave in a4.pares(candidatos, semente):
        a, b = alertas(par["a"]), alertas(par["b"])
        par["conferir"] = [nome for nome in a if a[nome] != b[nome]]
        formularios.append(par)
        chaves.append(chave)
    return dict(tabela={k: dict(resumir(v), casos_falsos=len(falsos[k])) for k, v in grupos.items()},
                extremos_por_serie=picos,
                carga_quente_descartada_ms={k: estatistica(v) for k, v in cargas.items()},
                falhas_por_perfil=falhas, falhas_aquecimento=aquecimentos,
                pares=principais, sem_par=300-principais, variantes=len(chaves)-principais), formularios, chaves


def concluir(pasta, semente):
    dados = json.loads(ler(pasta, "dados.json"))
    serie = dados.pop("serie")
    exigir(assinatura(dados) == serie, "série")
    dados["serie"] = serie
    progresso = raiz_local(pasta.parent/("progresso-a4-" + serie))
    diarios = {}
    lotes = (recuperar(progresso, pasta, nome, itens, dados, diarios) for nome, itens in matriz().items())
    resumo, formularios, chaves = agregar(lotes, semente)
    salvar(pasta/"pares.json", formularios)
    salvar(pasta/"chave.json", dict(semente=semente, itens=chaves))
    salvar(pasta/"parcial.json", dict(resumo, serie=serie, camadas=dados["camadas"],
                                      pares_hash=assinatura(formularios),
                                      chave_hash=assinatura(chaves)))


def relatorio(resumo, grupos):
    """Rascunho local para conferência antes de publicar qualquer agregado."""
    def tempo(item, campo, medida):
        t = item[campo]
        return f"{t[medida]:.1f}" if t else "—"

    def mib(item, campo):
        valor = item[campo]
        return f"{valor / 2**20:.1f}" if valor is not None else "—"

    linhas = [
        "# A4 pessoal · Conferência local",
        "",
        "Somente lotes auditados. Conferir falhas históricas, auditoria e margens antes da seleção.",
        f"Pares principais ausentes por falha — {resumo['sem_par']}.",
        "V/E/D contam o primeiro par quente. Críticos novos incluem variantes distintas.",
        "",
        "| Perfil / modo / fonte | V | E | D | Novos | Persistentes | Reparados |",
        "| --- | ---: | ---: | ---: | ---: | ---: | ---: |",
    ]
    for grupo, v in sorted(grupos.items()):
        totais = [sum(n for k, n in v.items() if k.startswith(prefixo))
                  for prefixo in ("novos", "persistentes/", "reparados/")]
        colunas = [grupo, v["vitórias"], v["empates"], v["derrotas"], *totais]
        linhas.append("| " + " | ".join(map(str, colunas)) + " |")
    linhas.extend(["", "Tempos de revisão após pausa textual em ms. Memória livre mínima em MiB.",
                   "Traço indica ausência de medição. O total da tarefa exclui a carga.",
                   "", "| Série / fundo / regime / classe | n | Falhas | FP | Mediana | p95 | Máx. | "
                   "Carga p95 | Inferência p95 | Total p95 | RAM | VRAM | Sem amostra |",
                   "| --- |" + " ---: |"*12])
    for grupo, r in sorted(resumo["tabela"].items()):
        valores = [tempo(r, "pausa_ms", k) for k in ("mediana", "p95", "maximo")]
        valores.extend(tempo(r, k, "p95") for k in ("carga_ms", "inferencia_ms", "total_ms"))
        colunas = [grupo, r["n"], r["falhas"], r["falsos"], *valores, mib(r, "ram_disponivel"),
                   mib(r, "vram_livre"), r["sem_amostra"]]
        linhas.append("| " + " | ".join(map(str, colunas)) + " |")
    return "\n".join(linhas) + "\n"
