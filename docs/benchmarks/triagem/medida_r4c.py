"""Conta a terceira prova de R4 com a medida de R1, sobre as mesmas respostas. Não carrega o modelo nem usa rede.

mudancas_r4c.tsv é a saída de "review_tests apply" com o filtro congelado em 98d15ea, e base_r4c.tsv, com o de 3802005.
"""
import casos_r4c
import medida_r1

RESPOSTAS, NOVO, BASE = (medida_r1.PASTA/f"{x}_r4c.tsv" for x in ("respostas", "mudancas", "base"))


def medir():
    feitos, novo = medida_r1.medir(casos_r4c.CASOS, medida_r1.abrir(NOVO))
    _, base = medida_r1.medir(casos_r4c.CASOS, medida_r1.abrir(BASE))
    return feitos, {"base": base["filtro"], "filtro novo": novo["filtro"], "regras locais": novo["regras locais"],
                    "modelo sem filtro": novo["modelo sem filtro"]}


if __name__ == "__main__":
    feitos, caminhos = medir()
    for nome, julgamentos in caminhos.items():
        print(nome)
        medida_r1.mostrar(feitos, julgamentos)
