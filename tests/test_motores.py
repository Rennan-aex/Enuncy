"""scripts/motores/montar.ps1 com arquivos pequenos e inventados. Não baixa nada: as origens são arquivos locais.

Uso: python -B tests/test_motores.py
"""
import hashlib
import json
import os
import re
import shutil
import subprocess
import sys
import tempfile
import unittest
import zipfile
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
SCRIPT = ROOT / "scripts/motores/montar.ps1"
SHELL = Path(os.environ["SystemRoot"]) / "System32/WindowsPowerShell/v1.0/powershell.exe"
sys.path.insert(0, str(ROOT / "scripts"))
import check_engine  # noqa: E402

FILES = {"fala": {"cuda/motor.dll": b"motor" * 900, "cuda/placa.dll": b"placa" * 700, "modelo.bin": b"modelo" * 1000},
         "revisor": {"cuda/motor.dll": b"outro" * 900, "cuda/placa.dll": b"placa" * 700, "revisor.gguf": b"revisor" * 1200}}


def digest(data):
    return hashlib.sha256(data).hexdigest()


class Engines(unittest.TestCase):
    def setUp(self):
        self.root = Path(tempfile.mkdtemp(prefix="Enuncy motores ação "))
        self.addCleanup(shutil.rmtree, self.root, True)
        self.official = self.root / "oficial"
        self.official.mkdir()
        self.target = self.root / "motores"
        table = {"fala": [], "revisor": [], "origens": []}
        for engine, files in FILES.items():
            package = self.official / f"{engine}.zip"
            with zipfile.ZipFile(package, "w", zipfile.ZIP_DEFLATED) as zipped:
                zipped.writestr("Release/sobra.exe", b"sobra")
                for name, data in files.items():
                    row = {"nome": name, "bytes": len(data), "sha256": digest(data), "origem": name}
                    if name.startswith("cuda/"):
                        zipped.writestr("Release/" + name[5:], data)
                        row |= {"origem": package.name, "dentro": "Release/" + name[5:]}
                    else:
                        (self.official / name).write_bytes(data)
                    table[engine].append(row)
        for path in sorted(self.official.iterdir()):
            table["origens"].append({"nome": path.name, "bytes": path.stat().st_size, "sha256": digest(path.read_bytes()), "url": path.as_uri()})
        self.table = self.root / "lista.json"
        self.table.write_text(json.dumps(table), encoding="utf-8")

    def run_script(self, *arguments, code=0, target=None):
        done = subprocess.run([str(SHELL), "-NoProfile", "-ExecutionPolicy", "Bypass", "-File", str(SCRIPT), "-Destino", str(target or self.target),
                               "-Lista", str(self.table), *map(str, arguments)], capture_output=True, stdin=subprocess.DEVNULL, timeout=60,
                              # Um console próprio, para as letras saírem sempre do mesmo jeito.
                              creationflags=subprocess.CREATE_NO_WINDOW)
        said = (done.stdout + done.stderr).decode("oem", "replace")
        self.assertEqual(done.returncode, code, said)
        return said

    def loose(self, name="soltos", engines=("fala", "revisor")):
        """Uma pasta que a pessoa já tem, com os arquivos soltos e um modelo com outro nome."""
        folder = self.root / name
        for engine in engines:
            for file, data in FILES[engine].items():
                path = folder / engine / file.replace("modelo.bin", "baixado.bin")
                path.parent.mkdir(parents=True, exist_ok=True)
                path.write_bytes(data)
        return folder

    def contents(self, folder=None):
        folder = folder or self.target
        return {path.relative_to(folder).as_posix(): path.read_bytes() for path in folder.rglob("*") if path.is_file()} if folder.exists() else {}

    def expected(self, *engines):
        wanted = {f"{engine}/{name}": data for engine in engines for name, data in FILES[engine].items()}
        return wanted | {f"licencas/{engine}.txt": (SCRIPT.parent / f"{engine}.txt").read_bytes() for engine in engines}

    def junction(self, link, to):
        subprocess.run(["cmd", "/c", "mklink", "/J", str(link), str(to)], check=True, capture_output=True)

    def named(self, said, flaw, path):
        """O arquivo é dito pelo caminho. O começo dele muda com o Windows, que pode encurtar a pasta temporária ou trocar um acento."""
        self.assertRegex(said, "(?m)" + re.escape(flaw) + r": .*\\" + re.escape(str(path.relative_to(self.root))) + "$")

    def test_whisper_alone_then_qwen(self):
        source = self.loose()
        before = self.contents(source)
        self.assertIn("3 arquivos conferidos em fala:", self.run_script("-Origem", source))
        self.assertEqual(self.contents(), self.expected("fala"))
        self.assertIn("6 arquivos conferidos em fala e revisor:", self.run_script("-Origem", source, "-Revisor"))
        self.assertEqual(self.contents(), self.expected("fala", "revisor"))
        # Montar de novo só o Whisper não tira o Qwen, e nada precisa vir da origem.
        self.assertNotIn("Montando", self.run_script())
        self.assertEqual(self.contents(), self.expected("fala", "revisor"))
        self.assertIn("6 arquivos conferidos", self.run_script("-Conferir"))
        self.assertEqual(self.contents(source), before)

    def test_packages(self):
        self.run_script("-Origem", f"{self.root / 'soltos'};{self.official}", code=1)
        self.run_script("-Origem", f"{self.loose(engines=['fala'])};{self.official}", "-Revisor")
        self.assertEqual(self.contents(), self.expected("fala", "revisor"))

    def test_bad_source(self):
        source = self.loose()
        model, library = source / "fala/baixado.bin", source / "fala/cuda/motor.dll"
        model.write_bytes(b"x" + model.read_bytes()[1:])
        library.write_bytes(library.read_bytes()[:-1])
        said = self.run_script("-Origem", source, code=1)
        for part in ("falta: fala/modelo.bin", "falta: fala/cuda/motor.dll", (self.official / "modelo.bin").as_uri()):
            self.assertIn(part, said)
        self.named(said, "trocado", model)
        self.named(said, "outro tamanho", library)
        self.assertEqual(self.contents(), {"fala/cuda/placa.dll": FILES["fala"]["cuda/placa.dll"]})
        # Com uma origem boa, o que faltou se completa.
        self.run_script("-Origem", f"{source};{self.official}")
        self.assertEqual(self.contents(), self.expected("fala"))

    def test_bad_package(self):
        source = self.root / "pacotes"
        shutil.copytree(self.official, source)
        package = source / "fala.zip"
        data = bytearray(package.read_bytes())
        data[len(data) // 2] ^= 0xFF
        package.write_bytes(data)
        self.named(self.run_script("-Origem", source, code=1), "trocado", package)
        package.write_bytes(data[:-9])
        self.named(self.run_script("-Origem", source, code=1), "outro tamanho", package)
        self.assertFalse([name for name in self.contents() if name.endswith(".parte")])

    def test_source_link(self):
        real, source = self.loose("verdadeira"), self.root / "atalhos"
        source.mkdir()
        self.junction(source / "fala", real / "fala")
        self.assertIn("falta: fala/modelo.bin", self.run_script("-Origem", source, code=1))
        self.assertEqual(self.contents(), {})

    def test_target_refused(self):
        """O que não é do conjunto é dito pelo nome, e nada muda na pasta."""
        source = self.loose()
        self.run_script("-Origem", source, "-Revisor")
        good = self.contents()
        for name in ("sobra.txt", "fala/sobra.dll", "fala/cuda/vcomp140.dll", "fala/cuda/sub/motor.dll", "revisor/modelo.bin", "licencas/outra.txt", "fala/modelo.bin.parte.parte"):
            path = self.target / name
            made = not path.parent.exists()
            path.parent.mkdir(exist_ok=True)
            path.write_bytes(b"x")
            shown = "fala/cuda/sub" if made else name
            for arguments in (("-Conferir",), ("-Origem", source, "-Revisor")):
                self.assertRegex(self.run_script(*arguments, code=1), "a mais: " + re.escape(shown) + r"\s")
            self.assertEqual(self.contents(), good | {name: b"x"})
            path.unlink()
            if made:
                path.parent.rmdir()

    def test_target_repaired(self):
        """Cada arquivo cortado, trocado ou ausente é dito pelo nome, e montar de novo conserta."""
        source = self.loose()
        self.run_script("-Origem", source, "-Revisor")
        good = self.contents()
        for name in good:
            path = self.target / name
            path.write_bytes(good[name][:-1])
            self.assertRegex(self.run_script("-Conferir", code=1), "(outro tamanho|trocado): " + re.escape(name))
            path.write_bytes(b"x" + good[name][1:])
            self.assertIn("trocado: " + name, self.run_script("-Conferir", code=1))
            path.unlink()
            self.assertIn("falta: " + name, self.run_script("-Conferir", code=1))
            self.run_script("-Origem", source, "-Revisor")
            self.assertEqual(self.contents(), good)

    def test_target_link(self):
        source = self.loose()
        self.run_script("-Origem", source)
        elsewhere = self.root / "fora"
        shutil.move(self.target / "fala/cuda", elsewhere)
        self.junction(self.target / "fala/cuda", elsewhere)
        before = self.contents(elsewhere)
        for arguments in (("-Conferir",), ("-Origem", source)):
            self.assertIn("atalho para outro lugar: fala/cuda", self.run_script(*arguments, code=1))
        link = self.root / "atalho"
        self.junction(link, elsewhere)
        self.assertIn("atalho", self.run_script("-Origem", source, code=1, target=link))
        self.assertEqual(self.contents(elsewhere), before)

    def test_interrupted(self):
        """O resto de uma montagem que caiu não fica nem atrapalha."""
        source = self.loose()
        (self.target / "fala").mkdir(parents=True)
        for name in ("fala/modelo.bin", "fala/modelo.bin.parte"):
            (self.target / name).write_bytes(FILES["fala"]["modelo.bin"][:50])
        self.assertIn("a mais: fala/modelo.bin.parte", self.run_script("-Conferir", code=1))
        self.run_script("-Origem", source)
        self.assertEqual(self.contents(), self.expected("fala"))
        (self.target / "fala/modelo.bin.parte").write_bytes(b"x")
        self.run_script()
        self.assertEqual(self.contents(), self.expected("fala"))

    def test_download(self):
        """O curl de verdade, com origens locais. Só o que falta é buscado, e só com -Baixar."""
        self.assertIn("falta: fala/modelo.bin", self.run_script(code=1))
        self.assertFalse(self.target.exists() and self.contents())
        store = self.root / "baixados"
        store.mkdir()
        # Continua de onde parou.
        (store / "fala.zip.parte").write_bytes((self.official / "fala.zip").read_bytes()[:40])
        self.run_script("-Baixar", store)
        self.assertEqual(self.contents(), self.expected("fala"))
        self.assertEqual(sorted(self.contents(store)), ["fala.zip", "modelo.bin"])
        # O que veio errado não entra nem fica.
        (self.official / "revisor.gguf").write_bytes(b"y" * len(FILES["revisor"]["revisor.gguf"]))
        self.assertIn("foi apagado", self.run_script("-Baixar", store, "-Revisor", code=1))
        self.assertNotIn("revisor.gguf", self.contents(store))
        self.assertEqual(self.contents(), self.expected("fala"))

    def test_table(self):
        """A lista de verdade é a do programa, com origens oficiais. Os textos de licença estão inteiros."""
        table = json.loads((SCRIPT.parent / "arquivos.json").read_text(encoding="utf-8"))
        rows = lambda engine: {row["nome"]: (row["bytes"], row["sha256"]) for row in table[engine]}  # noqa: E731
        speech = {name: value for name, value in check_engine.FILES.items() if name != "ggml-large-v3-q8_0.bin"}
        self.assertEqual((rows("fala"), rows("revisor")), (speech, check_engine.REVIEWER))
        self.assertEqual(len(table["fala"]) + len(table["revisor"]), 20)
        origins = {row["nome"]: row for row in table["origens"]}
        self.assertEqual({row["origem"] for engine in ("fala", "revisor") for row in table[engine]}, set(origins))
        for row in origins.values():
            self.assertRegex(row["url"], r"^https://(github\.com/ggml-org|huggingface\.co)/[^?#]+$")
            self.assertRegex(row["sha256"], "^[0-9a-f]{64}$")
        inventory = (ROOT / "docs/benchmarks/licencas.md").read_text(encoding="utf-8")
        for engine, project in (("fala", "whisper.cpp"), ("revisor", "llama.cpp")):
            text = (SCRIPT.parent / f"{engine}.txt").read_text(encoding="utf-8")
            self.assertIn((ROOT / f"third_party/{project}/LICENSE").read_text(encoding="utf-8").strip(), text)
            for row in table[engine]:
                self.assertIn(row["nome"].split("/")[-1], text)
                self.assertIn(f"| `{engine}/{row['nome']}` |", inventory)
        self.assertIn("Copyright (c) 2022 OpenAI", (SCRIPT.parent / "fala.txt").read_text(encoding="utf-8"))
        self.assertIn("Copyright (c) 2020-present Silero Team", (SCRIPT.parent / "fala.txt").read_text(encoding="utf-8"))
        reviewer = (SCRIPT.parent / "revisor.txt").read_text(encoding="utf-8")
        self.assertIn("Copyright 2024 Alibaba Cloud", reviewer)
        self.assertIn("LLVM Exceptions to the Apache 2.0 License", reviewer)


if __name__ == "__main__":
    unittest.main()
