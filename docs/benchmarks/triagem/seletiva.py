"""Operações locais A4 v3. A decisão externa só pode escolher A ou B."""
import re

DIA = r"(?:(?:na (?:segunda|terça|quarta|quinta|sexta)(?:-feira)?)|(?:no (?:sábado|domingo)))"
DATA = re.compile(rf"\b{DIA}[,.]\s+não,\s+(?={DIA}\b)", re.I)
PROTEGIDO = re.compile(r"""["“”‘’«»\x60]|https?://|<\||\x00""")
INICIO = re.compile(r"^(\s*)(?:eu |nós |por favor, )?(?:se |caso |quando |não |nunca )", re.I)
LIMITES = re.compile(r"(?<!\.)[.!?](?=\s|$)|\n+")


def aplicar(texto, edicoes):
    partes, fim = [], 0
    permitidas = propostas(texto)
    for e in edicoes:
        i, j = e["inicio"], e["fim"]
        if not fim <= i < j <= len(texto) or texto[i:j] != e["antes"] or e not in permitidas:
            raise ValueError("intervalo inválido ou desatualizado")
        partes.extend((texto[fim:i], e["depois"]))
        fim = j
    return "".join(partes)+texto[fim:]


def regras(texto):
    if PROTEGIDO.search(texto) or "\n" in texto:
        return texto
    return re.sub(r"(?<=[a-záéíóúãõçêô]) +,(?= [a-záéíóúãõçêô])", ",", texto)


def propostas(s):
    if any(s.count(a) != s.count(b) for a,b in (("“","”"),("«","»"),("‘","’"))) or s.count('"') % 2:
        return []
    limites = [0] + [m.end() for m in LIMITES.finditer(s)] + [len(s)]
    opcoes = []
    def incluir(m, tipo, novo):
        i, j = m.span()
        a = max(k for k in limites if k <= i)
        b = min(k for k in limites if k >= j)
        trecho = s[a:b]
        prefixo = s[:i]
        citado = prefixo.count('"') % 2 or any(prefixo.count(x) != prefixo.count(y)
                                               for x,y in (("“","”"),("«","»"),("‘","’")))
        if citado or PROTEGIDO.search(trecho) or len(trecho) > 640 or "\n" in m[0]:
            return
        opcoes.append(dict(inicio=i, fim=j, classe=tipo, antes=m[0], depois=novo,
                           contexto=trecho, pos=i-a))

    dias = list(DATA.finditer(s))
    if len(dias) == 1 and not PROTEGIDO.search(s) and not re.search(
            r"\b(?:se|nunca|nem|sem|exceto|ou|disse|citação|escreva)\b|[?!]", s, re.I):
        m = dias[0]
        if not re.search(r"\bnão\b", s[:m.start()]+s[m.end():], re.I):
            incluir(m, "retificação", "")
    for m in re.finditer(r", não(?= (?:altere|envie|apague|acesse|mude|esqueça|abra|feche|faça|remova|salve)\b)", s):
        trecho = s[max(k for k in limites if k <= m.start()):m.start()]
        if not INICIO.search(trecho) and not re.search(r"\b(?:não|se|mas|nem|ou)\b", trecho, re.I):
            incluir(m, "separação de ordens", ". Não")
    for m in re.finditer(r"(?<=[a-záéíóúãõçêô])\. (Onde|Ou|Por)(?= [a-záéíóúãõçêô])", s):
        resto = s[m.end():min(k for k in limites if k >= m.end())]
        if "?" in resto or (m[1] == "Por" and not resto.startswith(" até ")):
            continue
        incluir(m, "continuação", (", " if m[1]=="Onde" else " ")+m[1].lower())
    for m in re.finditer(r", (?:é|hum|ahn)(?:\.{3}|…)(?= [a-záéíóúãõçêô])", s):
        incluir(m, "hesitação", "")
    for m in re.finditer(r"\b[Hh]ouveram(?= (?:problemas|dificuldades|falhas|mudanças|erros)\b)", s):
        incluir(m, "concordância", m[0][:5])
    return sorted(opcoes, key=lambda e:e["inicio"])


def revisar(texto, votar):
    base = regras(texto)
    aceitas, falhas, votos = [], [], []
    for e in propostas(base):
        a, i = e["contexto"], e["pos"]
        b = a[:i]+e["depois"]+a[i+len(e["antes"]):]
        voto = votar(e["classe"], a, b)
        votos.append(voto)
        if voto == "B":
            aceitas.append(e)
        elif voto != "A":
            falhas.append(e["classe"])
    return dict(texto=aplicar(base, aceitas), regras=base, aceitas=aceitas, falhas=falhas, votos=votos)


def controle(texto):
    base = regras(texto)
    return aplicar(base, [e for e in propostas(base) if e["classe"] in ("retificação", "concordância")])


def reaplicar(texto, candidata):
    # A candidata antiga é apenas evidência de uma transformação local já prevista.
    # Exigir correspondência única de ambos os lados da edição.
    def escolher(tipo, a, b):
        if texto.casefold().count(a.strip().casefold()) != 1:
            return "A"
        if tipo == "retificação":
            # Ignorar pontuação das bordas, nunca a negação interna.
            b = b.strip().rstrip(".,")
            if not b or re.search(r"\bnão\b", candidata, re.I):
                return "A"
        return "B" if candidata.casefold().count(b.strip().casefold()) == 1 else "A"
    return revisar(texto, escolher)
