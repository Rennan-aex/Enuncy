"""O julgamento de tests/audit.py com registros inventados. Não abre o programa, não eleva e não toca na pasta da pessoa.

Uso: python -B tests/test_audit.py
Cada erro plantado precisa reprovar, e o mesmo registro sem ele precisa passar.
"""
import calendar
import contextlib
import ctypes
import io
import json
import os
import re
import sys
import tempfile
import unittest
from pathlib import Path, PureWindowsPath
from unittest import mock

sys.path.insert(0, str(Path(__file__).resolve().parent))
import audit  # noqa: E402

SAID = ["Falei com o Kauê sobre a entrega do armário verde na oficina."]
NAMES = ["Kauê", "Cauê"]
SETTINGS = {"version": 3, "start": "Ctrl+Mouse4", "pause": "Mouse4", "confirm": "Mouse5", "cancel": "Esc", "suspended": False, "requirePause": False, "idleSeconds": 300, "startup": False,
            "microphone": "", "review": "direct", "preview": True, "power": "balanced", "engine": "D:/Motores/fala", "engineSeal": "", "reviewer": "", "reviewerSeal": ""}
LOOK = {"version": 1, "theme": "dark", "compact": False, "width": 660, "height": 0, "x": 900, "y": 60, "review": True, "opacity": 80, "sounds": True, "soundWindow": True}
PLACES = {"version": 2, "programs": {"notepad.exe": "copy", "chrome.exe": "insert"}, "sites": {"exemplo.com": "send:ctrl+shift+enter", "localhost:8080": "copy"}}
PHRASES = {"version": 1, "commands": {"nova linha": "line", "pula linha": "line"}}
WORDS = {"version": 1, "terms": [{"term": "Kauê", "heard": ["Cauê"], "uses": 3, "learned": "2026-12-28"}, {"term": "NF-e", "heard": [], "program": "Code", "paused": True}]}
TERMS = b'{"version":1,"count":3,"day":20815,"doubt":0}\n'
DAY = {"words": 11, "dictations": 1, "speechMs": 9000, "effortMs": 15000, "count": 3}
NUMBERS = {"version": 1, "since": "2026-12-28", "words": 1600, "dictations": 24, "speechMs": 640000, "effortMs": 990000, "activeDays": 2, "streak": {"days": 2, "day": "2026-12-29"},
           "records": {"longest": {"value": 140, "day": "2026-12-28"}}, "typing": {"speed": 44, "day": "2026-12-29"}, "firsts": {"first": "2026-12-28", "thousand": "2026-12-29"}, "marks": {"50": "2026-12-28", "1000": "2026-12-29"},
           "notices": {"day": "2026-12-29", "count": 3}, "today": {"day": "2026-12-29", "hours": [0] * 23 + [11]},
           "days": [{"day": "2026-12-29", **DAY}], "weeks": [{"day": "2026-12-27", **DAY}]}
CHOICES = {"settings.json": SETTINGS, "editor.json": LOOK, "profiles.json": PLACES, "commands.json": PHRASES}


def sealed(text, seed=7):
    """O começo dos arquivos cifrados e bytes sem padrão, como a cifra deixa. No Windows, a cifra de verdade."""
    if os.name == "nt":
        class Blob(ctypes.Structure):
            _fields_ = [("size", ctypes.c_uint32), ("data", ctypes.c_void_p)]
        kept = ctypes.create_string_buffer(text.encode("utf-16-le"))
        source, out = Blob(len(kept) - 1, ctypes.addressof(kept)), Blob()
        if ctypes.windll.crypt32.CryptProtectData(ctypes.byref(source), None, None, None, None, 1, ctypes.byref(out)):
            data = ctypes.string_at(out.data, out.size)
            ctypes.windll.kernel32.LocalFree(ctypes.c_void_p(out.data))
            return b"ENUNCY1H" + data
    import random
    return b"ENUNCY1H" + random.Random(seed).randbytes(400)


class Folder(unittest.TestCase):
    def setUp(self):
        self.temporary = tempfile.TemporaryDirectory()
        self.addCleanup(self.temporary.cleanup)
        self.root = Path(self.temporary.name)
        for name, value in CHOICES.items():
            self.put(name, value)

    def put(self, name, value):
        path = self.root / name
        path.parent.mkdir(exist_ok=True)
        path.write_bytes(value if isinstance(value, bytes) else (json.dumps(value, ensure_ascii=False, separators=(",", ":")) + "\n").encode())

    def keep(self):
        """Tudo ligado, com os arquivos que cada chave cria."""
        self.put("dictionary.json", WORDS)
        self.put("prazos", TERMS)
        self.put("statistics.json", NUMBERS)
        for name in ("historico/2026-12-28", "historico/2026-12-29-2", "rascunhos", "recuperacao", "correcoes"):
            self.put(name, sealed(SAID[0]))

    def faults(self, off):
        return audit.judge_folder(self.root, off, SAID, NAMES)[0]

    def test_right(self):
        self.assertEqual(self.faults(True), [])
        self.keep()
        self.assertEqual(self.faults(False), [])

    def test_empty(self):
        for name in CHOICES:
            (self.root / name).unlink()
        self.assertEqual(self.faults(True), [])

    def test_off_keeps_nothing(self):
        self.keep()
        self.assertEqual(sum("com tudo desligado" in fault for fault in self.faults(True)), 8)

    def test_unforeseen_file(self):
        for name in ("notas.txt", "settings.json.bak", "historico/ditado.txt", "historico/2026-12-28.txt", "log/a.txt", "rascunhos-0"):
            with self.subTest(name):
                self.put(name, b"x")
                self.assertTrue(any("previst" in fault for fault in self.faults(False)))
                (self.root / name).unlink()
                for folder in ("log", "historico"):
                    if (self.root / folder).exists():
                        (self.root / folder).rmdir()

    def test_readable_history(self):
        self.keep()
        # Uma frase que o roteiro não conhece também precisa ser acusada, e com qualquer codificação.
        for text in (SAID[0], "outra frase qualquer que ninguém previu"):
            for code in ("utf-8", "utf-16-le"):
                for at in ("historico/2026-12-28", "rascunhos", "recuperacao", "correcoes"):
                    with self.subTest(text=text, code=code, at=at):
                        good = (self.root / at).read_bytes()
                        self.put(at, good[:150] + text.encode(code) + good[150:])
                        self.assertTrue(any("texto legível" in fault for fault in self.faults(False)))
                        self.put(at, good)
        self.assertEqual(self.faults(False), [])

    def test_empty_dictionary(self):
        self.put("dictionary.json", b'{"version":1,"terms":[\n]}\n')
        self.assertEqual(self.faults(True), [])
        self.put("dictionary.json", {"version": 1, "terms": [{"term": "Zoraide"}]})
        self.assertEqual(len(self.faults(True)), 1)

    def test_text_in_numbers(self):
        self.keep()
        self.assertEqual(self.faults(False), [])
        day = NUMBERS["days"][0]
        for wrong in ({"since": SAID[0]}, {"since": "ontem"}, {"since": "2026-02-30"}, {"program": "Code"}, {"best": 3}, {"words": "11"}, {"words": -1}, {"words": 1.5}, {"words": True}, {"marks": {"60": "2026-12-28"}},
                      {"days": [{**day, "text": "bancada"}]}, {"days": [{**day, "hour": 9}]}, {"days": [{**day, "day": "Kauê"}]}, {"weeks": ["bancada"]}, {"records": {"longest": {"value": 1, "day": "2026-12-28", "word": "a"}}}, {"typing": {"speed": 44}}, {"typing": {"speed": "44", "day": "2026-12-28"}}, {"typing": {"speed": 44, "day": "2026-12-28", "text": "A feira"}},
                      {"today": {"day": "2026-12-29", "hours": ["nove"] * 24}}, {"today": {"day": "2026-12-29", "hours": [0] * 25}}):
            with self.subTest(wrong):
                self.put("statistics.json", {**NUMBERS, **wrong})
                self.assertTrue(any("statistics.json" in fault and "previsto" in fault for fault in self.faults(False)))
        self.put("statistics.json", NUMBERS)
        self.assertEqual(self.faults(False), [])

    def test_opening_choice(self):
        self.put("editor.json", {**LOOK, "openAsLeft": True})
        self.assertEqual(self.faults(True), [])
        self.put("editor.json", {**LOOK, "openAsLeft": "uma frase"})
        self.assertTrue(self.faults(True))

    def test_unsealed(self):
        self.keep()
        self.put("rascunhos", sealed(SAID[0])[8:])
        self.assertTrue(self.faults(False))

    def test_text_in_choices(self):
        for name, value, field in (("settings.json", SETTINGS, "microphone"), ("editor.json", LOOK, "theme"), ("settings.json", SETTINGS, "novo"), ("editor.json", LOOK, "novo")):
            with self.subTest(name=name, field=field):
                self.put(name, {**value, field: "uma frase"})
                self.assertTrue(self.faults(True))
                self.put(name, value)
        self.put("profiles.json", {**PLACES, "sites": {"exemplo.com/pagina?busca": "copy"}})
        self.assertTrue(self.faults(True))
        self.put("profiles.json", PLACES)
        self.put("prazos", TERMS + b"texto")
        self.assertTrue(self.faults(False))

    def test_dictation_in_dictionary(self):
        self.keep()
        self.put("dictionary.json", {"version": 1, "terms": [{"term": SAID[0]}]})
        self.assertTrue(any("frase de um ditado" in fault for fault in self.faults(False)))
        self.put("dictionary.json", {"version": 1, "terms": [{"term": "Kauê", "said": "a frase"}]})
        self.assertTrue(self.faults(False))

    def test_term_elsewhere(self):
        self.put("commands.json", {"version": 1, "commands": {"kauê": "line"}})
        self.assertTrue(any("termo do dicionário" in fault for fault in self.faults(True)))

    def test_leftovers(self):
        self.keep()
        for name in ("importacao", "editor.json.123.tmp", "historico/2026-12-28.123.tmp"):
            with self.subTest(name):
                self.put(name, b"{}")
                self.assertTrue(any("sobra" in fault for fault in self.faults(False)))
                (self.root / name).unlink()

    def test_same_names_as_the_program(self):
        # Os mesmos casos de prefs_foreign, em tests/prefs.cpp.
        for name in ("settings.json", "settings.v2.json", "editor.json", "profiles.json", "commands.json", "dictionary.json", "statistics.json", "statistics.json.12.tmp", "editor.json.12.tmp", "settings.12.tmp"):
            self.assertTrue(audit.kind_of(name), name)
        for name in ("", "settings", "settings.json.bak", "settings.json..tmp", "settings.json.x.tmp", "settings..tmp", "meusettings.json", "notas.txt"):
            self.assertIsNone(audit.kind_of(name), name)


def event(number, pid, when="2026-12-28T12:00:00.0000000Z", **data):
    fields = "".join(f'<Data Name="{name}">{value}</Data>' for name, value in data.items())
    return (f'<Event xmlns="http://schemas.microsoft.com/win/2004/08/events/event"><System><EventID>{number}</EventID><TimeCreated SystemTime="{when}"/>'
            f'<Execution ProcessID="{pid}"/></System><EventData>{fields}</EventData></Event>')


class Traces(unittest.TestCase):
    # Os caminhos dos registros são do Windows, também quando o teste roda em outro sistema.
    HOME = PureWindowsPath("C:/bancada/auditoria/ligado")
    OWN = r"\Device\HarddiskVolume3\bancada\auditoria\ligado\AppData\Local\Enuncy"
    PROCESSES = {10: ("ditado", "enuncy.exe"), 11: ("controle", "audit_tests.exe"), 12: ("controle", "audit_tests.exe"), 13: ("ditado", "enuncy_whisper.exe")}
    LIVES = {pid: (0, 1 << 62) for pid in PROCESSES}

    def judge(self, lines, judge):
        with tempfile.TemporaryDirectory() as folder:
            path = Path(folder) / "registro.xml"
            path.write_text("\n".join(lines), encoding="utf-8")
            with contextlib.redirect_stdout(io.StringIO()):
                return judge(path)

    def network(self, *extra):
        control = dict(DestAddress="192.0.2.1", DestPort="443", Protocol="6", Direction="%%14593")
        return self.judge([event(5157, 4, ProcessID=pid, **control) for pid in (11, 12)] + list(extra), lambda path: audit.judge_network(path, self.PROCESSES))

    def test_network(self):
        self.assertTrue(self.network())
        for number in (5154, 5156, 5157, 5158):
            for pid in (10, 13):
                with self.subTest(number=number, pid=pid):
                    self.assertFalse(self.network(event(number, 4, ProcessID=pid, DestAddress="203.0.113.7", DestPort="443", Protocol="6", Direction="%%14593")))
        self.assertFalse(self.network(event(5156, 4, ProcessID=99, DestAddress="203.0.113.7")))
        self.assertFalse(self.network(event(1102, 4)))

    def written(self, target, pid=10, size=300, key="0x99"):
        return [event(12, pid, FileObject=key, FileName=target), event(16, pid, FileObject=key, IOSize=size, ByteOffset=0)]

    def files(self, off, *extra, saving=False):
        lines = [event(12, 13, FileObject="0x1", FileName=r"\Device\HarddiskVolume3\motor\modelo.bin")]
        for pid, moment in ((11, "antes"), (12, "depois")):
            lines += self.written(rf"\Device\HarddiskVolume3\bancada\controle-{moment}.bin", pid, audit.CONTROL_BYTES, hex(pid))
        lines += self.written(self.OWN + r"\editor.json.10.tmp") + list(extra)
        return self.judge(lines, lambda path: audit.judge_files(path, self.PROCESSES, self.LIVES, ["enuncy.exe", "enuncy_whisper.exe"], self.HOME, off, (), saving))

    def test_writes(self):
        kept = [line for name in (r"\historico\2026-12-28.10.tmp", r"\rascunhos.10.tmp", r"\recuperacao", r"\correcoes", r"\prazos", r"\dictionary.json") for line in self.written(self.OWN + name)]
        self.assertTrue(self.files(True))
        self.assertTrue(self.files(False, *kept))
        self.assertFalse(self.files(True, *kept))
        for target in (self.OWN + r"\registro.txt", self.OWN + r"\historico\ditado.txt", self.OWN + r"2\editor.json", r"\Device\HarddiskVolume3\bancada\auditoria\ligado\Documents\nota.txt",
                       r"\Device\HarddiskVolume3\Users\pessoa\AppData\Local\Enuncy\editor.json"):
            with self.subTest(target):
                self.assertFalse(self.files(False, *self.written(target)))
        # Na sessão, o arquivo que a pessoa manda salvar é o único fora da pasta, e só o programa o grava.
        chosen = r"\Device\HarddiskVolume3\bancada\auditoria\ligado\Documents\enuncy.json"
        self.assertTrue(self.files(False, *self.written(chosen), saving=True))
        self.assertFalse(self.files(False, *self.written(chosen, 13), saving=True))
        self.assertFalse(self.files(False, *self.written(chosen.replace("Documents", "Desktop")), saving=True))
        # Só o programa grava na pasta, nunca um auxiliar.
        self.assertFalse(self.files(False, *self.written(self.OWN + r"\editor.json", 13)))
        self.assertFalse(self.files(False, event(26, 10, FileObject="0x5", FileName=r"\Device\HarddiskVolume3\outra\coisa.txt")))

    @unittest.skipUnless(os.name == "nt", "o caminho é do Windows")
    def test_reused_number(self):
        """Páginas com o número de uma abertura antiga só passam se o arquivo daquele nome não mudou."""
        paths = []
        for age in (0, 400 * 86400):
            with tempfile.NamedTemporaryFile(dir=os.environ["TEMP"], delete=False) as made:
                paths.append(made.name)
            self.addCleanup(os.unlink, made.name)
            moment = calendar.timegm((2026, 12, 28, 12, 0, 0)) - age
            os.utime(made.name, (moment, moment))
        fresh, old = (path[2:] for path in paths)
        born = (calendar.timegm((2026, 12, 28, 11, 59, 0)) + 11644473600) * 10_000_000
        lives = {pid: (born, 1 << 62) for pid in self.PROCESSES}
        for target, size, flags, right in ((old, 4096, "393283", True), (old, 4096, "0", False), (old, 300, "393283", False), (fresh, 4096, "393283", False), (r"\nada\some.dll", 4096, "393283", False)):
            with self.subTest(target=target, size=size, flags=flags), mock.patch.object(self, "LIVES", lives):
                name = r"\Device\HarddiskVolume3" + target
                self.assertEqual(self.files(False, event(12, 10, FileObject="0x77", FileName=name), event(16, 10, FileObject="0x77", IOSize=size, ByteOffset=0, IOFlags=flags)), right)

    def test_save_window(self):
        base = self.OWN.rsplit("\\", 1)[0] + r"\Microsoft"
        made = [event(30, 10, FileObject=hex(90 + at), FileName=base + name) for at, name in enumerate(("", r"\Windows", r"\Windows\Caches", r"\Windows\Explorer"))]
        made += self.written(base + r"\Windows\Explorer\iconcache_16.db")
        self.assertTrue(self.files(False, *made, saving=True))
        # Só na parte em que a janela de salvar é usada, só o cache de ícones e só na conta da rodada.
        self.assertFalse(self.files(False, *made))
        for target in (base + r"\Windows\Explorer\ditado.db", base + r"\Windows\Recent\nota.lnk", r"\Device\HarddiskVolume3\Users\pessoa\AppData\Local\Microsoft\Windows\Explorer\iconcache_16.db"):
            with self.subTest(target):
                self.assertFalse(self.files(False, *made, *self.written(target), saving=True))
        # Uma pasta que existe não recebe páginas, mas um tamanho qualquer reprova.
        folder = r"\Device\HarddiskVolume3\bancada"
        self.assertFalse(self.files(True, *self.written(folder, size=audit.PAGE)))
        with mock.patch.object(audit.os.path, "isdir", lambda path: str(path).endswith(r"\bancada")):
            self.assertTrue(self.files(True, *self.written(folder, size=audit.PAGE)))
            self.assertFalse(self.files(True, *self.written(folder, size=300)))

    def test_driver_folders(self):
        base = self.OWN.rsplit("\\", 2)[0]
        probe = base + r"\Local\0000000000006370.nvph"
        made = [event(30, 10, FileObject=hex(90 + at), FileName=base + name) for at, name in enumerate((r"\locallow", r"\locallow\NVIDIA", r"\Local\NVIDIA"))]
        made += [event(30, 10, FileObject="0x99", FileName=probe), event(26, 10, FileObject="0x99", FileName=probe)]
        self.assertTrue(self.files(True, *made))
        # Um byte escrito, outro nome, outra pasta ou outro usuário já não são o driver sondando o cache.
        self.assertFalse(self.files(True, *made, *self.written(probe, size=1)))
        for target in (base + r"\Local\ditado.nvph", base + r"\Local\0000000000006370.nvph.txt", base + r"\Local\NVIDIA\texto.txt", base + r"\Roaming\NVIDIA",
                       r"\Device\HarddiskVolume3\Users\pessoa\AppData\Local\0000000000006370.nvph"):
            with self.subTest(target):
                self.assertFalse(self.files(True, *made, event(30, 10, FileObject="0x77", FileName=target)))


class Accounts(unittest.TestCase):
    def setUp(self):
        self.temporary = tempfile.TemporaryDirectory()
        self.addCleanup(self.temporary.cleanup)

    def finish(self, part, plant=None, seen=()):
        home = Path(self.temporary.name) / f"{part}{len(list(Path(self.temporary.name).iterdir()))}"
        folder = audit.account(home, part)
        folder.mkdir(exist_ok=True)
        if plant:
            plant(home, folder)
        vigil = audit.Vigil(folder, SAID, NAMES)
        vigil.look()
        vigil.look()
        vigil.seen |= set(seen)
        with contextlib.redirect_stdout(io.StringIO()):
            return audit.judge_end(part, folder, SAID, vigil)

    def test_accounts(self):
        session = ("history", "lessons", "dictionary")
        self.assertTrue(self.finish("desligado"))
        self.assertTrue(self.finish("antiga"))
        self.assertTrue(self.finish("sessao", seen=session))
        self.assertTrue(self.finish("sessao", lambda home, _: (home / "Documents/enuncy.json").write_text("{}"), session))
        # Uma sessão em que nada foi guardado não prova que Apagar tudo apagou.
        self.assertFalse(self.finish("sessao"))
        self.assertFalse(self.finish("ligado"))
        for part, name, data in (("desligado", "AppData/Local/Enuncy/historico/2026-12-28", sealed(SAID[0])), ("desligado", "Documents/nota.txt", b"x"),
                                 ("sessao", "Documents/enuncy.json", SAID[0].encode()), ("sessao", "Documents/enuncy.json", "Kauê".encode()),
                                 ("sessao", "AppData/Local/Enuncy/correcoes", sealed("Cauê")), ("sessao", "AppData/Local/Enuncy/dictionary.json", json.dumps(WORDS).encode()),
                                 ("desligado", "AppData/Local/D3DSCache/a", SAID[0].encode("utf-16-le"))):
            def plant(home, _):
                (home / name).parent.mkdir(parents=True, exist_ok=True)
                (home / name).write_bytes(data)
            with self.subTest(part=part, name=name):
                self.assertFalse(self.finish(part, plant, session if part == "sessao" else ()))

    def test_numbers_before_the_key(self):
        """statistics.json só pode existir depois de a chave das estatísticas aparecer ligada."""
        for on in (False, True):
            folder = audit.account(Path(self.temporary.name) / str(on), "numeros")
            vigil = audit.Vigil(folder, SAID, NAMES)
            if on:
                kept = json.loads((folder / "settings.json").read_text(encoding="utf-8"))
                (folder / "settings.json").write_text(json.dumps({**kept, "statistics": True}), encoding="utf-8")
                vigil.look()
            (folder / "statistics.json").write_text(json.dumps(NUMBERS), encoding="utf-8")
            vigil.look()
            vigil.look()
            with self.subTest(on=on):
                self.assertEqual(bool(vigil.faults), not on)

    def test_copied_account(self):
        """Uma cópia de uma conta antiga passa se as escolhas ficam, e reprova se uma muda ou se aparecem números."""
        source = Path(self.temporary.name) / "origem"
        old = source / "AppData/Local/Enuncy"
        old.mkdir(parents=True)
        for name, value in CHOICES.items():
            (old / name).write_text(json.dumps(value), encoding="utf-8")
        for at, (name, value, good) in enumerate(((None, None, True), ("settings.json", {**SETTINGS, "statistics": False}, True), ("settings.json", {**SETTINGS, "review": "rules"}, False),
                                                  ("editor.json", {**LOOK, "theme": "light"}, False), ("statistics.json", NUMBERS, False))):
            folder = audit.account(Path(self.temporary.name) / f"copia{at}", f"copia {at}", source=source)
            if name:
                (folder / name).write_text(json.dumps(value), encoding="utf-8")
            with self.subTest(name=name, good=good), contextlib.redirect_stdout(io.StringIO()):
                self.assertEqual(audit.judge_end(f"copia {at}", folder, SAID, audit.Vigil(folder, SAID, NAMES), source=source), good)
        self.assertEqual(json.loads((old / "settings.json").read_text(encoding="utf-8")), SETTINGS)


class Session(unittest.TestCase):
    # O campo e o arquivo a cada passo de accept_figures.txt, com o motor escrevendo cada frase como ela é.
    RIGHT = [(0, None), (8, None), (0, None), (8, (8, 1)), (0, (8, 1)), (0, (8, 1)), (0, (8, 1)), (8, (16, 2)), (38, (54, 3)),
             (0, (54, 3)), (0, (54, 3)), (0, (54, 3)), (0, None), (8, (8, 1)), (0, None), (8, (8, 1))]

    def told(self, rows):
        return "".join(f"conta {at}: no campo {field}, statistics.json: {'não existe' if kept is None else f'palavras {kept[0]}, ditados {kept[1]}'}\r\nresposta {at} (campo): entrou certo\r\n"
                       for at, (field, kept) in enumerate(rows, 1))

    def test_right(self):
        rows = audit.tallied(self.told(self.RIGHT))
        self.assertEqual(rows, self.RIGHT)
        self.assertEqual(audit.judge_tally(rows), [])
        # O aviso de antes do primeiro passo repete o número dele.
        first = "conta 1: no campo 0, statistics.json: não existe\r\nresposta 1 (continuar): funcionou\r\n"
        self.assertEqual(audit.tallied(first + self.told(self.RIGHT)), self.RIGHT)
        again = [(0, None), (0, None), (8, (8, 1)), (0, (8, 1)), (0, (8, 1)), (8, (16, 2))]
        self.assertEqual(audit.judge_tally(again, audit.AGAIN), [])
        self.assertEqual(len((audit.ROOT / "tests/accept_figures_again.txt").read_text(encoding="utf-8").splitlines()), len(audit.AGAIN))
        # Desfazer que não tira da conta, e reabrir que perde palavras.
        self.assertTrue(audit.judge_tally([*again[:3], (0, (16, 2)), *again[4:]], audit.AGAIN))
        self.assertTrue(audit.judge_tally([*again[:5], (5, (16, 2))], audit.AGAIN))

    def test_steps(self):
        """Uma linha de STEPS por passo do roteiro, e as frases com as palavras que a conta de cima diz."""
        lines = (audit.ROOT / "tests/accept_figures.txt").read_text(encoding="utf-8").splitlines()
        self.assertEqual(len(lines), len(audit.STEPS))
        for line, (field, _) in zip(lines, self.RIGHT):
            kind, _, text = line.split("\t")
            said = [len(phrase.split()) for phrase in re.findall(r"> ([^¶]+)", text)]
            # Reabrir não tem frase, e a de desfazer sai do campo.
            if said and kind == "campo":
                self.assertEqual(said, [field])

    def test_wrong(self):
        for at, row in ((1, (8, (8, 1))), (3, (8, (9, 1))), (6, (0, (16, 2))), (7, (8, (24, 3))), (7, (0, (8, 1))), (12, (0, (54, 3))), (13, (8, (62, 4))), (14, (0, (0, 0))), (15, (8, None))):
            rows = [*self.RIGHT]
            rows[at] = row
            with self.subTest(step=at + 1, row=row):
                self.assertTrue(audit.judge_tally(rows))
        self.assertTrue(audit.judge_tally(self.RIGHT[:-1]))


if __name__ == "__main__":
    unittest.main()
