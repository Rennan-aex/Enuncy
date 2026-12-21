import io
import json
import unittest
from contextlib import contextmanager, redirect_stdout
from unittest.mock import Mock, patch

import prioridade as p
from monitor_recarga import resumir


class Prioridade(unittest.TestCase):
    def test_relogios(self):
        t = dict(pausa=1, inferencia=2, fim=3, recebido=4, livre=5, saiu=6,
                 qinicio=6, qfim=7)
        p.conferir("prioridade", t)
        for mudanca in (dict(qinicio=5.99), dict(livre=3), dict(saiu=4), dict(qfim=6)):
            with self.assertRaises(ValueError):
                p.conferir("prioridade", dict(t, **mudanca))
        p.conferir("paralelo", dict(t, qinicio=1))
        for inicio, fim in [(1, 2), (3, 5), (0, 4)]:
            with self.assertRaises(ValueError):
                p.conferir("paralelo", dict(t, qinicio=inicio, qfim=fim))

    def test_reproducao(self):
        pcm = b"".join(i.to_bytes(2, "little")*320 for i in range(413))
        with patch.object(p, "sleep"), patch.object(p, "agora", return_value=0):
            self.assertEqual(p.reproduzir(pcm, 0)[0], pcm)

    def test_monitor_inclui_revisao_adiada(self):
        t = dict(zero=0, pausa=1, livre=2, final=4, host=1, fala=2, ia=3)
        serie = [dict(instante=i, gpu={}, comp={}, chrome=None, ram=0, total=0)
                 for i in (1, 3, 5)]
        self.assertEqual(resumir(t, serie)["n"], 2)
        del t["pausa"]
        self.assertEqual(resumir(t, serie)["n"], 1)

    def simular(self, modo, hash_invalido=False):
        eventos = []
        pcm = bytes(640)
        voz, ia = Mock(pid=1), Mock(pid=2)
        resposta = dict(inicio=.1, pronto=.2, texto="Hoje", inferencia=2, fim=3,
                        hash="inválido" if hash_invalido else p.sha256(pcm).hexdigest())
        voz.stdout.readline.side_effect = [json.dumps(resposta), '{"livre": 5}']
        voz.stdin.write.side_effect = lambda b: eventos.append("pcm" if b == pcm else "liberar")
        ia.stdin.write.side_effect = lambda b: eventos.append("revisar")
        ia.stdout.readline.return_value = json.dumps(dict(
            qinicio=6 if modo == "prioridade" else 1, qfim=7, tokens=[9]*4))

        @contextmanager
        def auxiliar(tipo):
            yield voz
            eventos.append("saiu")

        with (patch.object(p, "auxiliar", auxiliar), patch.object(p.r, "margem"),
              patch.object(p, "memoria", return_value=[0, 0]),
              patch.object(p, "agora", side_effect=[0, 4, 6, 8]),
              patch.object(p, "reproduzir", return_value=(pcm, 1, 0)),
              redirect_stdout(io.StringIO())):
            texto, _, _ = p.ciclo(ia, modo, 1, pcm, "", [])
            self.assertEqual(texto, "Hoje")
        return eventos

    def test_ordem_real_de_despacho(self):
        self.assertEqual(self.simular("prioridade"), ["pcm", "liberar", "saiu", "revisar"])
        self.assertEqual(self.simular("paralelo"), ["revisar", "pcm", "liberar", "saiu"])

    def test_hash_invalido(self):
        with self.assertRaises(ValueError):
            self.simular("prioridade", True)


if __name__ == "__main__":
    unittest.main()
