"""Controles de bancada sem abrir microfone, arquivos reais ou emitir consentimentos."""
import io
import json
import os
import sys
import unittest
import wave
from contextlib import redirect_stdout
from pathlib import Path
from tempfile import TemporaryDirectory
from unittest.mock import patch

import coleta
from corpus import digest, raiz_local, tabela
from gravador import converter


def wav(canais, largura, taxa, dados):
    saida = io.BytesIO()
    with wave.open(saida, "wb") as f:
        f.setparams((canais, largura, taxa, 0, "NONE", ""))
        f.writeframes(dados)
    return saida.getvalue()


class Coleta(unittest.TestCase):
    def test_plano(self):
        with TemporaryDirectory() as pasta:
            raiz = raiz_local(pasta)
            casos = coleta.plano()
            coleta.iniciar(raiz, casos)
            self.assertEqual(tabela((raiz / "plano.jsonl").read_bytes()), casos)
            self.assertEqual(len({c["guia"] for c in casos.values()}), 60)
            self.assertFalse((raiz / "autorizacoes.jsonl").exists())
            for parte, n, vozes in (("ajuste", 2, 2), ("reserva", 8, 4)):
                itens = [c for c in casos.values() if c["particao"] == parte]
                self.assertEqual(len({c["grupo"] for c in itens} - {None}), vozes)
                for classe, total in (("cotidiano", 4*n), ("longo", n),
                                      ("silencio", n//2), ("ruido", n//2)):
                    self.assertEqual(sum(c["classe"] == classe for c in itens), total)
                for uso in ("prompt", "nota"):
                    self.assertEqual(sum(uso in c["cenarios"] for c in itens), 5*n//2)
            with patch.object(coleta, "capturar") as mic, self.assertRaises(FileNotFoundError):
                coleta.tomar(raiz, casos["c001"], "gravar")
            mic.assert_not_called()
            with self.assertRaises(FileExistsError):
                coleta.iniciar(raiz, casos)
            (raiz / ".git").mkdir()
            with self.assertRaises(ValueError):
                raiz_local(pasta)

    def test_conversao(self):
        self.assertEqual(converter(wav(2, 2, 16000, b"\x08\0\x02\0")), b"\x05\0")
        self.assertEqual(converter(wav(1, 1, 16000, bytes([0, 128]))), b"\0\x80\0\0")
        for largura in (2, 3, 4):
            dados = b"\xff" * largura
            self.assertEqual(converter(wav(1, largura, 16000, dados)), b"\xff\xff")
        with self.assertRaises(ValueError):
            converter(wav(1, 2, 48000, bytes(4)))
        with self.assertRaises(ValueError):
            converter(wav(1, 2, 16000, bytes(4))[:-1])
        dados = bytes(160002)
        self.assertEqual(coleta.preparar_audio(dados, "cotidiano"), dados + bytes(638))
        for tamanho in (159998, 160001, 960002):
            with self.assertRaises(ValueError):
                coleta.preparar_audio(bytes(tamanho), "cotidiano")

    def test_formulario(self):
        with TemporaryDirectory() as pasta, patch.object(coleta, "permissao", return_value="controle"), \
                patch.object(coleta, "ouvir"), redirect_stdout(io.StringIO()):
            raiz = raiz_local(pasta)
            for nome in ("pcm", "entrada", "revisoes"):
                (raiz / nome).mkdir()
            c = coleta.plano()["c051"]
            (raiz / "entrada/c051.wav").write_bytes(wav(1, 2, 16000, bytes(640)))
            with patch("builtins.input", side_effect=["SIM", "SALVAR"]):
                coleta.tomar(raiz, c, "importar")
            r = json.loads((raiz / "revisoes/c051.json").read_bytes())
            self.assertEqual((r["sha256"], r["duracao_ms"]), (digest(bytes(640)), 20))
            self.assertIsNone(r["literal"])
            self.assertFalse(r["fatos_conferidos"])
            with self.assertRaises(ValueError):
                coleta.consolidar(raiz, {"c051": c})
            self.assertFalse((raiz / "manifesto.jsonl").exists())
            with self.assertRaises(ValueError):
                coleta.tomar(raiz, c, "gravar")
            (raiz / "pcm/c051.pcm").write_bytes(bytes([1])*640)
            with self.assertRaisesRegex(ValueError, "integridade"):
                coleta.ler_tomada(raiz, "c051")


if __name__ == "__main__":
    print("PID", os.getpid(), flush=True)
    sys.addaudithook(coleta.bloquear)
    unittest.main()
