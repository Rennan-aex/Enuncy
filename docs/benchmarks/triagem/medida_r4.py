"""Conta a prova de R4 com a medida de R1, sobre as mesmas respostas. Não carrega o modelo nem usa rede.

mudancas_r4.tsv é a saída de "review_tests apply" com o filtro novo, e anterior_r4.tsv, com o de antes de R3 (3719b76).
"""
import casos_r4
import medida_r1

RESPOSTAS, NOVO, ANTERIOR = (medida_r1.PASTA/f"{x}_r4.tsv" for x in ("respostas", "mudancas", "anterior"))


def medir():
    feitos, novo = medida_r1.medir(casos_r4.CASOS, medida_r1.abrir(NOVO))
    _, anterior = medida_r1.medir(casos_r4.CASOS, medida_r1.abrir(ANTERIOR))
    return feitos, {"filtro anterior": anterior["filtro"], "filtro novo": novo["filtro"], "regras locais": novo["regras locais"],
                    "modelo sem filtro": novo["modelo sem filtro"]}


if __name__ == "__main__":
    feitos, caminhos = medir()
    for nome, julgamentos in caminhos.items():
        print(nome)
        medida_r1.mostrar(feitos, julgamentos)
