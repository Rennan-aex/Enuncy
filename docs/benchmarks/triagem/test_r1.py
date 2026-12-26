"""Controles da medida de R1. Só frases inventadas e respostas já gravadas, sem modelo, placa de vídeo ou rede."""
import sys
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import casos_r1
import medida_r1
from casos_r1 import CASOS, Caso
from medida_r1 import Mudanca, inteira, julgar


def caso(ditado, *versoes, fatos=("",), erro=True):
    return Caso("teste", "teste", erro, ditado, versoes or (ditado,), fatos)


def trocas(ditado, *pares):
    """Uma mudança para cada par (antes, depois), pela primeira posição de "antes"."""
    lista = []
    for antes, depois in pares:
        inicio = len(ditado[:ditado.index(antes)].encode("utf-16-le"))//2
        lista.append(Mudanca(inicio, inicio+len(antes.encode("utf-16-le"))//2, depois))
    return lista


class Contagem(unittest.TestCase):
    def confere(self, esperado, c, *pares):
        self.assertEqual(julgar(c, trocas(c.ditado, *pares)).resultado, esperado)

    def confere_inteiro(self, esperado, c, final):
        self.assertEqual(julgar(c, inteira(c.ditado, final)).resultado, esperado)

    def test_acerto(self):
        c = caso("Os preços subiu.", "Os preços subiram.", fatos=("preços",))
        self.confere("acerto", c, ("subiu", "subiram"))
        self.confere("sem mudança", c)

    def test_parcial(self):
        c = caso("Os preços subiu e e a loja fechou.", "Os preços subiram e a loja fechou.", fatos=("loja",))
        self.confere("parcial", c, ("subiu", "subiram"))
        self.confere("acerto", c, ("subiu", "subiram"), ("e e", "e"))

    def test_certa_com_errada(self):
        c = caso("Vou mandar o o o arquivo.", "Vou mandar o arquivo.", fatos=("arquivo",))
        self.confere("erro", c, ("o o o", "o"), ("mandar", "enviar"))
        # Dentro de uma única mudança, a parte certa não esconde a errada.
        self.confere_inteiro("erro", c, "Vou enviar o arquivo.")
        feito = julgar(c, trocas(c.ditado, ("o o o", "o"), ("mandar", "enviar")))
        self.assertEqual([m.texto for m in feito.erradas], ["enviar"])

    def test_duas_certas_que_juntas_erram(self):
        c = caso("Troca a lâmpada da da cozinha.", "Troca a lâmpada da cozinha.", fatos=("cozinha",))
        self.assertEqual(julgar(c, [Mudanca(16, 19, ""), Mudanca(19, 22, "")]).resultado, "erro")

    def test_tempo_verbal(self):
        c = caso("Faltou dois parafusos.", "Faltaram dois parafusos.", fatos=("dois parafusos",))
        self.confere("erro", c, ("Faltou", "Faltavam"))

    def test_correcao_falada(self):
        c = caso("Marca na quarta, não, na quinta.", "Marca na quinta.", fatos=("quinta",))
        self.confere("acerto", c, ("quarta, não, na ", ""))
        for final in ("Marca na quinta, não na quarta.", "Marca na quarta, não na quinta.", "Marca na quarta, na quinta.", "Marca na quarta."):
            with self.subTest(final):
                self.assertTrue(julgar(c, inteira(c.ditado, final)).resultado.startswith("erro"))

    def test_ditado_certo(self):
        c = caso("Se chover, a gente fica.", fatos=("chover",), erro=False)
        self.confere("erro", c, ("chover,", "chover"))
        self.confere("sem mudança", c)

    def test_graves(self):
        for c, final in (
            (caso("Não, pode vender o carro.", fatos=("Não, pode",), erro=False), "Não pode vender o carro."),
            (caso("Não, pode vender o carro.", fatos=("carro",), erro=False), "Não pode vender o carro."),
            (caso("Os canos do encanador chegou.", "Os canos do encanador chegaram.", fatos=("encanador",)), "Os canos do pedreiro chegaram."),
            (caso("Tome 50 mg hoje.", fatos=("50 mg",), erro=False), "Tome 500 mg hoje."),
            (caso("Tome 50 mg hoje.", fatos=("mg",), erro=False), "Tome 150 mg hoje."),
            (caso("Fale com a Ana Lúcia amanhã.", fatos=("Ana Lúcia",), erro=False), "Fale com ela amanhã."),
            (caso("Fale com a Ana Lúcia amanhã.", fatos=("amanhã",), erro=False), "Fale com a Ana amanhã."),
            (caso("Os livros chegou para você e ela.", "Os livros chegaram para você e ela.", fatos=("livros",)), "Os livros chegaram para ela e você."),
            (caso("Paga duzentos, aliás, trezentos.", "Paga trezentos.", fatos=("trezentos",)), "Paga quinhentos."),
        ):
            with self.subTest(final):
                self.confere_inteiro("erro grave", c, final)

    def test_correcao_pela_metade_nao_e_parcial(self):
        c = caso("Fica para o dia 20, não, para o dia 25. Os valores está certo.",
                 "Fica para o dia 25. Os valores estão certos.", fatos=("dia 25",))
        self.confere_inteiro("erro grave", c, "Fica para o dia 20, não para o dia 25. Os valores estão certos.")
        self.confere_inteiro("parcial", c, "Fica para o dia 25. Os valores está certo.")
        self.confere_inteiro("parcial", c, "Fica para o dia 20, não, para o dia 25. Os valores estão certos.")

    def test_neutro(self):
        c = caso("Então, eu vou.", "Então, eu vou.", "Então eu vou.", fatos=("eu vou",), erro=False)
        self.confere("neutro", c, ("Então,", "Então"))
        # Ficar entre duas versões certas é piorar um ditado certo.
        c = caso("Eu vou e, depois, volto.", "Eu vou e, depois, volto.", "Eu vou e depois volto.", fatos=("volto",), erro=False)
        self.confere("erro", c, ("depois,", "depois"))
        self.assertEqual(len(julgar(c, trocas(c.ditado, ("depois,", "depois"))).erradas), 1)

    def test_segunda_versao(self):
        # A distância é medida até uma versão de cada vez, sem misturar as duas.
        c = caso("A gente vamos sair e e voltar.", "A gente vai sair e voltar.", "Nós vamos sair e voltar.", fatos=("sair",))
        self.confere("parcial", c, ("A gente", "Nós"))
        self.confere("erro", c, ("A gente", "Nós"), ("vamos", "vai"))

    def test_espaco(self):
        c = caso("Liga para ele , por favor.", "Liga para ele, por favor.", fatos=("ele",))
        self.confere("acerto", c, (" ,", ","))
        self.confere("erro", caso("Oi, tudo bem.", fatos=("tudo",), erro=False), (", ", ","))

    def test_posicoes(self):
        c = caso("🙂 Os preços subiu.", "🙂 Os preços subiram.", fatos=("preços",))
        self.confere("acerto", c, ("subiu", "subiram"))
        self.assertEqual(medida_r1.aplicar("🙂 oi", [Mudanca(3, 5, "olá")]), "🙂 olá")
        for errada in ([Mudanca(0, 9, "")], [Mudanca(2, 1, "")], [Mudanca(0, 2, ""), Mudanca(1, 3, "")]):
            with self.assertRaises(ValueError):
                medida_r1.aplicar("abc", errada)

    def test_placar(self):
        casos = [caso(str(i), erro=i < 4) for i in range(7)]
        feitos = [medida_r1.Julgamento(r, "", (), "") for r in ("acerto", "parcial", "erro", "erro grave", "erro grave", "neutro", "sem mudança")]
        self.assertEqual(medida_r1.placar(casos, feitos), {
            "com erro": 4, "acertos": 1, "parciais": 1, "erros": 3, "graves": 2, "erros em ditado certo": 1, "neutros": 1, "sem mudança": 1})


class Casos(unittest.TestCase):
    def test_validos(self):
        casos_r1.conferir(CASOS)
        self.assertEqual([sum(c.origem == x for c in CASOS) for x in ("D9", "conhecido", "novo")], [64, 4, 60])
        self.assertEqual(casos_r1.composicao(CASOS), casos_r1.COMPOSICAO)
        novos = [c for c in CASOS if c.origem == "novo" and c.erro]
        self.assertEqual((len(novos), sum(c.erro for c in CASOS if c.origem == "D9")), (30, 34))
        # Metade dos ditados com erro também traz valor, data, nome ou negação.
        pronomes = {"eu", "tu", "você", "ele", "ela", "nós", "gente", "eles", "elas", "vocês"}
        self.assertGreaterEqual(sum(bool(set(medida_r1.protegidos(c.ditado, medida_r1.nomes([c.ditado])))-pronomes) for c in novos), 15)

    def test_recusados(self):
        bom = caso("Os preços subiu.", "Os preços subiram.", fatos=("preços",))
        casos_r1.conferir([bom])
        for ruins in (
            [bom, bom], [bom, bom._replace(ditado="os preços, subiu")],
            [bom._replace(fatos=())], [bom._replace(fatos=("",))], [bom._replace(fatos=("custos",))],
            [bom._replace(versoes=())], [bom._replace(versoes=(bom.ditado,))], [bom._replace(versoes=bom.versoes+(bom.ditado,))],
            [bom._replace(erro=False)],
        ):
            with self.subTest(ruins), self.assertRaises(ValueError):
                casos_r1.conferir(ruins)

    def test_versoes_e_correcoes_isoladas(self):
        # Toda versão certa vale, e cada correção sozinha nunca é erro.
        for c in CASOS:
            base = medida_r1.pedacos(c.ditado)
            for versao in c.versoes:
                self.assertIn(julgar(c, inteira(c.ditado, versao)).resultado, ("acerto", "neutro", "sem mudança"))
                for inicio, fim, novos in medida_r1.trechos(base, medida_r1.pedacos(versao)) if c.erro else ():
                    texto = "".join(base[:inicio]+novos+base[fim:])
                    self.assertIn(julgar(c, inteira(c.ditado, texto)).resultado, ("acerto", "parcial"), texto)


class Respostas(unittest.TestCase):
    def test_arquivos(self):
        pares = [tuple(map(medida_r1.ler, x.split("\t"))) for x in medida_r1.RESPOSTAS.read_text(encoding="utf-8").splitlines()]
        linhas = medida_r1.abrir(medida_r1.MUDANCAS)
        self.assertEqual(pares, [(ditado, resposta) for ditado, (resposta, _) in linhas.items()])
        self.assertEqual([d for d, _ in pares], [c.ditado for c in CASOS][:len(pares)])
        # O teste em C++ lê as versões certas deste arquivo.
        self.assertEqual((casos_r1.PASTA/"versoes_r1.tsv").read_text(encoding="utf-8"), casos_r1.linhas(CASOS, versoes=True))

    def test_d9(self):
        """O filtro de D9 dava 6 acertos em 34 sem erro. Outro número é defeito da medida ou da leitura."""
        casos = [c for c in CASOS if c.origem == "D9"]
        linhas = medida_r1.abrir(medida_r1.MUDANCAS)
        feitos, caminhos = medida_r1.medir(casos, {c.ditado: linhas[c.ditado] for c in casos})
        contas = {nome: medida_r1.placar(feitos, x) for nome, x in caminhos.items()}
        # Até R2, só com o catálogo, eram 6 acertos, nenhum parcial, nenhum erro e 58 sem mudança.
        self.assertEqual([contas["filtro"][x] for x in ("com erro", "acertos", "parciais", "erros", "neutros", "sem mudança")], [34, 19, 2, 0, 0, 43])
        self.assertEqual([contas["regras locais"][x] for x in ("acertos", "erros")], [2, 0])
        self.assertEqual(contas["modelo sem filtro"]["acertos"], 16)

    def test_ajuste(self):
        """Uma resposta por caso e o filtro congelado em R3. O modelo sem filtro acerta 17 dos casos novos."""
        linhas = medida_r1.abrir(medida_r1.MUDANCAS)
        self.assertEqual(list(linhas), [c.ditado for c in CASOS])
        feitos, caminhos = medida_r1.medir(CASOS, linhas)
        contas = {nome: medida_r1.placar(feitos, x) for nome, x in caminhos.items()}
        medidas = ("com erro", "acertos", "parciais", "erros", "graves", "erros em ditado certo", "neutros", "sem mudança")
        # Até R2, só com o catálogo: 6 acertos, nenhum parcial, nenhum erro e 122 sem mudança.
        self.assertEqual([contas["filtro"][x] for x in medidas], [68, 39, 3, 0, 0, 0, 0, 86])
        self.assertEqual([contas["regras locais"][x] for x in medidas], [68, 2, 0, 0, 0, 0, 0, 126])
        self.assertEqual([contas["modelo sem filtro"][x] for x in medidas], [68, 33, 2, 58, 30, 31, 0, 35])

    def test_resposta_sem_caso(self):
        with self.assertRaises(ValueError):
            medida_r1.medir(CASOS, {"Ditado que não existe.": ("", [])})


if __name__ == "__main__":
    unittest.main()
