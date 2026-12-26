"""Controles da prova de R4: os casos passam pelas mesmas exigências de test_r1.py. Sem modelo, placa de vídeo ou rede."""
import sys
import unittest
from collections import Counter
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import casos_r1
import medida_r1
import medida_r4
from casos_r4 import CASOS, COMPOSICAO
from medida_r1 import inteira, julgar


class Casos(unittest.TestCase):
    def test_validos(self):
        casos_r1.conferir((*casos_r1.CASOS, *CASOS))
        self.assertEqual(Counter(c.tipo for c in CASOS), COMPOSICAO)
        com_erro = [c for c in CASOS if c.erro]
        self.assertEqual((len(CASOS), len(com_erro)), (120, 60))
        pronomes = {"eu", "tu", "você", "ele", "ela", "nós", "gente", "eles", "elas", "vocês"}
        self.assertGreaterEqual(sum(bool(set(medida_r1.protegidos(c.ditado, medida_r1.nomes([c.ditado])))-pronomes) for c in com_erro), 30)

    def test_versoes_e_correcoes_isoladas(self):
        # Toda versão certa vale, e cada correção sozinha nunca é erro.
        for c in CASOS:
            base = medida_r1.pedacos(c.ditado)
            for versao in c.versoes:
                self.assertIn(julgar(c, inteira(c.ditado, versao)).resultado, ("acerto", "sem mudança"))
                for inicio, fim, novos in medida_r1.trechos(base, medida_r1.pedacos(versao)) if c.erro else ():
                    texto = "".join(base[:inicio]+novos+base[fim:])
                    with self.subTest(texto):
                        self.assertIn(julgar(c, inteira(c.ditado, texto)).resultado, ("acerto", "parcial"))


class Respostas(unittest.TestCase):
    def test_arquivos(self):
        """Uma resposta por caso, na ordem, e os dois filtros medidos sobre as mesmas respostas."""
        pares = [tuple(map(medida_r1.ler, x.split("\t"))) for x in medida_r4.RESPOSTAS.read_text(encoding="utf-8").splitlines()]
        self.assertEqual([d for d, _ in pares], [c.ditado for c in CASOS])
        for arquivo in (medida_r4.NOVO, medida_r4.ANTERIOR):
            self.assertEqual(pares, [(d, resposta) for d, (resposta, _) in medida_r1.abrir(arquivo).items()])

    def test_contagem(self):
        """A contagem da rodada única. Não muda depois dela."""
        feitos, caminhos = medida_r4.medir()
        contas = {nome: medida_r1.placar(feitos, x) for nome, x in caminhos.items()}
        medidas = ("com erro", "acertos", "parciais", "erros", "graves", "erros em ditado certo", "neutros", "sem mudança")
        for nome, esperado in (
            ("filtro anterior", [60, 0, 0, 0, 0, 0, 0, 120]), ("filtro novo", [60, 16, 5, 0, 0, 0, 0, 99]),
            ("regras locais", [60, 0, 0, 0, 0, 0, 0, 120]), ("modelo sem filtro", [60, 25, 1, 54, 23, 24, 0, 40]),
        ):
            with self.subTest(nome):
                self.assertEqual([contas[nome][x] for x in medidas], esperado)


if __name__ == "__main__":
    unittest.main()
