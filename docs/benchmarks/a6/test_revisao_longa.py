from itertools import product
import unittest
from unittest.mock import Mock

import revisao_longa as ensaio
from monitor_recarga import fim_janela


class RevisaoLonga(unittest.TestCase):
    def setUp(self):
        self.t = dict(zero=1, pausa=3, inferencia=4, fim=5, recebido=6, livre=7, final=8)
        self.resp = dict(inicio=0, fim=3.5, antes=100, tokens=200, texto="completo")

    def test_matriz(self):
        self.assertCountEqual(ensaio.plano(), product(ensaio.ACOES, ensaio.MODOS))

    def test_geracao_ativa(self):
        ensaio.validar("aguardar", self.t, self.resp)
        for mudanca in (dict(inicio=1), dict(fim=3), dict(antes=0), dict(tokens=512),
                        dict(tokens=100), dict(texto=None), dict(fim=4.1)):
            with self.assertRaises(ValueError):
                ensaio.validar("aguardar", self.t, dict(self.resp, **mudanca))

    def test_paralelo_exige_concorrencia(self):
        with self.assertRaises(ValueError):
            ensaio.validar("paralelo", self.t, self.resp)
        ensaio.validar("paralelo", self.t, dict(self.resp, fim=9))
        self.assertEqual(fim_janela(dict(self.t, fim_revisao=9)), 9)
        self.assertEqual(fim_janela(dict(self.t, fim_revisao=4)), 8)

    def test_interrupcao(self):
        corte = dict(self.resp, texto=None, tokens=101)
        ensaio.validar("interromper", self.t, corte)
        for mudanca in (dict(tokens=102), dict(texto="parcial"), dict(fim=5)):
            with self.assertRaises(ValueError):
                ensaio.validar("interromper", self.t, dict(corte, **mudanca))

    def test_erros_nativos_nao_sao_interrupcoes(self):
        lib = Mock()
        lib.gerar.return_value = -4
        lib.progresso.return_value = 99
        self.assertEqual(ensaio.nativo.gerar(lib, "teste"), (None, 99))
        for erro in (-1, -2, -3):
            lib.gerar.return_value = erro
            with self.assertRaises(ValueError):
                ensaio.nativo.gerar(lib, "teste")

        def parcial(prompt, buf, capacidade):
            buf.value = b"incompleto"
            return -4

        lib.gerar.side_effect = parcial
        with self.assertRaises(ValueError):
            ensaio.nativo.gerar(lib, "teste")

    def test_instrumentacao_unica(self):
        fonte = (ensaio.PASTA.parent/"a4.cpp").read_text(encoding="utf8")
        self.assertEqual(ensaio.nativo.instrumentar(fonte).count("parar.load()"), 1)
        for invalida in ("", fonte+fonte):
            with self.assertRaises(ValueError):
                ensaio.nativo.instrumentar(invalida)


if __name__ == "__main__":
    unittest.main()
