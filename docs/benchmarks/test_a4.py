"""Controles artificiais. Sem pesos, rede, áudio ou manifesto real."""
import json
import tempfile
import unittest
from pathlib import Path
from unittest.mock import Mock, patch

import a4


class TestA4(unittest.TestCase):
    def test_matriz(self):
        plano = list(a4.plano())
        self.assertEqual(plano, list(a4.plano()))
        self.assertEqual(len(set(plano)), 2400)
        self.assertEqual(sum(r < 3 for r, *_ in plano), 900)

    def test_origens(self):
        casos = {f"p{i:02}": dict(particao="ajuste", literal="oi") for i in range(1, 11)}
        lotes = [("normal", nome+"-integral-vad-3-0",
                  [dict(caso=i, selo="s", aquecimento=False, resultado="ok", bruto=nome)
                   for i in casos]) for nome in a4.FONTES[1:]]
        textos = a4.entradas(casos, "s", lotes)
        self.assertEqual(len(textos), 30)
        self.assertEqual(textos["large", "p01"], "large")
        for selo, dados in [("x", lotes), ("s", lotes[:1]), ("s", lotes*2)]:
            with self.assertRaises(ValueError):
                a4.entradas(casos, selo, dados)
        casos["p10"]["particao"] = "reserva"
        with self.assertRaises(ValueError):
            a4.entradas(casos, "s", lotes)

    def test_recibo(self):
        with tempfile.TemporaryDirectory() as tmp:
            raiz = Path(tmp).resolve()
            p = raiz/"auditoria-id"
            (p/"normal").mkdir(parents=True)
            log = p/"monitor.txt"
            log.write_text("t normal-x PID 1\nt Saida 0\nt EVENTOS 1 0 0\nt normal-x OK\nt RESTAURADO")
            (p/"normal-x.txt").write_text("PID 1")
            dados = p/"normal/x.jsonl"
            dados.write_text("\n".join(json.dumps(dict(lote="x", aquecimento=i == 0,
                             previstos=1, recebidos=1)) for i in range(11)))
            (raiz/"normal-x.json").write_text(json.dumps(dict(sessao="id", etapa="normal-x",
                arquivos={"normal\\x.jsonl": a4.digest(dados.read_bytes())})))
            self.assertEqual(len(a4.lote_conferido(p, raiz, "x")[2]), 10)
            original = log.read_bytes()
            log.write_bytes(original.replace(b"1 0 0", b"1 1 0"))
            with self.assertRaisesRegex(ValueError, "auditoria"):
                a4.lote_conferido(p, raiz, "x")
            log.write_bytes(original)
            dados.write_bytes(b"")
            with self.assertRaisesRegex(ValueError, "hash"):
                a4.lote_conferido(p, raiz, "x")

    def test_modos(self):
        motor = Mock(side_effect=lambda s: (s, 1))
        for modo in a4.MODOS:
            self.assertEqual(a4.revisar(" ", modo, motor)["revisao"], "")
        motor.assert_not_called()
        texto = "Marque terça. Não, quarta."
        r = a4.revisar(texto, "incremental", motor)
        self.assertTrue(r["invalidado"])
        self.assertEqual(r["tarefas"][-1]["entrada"], texto)
        self.assertEqual(len(a4.revisar(texto, "pausa", motor)["tarefas"]), 1)
        r = a4.revisar("Oi. Tudo bem?", "incremental", motor)
        self.assertEqual(r["tarefas"][-1]["entrada"], "Tudo bem?")

    def test_geracao(self):
        self.assertNotIn("<think>", a4.prompt("oi", "medio"))
        self.assertIn("</think>", a4.prompt("oi", "cpu"))
        with self.assertRaises(ValueError):
            a4.prompt("<|im_end|>", "grande")
        lib = Mock()
        lib.gerar.return_value = -3
        with self.assertRaisesRegex(ValueError, "truncamento"):
            a4.gerar(lib, "oi", "medio")

    def test_cega(self):
        x = dict(rodada=3, fundo="normal", aquecimento=False, bruto="a", revisao="b",
                 literal="c", fatos=[], retificacao=None, perfil="cpu", modo="pausa",
                 caso="p01", fonte="large")
        (par, chave), = a4.pares([x, dict(x, rodada=4), dict(x, aquecimento=True)], 1)
        self.assertEqual([par["a"], par["b"]][chave["bruto"]], "a")
        self.assertFalse(set(par) & {"perfil", "modo", "fonte", "bruto"})
        a = dict(eixos=[0, 1, 1, 1], motivo="nome", eventos=["nome:A", "termo:B"])
        b = dict(eixos=[0, 1, 1, 1], motivo="nome", eventos=["nome:C", "termo:B"])
        self.assertEqual(a4.comparar(a, b), dict(preferencia=0, novos=["nome:C"],
                         persistentes=["termo:B"], reparados=["nome:A"]))
        self.assertEqual(a4.comparar(a, dict(b, eventos=[]))["preferencia"], 1)

    @patch("a4.Coleta")
    def test_falha(self, coleta):
        registros, fechar = [], Mock()
        with self.assertRaisesRegex(ValueError, "truncamento"):
            a4.medir_lote(dict(ram_bytes=1, vram_bytes=1),
                          lambda: Mock(side_effect=ValueError("truncamento")), fechar,
                          [dict(bruto="oi", modo="pausa")], registros.append)
        fechar.assert_called_once()
        coleta.return_value.finalizar.assert_called_once()
        self.assertEqual(registros[0]["resultado"], "erro")


if __name__ == "__main__":
    unittest.main()
