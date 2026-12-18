"""Controles isolados. Nenhum manifesto de áudio ou permissão é produzido."""
import sys
import os
import unittest
from contextlib import redirect_stdout
from datetime import date
from io import StringIO
from pathlib import Path
from tempfile import TemporaryDirectory
from unittest.mock import patch

import executor as e
from corpus import (autorizar, digest, ler, normalizar, particoes, pcm, tabela,
                    validar_item)
from validar import conferir

BASE = Path(__file__).parent
CONTROLES = tabela((BASE / "validos.jsonl").read_bytes())


class Relogio:
    """Substitui só PDH nos testes portáveis."""
    falha = False

    def __init__(self, *args):
        pass

    def iniciar(self):
        pass

    def finalizar(self, zero):
        return [dict(ms=(e.time.monotonic_ns()-zero)/1e6, alvo="processo", fase="fim")]


class Contrato(unittest.TestCase):
    def test_cobertura(self):
        serie = [dict(ms=-90, alvo="processo", fase="repouso", cpu=0, gpu=None),
                 dict(ms=120, alvo="processo", fase="reproducao", cpu=None, gpu=0)]
        resumo = e.cobertura(serie)
        p = resumo["processo"]
        self.assertEqual(p["maior_intervalo_ms"], 210)
        self.assertEqual(p["fases"]["carga"], 0)
        self.assertEqual(p["fases"]["repouso"], 1)
        self.assertEqual((p["presentes"]["cpu"], p["presentes"]["gpu"]), (1, 1))
        self.assertNotIn("vram_livre", p["presentes"])
        self.assertEqual(resumo["sistema"]["amostras"], 0)
        self.assertIsNone(resumo["sistema"]["maior_intervalo_ms"])
        self.assertEqual(resumo["sistema"]["presentes"]["vram_livre"], 0)

    def test_registro(self):
        with TemporaryDirectory() as pasta:
            raiz = Path(pasta)
            ambiente = dict.fromkeys("gpu cpu disco windows driver cuda energia fundo ram python".split(),
                                     "controle")
            ambiente.update(nucleos=1, ram_bytes=1, vram_bytes=1, reinicio=False)
            (raiz / "ambiente.json").write_text(e.json.dumps(ambiente))
            (raiz / "manifesto.jsonl").write_bytes(b"")
            item = dict(id="ctl", duracao_ms=60, literal="", revisao="")
            with patch.object(e, "preparar", return_value=([item], "controle")), \
                    patch.object(e, "pcm", return_value=bytes(1920)), \
                    patch.object(e, "Coleta", Relogio), redirect_stdout(StringIO()) as saida:
                for rodada in (1, 2):
                    e.executar(raiz, rodada)
                linhas = saida.getvalue().splitlines()
                self.assertEqual(len(linhas), 4)
                for linha in linhas:
                    self.assertEqual(e.json.loads(linha)["processo"]["amostras"], 1)
            self.assertEqual(len(list(raiz.glob("*.jsonl"))), 3)

    def test_manifesto(self):
        self.assertEqual(conferir(BASE / "validos.jsonl"), 3)
        for nome in ("duplicado", "locutor", "variante", "sem_autorizacao"):
            with self.assertRaises(ValueError):
                conferir(BASE / (nome + ".jsonl"))
        for caso in CONTROLES.values():
            with self.assertRaises(ValueError):
                validar_item(caso, {})
        with self.assertRaises(ValueError):
            autorizar({"estado": "revogado"}, "c01", date.today())

    def test_divisao(self):
        linhas = []
        for parte, n in (("ajuste", 2), ("reserva", 8)):
            for j in range(6*n):
                classe = ("cotidiano", "cotidiano", "cotidiano", "cotidiano",
                          "longo", "ruido")[j//n]
                linhas.append(dict(particao=parte, classe=classe, roteiro=len(linhas),
                                   sha256=len(linhas), grupo=None if j >= 5*n else (parte, j%n)))
        particoes(linhas)
        for k in ("grupo", "roteiro", "sha256"):
            with self.assertRaises(ValueError):
                particoes(linhas[:-2] + [dict(linhas[-2], **{k: linhas[0][k]}), linhas[-1]])
        with self.assertRaises(ValueError):
            particoes(linhas[:-1])

    def test_integridade(self):
        with TemporaryDirectory() as pasta:
            raiz = Path(pasta)
            dados = bytes(640)
            (raiz / "controle").write_bytes(dados)
            c = dict(caminho="controle", duracao_ms=20, sha256=digest(dados))
            self.assertEqual(pcm(raiz, c), dados)
            with self.assertRaisesRegex(ValueError, "hash"):
                pcm(raiz, dict(c, sha256="0"*64))
            with self.assertRaisesRegex(ValueError, "tamanho"):
                pcm(raiz, dict(c, duracao_ms=40))
            with self.assertRaises(FileNotFoundError):
                pcm(raiz, dict(c, caminho="ausente"))
            for nome in ("../controle", "C:controle", "//host/share", "arquivo:fluxo"):
                with self.assertRaises(ValueError):
                    ler(raiz, nome)

    def test_relogio(self):
        respostas = {"c01": ("envie três itens", "Não envie três itens."),
                     "c02": ("terça, não, quarta", "Quarta."), "c03": ("Olá", "")}
        self.assertEqual(normalizar(" NÃO—É! "), "não é")
        for rodada, ordem in enumerate(("c02 c03 c01", "c02 c01 c03"), 1):
            ids = e.ordem(respostas, 4060, rodada)
            self.assertEqual(ids, ordem.split())
            resultados = {}
            for i in ids:
                r = controle(i, respostas[i], atraso=80 if i == "c01" else 0)
                resultados[i] = r
                self.assertEqual(r["resultado"], "ok")
                t, c = r["tempos"], r["contadores"]
                self.assertEqual([q["quadro"] for q in t["tarefas"]], list(range(15)))
                self.assertTrue(all(20*q["quadro"] <= q["entrada"] <= q["inicio"] <= q["fim"]
                                    for q in t["tarefas"]))
                self.assertGreaterEqual(t["revisao"], t["pausa"])
                self.assertGreaterEqual(t["pausa"], 300)
                self.assertEqual((c["recebidos"], c["duplicados"], c["perdidos"],
                                  c["tentativas_rede"]), (15, 0, 0, 0))
            c = resultados["c01"]["contadores"]
            self.assertEqual(c["palavra"], dict(S=0, D=1, I=0, N=4))
            self.assertEqual(c["caractere"], dict(S=0, D=4, I=0, N=20))
            self.assertGreaterEqual(resultados["c01"]["tempos"]["carga_fim"], 80)
            self.assertEqual(resultados["c02"]["contadores"]["palavra"], dict(S=0,D=0,I=0,N=3))
            self.assertEqual(resultados["c02"]["revisado"], "Quarta.")
            silencio = resultados["c03"]["contadores"]
            self.assertEqual((silencio["fp_bruto"], silencio["fp_revisado"],
                              silencio["palavra"]["N"]), (1, 0, 0))

    def test_falhas(self):
        r = controle("c03", ("", ""), atraso=180, capacidade=1)
        self.assertEqual(r["resultado"], "erro")
        self.assertGreater(r["contadores"]["perdidos"], 0)
        self.assertEqual(controle("c03", ("", ""), timeout=50)["resultado"], "timeout")
        self.assertEqual(e.tentativas, 0)


def controle(i, resposta, timeout=5000, **opcoes):
    blocos = b"".join(bytes([n])*640 for n in range(15))
    c = dict(id=i, literal=CONTROLES[i]["literal"], duracao_ms=300)
    return e.tentativa(c, lambda: blocos, resposta, Relogio(), timeout, **opcoes)


if __name__ == "__main__":
    print("PID", os.getpid(), flush=True)
    sys.addaudithook(e.bloquear)
    unittest.main()
