"""Contrato artificial da A3, sem DLLs ou corpus privado."""
import unittest
from types import SimpleNamespace

from a3 import ensaio, janelas, plano, unir


class Transcricao(unittest.TestCase):
    def test_carga_cuda_antes_da_descoberta(self):
        from pathlib import Path
        from unittest.mock import Mock, patch
        from a3 import Motor

        base = Path.cwd()
        carregadas = []
        ggml = Mock()

        def abrir(caminho):
            carregadas.append(Path(caminho))
            return ggml if Path(caminho).name == "ggml.dll" else Mock()

        def descobrir(pasta):
            ggml.ggml_backend_dev_by_name.return_value = base/"cuda"/"ggml-cuda.dll" in carregadas

        ggml.ggml_backend_load_all_from_path.side_effect = descobrir
        with patch("a3.os.add_dll_directory", create=True), patch("a3.ct.CDLL", side_effect=abrir):
            Motor(base, "cpu", False)
            self.assertEqual([x.name for x in carregadas], ["ggml.dll", "a3.dll", "whisper.dll"])
            Motor(base, "turbo8", True)
            ggml.ggml_backend_dev_by_name.assert_called_once_with(b"CUDA0")
            ggml.ggml_backend_load_all_from_path.side_effect = None
            ggml.ggml_backend_dev_by_name.return_value = None
            with self.assertRaisesRegex(ValueError, "CUDA indisponivel"):
                Motor(base, "turbo8", True)

    def test_interferencia(self):
        from resumo_a3 import interferencia
        serie = [dict(ms=10, cpu=85, alvo="sistema", gpu_externa=10),
                 dict(ms=10, cpu=70, alvo="processo")]
        self.assertEqual(interferencia(serie), "normal")
        serie[0]["gpu_externa"] = 50
        self.assertEqual(interferencia(serie), "alta")
        serie[0]["gpu_externa"] = None
        self.assertEqual(interferencia(serie), "incompleta")

    def test_resumo(self):
        from resumo_a3 import estatistica, taxa
        self.assertEqual(estatistica(range(1, 21)), dict(n=20, mediana=10.5, p95=19, maximo=20))
        self.assertIsNone(estatistica([None]))
        self.assertEqual(taxa([dict(p=dict(S=0, D=1, I=0, N=4)),
                               dict(p=dict(S=0, D=0, I=0, N=3))], "p"), 1/7)

    def test_auditoria(self):
        import json
        import tempfile
        from pathlib import Path
        from executor import medir
        from resumo_a3 import reunir
        from unittest.mock import patch

        lote = "small-integral-sem-0-1"
        item = dict(lote=lote, caso="p01", classe="cotidiano", aquecimento=False,
                    selo="artificial", resultado="ok", previstos=1, recebidos=1,
                    recursos=[], rtf=.1, tempos=dict(transcricao=22, pausa=20, previa=None,
                    carga_inicio=0, carga_fim=1, tarefas=[]), **medir("um", "um", ""))
        with (tempfile.TemporaryDirectory() as temp,
              patch("resumo_a3.selecionar", return_value=[lote]),
              patch("resumo_a3.triagem", return_value=[])):
            raiz = Path(temp)
            (raiz/"plano.txt").write_text(lote)
            for fundo in ("normal", "carga"):
                (raiz/fundo).mkdir()
                (raiz/fundo/(lote+".jsonl")).write_text(json.dumps(item), encoding="utf8")
            diario = raiz/"monitor.txt"
            diario.write_text(f"data normal-{lote} OK\n")
            with self.assertRaises(ValueError):
                reunir(raiz)
            with diario.open("a") as f:
                f.write(f"data carga-{lote} OK\n")
            resumo = reunir(raiz)
            self.assertEqual(len(resumo), 2)
            self.assertTrue(all(r["pausa_ms"]["p95"] == 2 for r in resumo.values()))

    def test_selecao(self):
        from a3 import triagem
        from executor import medir
        from resumo_a3 import escolher
        self.assertEqual(len(set(triagem())), 20)
        resultados = {l: [medir("um", "dois", "")] for l in triagem()}
        for l in ("turbo8-progressiva-vad-3-0", "turbo16-integral-sem-3-0"):
            resultados[l] = [medir("um", "um", "")]
        lotes = escolher(resultados)
        self.assertEqual(len(set(lotes)), 210)
        for par in ("turbo8-progressiva", "turbo16-integral", "cpu-integral"):
            for vad in ("sem", "vad"):
                grupo = [l for l in lotes if l.startswith(f"{par}-{vad}-")]
                self.assertEqual(len(grupo), 35)
                self.assertEqual(sum(l.endswith("-0") for l in grupo), 5)
        self.assertEqual(lotes, escolher(dict(reversed(list(resultados.items())))))

    def test_queda(self):
        import json
        import tempfile
        import uuid
        from pathlib import Path
        from corpus import digest
        from retomar_a3 import recuperar
        from a3 import triagem
        with tempfile.TemporaryDirectory() as temp:
            raiz = Path(temp).resolve()
            progresso = raiz/"controle"
            progresso.mkdir()
            sessao = str(uuid.uuid4())
            antigo = raiz/"Tecnica"/("auditoria-"+sessao)
            (antigo/"triagem").mkdir(parents=True)
            lote = triagem()[0]
            id_lote = "triagem-"+lote
            registro = dict(sessao=sessao, etapa=id_lote, arquivos={})
            diario = antigo/"monitor.txt"
            diario.write_text(f"t {id_lote} PID 5\nt Saida 0\nt EVENTOS 5 0 0\nt {id_lote} OK\n")
            for nome, b in [(id_lote+".txt", b"PID 5"), (id_lote+"-erro.txt", b""),
                            (f"triagem/{lote}.json", b"{}"), (f"triagem/{lote}.jsonl", b"dados")]:
                (antigo/nome).write_bytes(b)
                registro["arquivos"][nome.replace("/", chr(92))] = digest(b)
            (progresso/"pendente.tmp").write_bytes(b"parcial")
            self.assertEqual(recuperar(raiz, raiz, progresso), {})
            (progresso/(id_lote+".json")).write_text(json.dumps(registro))
            (raiz/"triagem").mkdir()
            self.assertEqual(recuperar(raiz, raiz, progresso), {id_lote: sessao})
            self.assertEqual((raiz/nome).read_bytes(), b"dados")
            (antigo/nome).write_bytes(b"adulterado")
            for falha in ("hash", "auditoria"):
                saida = raiz/falha
                (saida/"triagem").mkdir(parents=True)
                with self.assertRaisesRegex(ValueError, "integridade" if falha == "hash" else falha):
                    recuperar(raiz, saida, progresso)
                diario.write_text(diario.read_text().replace("5 0 0", "5 0 1"))

    def test_fluxo_integral_com_retomada(self):
        import json
        import tempfile
        from pathlib import Path
        from a3 import triagem
        from executor import medir
        from resumo_a3 import reunir, selecionar
        with tempfile.TemporaryDirectory() as temp:
            raiz = Path(temp)
            diario = raiz/"monitor.txt"
            diario.write_text("t retomar OK\n")
            recuperados = {}
            for fase in ("triagem", "normal", "carga"):
                (raiz/fase).mkdir()
                if fase == "triagem":
                    lotes = triagem()
                elif fase == "normal":
                    lotes = selecionar(raiz)
                    (raiz/"plano.txt").write_text("\n".join(lotes))
                for n, lote in enumerate(lotes):
                    indice = int(lote.split("-")[-1])
                    log = raiz/fase/(lote+".jsonl")
                    with log.open("w", encoding="utf8") as f:
                        for pos, i in enumerate([indice] if indice else [1, *range(1, 11)]):
                            item = dict(lote=lote, caso=f"p{i:02}", classe="cotidiano",
                                        aquecimento=not indice and pos == 0, selo="s", resultado="ok",
                                        previstos=1, recebidos=1, recursos=[], rtf=.1,
                                        tempos=dict(transcricao=20, pausa=20, previa=None,
                                                    carga_inicio=None, tarefas=[]),
                                        **medir("um", "um", ""))
                            print(json.dumps(item), file=f)
                    if n % 2:
                        recuperados[fase+"-"+lote] = "anterior"
                    else:
                        with diario.open("a") as f:
                            print(f"t {fase}-{lote} OK", file=f)
                (raiz/"retomados.json").write_text(json.dumps(recuperados))
            resumo = reunir(raiz)
            self.assertEqual(sum(x["n"] for x in resumo.values()), 1160)
            self.assertEqual(sum(x["n"] for k, x in resumo.items() if k.startswith("triagem/")), 200)
            (raiz/"plano.txt").write_text("plano alterado")
            with self.assertRaisesRegex(ValueError, "plano"):
                reunir(raiz)

    def test_matriz(self):
        lotes = list(plano())
        self.assertEqual(len(set(lotes)), 700)
        self.assertEqual(lotes, list(plano()))
        self.assertEqual(sum(x.endswith("-0") for x in lotes), 100)

    def test_janelas(self):
        self.assertEqual(list(janelas(612, False)), [(0, 612)])
        self.assertEqual(list(janelas(612, True))[-3:], [(0, 500), (100, 600), (112, 612)])
        self.assertEqual(list(janelas(100, True)), [(0, 100)])

    def test_marcas_invalidas(self):
        from a3 import temporizar
        tokens = [(0, 100, b" A"), (300, 200, b" B"), (-10, -10, b"C"), (500, 600, b" D")]
        saida, reparos = temporizar(tokens, 600)
        self.assertEqual(reparos, [(1, 300, 200, 100, 300), (2, -10, -10, 300, 500)])
        self.assertEqual(unir([(0, 600, saida)])[0], "A BC D")
        self.assertEqual(temporizar(saida, 600), (saida, []))
        self.assertEqual(temporizar([(-1, -1, b"x")], 200)[0], [(0, 200, b"x")])
        self.assertEqual(temporizar([], 200), ([], []))
        saida, _ = temporizar([(0, 80, b"a"), (-1, 0, b"b"), (60, 90, b"c")], 100)
        self.assertEqual(saida[1], (70, 70, b"b"))

    def test_longo_progressivo(self):
        from unittest.mock import patch
        motor = SimpleNamespace(ctx=True, fechar=lambda: None,
                                inferir=lambda b: [(0, 10, b" A"), (80, 20, b" B")])
        coleta = SimpleNamespace(iniciar=lambda: None, finalizar=lambda zero: [], falha=False)
        with patch("a3.time.sleep"):
            r = ensaio(bytes(640*4501), motor, True, coleta, True)
        self.assertEqual(r["recebidos"], 4501)
        self.assertEqual(len(r["tempos"]["tarefas"]), 46)
        for tarefa in r["tempos"]["tarefas"]:
            self.assertEqual(tarefa["janela"], " A B")
            self.assertEqual(tarefa["reparos"][0][:3], (1, 80, 20))

    def test_fronteira(self):
        partes = [(0, 10000, [(10, 1000, b" A"), (7000, 7100, b" B")]),
                  (2000, 12000, [(0, 1200, b" A"), (5000, 5100, b" B"),
                                  (5100, 5200, b"C")])]
        self.assertEqual(unir(partes), ("A BC", [6000]))
        self.assertEqual(unir([(0, 2000, []), (0, 4000, [])]), ("", []))

    def test_falha_na_previa(self):
        from unittest.mock import Mock, patch
        motor = Mock()
        motor.inferir.side_effect = [ValueError("previa"), []]
        coleta = SimpleNamespace(iniciar=lambda: None, finalizar=lambda zero: [], falha=False)
        with patch("a3.time.sleep"), self.assertRaisesRegex(ValueError, "previa"):
            ensaio(bytes(640*101), motor, True, coleta, True)

    def test_transporte(self):
        audio = b"ab"*640
        motor = SimpleNamespace(ctx=None, carregar=lambda: None, fechar=lambda: None,
                                inferir=lambda b: [(0, 20, b" ok")] if b == audio else [])
        coleta = SimpleNamespace(iniciar=lambda: None, finalizar=lambda zero: [], falha=False)
        r = ensaio(audio, motor, True, coleta, True)
        self.assertEqual((r["bruto"], r["recebidos"]), ("ok", 2))
        self.assertGreaterEqual(r["tempos"]["pausa"], 40)
        with self.assertRaises(ValueError):
            ensaio(audio[:-1], motor, False, coleta, True)


if __name__ == "__main__":
    unittest.main()
