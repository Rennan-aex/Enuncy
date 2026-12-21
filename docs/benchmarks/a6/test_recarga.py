import unittest
from unittest.mock import patch

import recarga as r
import monitor_recarga as m


class Recarga(unittest.TestCase):
    def test_arvore_isolada(self):
        pais = {1: 7, 2: 1, 3: 2, 4: 7, 5: 4}
        self.assertEqual(m.descendentes(1, pais), {1, 2, 3})

    def test_intervalos(self):
        t = dict(zero=1, livre=4, final=35, fala=1, ia=2, host=3)

        def amostra(s, uso):
            return dict(instante=s, gpu={"pid_1_a": uso*r.d.MIB, "pid_10_a": 999*r.d.MIB},
                        comp={}, ram=5000*r.d.MIB, total=6000*r.d.MIB, chrome=None)

        serie = [amostra(0, 999), amostra(2, 1915), amostra(33.99, 500), amostra(34, 95)]
        x = m.resumir(t, serie)
        self.assertEqual((x["fala"], x["fala30"], x["n30"]), (1915, 95, 1))
        self.assertIsNone(x["host"])
        self.assertIsNone(x["qwen"])
        self.assertIsNone(m.resumir(dict(t, final=5), serie)["fala30"])
        with self.assertRaises(ValueError):
            m.resumir(t, [])

    def test_concorrencia(self):
        t = dict(zero=10, fim=13)
        bordas = [(9, 10, 4), (13, 14, 5)]
        with self.assertRaises(ValueError):
            r.sobreposicoes(t, bordas)
        self.assertEqual(r.sobreposicoes(t, bordas+[(9, 11, 4), (12, 14, 2)]), 2)

    def test_cronometro(self):
        t = dict(zero=1, base=1.3, inicio=1.31, dll=1.44, carga=3.1, fim=3.5, recebido=3.51)
        self.assertEqual(r.tempos(t), dict(partida=300, dll=130, carga=1660,
                                           inferencia=400, bruto=2510))

    def test_margem(self):
        def livre(memoria):
            memoria[2] = 6144*r.d.MIB
            return True

        with (patch.object(r.d.ct, "windll", create=True) as w,
              patch.object(r.subprocess, "check_output") as gpu):
            w.kernel32.GlobalMemoryStatusEx.side_effect = livre
            gpu.return_value = b"6080"
            r.margem(True)
            gpu.return_value = b"6079"
            with self.assertRaises(ValueError):
                r.margem(True)
            r.margem(False)


if __name__ == "__main__":
    unittest.main()
