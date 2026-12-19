"""Contrato artificial da A3, sem DLLs ou corpus privado."""
import unittest
from types import SimpleNamespace

from a3 import ensaio, janelas, plano, unir


class Transcricao(unittest.TestCase):
    def test_resumo(self):
        from resumo_a3 import estatistica, taxa
        self.assertEqual(estatistica(range(1, 21)), dict(n=20, mediana=10.5, p95=19, maximo=20))
        self.assertIsNone(estatistica([None]))
        self.assertEqual(taxa([dict(p=dict(S=0, D=1, I=0, N=4)),
                               dict(p=dict(S=0, D=0, I=0, N=3))], "p"), 1/7)

    def test_auditoria(self):
        import json
        import tempfile
        from pathlib import Path
        from executor import medir
        from resumo_a3 import reunir
        from unittest.mock import patch

        lote = "small-integral-sem-0-1"
        item = dict(lote=lote, caso="p01", classe="cotidiano", aquecimento=False,
                    selo="artificial", resultado="ok", previstos=1, recebidos=1,
                    recursos=[], rtf=.1, tempos=dict(transcricao=22, pausa=20, previa=None,
                    carga_inicio=0, carga_fim=1, tarefas=[]), **medir("um", "um", ""))
        with tempfile.TemporaryDirectory() as temp, patch("resumo_a3.plano", return_value=[lote]):
            raiz = Path(temp)
            for fundo in ("normal", "carga"):
                (raiz/fundo).mkdir()
                (raiz/fundo/(lote+".jsonl")).write_text(json.dumps(item), encoding="utf8")
            diario = raiz/"monitor.txt"
            diario.write_text(f"data normal-{lote} OK\n")
            with self.assertRaises(ValueError):
                reunir(raiz)
            with diario.open("a") as f:
                f.write(f"data carga-{lote} OK\n")
            resumo = reunir(raiz)
            self.assertEqual(len(resumo), 2)
            self.assertTrue(all(r["pausa_ms"]["p95"] == 2 for r in resumo.values()))

    def test_matriz(self):
        lotes = list(plano())
        self.assertEqual(len(set(lotes)), 700)
        self.assertEqual(lotes, list(plano()))
        self.assertEqual(sum(x.endswith("-0") for x in lotes), 100)

    def test_janelas(self):
        self.assertEqual(list(janelas(612, False)), [(0, 612)])
        self.assertEqual(list(janelas(612, True))[-3:], [(0, 500), (100, 600), (112, 612)])
        self.assertEqual(list(janelas(100, True)), [(0, 100)])

    def test_fronteira(self):
        partes = [(0, 10000, [(10, 1000, b" A"), (7000, 7100, b" B")]),
                  (2000, 12000, [(0, 1200, b" A"), (5000, 5100, b" B"),
                                  (5100, 5200, b"C")])]
        self.assertEqual(unir(partes), ("A BC", [6000]))
        self.assertEqual(unir([(0, 2000, []), (0, 4000, [])]), ("", []))

    def test_falha_na_previa(self):
        from unittest.mock import Mock, patch
        motor = Mock()
        motor.inferir.side_effect = [ValueError("previa"), []]
        coleta = SimpleNamespace(iniciar=lambda: None, finalizar=lambda zero: [], falha=False)
        with patch("a3.time.sleep"), self.assertRaisesRegex(ValueError, "previa"):
            ensaio(bytes(640*101), motor, True, coleta, True)

    def test_transporte(self):
        audio = b"ab"*640
        motor = SimpleNamespace(ctx=None, carregar=lambda: None, fechar=lambda: None,
                                inferir=lambda b: [(0, 20, b" ok")] if b == audio else [])
        coleta = SimpleNamespace(iniciar=lambda: None, finalizar=lambda zero: [], falha=False)
        r = ensaio(audio, motor, True, coleta, True)
        self.assertEqual((r["bruto"], r["recebidos"]), ("ok", 2))
        self.assertGreaterEqual(r["tempos"]["pausa"], 40)
        with self.assertRaises(ValueError):
            ensaio(audio[:-1], motor, False, coleta, True)


if __name__ == "__main__":
    unittest.main()
