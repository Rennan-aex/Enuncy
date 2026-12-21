import sys
from pathlib import Path
import unittest

base = Path(__file__).resolve().parents[1]
sys.path.extend(map(str, [base, base/"piloto", base/"triagem"]))
from integracao import Sessao, ids, margem, medir, MIB
from resumo import auditar, tempos, recursos


class Controle(unittest.TestCase):
    def test_auditoria(self):
        diario = "\n".join("hora "+s for s in [
            "par-cpu PID 7","Saida 0","par-cpu REVISOR 12",
            "EVENTOS 7 0 0","EVENTOS 12 0 0","par-cpu OK"])
        auditar(diario,"cpu")
        for invalido in ("EVENTOS 12 0 1", "EVENTOS 7 0 0", "ausente"):
            with self.assertRaises(ValueError):
                auditar(diario.replace("EVENTOS 12 0 0", invalido),"cpu")

    def test_picos(self):
        self.assertEqual(tempos(list(range(1,21))), [10.5,19,20])
        serie = []
        for ms, a, b in ((0,1,4),(100,3,1)):
            for alvo, uso in (("sistema",8),("processo",a),("revisor",b)):
                serie.append(dict(ms=ms, alvo=alvo, ram_residente=uso*MIB,
                                  ram_comprometida=None, vram_dedicada=None,
                                  vram_compartilhada=None, cpu=None, gpu=None,
                                  paginacao=None, vram_livre=None, ram_disponivel=None))
        self.assertEqual(recursos(serie)["par_ram_residente"], 5)

    def test_manual(self):
        s = Sessao("original")
        self.assertFalse(s.enviar(True))
        self.assertFalse(s.liberar(300))
        self.assertFalse(s.liberar(0, True))
        s.editar("nova")
        s.concluir(0, "tardia")
        self.assertEqual((s.original, s.texto, s.revisao), ("original", "nova", ""))
        self.assertFalse(s.confirmar)
        self.assertFalse(s.liberar(299))
        self.assertTrue(s.liberar(300))
        self.assertTrue(s.liberar(0, True))

    def test_confirmar(self):
        s = Sessao("original")
        for _ in range(2):
            self.assertFalse(s.enviar(True))
        s.concluir(0, "revisada")
        self.assertTrue(s.confirmar)
        self.assertFalse(s.enviar(False))
        self.assertEqual(s.texto, "revisada")
        self.assertTrue(s.enviar(True))
        self.assertFalse(s.enviar(True))

    def test_cancelar(self):
        s = Sessao("original")
        s.enviar(True)
        s.cancelar()
        s.concluir(0, "tardia")
        self.assertFalse(s.enviar(True))
        self.assertFalse(s.confirmar)
        self.assertEqual(s.texto, "original")

    def test_falha(self):
        s = Sessao("original")
        s.concluir(0, None)
        self.assertEqual(s.texto, "original")
        s = Sessao("")
        s.concluir(0, "inventado")
        self.assertFalse(s.enviar(True))

    def test_margem(self):
        linha = dict(alvo="sistema", ram_disponivel=2048*MIB, vram_livre=1024*MIB)
        self.assertTrue(margem([linha]))
        self.assertFalse(margem([linha, dict(linha, vram_livre=1024*MIB-1)]))
        self.assertFalse(margem([dict(linha, ram_disponivel=None)]))

    def test_ajuste(self):
        self.assertEqual(sorted(ids("large")[1:]), [f"p{i:02}" for i in range(1,11)])
        self.assertEqual(ids("large"), ids("carga-turbo"))

    def test_fila(self):
        class Motor:
            def carregar(self):
                self.pronto = True

            def inferir(self, pcm):
                assert self.pronto and pcm == bytes(640)
                return []

        def pedir(acao):
            self.assertEqual(acao, "abrir")
            return dict(inicio=0, fim=0)

        x = medir(bytes(640), Motor(), pedir, [], None, False, False)
        self.assertEqual((x["quadros"], x["entregue"]), (1, ""))
        self.assertGreaterEqual(x["tempos"]["pausa"], 19)
        with self.assertRaises(ValueError):
            medir(bytes(641), Motor(), pedir, [], None, False, False)


if __name__ == "__main__":
    unittest.main()
