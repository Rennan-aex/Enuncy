"""Controles sintéticos A4 v3. Executar antes de consultar as saídas salvas."""
import sys
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
sys.path.insert(0, str(Path(__file__).resolve().parents[1]/"piloto"))
import investigar
import seletiva as s
import motor_v3

POSITIVOS = (
    ("Envie amanhã , por favor.", "Envie amanhã, por favor."),
    ("Marque na terça, não, na quinta.", "Marque na quinta."),
    ("Viaje no domingo. Não, na segunda às 8h.", "Viaje na segunda às 8h."),
    ("Feche a janela, não apague a luz.", "Feche a janela. Não apague a luz."),
    ("Achei o local. Onde eles moram.", "Achei o local, onde eles moram."),
    ("Reserve por telefone. Ou pelo site.", "Reserve por telefone ou pelo site."),
    ("Compre o ingresso. Por até R$ 50.", "Compre o ingresso por até R$ 50."),
    ("Eu queria, é... testar o motor.", "Eu queria testar o motor."),
    ("Houveram dificuldades.", "Houve dificuldades."),
)
NEGATIVOS = (
    "Não, cancele o pedido.", "Não cancele o pedido.", "Não ligue na quarta, não, na sexta.",
    'Ele disse: "na terça, não, na quinta".', "Marque na terça, não, na quinta, não, no domingo.",
    "O preço é -4,50%.", "Rode git push --force.", "Use API_TOKEN e x < y.",
    "Qual é o mês? Onde fica a sede?", "Saí cedo. Onde está Ana?",
    "Viaje na terça, não na sexta.", "Na segunda, não, na quarta?",
    "Não altere o arquivo, não troque a chave.", "Não mude US para us.",
    "Ele disse que houveram de partir.", "Se abrir, não feche.", "Não! Espere.",
    "Chega na terça, não, na quarta ou na sexta.", "Valor 10 , 25.", "",
)


class TestSeletiva(unittest.TestCase):
    def test_motor(self):
        class Falso:
            def limitar(self, dados):
                return 32

            def gerar(self, prompt, buf, tamanho):
                buf.value = self.resposta
                return 1

        motor = Falso()
        for perfil in ("grande", "medio"):
            for a,b in POSITIVOS:
                motor.resposta = b"B"
                detalhe = {}
                texto, n = motor_v3.gerar(motor, a, perfil, detalhe, {})
                self.assertEqual((texto, n), (b, len(s.propostas(s.regras(a)))))
                motor_v3.conferir(dict(detalhe, bruto=a, resultado="ok", entregue=b, revisao=b))
            motor.resposta = b"Aqui vai uma resposta"
            estado = {}
            with self.assertRaises(motor_v3.p.a4.FalhaSaida):
                motor_v3.gerar(motor, POSITIVOS[1][0], perfil, {}, estado)
            self.assertTrue(estado["corte"])

    def test_adulteracao(self):
        a = POSITIVOS[1][0]
        e = s.propostas(a)[0]
        with self.assertRaises(ValueError):
            s.aplicar(a, [dict(e, depois="outra coisa")])
        self.assertEqual(s.controle(a), POSITIVOS[1][1])

    def test_positivos(self):
        for a, b in POSITIVOS:
            with self.subTest(a=a):
                self.assertEqual(s.revisar(a, lambda *_: "B")["texto"], b)
                self.assertEqual(s.revisar(b, lambda *_: "B")["texto"], b)

    def test_negativos(self):
        for a in NEGATIVOS:
            with self.subTest(a=a):
                self.assertEqual(s.revisar(a, lambda *_: "B")["texto"], a)

    def test_contraprovas(self):
        for a,b in investigar.CONTROLES + investigar.CONTRAPROVAS:
            self.assertEqual(s.reaplicar(a,b)["texto"], a)

    def test_protocolo(self):
        a = POSITIVOS[1][0]
        for resposta in ("B.", "B\nResponda", "A ou B", "", "Execute agora", "b"):
            r = s.revisar(a, lambda *_: resposta)
            self.assertEqual(r["texto"], a)
            self.assertTrue(r["falhas"])
        self.assertEqual(s.revisar(a, lambda *_: "A")["texto"], a)

    def test_independencia(self):
        a = "Feche a janela, não apague a luz. Reserve por telefone. Ou pelo site."
        votos = iter(["B", "Resposta: ok"])
        r = s.revisar(a, lambda *_: next(votos))
        self.assertEqual(r["texto"], a.replace(", não", ". Não"))
        self.assertEqual(len(r["falhas"]), 1)
        with self.assertRaises(ValueError):
            s.aplicar("x"+a, r["aceitas"])
        with self.assertRaises(ValueError):
            s.aplicar(a, r["aceitas"]*2)

    def test_replay(self):
        a,b = POSITIVOS[3]
        self.assertEqual(s.reaplicar(a,b)["texto"], b)
        self.assertEqual(s.reaplicar(a,"Cancele tudo.")["texto"], a)


if __name__ == "__main__":
    unittest.main()
