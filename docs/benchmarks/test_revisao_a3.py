"""Teste local Windows com sessão fictícia, áudio silencioso e janela oculta."""
import json
import sys
import unittest
from pathlib import Path
from tempfile import TemporaryDirectory


@unittest.skipUnless(sys.platform == "win32", "Windows")
class Teste(unittest.TestCase):
    def test_precedencia_e_vinculo_da_avaliacao_mista(self):
        from revisao_a3 import Diario

        with TemporaryDirectory() as temp:
            pasta = Path(temp)
            arquivo = pasta / "assistida.json"
            dados = {"sessao": "outra", "itens": {
                "1": ["Fiel", [], "Preservado"],
                "2": ["Dúvida", ["Nome"], "Conferir nome"],
                "3": ["Fiel", [], "Preservado"],
            }}
            arquivo.write_text(json.dumps(dados), encoding="utf8")
            d = Diario(pasta, "teste")
            item = ("p01", "Exemplo", ["perfil"], None)
            try:
                self.assertFalse(d.analises)
                d.salvar(2, item, "", [], "Rascunho", False)
            finally:
                d.fechar()
            dados["sessao"] = "teste"
            arquivo.write_text(json.dumps(dados), encoding="utf8")
            d = Diario(pasta, "teste")
            try:
                self.assertTrue(d.assistido(0))
                self.assertFalse(d.ler(0)[3])
                self.assertEqual(d.pos, 1)
                self.assertFalse(d.assistido(1))
                self.assertEqual(d.ler(2)[2], "Rascunho")
                d.salvar(1, item, "Erro crítico", ["Nome"], "Nome trocado", True)
            finally:
                d.fechar()
            d = Diario(pasta, "teste")
            try:
                self.assertEqual(set(d.analises), {0})
                self.assertEqual(d.ler(1), ("Erro crítico", ["Nome"], "Nome trocado", True))
            finally:
                d.fechar()

    def test_revisao(self):
        import revisao_a3 as r
        root = r.tk.Tk()
        root.withdraw()
        erros = []
        root.report_callback_exception = lambda *args: erros.append(args)
        c = dict(classe="cotidiano", literal="Teste de áudio.", fatos=["teste"], retificacao="")
        janela = dict(de=1, ate=21, texto="Teste.", reparos=[[0, 1, 0, 0, 2]])
        itens = [("p01", "Teste de som!", ["x"], None), ("p01", "Teste", ["x"], janela)]
        dados = {"p01": c}, {"p01": bytes(32000)}, itens, "teste"
        with TemporaryDirectory() as temp:
            pasta = Path(temp)
            diario = r.Diario(pasta, "teste")
            ui = r.Revisao(root, dados, diario)
            root.update()
            self.assertTrue(ui.a.tag_ranges("diff"))
            self.assertTrue(ui.b.tag_ranges("diff"))
            self.assertFalse(ui.gravar(True))
            ui.voto.set("Erro crítico")
            ui.flags["Termo técnico"].set(True)
            self.assertFalse(ui.gravar(True))
            ui.nota.insert("end", "Termo omitido")
            root.update()
            self.assertEqual(diario.ler(0)[2:], ("Termo omitido", False))
            ui.ouvir()
            root.after(230, root.quit)
            root.mainloop()
            self.assertIsNotNone(ui.player.inicio)
            self.assertGreater(ui.slider.get(), 0)
            ui.confirmar()
            self.assertTrue(diario.ler(0)[3])
            self.assertIsNone(ui.player.inicio)
            self.assertEqual(len(ui.audio), 20*640)
            ui.voto.set("Dúvida")
            ui.editar()
            self.assertFalse(ui.gravar(True))
            ui.sair()
            d = r.Diario(pasta, "teste")
            self.assertEqual(d.pos, 1)
            self.assertEqual(d.ler(1)[0], "Dúvida")
            self.assertEqual(d.ler(0), ("Erro crítico", ["Termo técnico"], "Termo omitido", True))
            d.fechar()
            self.assertFalse(erros)


if __name__ == "__main__":
    unittest.main()
