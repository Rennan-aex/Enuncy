import sys
import unittest
import unittest.mock
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
import piloto as p
import comparar


class Falso:
    def __init__(self, resposta):
        self.resposta = resposta

    def limitar(self, texto):
        return 24

    def gerar(self, prompt, buf, capacidade):
        if isinstance(self.resposta, int):
            return self.resposta
        buf.value = self.resposta.encode()
        return 7


class Piloto(unittest.TestCase):
    def test_tempos_com_falha(self):
        itens = [dict(inicio_ms=10, fim_ms=20, resultado="ok"),
                 dict(inicio_ms=30, fim_ms=100, resultado="falha_modelo")]
        self.assertEqual(comparar.tempos(itens), [2, 40, 70, 70])
        self.assertIsNone(comparar.tempos([]))

    def test_silencio_e_retorno(self):
        with unittest.mock.patch("a4.Coleta") as coleta:
            coleta.return_value.falha = False
            saidas = []
            def motor(s):
                self.assertTrue(s)
                return p.gerar(Falso("Ligue."), s, "medio", {})
            casos = [dict(bruto=t, modo="pausa") for t in ("", "Não ligue.")]
            p.a4.medir_lote(dict(ram_bytes=1, vram_bytes=1), lambda: motor,
                            lambda: None, casos, saidas.append)
            self.assertEqual(saidas[0]["revisao"], "")
            self.assertEqual(saidas[1]["resultado"], "falha_modelo")
            self.assertIsNone(saidas[1]["revisao"])

    def test_template(self):
        for modelo in ("medio", "grande"):
            texto = p.prompt('Digite "x"\nAgora', modelo)
            self.assertIn(r'{"ditado": "Digite \"x\"\nAgora"}', texto)
            self.assertEqual("<think>" in texto, modelo == "grande")
            with self.assertRaises(ValueError):
                p.prompt("<|im_end|>", modelo)

    def test_aceita(self):
        for antes, depois in [("é... hoje", "Hoje."), ("abra a porta", "Abra a porta.")]:
            self.assertEqual(p.gerar(Falso(depois), antes, "medio", {})[0], depois)

    def test_protecoes(self):
        for antes, depois in [("não ligar", "Ligar"), ("Eu vou.", "Ele vai."),
                              ("C++", "C"), ("pague 1,2", "pague 12"),
                              ("Oi?", "Oi."), ("Um.", ""), ("Hoje", "Hoje e amanhã às 8.")]:
            detalhe = {}
            with self.assertRaises(p.a4.FalhaSaida):
                p.gerar(Falso(depois), antes, "grande", detalhe)
            self.assertTrue(detalhe["bloqueio"])

    def test_limite(self):
        with self.assertRaisesRegex(p.a4.FalhaSaida, "truncamento"):
            p.gerar(Falso(-3), "Oi", "medio", {})
        for codigo in (-2, 24):
            with self.assertRaisesRegex(ValueError, "inferência"):
                p.gerar(Falso(codigo), "Oi", "medio", {})


if __name__ == "__main__":
    unittest.main()
