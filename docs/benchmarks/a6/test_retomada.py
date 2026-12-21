import unittest
from unittest.mock import patch

import monitor_recarga as monitor
import retomada as r
from descarga import MIB


class Retomada(unittest.TestCase):
    def setUp(self):
        self.s = r.Sessao("Primeiro")
        self.resposta = dict(id=3, versao=0, texto="Revisado", inicio=1, fim=2.25)

    def test_retomada_invalida_antes_do_segundo_resultado(self):
        destino = r.invalidar(self.s, "continuar")
        self.assertEqual(r.receber(self.s, 3, self.resposta, 2), 250)
        r.anexar(destino, "Segundo")
        self.assertEqual(destino.texto, "Primeiro Segundo")
        self.assertFalse(destino.enviada)

    def test_edicao_com_resposta_apos_segundo_resultado(self):
        destino = r.invalidar(self.s, "editar")
        r.anexar(destino, "Segundo")
        r.receber(self.s, 3, self.resposta, 2)
        self.assertEqual(destino.texto, "Primeiro [manual] Segundo")
        self.assertFalse(destino.pendente)

    def test_cancelamento_isola_o_novo_rascunho(self):
        novo = r.invalidar(self.s, "cancelar")
        r.anexar(novo, "Segundo")
        r.receber(self.s, 3, self.resposta, 2)
        self.assertFalse(self.s.enviar(True))
        self.assertEqual(novo.texto, "Segundo")
        with self.assertRaises(ValueError):
            r.anexar(self.s, "inválido")

    def test_rejeita_identidade_e_sobreposicao_invalidas(self):
        for campos in (dict(id=4), dict(inicio=2), dict(fim=2), dict(texto="")):
            with self.assertRaises(ValueError):
                r.receber(self.s, 3, dict(self.resposta, **campos), 2)
        self.assertTrue(self.s.pendente)

    def test_quadro_parcial(self):
        pcm = bytes(136*640+512)
        with patch.object(r.PASTA.__class__, "read_bytes", return_value=pcm):
            completo = r.sintetico("curta.tmp", r.sha256(pcm).hexdigest())
            self.assertEqual(completo, pcm+bytes(128))
            with self.assertRaises(ValueError):
                r.sintetico("curta.tmp", "divergente")

    def test_janela_entre_pares(self):
        t = dict(zero=0, pausa=1, livre=2, final=3, host=1, fala=2, ia=3, entre_pares=True)
        serie = [dict(instante=i, gpu={}, comp={}, chrome=None, ram=0, total=v*MIB)
                 for i, v in [(2, 6), (3.1, 5), (3.3, 3), (3.7, 7)]]
        self.assertEqual(monitor.resumir(t, serie)["intervalo"], 3)
        with self.assertRaises(ValueError):
            monitor.resumir(t, serie[:2])


if __name__ == "__main__":
    unittest.main()
