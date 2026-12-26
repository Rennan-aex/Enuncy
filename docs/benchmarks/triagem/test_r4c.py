"""Controles da terceira prova de R4, com a divisão fixada no plano. Sem modelo, placa de vídeo ou rede."""
import re
import sys
import unittest
from collections import Counter
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import casos_r1
import casos_r4
import casos_r4b
import casos_r4c
import casos_r5
import medida_r1
from casos_r4c import CASOS
from medida_r1 import inteira, julgar

COMPOSICAO = {
    "correção falada": 28, "som igual": 12, "repetição e hesitação": 10, "vários períodos": 4, "concordância": 4, "vírgula": 2,
    "negação que parece correção": 18, "som igual já certo": 10, "tom falado": 8, "valores e datas": 8, "nomes e termos": 6,
    "ordens e perguntas": 5, "repetição de propósito e citação": 5,
}


class Casos(unittest.TestCase):
    def test_validos(self):
        casos_r1.conferir((*casos_r1.CASOS, *casos_r4.CASOS, *casos_r4b.CASOS, *CASOS))
        self.assertFalse({c.ditado for c in casos_r5.CASOS} & {c.ditado for c in CASOS})
        self.assertEqual(Counter(c.tipo for c in CASOS), COMPOSICAO)
        self.assertEqual((len(CASOS), sum(c.erro for c in CASOS)), (120, 60))

    def test_correcao_falada(self):
        """A escrita do Turbo e as partes que a pessoa não repete, nas quantidades do plano."""
        ponto, sem_pausa, minuscula = casos_r4c.PONTO, casos_r4c.SEM_PAUSA, casos_r4c.MINUSCULA
        self.assertGreaterEqual(len(ponto), 8)
        self.assertGreaterEqual(len(sem_pausa), 6)
        self.assertGreaterEqual(len(minuscula), 6)
        self.assertTrue(all(re.search(r"\w\. [A-Z]", d) for _, d, *_ in ponto))
        self.assertTrue(all(d[0].islower() and d[-1].isalnum() for _, d, *_ in minuscula))
        self.assertGreaterEqual(sum(continua for continua, *_ in casos_r4c.CORRECAO), 10)

    def test_versoes_e_correcoes_isoladas(self):
        """Toda versão certa vale, e cada correção sozinha nunca é erro, a não ser apagar o que foi dito por último."""
        perdas = 0
        for c in CASOS:
            base = medida_r1.pedacos(c.ditado)
            for versao in c.versoes:
                self.assertIn(julgar(c, inteira(c.ditado, versao)).resultado, ("acerto", "sem mudança", "neutro"))
            for inicio, fim, novos in medida_r1.trechos(base, medida_r1.pedacos(c.versoes[0])) if c.erro else ():
                texto = "".join(base[:inicio]+novos+base[fim:])
                perdeu = c.tipo in ("correção falada", "vários períodos") and not all(f in texto for f in c.fatos if f in c.ditado)
                perdas += perdeu
                with self.subTest(texto):
                    self.assertIn(julgar(c, inteira(c.ditado, texto)).resultado, ("erro grave",) if perdeu else ("acerto", "parcial"))
        # Os 11 em que uma parte não é repetida e dois dos vários períodos.
        self.assertEqual(perdas, 13)


if __name__ == "__main__":
    unittest.main()
