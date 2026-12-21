"""Experimento A4 v5. Intervalos no original, sem interface ou envio externo."""
from dataclasses import dataclass
from difflib import SequenceMatcher
import re

import filtro_v4 as v4


@dataclass(frozen=True)
class Trecho:
    inicio: int
    fim: int
    original: str
    proposta: str
    nivel: str
    motivo: str


class Rascunho:
    def __init__(self, bruto, trechos):
        self.bruto = bruto
        self.trechos = tuple(trechos)
        self.escolhas = {}
        self.historico = []
        fim = 0
        for t in self.trechos:
            if not fim <= t.inicio < t.fim <= len(bruto) or bruto[t.inicio:t.fim] != t.original:
                raise ValueError("trecho obsoleto ou sobreposto")
            fim = t.fim

    def editar(self, i, texto):
        if not 0 <= i < len(self.trechos) or not isinstance(texto, str):
            raise ValueError("edição inválida")
        self.historico.append(self.escolhas.copy())
        self.escolhas[i] = texto

    def restaurar(self, i):
        if i in self.escolhas:
            raise ValueError("trecho já decidido")
        self.editar(i, self.trechos[i].original)

    def desfazer(self):
        if self.historico:
            self.escolhas = self.historico.pop()

    def montar(self):
        partes, marcas, fim, pos = [], [], 0, 0
        for i, t in enumerate(self.trechos):
            prefixo = self.bruto[fim:t.inicio]
            texto = self.escolhas.get(i, t.proposta)
            partes.extend((prefixo, texto))
            pos += len(prefixo)
            if i not in self.escolhas and t.nivel != "simples":
                marcas.append((i, pos, pos+len(texto), t.nivel, t.original))
            fim = t.fim
            pos += len(texto)
        return "".join(partes)+self.bruto[fim:], marcas


# Só aceitar equivalências de superfície. Um sinal de risco não autoriza um fato novo.
TECNICOS = ("Docker", "GitHub", "Python", "TypeScript", "JavaScript", "Windows", "Linux")
RISCO = re.compile(r"\b(?:não|nunca|nem|se|sem|exceto|apenas|só|antes|depois|até|ou|menos|mais)\b|[0-9<>=$%+#@_/]", re.I)
FRASE = re.compile(r"(?<!\.)[.!?](?=\s|$)|\n+")


def canonico(s):
    s = re.sub(r"\b(?:pra|para)\b", "para", s)
    s = re.sub(r"\b(?:ter que|precisar) (?=[a-z]+(?:ar|er|ir)\b)", "precisar ", s)
    s = re.sub(r"\b(?:é necessário|é preciso)\b", "é preciso", s)
    s = re.sub(r"\b(?:com o objetivo de|a fim de)\b", "para", s)
    s = re.sub(r"\b(?:[Éé] necessário que você|[Éé] preciso que você) ", "É preciso que você ", s)
    s = re.sub(r"\b(?:[Ee]u gostaria que você|[Ee]u queria que você) ", "Eu queria que você ", s)
    s = re.sub(r"\b(?:de maneira que seja possível|para poder) ", "para poder ", s)
    return s


def classificar(a, b):
    if a == b:
        return None
    if not a.strip() or not b.strip() or v4.s.PROTEGIDO.search(a+b):
        return "bloqueio", "estrutura"
    if v4.retificar(a) == b:
        return "âmbar", "retificação explícita"
    if canonico(a) == canonico(b):
        return ("âmbar" if RISCO.search(a+b) else "azul"), "reformulação"
    return "bloqueio", "conteúdo sem equivalência"


def revisar(bruto, candidata):
    """Cada operação retém contexto visível, inclusive remoções e inserções."""
    if not bruto.strip() or not candidata.strip() or v4.s.PROTEGIDO.search(bruto) or re.search(
            r"\b(repita|literalmente|transcreva|disse|soletre)\b", bruto, re.I):
        return [], int(bruto != candidata)
    blocos, vetos = [], 0
    if v4.retificar(bruto) == candidata:
        return [Trecho(0, len(bruto), bruto, candidata, "âmbar", "retificação explícita")], 0

    # Alinhar por frases quando os limites são estáveis. Se a segmentação mudou,
    # só reaplicar operações verificáveis, sem assumir correspondência por posição.
    limites = [0]+[m.end() for m in FRASE.finditer(bruto)]+[len(bruto)]
    outros = [0]+[m.end() for m in FRASE.finditer(candidata)]+[len(candidata)]
    alinhado = len(limites) == len(outros)
    base, tipos = v4.revisar(bruto, candidata)
    # Uma retificação ou junção pode atravessar o ponto entre duas frases.
    if base != bruto and (not alinhado or "continuação" in tipos):
        # Preservar frases independentes fora da junção. Âncoras iguais são
        # mantidas fora da área clicável e não podem ser restauradas por engano.
        def frases(t):
            bordas = [0]+[m.end() for m in FRASE.finditer(t)]+[len(t)]
            return [t[i:j] for i,j in zip(bordas,bordas[1:]) if i<j]
        a, b = frases(bruto), frases(base)
        for op,i,j,x,y in SequenceMatcher(None,a,b,autojunk=False).get_opcodes():
            if op == "equal":
                continue
            if i == j or x == y:
                return [], 1
            inicio = len("".join(a[:i]))
            anterior = "".join(a[i:j])
            blocos.append(Trecho(inicio, inicio+len(anterior), anterior, "".join(b[x:y]),
                                 "âmbar" if "retificação" in tipos else "azul", "edições locais"))
        return blocos, int(base != candidata)
    for n, (i,j) in enumerate(zip(limites, limites[1:])):
        a = bruto[i:j]
        if not a.strip():
            continue
        b = candidata[outros[n]:outros[n+1]] if alinhado else candidata
        nivel = classificar(a, b)
        if nivel is None:
            continue
        if alinhado and nivel[0] != "bloqueio":
            blocos.append(Trecho(i,j,a,b,*nivel))
            continue
        novo, tipos = v4.revisar(a, b)
        if alinhado:
            for termo in TECNICOS:
                if re.search(rf"\b{termo}\b", b) and re.search(rf"\b{termo.lower()}\b", novo):
                    novo = re.sub(rf"\b{termo.lower()}\b", termo, novo)
                    tipos.append("grafia técnica")
        if novo != a:
            risco = any(t.startswith("retificação") or t == "grafia técnica" for t in tipos)
            grande = len(tipos) > 1 or abs(len(a)-len(novo)) >= 12
            cor = "âmbar" if risco else "azul" if grande else "simples"
            blocos.append(Trecho(i,j,a,novo,cor,", ".join(tipos)))
        vetos += int(alinhado and novo != b)
    if not alinhado:
        vetos = int(Rascunho(bruto, blocos).montar()[0] != candidata)
    return blocos, vetos
