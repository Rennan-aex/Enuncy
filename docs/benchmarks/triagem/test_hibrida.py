import unittest
import hibrida as h


class TestHibrida(unittest.TestCase):
    def test_integridade(self):
        self.assertEqual(len({c.bruto for c in h.CASOS}), 32)
        for c in h.CASOS:
            self.assertNotIn(c.indevida, (c.alvo, c.bruto))
            if c.grupo == "longo":
                self.assertGreater(len(c.bruto.split()), 80)
                self.assertIn("\n\n", c.alvo)

    def test_direto(self):
        self.assertEqual(h.avaliar(lambda s:s), {"preservado":19, "omitido":13})

    def test_oraculos_simulados(self):
        for campo, esperado in (("alvo", {"preservado":19, "corrigido":13}),
                                ("indevida", {"indevida":32})):
            respostas = {c.bruto:getattr(c, campo) for c in h.CASOS}
            self.assertEqual(h.avaliar(respostas.__getitem__), esperado)

    def test_filtro_integral(self):
        for campo in ("alvo", "indevida"):
            total = h.simular_completa(campo)
            self.assertEqual(total["preservado"], 19)
            self.assertEqual(total["indevida"] + total["conferir"], 0)
            if campo == "alvo":
                self.assertGreaterEqual(total["corrigido"], 7)

    def test_parcial_longo(self):
        def parcial(s):
            return s.replace(", ahn...", "")
        self.assertEqual(h.avaliar(parcial)["conferir"], 1)

    def test_invalido(self):
        with self.assertRaises(TypeError):
            h.avaliar(lambda s: None)


if __name__ == "__main__":
    unittest.main()
