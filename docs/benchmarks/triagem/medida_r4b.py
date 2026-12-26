"""Conta a segunda prova de R4 com a medida de R1, sobre as mesmas respostas. Não carrega o modelo nem usa rede.

mudancas_r4b.tsv é a saída de "review_tests apply" com o filtro congelado em 3802005, e base_r4b.tsv, com o de f89ac0c.
"""
import casos_r4b
import medida_r1

RESPOSTAS, NOVO, BASE = (medida_r1.PASTA/f"{x}_r4b.tsv" for x in ("respostas", "mudancas", "base"))


def medir():
    feitos, novo = medida_r1.medir(casos_r4b.CASOS, medida_r1.abrir(NOVO))
    _, base = medida_r1.medir(casos_r4b.CASOS, medida_r1.abrir(BASE))
    return feitos, {"base": base["filtro"], "filtro novo": novo["filtro"], "regras locais": novo["regras locais"],
                    "modelo sem filtro": novo["modelo sem filtro"]}


if __name__ == "__main__":
    feitos, caminhos = medir()
    for nome, julgamentos in caminhos.items():
        print(nome)
        medida_r1.mostrar(feitos, julgamentos)
