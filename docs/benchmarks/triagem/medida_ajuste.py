"""Compara o filtro da segunda prova com o da primeira, sobre as mesmas respostas dos 248 ditados de ajuste. Sem modelo nem rede.

São os 128 de R1 e os 120 da prova de R4, que agora também servem de ajuste. ajuste_r1.tsv e ajuste_r4.tsv são a saída
de "review_tests apply" com o filtro de 3802005. mudancas_r1.tsv e mudancas_r4.tsv são a do filtro de f89ac0c. Nenhuma muda. O filtro atual está em medida_rodada3.py.
"""
import casos_r1
import casos_r4
import medida_r1

GRUPOS = (("r1", casos_r1.CASOS), ("r4", casos_r4.CASOS))
MEDIDAS = ("com erro", "acertos", "parciais", "erros", "graves", "erros em ditado certo", "neutros", "sem mudança")
# Os nomes antigos de D9 e os de R1 juntam-se nos mesmos tipos.
TIPOS = {"gramática": "concordância", "repetição": "repetição e hesitação", "hesitação": "repetição e hesitação", "retificação": "correção falada",
         "pontuação": "vírgula", "longo": "vários períodos"}


def medir():
    """Casos na ordem e, para cada filtro, um julgamento por caso."""
    casos, base, novo = [], [], []
    for nome, grupo in GRUPOS:
        for destino, arquivo in ((base, "mudancas"), (novo, "ajuste")):
            destino += medida_r1.medir(grupo, medida_r1.abrir(medida_r1.PASTA/f"{arquivo}_{nome}.tsv"))[1]["filtro"]
        casos += grupo
    return casos, {"filtro base": base, "filtro novo": novo}


def por_tipo(casos, julgamentos):
    """Placar de cada tipo, só com os ditados que têm algo a corrigir."""
    grupos = {}
    for caso, j in zip(casos, julgamentos):
        if caso.erro:
            grupos.setdefault(TIPOS.get(caso.tipo, caso.tipo), []).append((caso, j))
    return {tipo: medida_r1.placar(*zip(*pares)) for tipo, pares in grupos.items()}


if __name__ == "__main__":
    casos, caminhos = medir()
    for nome, julgamentos in caminhos.items():
        print(nome)
        print("  todos:", medida_r1.placar(casos, julgamentos))
        for tipo, conta in por_tipo(casos, julgamentos).items():
            print(f"  {tipo}:", {x: conta[x] for x in MEDIDAS[:5]})
