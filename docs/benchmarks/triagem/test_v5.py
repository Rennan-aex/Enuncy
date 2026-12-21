"""Testes sem tela, rede, pesos ou corpus pessoal."""
import unittest

import test_v4 as q
import destaques as g
import motor_v5 as motor
from pathlib import Path


def montar(t, c):
    return g.Rascunho(t, g.revisar(t,c)[0])


class TestV5(unittest.TestCase):
    def test_somente_4b(self):
        pasta = Path("destaques-teste")
        t = q.investigar.t
        self.assertIs(t.motor_local(pasta), motor)
        self.assertEqual(t.perfis(pasta), ("medio-99",))
        self.assertEqual(t.perfis(Path("hibrida-teste")), t.CONFIGS)
        with self.assertRaises(ValueError):
            motor.prompt("Leia.", "grande")

    def test_geracao_e_auditoria(self):
        class Falso:
            def limitar(self, dados):
                return 64

            def gerar(self, prompt, buf, tamanho):
                buf.value = self.resposta
                return 8

        modelo, estado, dados = Falso(), {}, {}
        modelo.resposta = b"Abra o Docker."
        texto, _ = motor.gerar(modelo, "Abra o docker.", "medio", dados, estado)
        self.assertEqual(texto, "Abra o Docker.")
        x = dict(dados, config="medio-99", bruto="Abra o docker.", resultado="ok",
                 revisao=texto, entregue=texto)
        motor.conferir(x)
        with self.assertRaises(ValueError):
            motor.conferir(dict(x, destaques=0))
        for resposta in (b"",b'{"ditado": "Oi"}'):
            modelo.resposta = resposta
            with self.assertRaises(motor.p.a4.FalhaSaida):
                motor.gerar(modelo, "Oi.", "medio", {}, estado)
        self.assertTrue(estado["corte"])

    def test_controles(self):
        for c in q.h.CASOS:
            self.assertEqual(montar(c.bruto,c.alvo).montar()[0], c.alvo)
            self.assertIn(montar(c.bruto,c.indevida).montar()[0], (c.alvo,c.bruto))
        for t,b in q.DESAFIOS + q.investigar.CONTROLES + q.investigar.CONTRAPROVAS:
            self.assertEqual(montar(t,b).montar()[0],t)

    def test_duas_marcas(self):
        a = "Eu gostaria que você lesse com o objetivo de aprender."
        b = "Eu queria que você lesse para aprender."
        c = " Abra o docker."
        d = " Abra o Docker."
        r = montar(a+c,b+d)
        texto, marcas = r.montar()
        self.assertEqual(texto,b+d)
        self.assertEqual([m[3:] for m in marcas],[("azul",a),("âmbar",c)])
        self.assertEqual(r.montar()[0],texto)
        r.restaurar(0)
        texto, marcas = r.montar()
        self.assertEqual(texto,a+d)
        i,x,y,_,original = marcas[0]
        self.assertEqual((texto[x:y],original),(d,c))
        r.restaurar(i)
        self.assertEqual(r.montar(),(a+c,[]))
        r.desfazer()
        self.assertEqual(r.montar()[0],a+d)
        r.desfazer()
        self.assertEqual(r.montar()[0],b+d)

    def test_duplicada_e_manual(self):
        a = "Abra o docker."
        b = "Abra o Docker."
        r = montar(a+"\n"+a,b+"\n"+b)
        r.editar(1,"Edição minha.")
        with self.assertRaises(ValueError):
            r.restaurar(1)
        r.restaurar(0)
        self.assertEqual(r.montar(), (a+"\nEdição minha.",[]))
        r.desfazer()
        self.assertEqual(r.montar()[0],b+"\nEdição minha.")

    def test_riscos(self):
        for a,b in (("Não feche.","Feche."),("Eu abro.","Você abre."),
                    ("Pague 3,50.","Pague 350."),("Fale com Lia.","Fale com Bia."),
                    ("Espere 1 ms.","Espere 1 s."),("Avise se puder.","Avise."),
                    ("Qual é o saldo?","O saldo é zero."),("Envie hoje.","Envie hoje às 14h."),
                    ("O projeto é US.","O projeto é us."),("","Olá.")):
            trechos,n = g.revisar(a,b)
            self.assertFalse(trechos)
            self.assertGreater(n,0)
        a = "Abra o docker. Não feche."
        r = montar(a,"Abra o Docker. Feche.")
        self.assertEqual(r.montar()[0],"Abra o Docker. Não feche.")
        r.restaurar(0)
        self.assertEqual(r.montar()[0],a)

    def test_sem_ruido(self):
        self.assertEqual(montar("Eu eu vou.","Eu vou.").montar(),("Eu vou.",[]))
        self.assertEqual(montar("","").montar(),("",[]))
        self.assertEqual(montar("Abra o Docker.","Abra o Docker.").montar()[1],[])

    def test_intervalos(self):
        t = g.Trecho(0,2,"Oi","Olá","azul","teste")
        for blocos in ((t,t),(t,)):
            with self.assertRaises(ValueError):
                g.Rascunho("Oi" if len(blocos)==2 else "Ei",blocos)


if __name__ == "__main__":
    unittest.main()
