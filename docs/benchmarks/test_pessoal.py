"""Controles artificiais descartáveis. Nenhuma captura."""
import shutil
import tempfile
import unittest
from pathlib import Path

from corpus import digest, preparar
from pessoal import Campanha, PLANO, avaliar, consentir, dados, rascunho


def sinal(n, segundos=6):
    return (n.to_bytes(2, "little", signed=True) + (-n).to_bytes(2, "little", signed=True))*8000*segundos


class Artificial(unittest.TestCase):
    def setUp(self):
        tmp = tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        self.r = Path(tmp.name)
        for nome in ("Tecnica", "Gravacoes", "Importar"):
            (self.r/nome).mkdir()

    def test_sugestoes(self):
        for i in PLANO:
            d = rascunho(i)
            if dados(i)[1] != "cotidiano":
                self.assertEqual(d, {})
                continue
            self.assertEqual(set(d), {"revisao", "primeira_silaba", "fatos", "retificacao"})
            self.assertTrue(d["revisao"] and d["primeira_silaba"] and d["fatos"])
            self.assertEqual(bool(d["retificacao"]), i in ("p03", "p15"))
            if d["retificacao"]:
                self.assertIn(d["retificacao"], d["fatos"].splitlines())
                self.assertIn(d["retificacao"].lower(), d["revisao"].lower())

    def test_limites(self):
        a = Campanha(self.r)
        with self.assertRaises(FileNotFoundError):
            a.salvar("p01", sinal(3000), "controle")
        for b in (sinal(100), sinal(32767), sinal(2000, 2), b"x"):
            with self.assertRaises(ValueError):
                avaliar("p01", b)
        consentir(self.r)
        b = sinal(2000)
        a.salvar("p01", b, digest(b))
        for i in ("p01", "p02", "p11"):
            with self.assertRaises(ValueError):
                a.salvar(i, b, digest(b))
        (self.r/a.c["p01"]["caminho"]).write_bytes(b"x")
        with self.assertRaises(ValueError):
            Campanha(self.r)

    def test_campanha(self):
        consentir(self.r)
        a = Campanha(self.r)
        for n, i in enumerate(PLANO):
            if n == 10:
                a = Campanha(self.r)
            b = sinal(2000+n, 60 if dados(i)[1] == "longo" else 8)
            a.salvar(i, b, digest(b))
        with self.assertRaises(ValueError):
            preparar(self.r, True, True)
        for i, c in a.c.items():
            if c["grupo"]:
                c.update(literal="controle", revisao="controle")
            a.f[i].update(estado="conferida", fatos_conferidos=True,
                          variantes_conferidas=True, primeira_silaba="con")
        sessao = a.f["p11"]["sessao"]
        a.f["p11"]["sessao"] = a.f["p01"]["sessao"]
        a.relatorio()
        with self.assertRaises(ValueError):
            preparar(self.r, True, True)
        a.f["p11"]["sessao"] = sessao
        a.relatorio()
        ajuste, selo = preparar(self.r, True, True)
        self.assertEqual(len(ajuste), 10)
        self.assertTrue(all(c["particao"] == "ajuste" for c in ajuste))
        self.assertEqual(preparar(self.r, pessoal=True)[1], selo)
        from a3 import ajuste as ler_ajuste
        (self.r / a.c["p11"]["caminho"]).unlink()
        casos, assinatura = ler_ajuste(self.r)
        self.assertEqual(list(casos.values()), ajuste)
        self.assertEqual(assinatura, selo)
        with (self.r / "Tecnica/manifesto.jsonl").open("ab") as f:
            f.write(b" ")
        with self.assertRaises(ValueError):
            ler_ajuste(self.r)
        with self.assertRaises(ValueError):
            Campanha(self.r)

    @unittest.skipUnless(shutil.which("ffmpeg"), "FFmpeg local")
    def test_conversao(self):
        import subprocess
        from janela import importar
        for formato in ("wav", "flac", "mp3"):
            p = self.r / ('controle.' + formato)
            subprocess.check_call(["ffmpeg", "-v", "error", "-f", "lavfi", "-i",
                 "sine=duration=6", "-ac", "2", "-f", formato, str(p)])
            b = p.read_bytes()
            self.assertAlmostEqual(len(avaliar("p01", importar(b)))/32000, 6, delta=.1)
        with self.assertRaises(ValueError):
            importar(b"invalido")


if __name__ == "__main__":
    unittest.main()
