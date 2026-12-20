import sys
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
sys.path.insert(0, str(Path(__file__).resolve().parents[1]/"piloto"))
import triagem as t
import resultado
from collections import Counter


class TestTriagem(unittest.TestCase):
    def test_decisao(self):
        self.assertFalse(resultado.avaliar(Counter(vitorias=1, derrotas=1)))
        self.assertTrue(resultado.avaliar(Counter(vitorias=1)))
        for k in ("bloqueios", "aquecimentos_falhos", "novos", "pendentes", "falsos", "cortes"):
            self.assertFalse(resultado.avaliar(Counter(vitorias=2, **{k: 1})))

    def test_refino(self):
        bruto = "Marque na terça. Não, na quarta."
        self.assertIsNone(t.proteger_refino(bruto, "Marque na quarta."))
        for texto in ("Marque na terça.", "Não marque na quarta.", "Marque na quinta."):
            self.assertTrue(t.proteger_refino(bruto, texto))
        dados = dict(serie="teste", casos={f"p{i:02}": dict(
            classe="longo" if i == 8 else "cotidiano",
            textos=dict(large="a", turbo16="b", literal="c")) for i in range(1, 11)})
        xs = list(t.casos("grande", dados, {}, True))[1:]
        novos = {(x["caso"], x["fonte"]) for x in xs if x["modo"] == "pausa"}
        self.assertEqual((len(xs), len(novos), len(novos.union(t.AMOSTRA))), (26, 22, 30))
        self.assertEqual(sum(x["modo"] == "incremental" for x in xs), 4)

    def test_equivalencias(self):
        for a, b in [("doze itens", "12 itens."), ("às 8:30", "Às 8h30."),
                     ("na terça, não, na quinta", "Na quinta.")]:
            self.assertIsNone(t.proteger(a, b))

    def test_fatos(self):
        for a, b in [("eu espero", "eu envio"), ("não envie", "envie"),
                     ("na terça, não, na quarta", "Na terça."),
                     ("dois itens", "três itens"), ("8:35", "8h34"),
                     ("Quando?", "Quando."), ("gere SQL", "Resposta: SELECT")]:
            self.assertTrue(t.proteger(a, b))

    def test_matriz_e_corte(self):
        casos = {f"p{i:02}": dict(classe="cotidiano", textos=dict(large="a", turbo16="b"))
                 for i in range(1, 11)}
        dados = dict(casos=casos, serie="teste")
        for perfil in ("medio", "grande"):
            xs = list(t.casos(perfil, dados, {}))
            self.assertEqual(len(xs), 9)
            self.assertTrue(xs[0]["aquecimento"])
            self.assertEqual(len({x["caso"] for x in xs}), 9)
            self.assertNotIn("p08", [x["caso"] for x in xs])
            estado = {}
            it = t.casos(perfil, dados, estado)
            next(it)
            estado["corte"] = True
            self.assertEqual(list(it), [])


if __name__ == "__main__":
    unittest.main()
