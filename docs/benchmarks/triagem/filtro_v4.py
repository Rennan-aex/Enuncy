"""Revisão local por evidência na candidata integral. Não copia texto livre."""
import re
from difflib import SequenceMatcher

import seletiva as s


def retificar(t):
    # Só uma quantidade, unidade e correção final inequívocas, sem outro contexto.
    hora = r"(?:[01]?\d|2[0-3])h(?:[0-5]\d)?"
    numero = r"(?:[1-9]\d?|dois|três|quatro|cinco|seis|sete|oito|nove|dez|onze|doze)"
    m = re.fullmatch(rf"(Entrega|Chegada|Saída|Reunião) às {hora}\. (?:Pera|Corrigindo), às ({hora})\.", t)
    if m:
        return f"{m[1]} às {m[2]}."
    m = re.fullmatch(rf"(Reserva|Reserve|Compre|Separe) {numero} (lugares|itens|livros|ingressos)\. Corrigindo, ({numero})\.", t)
    if m:
        return f"{m[1]} {m[3]} {m[2]}."


def opcoes(t):
    for e in s.propostas(t):
        i, j, tipo = e["inicio"], e["fim"], e["classe"]
        if tipo == "hesitação" and e["antes"].startswith(", é"):
            if not re.search(r"\b(queria|explica|preciso|você|pesquisar|vou|livros)$", t[:i], re.I):
                continue
        if tipo == "retificação" and re.search(r"\b(quando|repita|disser|mantenha|literalmente|transcreva)\b", t, re.I):
            continue
        yield i, j, e["depois"], tipo
    for padrao, troca, tipo in (
        (r"(?m)^(Eu|Nós|Você|Ele|Ela) (\w+)(?= \w)", None, "repetição"),
        (r"\b([Aa] gente) vamos\b", r"\1 vai", "concordância"),
        (r"\b([OA]s [a-záéíóúãõçêô]+s) tá\b", r"\1 estão", "concordância"),
        (r"\b([Tt]u) vai\b", r"\1 vais", "concordância"),
        (r"(?m)^(Leia|Confira|Revise|Abra) ([^,.\n?!]+), não(?= assine\b)", r"\1 \2. Não", "ordens"),
        (r"(?m)^(Por favor|Nesse caso|Além disso|No entanto) (?=[a-z])", r"\1, ", "vírgula"),
    ):
        for m in re.finditer(padrao, t):
            if troca is None:
                if m[1].lower() != m[2]:
                    continue
                novo = m[1]
            else:
                novo = m.expand(troca)
            yield m.start(), m.end(), novo, tipo


def revisar(bruto, candidata):
    if not bruto.strip() or s.PROTEGIDO.search(bruto) or re.search(
            r"\b(repita|literalmente|transcreva|disse|soletr[ea])\b", bruto, re.I):
        return bruto, []
    final = retificar(bruto)
    if final and candidata == final:
        return final, ["retificação explícita"]
    t = s.regras(bruto)
    aceitas = [] if t == bruto else ["espaço"]
    # Projetar cada alteração com contexto em ambos os lados. Só o catálogo
    # fornece bytes para a saída, mesmo se a candidata inventar outros fatos.
    for i, j, novo, tipo in sorted(opcoes(t), reverse=True):
        antes, depois = t[:i], t[j:]
        a = re.split(r"[.!?\n]", antes)[-1][-22:]
        b = re.split(r"[.!?\n]", depois)[0][:22]
        alvo = (a + novo + b).strip()
        if not alvo or t.casefold().count((a+t[i:j]+b).strip().casefold()) != 1:
            continue
        # A caixa da âncora não autoriza reescrever grafia de nomes ou siglas.
        evidencia = candidata.casefold()
        if tipo == "continuação" and novo == " por":
            evidencia = evidencia.replace(", por até ", " por até ")
        if tipo == "retificação":
            if re.search(r"\bnão\b", evidencia):
                continue
            # A pontuação do limite de preço pode mudar junto com a data.
            alvo = (a + re.split(r"[,.\n]| por até ", depois)[0]).strip()
        if alvo in t or not alvo or evidencia.count(alvo.casefold()) != 1:
            continue
        t = antes + novo + depois
        aceitas.append(tipo)
    return t, aceitas


def trabalho(texto, alvo):
    """Caracteres a editar por blocos alinhados, sem estimar segundos ou teclas."""
    return sum(max(j-i, y-x) for op,i,j,x,y in
               SequenceMatcher(None, texto, alvo, autojunk=False).get_opcodes() if op != "equal")
