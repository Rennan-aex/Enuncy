"""Controles da medida de ajuste. Só respostas já gravadas, sem modelo, placa de vídeo ou rede."""
import sys
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import casos_r1
import casos_r4
import medida_ajuste
import medida_r1


class Ajuste(unittest.TestCase):
    def test_arquivos(self):
        """Os dois filtros medidos sobre as mesmas respostas, e as versões certas que changes_tests lê iguais aos casos."""
        for nome, grupo in medida_ajuste.GRUPOS:
            base, novo = (medida_r1.abrir(medida_r1.PASTA/f"{x}_{nome}.tsv") for x in ("mudancas", "ajuste"))
            self.assertEqual([(d, r) for d, (r, _) in base.items()], [(d, r) for d, (r, _) in novo.items()])
            self.assertEqual((medida_r1.PASTA/f"versoes_{nome}.tsv").read_text(encoding="utf-8"), casos_r1.linhas(grupo, True))

    def test_contagem(self):
        """A contagem publicada do filtro congelado."""
        casos, caminhos = medida_ajuste.medir()
        self.assertEqual((len(casos), len(casos_r4.CASOS)), (248, 120))
        for nome, esperado in (("filtro base", [128, 55, 8, 0, 0, 0, 0, 185]), ("filtro novo", [128, 126, 0, 0, 0, 0, 0, 122])):
            with self.subTest(nome):
                conta = medida_r1.placar(casos, caminhos[nome])
                self.assertEqual([conta[x] for x in medida_ajuste.MEDIDAS], esperado)

    def test_por_tipo(self):
        casos, caminhos = medida_ajuste.medir()
        tipos = {nome: medida_ajuste.por_tipo(casos, x) for nome, x in caminhos.items()}
        for tipo, total, base, novo in (
            ("concordância", 39, 24, 39), ("repetição e hesitação", 28, 19, 28), ("vírgula", 17, 8, 16), ("som igual e acento", 10, 1, 10),
            ("correção falada", 18, 0, 18), ("vários períodos", 15, 3, 15), ("armadilha", 1, 0, 0),
        ):
            with self.subTest(tipo):
                self.assertEqual((tipos["filtro base"][tipo]["com erro"], tipos["filtro base"][tipo]["acertos"], tipos["filtro novo"][tipo]["acertos"]),
                                 (total, base, novo))


if __name__ == "__main__":
    unittest.main()
