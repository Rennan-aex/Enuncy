"""A4 com textos fictícios, sem DLL, download, firewall ou sessão pessoal."""
import json
import tempfile
import unittest
import zipfile
from pathlib import Path
from unittest.mock import patch

import a4
import campanha_a4 as campanha
import preparar_a4
import resumo_a4
import votos_a4
from corpus import digest


def dados():
    casos = {}
    for n in range(1, 11):
        classe = (["cotidiano"]*7 + ["longo", "silencio", "ruido"])[n-1]
        literal = "Não mande três itens." if n < 9 else ""
        casos[f"p{n:02}"] = dict(literal=literal, fatos=[], retificacao=None, classe=classe,
                                  textos={k: literal for k in a4.FONTES})
    return dict(serie="s", casos=casos)


def simular(itens, base):
    linhas = []
    for x in campanha.tentativas(itens, base):
        saida = a4.revisar(x["bruto"], x["modo"], lambda t: (t, 4))
        linhas.append(dict(x, **saida, inicio_ms=1, fila_ms=0, fim_ms=100, resultado="ok"))
    s = dict(ms=10, cpu=10, gpu_externa=5, ram_disponivel=2000, vram_livre=1000)
    return linhas, [dict(s, alvo="sistema"), dict(s, alvo="processo")], 20


def voto():
    lado = dict(eixos=[1]*4, eventos=[], motivo="Sentido mantido")
    return dict(a=lado, b=lado, origem="assistida", duvida=False)


class TestCampanha(unittest.TestCase):
    def test_completa(self):
        lotes = campanha.matriz()
        self.assertEqual(len(lotes), 2100)
        base = dados()
        resumo, pares, chaves = resumo_a4.agregar((simular(itens, base) for itens in lotes.values()), 7)
        self.assertEqual(len(pares), 300)
        self.assertEqual(len(resumo["tabela"]), 480)
        self.assertEqual(sum(x["n"] for x in resumo["tabela"].values()), 4800)
        self.assertEqual(resumo["variantes"], 0)
        self.assertNotIn("mande", json.dumps(resumo))
        self.assertTrue(all("perfil" not in p and "fonte" not in p for p in pares))
        notas = votos_a4.consolidar(chaves, {i: voto() for i in range(300)})
        self.assertEqual(len(notas), 30)
        texto = resumo_a4.relatorio(resumo, notas)
        self.assertNotIn("mande", texto)
        self.assertEqual(len([s for s in texto.splitlines() if s.startswith("| ")]), 514)
        for lote in lotes.values():
            if lote[0]["rodada"] >= 3:
                aquecimento = next(campanha.tentativas(lote, base))
                self.assertTrue(aquecimento["aquecimento"] and aquecimento["bruto"])
        self.assertTrue(all(x["empates"] == 10 for x in notas.values()))

    def test_variante_nao_pesa_na_preferencia(self):
        base = dados()
        def gerar():
            for i, itens in enumerate(campanha.matriz().values()):
                linhas, serie, carga = simular(itens, base)
                if i == 0:
                    linhas[0]["revisao"] = "Outro texto"
                yield linhas, serie, carga
        resumo, pares, chaves = resumo_a4.agregar(gerar(), 91)
        self.assertEqual(resumo["variantes"], 1)
        self.assertEqual(len(pares), 301)
        notas = votos_a4.consolidar(chaves, {i: voto() for i in range(301)})
        self.assertEqual(sum(v["empates"] for v in notas.values()), 300)
        self.assertEqual(sum(v["variantes conferidas"] for v in notas.values()), 1)

    @patch("a4.Coleta")
    def test_truncamento_continua(self, coleta):
        registros = []
        coleta.return_value.falha = False
        respostas = iter([a4.FalhaSaida("truncamento"), ("Tudo bem.", 3)])

        def motor(s):
            valor = next(respostas)
            if isinstance(valor, Exception):
                raise valor
            return valor

        a4.medir_lote(dict(ram_bytes=1, vram_bytes=1), lambda: motor, lambda: None,
                      [dict(bruto="oi", modo="pausa")]*2, registros.append)
        self.assertEqual(registros[0]["resultado"], "falha_modelo")
        self.assertIsNone(registros[0]["revisao"])
        self.assertEqual(registros[1]["revisao"], "Tudo bem.")

    def test_falha_sem_par(self):
        base = dados()

        def gerar():
            for itens in campanha.matriz().values():
                linhas, serie, carga = simular(itens, base)
                for x in linhas:
                    if (x["perfil"], x["modo"], x["fonte"], x["rodada"], x["fundo"]) == (
                            "medio", "incremental", "large", 3, "normal"):
                        x.update(resultado="falha_modelo", motivo="truncamento", revisao=None,
                                 tarefas=None, pausa_ms=None)
                yield linhas, serie, carga

        r, pares, chaves = resumo_a4.agregar(gerar(), 7)
        self.assertEqual((r["pares"], r["sem_par"], r["variantes"]), (290, 10, 10))
        self.assertEqual(sum(i["falhas"] for i in r["tabela"].values()), 10)
        self.assertEqual(sum(r["falhas_aquecimento"].values()), 1)
        self.assertTrue(all(p["a"] is not None and p["b"] is not None for p in pares))
        notas = votos_a4.consolidar(chaves, {i: voto() for i in range(len(pares))}, r)
        self.assertFalse(notas["medio/incremental/large"]["ganho sem crítico novo"])

    def test_incompleta(self):
        with self.assertRaisesRegex(ValueError, "matriz"):
            resumo_a4.agregar([], 7)

    def test_executor_quente(self):
        with tempfile.TemporaryDirectory() as tmp:
            p = Path(tmp).resolve()
            sessao = p/"sessao"
            (sessao/"medidas").mkdir(parents=True)
            nome = "normal-medio-incremental-large-3"
            (p/"v2.lock").write_bytes(b"s")
            (p/"build.json").write_bytes(b"{}")
            base = dados()
            base.pop("serie")
            base.update(inventario=digest(b"{}"), selo=digest(b"s"), camadas={"medio":99}, fontes={})
            base["serie"] = campanha.assinatura(base)
            campanha.salvar(sessao/"dados.json", base)
            campanha.salvar(sessao/"fila.json", dict(serie=base["serie"]))
            campanha.salvar(sessao/"medidas"/(nome+".json"), dict(ram_bytes=1, vram_bytes=1))
            with patch.object(campanha, "permissao"), patch.object(campanha, "Motor") as motor, \
                    patch.object(a4, "Coleta") as coleta:
                motor.return_value.abrir.return_value = lambda t: (t,1)
                coleta.return_value.finalizar.return_value = [dict(ms=2)]
                coleta.return_value.falha = False
                campanha.executar(sessao, p, nome)
                motor.return_value.fechar.assert_called_once()
            linhas = [json.loads(s) for s in (sessao/"medidas"/(nome+".jsonl")).read_bytes().splitlines()]
            self.assertEqual(len(linhas), 13)
            self.assertTrue(linhas[0]["aquecimento"])
            self.assertTrue(all(x["resultado"] == "ok" for x in linhas[:-2]))
            self.assertEqual(linhas[-2]["recursos"], [dict(ms=2)])
            self.assertGreaterEqual(linhas[-1]["carga_ms"], 0)

    def test_recuperar(self):
        with tempfile.TemporaryDirectory() as tmp:
            raiz = Path(tmp).resolve()
            p = raiz/("auditoria-" + "a"*36)
            (p/"medidas").mkdir(parents=True)
            nome, itens = next(iter(campanha.matriz().items()))
            etapa = "medidas-" + nome
            base = dados()
            linhas, serie, carga = simular(itens, base)
            linhas.extend([dict(recursos=serie, falha=False), dict(carga_ms=carga)])
            arquivos = {etapa+".txt": "PID 19", etapa+"-erro.txt": "",
                        "medidas/"+nome+".json": "{}",
                        "medidas/"+nome+".jsonl": "\n".join(map(json.dumps, linhas))}
            hashes = {}
            for k, conteudo in arquivos.items():
                (p/k).write_bytes(conteudo.encode())
                hashes[k.replace("/", chr(92))] = digest(conteudo.encode())
            campanha.salvar(raiz/(etapa+".json"), dict(etapa=etapa, sessao="a"*36, arquivos=hashes))
            monitor = p/"monitor.txt"
            log = f"t controle OK\nt {etapa} PID 19\nt Saida 0\nt EVENTOS 19 0 0\nt {etapa} OK\nt RESTAURADO"
            def retomar():
                return campanha.recuperar(raiz, raiz/"nova", nome, itens, base)
            for ruim in (log.replace("19 0 0", "19 1 0"), log.replace("RESTAURADO", "falha")):
                monitor.write_text(ruim)
                with self.assertRaises(ValueError):
                    retomar()
            monitor.write_text(log)
            self.assertEqual(retomar()[2], 20)
            monitor.write_text(log+"\nt Falha 98 Falha em outro lote")
            self.assertEqual(retomar()[2], 20)
            (p/(etapa+".txt")).write_text("PID 20")
            with self.assertRaisesRegex(ValueError, "hash"):
                retomar()

    def test_votos(self):
        v = voto()
        v["a"] = dict(eixos=[0, 1, 1, 1], motivo="negação", eventos=["polaridade:1"])
        self.assertTrue(votos_a4.pendente(v))
        self.assertTrue(votos_a4.pendente(dict(voto(), duvida=True)))
        chave = dict(perfil="cpu", modo="pausa", fonte="large", bruto=1, indice=0, variante=False)
        r = votos_a4.consolidar([chave], {0: dict(v, origem="titular")})["cpu/pausa/large"]
        self.assertEqual(r["novos/polaridade"], 1)
        self.assertEqual(r["derrotas"], 1)
        with tempfile.TemporaryDirectory() as tmp:
            p = Path(tmp)
            pacote = dict(pares_hash=campanha.assinatura([{}]), votos=[dict(v, indice=0)])
            campanha.salvar(p/"assistida.json", pacote)
            db, votos = votos_a4.banco(p, [{}])
            self.assertTrue(votos_a4.pendente(votos[0]))
            with db:
                db.execute("INSERT INTO votos VALUES(?,?,?)",
                           (pacote["pares_hash"], 0, json.dumps(dict(v, origem="titular"))))
            db.close()
            db, votos = votos_a4.banco(p, [{}])
            db.close()
            self.assertFalse(votos_a4.pendente(votos[0]))

    def test_artefatos(self):
        self.assertEqual(len(preparar_a4.manifesto()), 14)
        with tempfile.TemporaryDirectory() as tmp:
            p = Path(tmp)
            with self.assertRaisesRegex(ValueError, "pendentes"):
                preparar_a4.verificar(p)
            with zipfile.ZipFile(p/"teste.zip", "w") as z:
                for nome in ("llama.dll", "ggml-cpu-x64.dll", "cublasLt64_12.dll", "server.exe",
                             "libomp.dll", "ggml-rpc.dll", "cudart64_12.dll", "cublas64_12.dll"):
                    z.writestr("Release/"+nome, b"teste")
            preparar_a4.extrair(p/"teste.zip", p)
            self.assertEqual(len(list(p.glob("*.dll"))), 6)
            self.assertTrue((p/"libomp.dll").exists())
            self.assertFalse((p/"ggml-rpc.dll").exists())
            self.assertFalse((p/"server.exe").exists())
            with patch.object(preparar_a4, "manifesto", return_value={"llama.dll": "0"*64}):
                with self.assertRaisesRegex(ValueError, "divergente"):
                    preparar_a4.verificar(p)

    def test_alertas(self):
        a, b = map(resumo_a4.alertas, ("Não envie 20 hoje para Bia", "Envie 2 amanhã para Ana"))
        self.assertTrue(all(a[k] != b[k] for k in a))


if __name__ == "__main__":
    unittest.main()
