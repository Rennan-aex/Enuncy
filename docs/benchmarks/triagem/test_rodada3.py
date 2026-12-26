"""Controles da medida da terceira rodada. Só respostas já gravadas, sem modelo, placa de vídeo ou rede."""
import sys
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import casos_r1
import casos_r5
import medida_ajuste
import medida_r1
import medida_rodada3


class Rodada3(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.grupos = medida_rodada3.medir()
        cls.todos = medida_rodada3.somar(cls.grupos.values())

    def test_arquivos(self):
        """Os dois filtros medidos sobre as mesmas respostas, e as versões certas que changes_tests lê iguais aos casos."""
        for nome, casos, base in medida_rodada3.GRUPOS:
            with self.subTest(nome):
                gravadas = {}
                for linha in (medida_r1.PASTA/f"respostas_{nome}.tsv").read_text(encoding="utf-8").splitlines():
                    ditado, resposta = linha.split("\t")
                    gravadas[ditado] = medida_r1.ler(resposta)
                for arquivo in (base, f"rodada3_{nome}"):
                    saida = medida_r1.abrir(medida_r1.PASTA/f"{arquivo}.tsv")
                    self.assertEqual({d: r for d, (r, _) in saida.items()}, {medida_r1.ler(d): r for d, r in gravadas.items()})
                self.assertEqual((medida_r1.PASTA/f"versoes_{nome}.tsv").read_text(encoding="utf-8"), casos_r1.linhas(casos, True))

    def test_casos_de_voz(self):
        """As versões certas têm os fatos, e nenhum ditado se repete."""
        self.assertEqual(len({c.ditado for c in casos_r5.CASOS}), 20)
        for caso in casos_r5.CASOS:
            self.assertEqual(caso.erro, caso.ditado not in caso.versoes)
            for versao in caso.versoes:
                for fato in caso.fatos:
                    self.assertIn(fato, versao)

    def test_contagem(self):
        """A contagem publicada dos dois filtros congelados."""
        medidas = ("com erro", "acertos", "parciais", "erros", "graves", "erros em ditado certo")
        for nome, base, novo in (
            ("r1", [68, 67, 0, 0, 0, 0], [68, 67, 0, 0, 0, 0]), ("r4", [60, 59, 0, 0, 0, 0], [60, 59, 0, 0, 0, 0]),
            ("r4b", [60, 41, 3, 1, 0, 1], [60, 48, 3, 0, 0, 0]), ("r5", [11, 2, 0, 3, 2, 0], [11, 11, 0, 0, 0, 0]),
        ):
            casos, *julgados = self.grupos[nome]
            for esperado, julgamentos in zip((base, novo), julgados):
                with self.subTest(nome):
                    conta = medida_r1.placar(casos, julgamentos)
                    self.assertEqual([conta[x] for x in medidas], esperado)

    def test_por_tipo(self):
        """Nenhum tipo piora."""
        casos, base, novo = self.todos
        antes, depois = medida_ajuste.por_tipo(casos, base), medida_ajuste.por_tipo(casos, novo)
        for tipo, total, a, d in (
            ("correção falada", 32, 25, 32), ("som igual e acento", 18, 11, 18), ("repetição e hesitação", 42, 40, 42),
            ("concordância", 58, 53, 53), ("vírgula", 25, 20, 20), ("vários períodos", 23, 20, 20), ("armadilha", 1, 0, 0),
        ):
            with self.subTest(tipo):
                self.assertEqual((antes[tipo]["com erro"], antes[tipo]["acertos"], depois[tipo]["acertos"]), (total, a, d))


if __name__ == "__main__":
    unittest.main()
