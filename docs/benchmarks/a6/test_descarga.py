import io
import json
import unittest
from contextlib import redirect_stdout
from unittest.mock import MagicMock, patch

import descarga as d
from observar import dedicada, resumo


class Descarga(unittest.TestCase):
    def test_integridade(self):
        d.confirmar(0, 0, "a", "a")
        for args in [(1, 0, "a"), (0, 1, "a"), (0, 0, "b")]:
            with self.assertRaises(ValueError):
                d.confirmar(*args, "a")

    def test_contadores(self):
        self.assertEqual(d.delta([d.MIB, 4*d.MIB], [257*d.MIB, 3*d.MIB]), [256, -1])
        gpu = {"pid_70_x": 4, "pid_7_x": 1, "pid_7_y": 2, "pid_8_x": 0}
        self.assertEqual(dedicada(gpu, "7"), 3)
        self.assertEqual(dedicada(gpu, "8"), 0)
        self.assertIsNone(dedicada(gpu, "9"))
        medidas = resumo([("base", d.MIB, None, None, None),
                          ("carga", 0, d.MIB, None, 2*d.MIB),
                          ("fim", d.MIB, None, None, None)])
        self.assertEqual(medidas["fala"], [None, 2, 2, None])
        self.assertNotIn("host", medidas)

    def simular(self, modo, anterior="ditado", codigo=0):
        f = MagicMock()
        f.stdout.readline.side_effect = [b"[0,0]", b'"ditado"']
        f.returncode = codigo
        pcm = bytes(640)
        recibo = dict(rede=0, entrada=d.sha256(pcm).hexdigest(), dll=[0, 0],
                       uso=[0, 0], livre=[0, 0])
        linhas = [json.dumps(recibo)]
        if modo == "manter":
            linhas.append(json.dumps([454*d.MIB, 0]))
        f.communicate.return_value = ("\n".join(linhas).encode(), None)
        with (patch.object(d.subprocess, "Popen") as criar, patch.object(d, "marcar"),
              patch.object(d, "memoria", return_value=[0, 0]), patch.object(d, "sleep") as pausa,
              redirect_stdout(io.StringIO()) as saida):
            criar.return_value.__enter__.return_value = f
            self.assertEqual(d.ciclo(modo, 1, pcm, anterior), "ditado")
            f.communicate.assert_called_once_with(b"liberar\n", timeout=60)
            self.assertEqual(pausa.call_count, 2 if modo == "sair" else 1)
            if modo == "sair":
                pausa.assert_called_with(30)
            return json.loads(saida.getvalue())

    def test_manter(self):
        self.assertEqual(self.simular("manter")["apos30"], [454, 0])

    def test_sair(self):
        self.assertNotIn("apos30", self.simular("sair"))

    def test_falhas(self):
        with self.assertRaises(ValueError):
            self.simular("sair", anterior="outro")
        with self.assertRaises(ValueError):
            self.simular("sair", codigo=1)


if __name__ == "__main__":
    unittest.main()
