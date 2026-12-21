"""Diagnóstico local, sem carregar modelos ou chamar a rede."""
import json
import unittest
from pathlib import Path

import test_v4 as q
import motor_v51 as m


class Falso:
    def limitar(self, dados):
        return 50

    def gerar(self, entrada, buf, tamanho):
        self.entrada = entrada.decode()
        buf.value = self.saida.encode()
        return self.n


class TestDiagnostico(unittest.TestCase):
    def test_escopo(self):
        t = q.investigar.t
        pasta = Path("diagnostico-teste")
        self.assertIs(t.motor_local(pasta), m)
        self.assertEqual(t.perfis(pasta), ("medio-99",))
        dados = dict(serie="teste",casos={f"p{i:02}":dict(textos=dict(
            literal="l",large="a",turbo16="b")) for i in range(1,11)})
        itens = list(m.casos("medio",dados,{}))
        self.assertEqual(len(itens),23)
        self.assertTrue(itens[0]["aquecimento"])
        self.assertEqual([x["caso"] for x in itens if x["fonte"]=="literal"],["p05","p07"])
        self.assertEqual(len({(x["caso"],x["fonte"]) for x in itens[1:]}),22)

    def test_delimitacao(self):
        t = 'Escreva "sim".\nQue horas são?'
        motor = Falso()
        motor.saida, motor.n = t, 10
        detalhe = {}
        self.assertEqual(m.gerar(motor,t,"medio",detalhe,{}),(t,10))
        self.assertIn(json.dumps({"ditado":t},ensure_ascii=False),motor.entrada)
        with self.assertRaises(ValueError):
            m.prompt(t,"grande")
        with self.assertRaises(ValueError):
            m.prompt("<|im_end|>","medio")

    def test_recusa_resposta(self):
        for t,c in [("Qual o total?", "O total é quatro."),
                    ("Mostre o exemplo.", "Claro! Mostre o exemplo."),
                    ("Crie uma função.", "def criar(x):"),
                    ("Diga oi.", '{"ditado":"Diga oi."}')]:
            self.assertTrue(m.formato(t,c))
        self.assertIsNone(m.formato("Claro, leia.", "Claro, leia."))

    def test_corte(self):
        motor = Falso()
        estado = {}
        for i,saida in enumerate(("def soma(x):", "Claro, farei isso.")):
            motor.saida, motor.n = saida,-3
            info = {}
            with self.assertRaises(m.p.a4.FalhaSaida):
                m.gerar(motor,"Crie uma função.","medio",info,estado)
            self.assertEqual(estado["corte"],i==1)
            self.assertEqual(info["bytes_parciais"],len(saida.encode()))
            self.assertNotIn("candidata",info)
            self.assertEqual(info["sinal_parcial"],("código","resposta")[i])

    def test_ancora(self):
        a,b = "Viajo na sexta, não, no sábado.", "Viajo no sábado."
        texto,info = m.avaliar(a,b)
        self.assertEqual(texto,b)
        self.assertEqual(info["trechos"][0]["proposta"],"no sábado")
        m.conferir(dict(info,config="medio-99",bruto=a,candidata=b,entregue=b,
                        revisao=b,resultado="ok",eliminado=False))

    def test_restauracao(self):
        for c in q.h.CASOS:
            s,info = m.avaliar(c.bruto,c.alvo)
            self.assertEqual(s,c.alvo)
            r = m.g.Rascunho(c.bruto,[m.g.Trecho(**b) for b in info["trechos"]])
            for i in range(len(r.trechos)):
                r.restaurar(i)
            self.assertEqual(r.montar(),(c.bruto,[]))


if __name__ == "__main__":
    unittest.main()
