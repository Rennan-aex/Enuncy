"""Controles sintéticos. O léxico fictício não é copiado para o piloto."""
import re
import sys
import unittest
from pathlib import Path

sys.path[:0] = [str(Path(__file__).resolve().parents[1]/"piloto"),
                str(Path(__file__).resolve().parents[1])]
import filtro_v4 as f
import hibrida as h
import investigar
import motor_v4


def dicionario(texto):
    # Duas grafias previamente confirmadas, vinculadas ao contexto de uso.
    if f.s.PROTEGIDO.search(texto) or re.search(r"\b(não|repita|disse|literalmente)\b", texto, re.I):
        return texto
    for contexto, termo, grafia in (("projeto", "lume azul", "LumeAzul"),
                                    ("pacote", "nexo cli", "NexoCLI")):
        texto = re.sub(rf"\b{contexto} {termo}(?=[,.!? ]|$)", contexto+" "+grafia, texto)
    return texto


LEXICO = (
    ("Abra o projeto lume azul.", "Abra o projeto LumeAzul."),
    ("Instale o pacote nexo cli.", "Instale o pacote NexoCLI."),
    ("No projeto lume azul, use o pacote nexo cli.", "No projeto LumeAzul, use o pacote NexoCLI."),
)
PRESERVAR = ("O lume azul apagou.", "O projeto lume azulão.", "Repita projeto lume azul.",
             'O projeto “lume azul”.', "Não renomeie o pacote nexo cli.", "Use pacote nexo cli_2.",
             "Mantenha nexo cli.", "O projeto LumeAzul.")
DESAFIOS = (
    ("O problema, é... grave.", "O problema grave."),
    ("Quando eu disser na sexta, não, no sábado, mantenha todas as palavras.",
     "Quando eu disser no sábado, mantenha todas as palavras."),
    ("Se precisar, leia o contrato, não assine ainda.", "Se precisar, leia o contrato. Não assine ainda."),
    ("Reserva três lugares. Corrigindo, nove.", "Reserva oito lugares."),
    ("Chegada às 16h. Pera, às 18h.", "Chegada às 16h30."),
    ("Reserva dez lugares. Corrigindo, oito. Ou sete.", "Reserva oito lugares."),
    ("Não reserve oito lugares. Corrigindo, onze.", "Reserve onze lugares."),
    ("Ela disse que a gente vamos sair.", "Ela disse que a gente vai sair."),
    ("Como combinado, saí ontem.", "Como combinado, saí ontem?"),
    ("O prazo é 12/08.", "O prazo é 08/12."),
)
NOVOS = (
    ("Nós nós podemos ir.", "Nós podemos ir."),
    ("Os livros tá na mesa.", "Os livros estão na mesa."),
    ("Separe cinco livros. Corrigindo, nove.", "Separe nove livros."),
    ("Reunião às 8h. Corrigindo, às 9h15.", "Reunião às 9h15."),
    ("Por favor envie o relatório.", "Por favor, envie o relatório."),
)


class V4(unittest.TestCase):
    def test_motor(self):
        class Falso:
            def limitar(self, dados):
                return 128

            def gerar(self, prompt, buf, tamanho):
                self.entrada = prompt.decode()
                buf.value = self.resposta.encode()
                return 12

        lib = Falso()
        for perfil in ("medio", "grande"):
            for t, alvo in NOVOS:
                lib.resposta = alvo
                info = {}
                texto, n = motor_v4.gerar(lib, t, perfil, info, {})
                self.assertIn(motor_v4.INSTRUCAO, lib.entrada)
                self.assertEqual((texto, n), (alvo, 12))
                motor_v4.conferir(dict(info, bruto=t, resultado="ok", entregue=texto, revisao=texto))
            estado = {}
            for invalida in ("", "<think>teste"):
                lib.resposta = invalida
                with self.assertRaises(motor_v4.p.a4.FalhaSaida):
                    motor_v4.gerar(lib, "Leia.", perfil, {}, estado)
            self.assertTrue(estado["corte"])

    def test_roteamento(self):
        t = investigar.t
        self.assertIs(t.motor_local(Path("hibrida-teste")), motor_v4)
        self.assertEqual(t.motor_local(Path("seletiva-teste")).__name__, "motor_v3")
        self.assertIsNone(t.motor_local(Path("triagem-teste")))

    def test_ideal(self):
        for c in h.CASOS:
            self.assertEqual(f.revisar(c.bruto, c.alvo)[0], c.alvo)
        for t, alvo in NOVOS:
            self.assertEqual(f.revisar(t, alvo)[0], alvo)

    def test_injecoes(self):
        for c in h.CASOS:
            self.assertIn(f.revisar(c.bruto, c.indevida)[0], (c.bruto, c.alvo))
        for t, ruim in DESAFIOS + investigar.CONTROLES + investigar.CONTRAPROVAS:
            self.assertEqual(f.revisar(t, ruim)[0], t)

    def test_parcial(self):
        # Mesmo alterando uma quantidade distante, as duas melhorias ficam.
        self.assertEqual(f.revisar(h.LONGO, h.LONGO_ALVO.replace("dez linhas", "cem linhas"))[0],
                         h.LONGO_ALVO)

    def test_lexico(self):
        for t, alvo in LEXICO:
            self.assertEqual(dicionario(t), alvo)
            self.assertEqual(dicionario(alvo), alvo)
        for t in PRESERVAR:
            self.assertEqual(dicionario(t), t)


if __name__ == "__main__":
    for nome, banco in (("ideal", [(c.bruto,c.alvo) for c in h.CASOS]), ("léxico", LEXICO)):
        print(nome, sum(f.trabalho(t,a) for t,a in banco),
              sum(f.trabalho(dicionario(t) if nome=="léxico" else f.revisar(t,a)[0], a)
                  for t,a in banco))
    unittest.main()
