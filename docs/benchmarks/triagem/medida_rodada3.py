"""Compara o filtro da terceira rodada com o congelado em 3802005, sobre as mesmas respostas já gravadas. Sem modelo nem rede.

São os 248 ditados das rodadas anteriores, os 120 da segunda prova e as 20 transcrições do roteiro de R5.
rodada3_*.tsv são a saída de "review_tests apply" com o filtro atual. As da base não mudam: ajuste_r1.tsv, ajuste_r4.tsv,
mudancas_r4b.tsv e base_r5.tsv.
"""
import casos_r1
import casos_r4
import casos_r4b
import casos_r5
import medida_ajuste
import medida_r1

GRUPOS = (("r1", casos_r1.CASOS, "ajuste_r1"), ("r4", casos_r4.CASOS, "ajuste_r4"), ("r4b", casos_r4b.CASOS, "mudancas_r4b"), ("r5", casos_r5.CASOS, "base_r5"))
MEDIDAS = medida_ajuste.MEDIDAS


def julgar(casos, arquivo):
    linhas = medida_r1.abrir(medida_r1.PASTA/f"{arquivo}.tsv")
    if list(linhas) != [c.ditado for c in casos]:
        raise ValueError(f"{arquivo} não tem os mesmos ditados dos casos")
    return [medida_r1.julgar(c, linhas[c.ditado][1]) for c in casos]


def medir():
    """Para cada grupo, os casos e um julgamento por caso de cada filtro."""
    return {nome: (casos, julgar(casos, base), julgar(casos, f"rodada3_{nome}")) for nome, casos, base in GRUPOS}


def somar(grupos):
    """Os grupos juntos, na mesma forma."""
    return tuple(sum((list(g[k]) for g in grupos), []) for k in range(3))


if __name__ == "__main__":
    grupos = medir()
    for nome, (casos, base, novo) in {**grupos, "todos": somar(grupos.values())}.items():
        print(nome)
        for rotulo, julgamentos in (("base", base), ("novo", novo)):
            conta = medida_r1.placar(casos, julgamentos)
            print(f"  {rotulo}:", {x: conta[x] for x in MEDIDAS})
            for tipo, c in medida_ajuste.por_tipo(casos, julgamentos).items():
                print(f"    {tipo}:", {x: c[x] for x in MEDIDAS[:5]})
