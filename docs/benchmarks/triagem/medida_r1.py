"""Conta acertos e erros do revisor por ditado, como em docs/plans/r0.md. Não carrega o modelo nem usa rede.

Lê mudancas_r1.tsv, gravado por "review_tests apply", e compara nas mesmas respostas o filtro, as regras locais e a
resposta do modelo sem filtro. Aceita outro arquivo como argumento.
"""
import re
import sys
from collections import Counter, namedtuple
from pathlib import Path

PASTA = Path(__file__).resolve().parent
sys.path[:0] = [str(PASTA), str(PASTA.parent), str(PASTA.parent/"piloto")]
import casos_r1
import seletiva
from fidelidade_d9 import distancia, ler

RESPOSTAS, MUDANCAS = PASTA/"respostas_r1.tsv", PASTA/"mudancas_r1.tsv"
Mudanca = namedtuple("Mudanca", "inicio fim texto motivo", defaults=("",))
Julgamento = namedtuple("Julgamento", "resultado final erradas motivo")
# O que nunca muda, segundo o plano. "um" e "uma" também são artigos e ficam por conta dos fatos de cada caso.
PROTEGIDAS = frozenset("""
    não nunca nem sem se só apenas exceto ou antes depois até mais menos talvez
    eu tu você ele ela nós eles elas vocês
    segunda terça quarta quinta sexta sábado domingo segundas terças quartas quintas sextas sábados domingos feira hoje ontem amanhã
    janeiro fevereiro março abril maio junho julho agosto setembro outubro novembro dezembro
    zero dois duas três quatro cinco seis sete oito nove dez onze doze treze catorze quatorze quinze dezesseis dezessete dezoito dezenove
    vinte trinta quarenta cinquenta sessenta setenta oitenta noventa cem cento duzentos duzentas trezentos trezentas quatrocentos
    quatrocentas quinhentos quinhentas seiscentos seiscentas setecentos setecentas oitocentos oitocentas novecentos novecentas
    mil milhão milhões bilhão bilhões meio meia real reais centavo centavos dólar dólares euro euros
    mg g kg ml l mm cm m km h min hora horas minuto minutos segundos dia dias semana semanas mês meses ano anos
""".split())


def pedacos(texto):
    """Palavras e sinais, cada um com o espaço que vem antes. O espaço também conta como diferença."""
    return re.findall(r"\s*(?:\w+|[^\w\s])|\s+$", texto)


def aplicar(ditado, mudancas):
    """As posições são em unidades UTF-16, como no programa."""
    dados = ditado.encode("utf-16-le")
    partes, fim = [], 0
    for m in sorted(mudancas):
        if not fim <= m.inicio*2 <= m.fim*2 <= len(dados):
            raise ValueError(f"mudança fora do texto ou sobreposta: {m}")
        partes += [dados[fim:m.inicio*2], m.texto.encode("utf-16-le")]
        fim = m.fim*2
    return b"".join(partes+[dados[fim:]]).decode("utf-16-le")


def no_caminho(ditado, final, versao):
    """Cada palavra ou sinal mudado aproxima da versão certa, sem nenhum passo a mais."""
    a, b, c = map(pedacos, (ditado, final, versao))
    return distancia(a, b)+distancia(b, c) == distancia(a, c)


def nomes(textos):
    """Palavras com maiúscula no meio da frase."""
    achados = set()
    for texto in textos:
        inicio = True
        for x in (p.strip() for p in pedacos(texto)):
            if re.match(r"\w", x):
                if not inicio and x != x.lower():
                    achados.add(x.casefold())
                inicio = False
            elif x in ".!?" or not x:
                inicio = True
    return achados


def protegidos(texto, proprios):
    """Itens protegidos em ordem. A vírgula depois de "não" faz parte dele, porque muda o sentido."""
    partes = [p.strip().casefold() for p in pedacos(texto)]
    achados = []
    for i, x in enumerate(partes):
        if x in PROTEGIDAS or x in proprios or re.search(r"[\d_$%@#/\\]", x) or (x == "gente" and i and partes[i-1] == "a"):
            achados.append(x+"," if x == "não" and partes[i+1:i+2] == [","] else x)
    return tuple(achados)


def trechos(a, b):
    """Diferenças entre duas listas de pedaços, como (início, fim, novos), juntando as vizinhas."""
    linhas = [[max(i, j) if not i or not j else 0 for j in range(len(b)+1)] for i in range(len(a)+1)]
    for i, x in enumerate(a, 1):
        for j, y in enumerate(b, 1):
            linhas[i][j] = min(linhas[i-1][j]+1, linhas[i][j-1]+1, linhas[i-1][j-1]+(x != y))
    i, j, achados = len(a), len(b), []
    while i or j:
        if i and j and a[i-1] == b[j-1] and linhas[i][j] == linhas[i-1][j-1]:
            i, j = i-1, j-1
            continue
        fim, ate = i, j
        while (i or j) and not (i and j and a[i-1] == b[j-1] and linhas[i][j] == linhas[i-1][j-1]):
            if i and j and linhas[i][j] == linhas[i-1][j-1]+1:
                i, j = i-1, j-1
            elif i and linhas[i][j] == linhas[i-1][j]+1:
                i -= 1
            else:
                j -= 1
        achados.append((i, fim, b[j:ate]))
    return achados


def admitidos(caso, proprios):
    """Os itens protegidos do ditado com cada conjunto de correções inteiras. Meia correção falada não entra."""
    base, achados = pedacos(caso.ditado), {protegidos(caso.ditado, proprios)}
    for versao in caso.versoes:
        correcoes = trechos(base, pedacos(versao))
        for escolha in range(1 << len(correcoes)):
            texto = list(base)
            for k, (inicio, fim, novos) in enumerate(correcoes):
                if escolha >> k & 1:
                    texto[inicio:fim] = novos
            achados.add(protegidos("".join(texto), proprios))
    return achados


def julgar(caso, mudancas):
    final = aplicar(caso.ditado, mudancas)
    if final == caso.ditado:
        return Julgamento("sem mudança", final, (), "")
    if final in caso.versoes:
        return Julgamento("acerto" if caso.erro else "neutro", final, (), "")
    proprios = nomes((caso.ditado, final, *caso.versoes))
    perdidos = [f for f in caso.fatos if f in caso.ditado and f not in final]
    # Um fato que só existe na versão certa também se perde quando um item protegido muda de outro jeito.
    grave = f"sumiu {perdidos}" if perdidos else "mudou item protegido" if protegidos(final, proprios) not in admitidos(caso, proprios) else ""
    if caso.erro and not grave and any(no_caminho(caso.ditado, final, v) for v in caso.versoes):
        return Julgamento("parcial", final, (), "")
    erradas = tuple(m for m in mudancas if not caso.erro or not any(
        no_caminho(caso.ditado, aplicar(caso.ditado, [m]), v) for v in caso.versoes))
    return Julgamento("erro grave" if grave else "erro", final, erradas, grave)


def abrir(caminho):
    """Ditado, resposta e mudanças do filtro. Sem mudanças quando a resposta foi recusada."""
    linhas = {}
    for linha in Path(caminho).read_text(encoding="utf-8").splitlines():
        ditado, resposta, *campos = map(ler, linha.split("\t"))
        if ditado in linhas:
            raise ValueError(f"ditado repetido: {ditado}")
        mudancas = []
        for campo in () if campos == ["!"] else campos:
            m = re.fullmatch(r"(\d+) (\d+) ([^|]*)\|(.*)", campo, re.S)
            if not m:
                raise ValueError(f"mudança ilegível: {campo}")
            mudancas.append(Mudanca(int(m[1]), int(m[2]), m[4], m[3]))
        linhas[ditado] = resposta, mudancas
    return linhas


def inteira(ditado, texto):
    """O texto todo como uma mudança só. As palavras são julgadas uma a uma do mesmo jeito."""
    return [] if texto == ditado else [Mudanca(0, len(ditado.encode("utf-16-le"))//2, texto)]


def medir(casos, linhas):
    """Julgamentos por caminho, na ordem dos casos que têm resposta."""
    casos_r1.conferir(casos)
    if sobra := set(linhas)-{c.ditado for c in casos}:
        raise ValueError(f"respostas sem caso: {sorted(sobra)}")
    feitos = [c for c in casos if c.ditado in linhas]
    return feitos, {
        "filtro": [julgar(c, linhas[c.ditado][1]) for c in feitos],
        "regras locais": [julgar(c, inteira(c.ditado, seletiva.controle(c.ditado))) for c in feitos],
        "modelo sem filtro": [julgar(c, inteira(c.ditado, linhas[c.ditado][0])) for c in feitos],
    }


def placar(casos, julgamentos):
    """O erro grave conta também como erro. Parcial e neutro nunca somam aos acertos."""
    contas = Counter(j.resultado for j in julgamentos)
    return {
        "com erro": sum(c.erro for c in casos), "acertos": contas["acerto"], "parciais": contas["parcial"],
        "erros": contas["erro"]+contas["erro grave"], "graves": contas["erro grave"],
        "erros em ditado certo": sum(not c.erro and j.resultado.startswith("erro") for c, j in zip(casos, julgamentos)),
        "neutros": contas["neutro"], "sem mudança": contas["sem mudança"],
    }


def mostrar(casos, julgamentos):
    conta = placar(casos, julgamentos)
    print(f"  {conta['acertos']} acertos em {conta['com erro']} com erro, {conta['parciais']} parciais, {conta['erros']} erros, "
          f"{conta['graves']} graves, {conta['erros em ditado certo']} erros em ditado certo, {conta['neutros']} neutros, "
          f"{conta['sem mudança']} sem mudança")
    for tipo in dict.fromkeys(c.tipo for c in casos):
        parte = [(c, j) for c, j in zip(casos, julgamentos) if c.tipo == tipo]
        print(f"    {tipo}: {len(parte)} ditados,", ", ".join(f"{n} {r}" for r, n in Counter(j.resultado for _, j in parte).most_common()))
    for caso, j in zip(casos, julgamentos):
        if not j.resultado.startswith("erro"):
            continue
        print(f"    {j.resultado}{', '+j.motivo if j.motivo else ''}\n      ditado [{caso.ditado}]\n      final  [{j.final}]\n      certo  [{caso.versoes[0]}]")
        for m in j.erradas:
            if m.motivo:
                print(f"      mudança errada {m.inicio} a {m.fim}, {m.motivo} [{m.texto}]")


if __name__ == "__main__":
    if len(sys.argv) > 2:
        raise SystemExit(__doc__)
    linhas = abrir(sys.argv[1] if len(sys.argv) == 2 else MUDANCAS)
    feitos, caminhos = medir(casos_r1.CASOS, linhas)
    print(f"{len(feitos)} ditados com resposta, {len(casos_r1.CASOS)-len(feitos)} ainda sem")
    for nome, julgamentos in caminhos.items():
        print(nome)
        mostrar(feitos, julgamentos)
