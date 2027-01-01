"""O instalador de verdade, com programa e motores inventados, em pastas próprias e sem administrador. Nada aparece na tela.

Precisa de ENUNCY_BUILD, a pasta da compilação, e de ENUNCY_INNO, o ISCC.exe.
Uso: python -B tests/test_instalar.py --make && python -B tests/test_instalar.py
"""
import ctypes
import hashlib
import json
import os
import shutil
import subprocess
import sys
import tempfile
import time
import unittest
import uuid
import winreg
from ctypes import wintypes
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
BUILD = Path(os.environ["ENUNCY_BUILD"])
MADE = BUILD / "instalar"
OLD, NEW = "1.0.0", "1.1.0"
ENGINES = {"fala": {"cuda/motor.dll": b"motor" * 900, "modelo.bin": b"modelo" * 1000},
           "revisor": {"cuda/motor.dll": b"outro" * 900, "revisor.gguf": b"revisor" * 1200}}
UNINSTALL = r"Software\Microsoft\Windows\CurrentVersion\Uninstall"
SILENT = ["/VERYSILENT", "/SUPPRESSMSGBOXES", "/NORESTART"]
# Um arquivo de cada tipo que o programa conhece, com conteúdo inventado.
DATA = {name: f"conteúdo de {name}".encode() * 9 for name in (
    "settings.json", "settings.v2.json", "editor.json", "profiles.json", "commands.json", "dictionary.json", "statistics.json", "importacao",
    "historico/2026-12-28", "historico/2026-12-29-2", "rascunhos", "rascunhos-2", "recuperacao", "correcoes", "prazos",
    "settings.123.tmp", "statistics.json.4567.tmp", "historico/2026-12-29.88.tmp")}
# O que a pessoa pode ter posto na mesma pasta.
HERS = {"minhas notas.txt": b"da pessoa", "rascunhos.bak": b"da pessoa", "historico/foto.png": b"da pessoa", "outra pasta/settings.json": b"da pessoa"}


def make():
    """Dois instaladores, um de cada versão."""
    shutil.rmtree(MADE, True)
    MADE.mkdir(parents=True)
    table = {engine: [{"nome": name, "bytes": len(data), "sha256": hashlib.sha256(data).hexdigest()} for name, data in files.items()] for engine, files in ENGINES.items()}
    (MADE / "motores.json").write_text(json.dumps(table), encoding="utf-8")
    for version in (OLD, NEW):
        package = MADE / f"pacote-{version}"
        package.mkdir()
        shutil.copyfile(BUILD / f"installed_{version.replace('.', '_')}.exe", package / "enuncy.exe")
        (package / "auxiliar.dll").write_bytes(version.encode() * 800)
        (package / "igual.dll").write_bytes(b"igual" * 800)
        shutil.copyfile(ROOT / "LICENSE", package / "LICENSE.txt")
        shutil.copyfile(ROOT / "AVISOS.txt", package / "AVISOS.txt")
        subprocess.run(["cmake", f"-DINNO={os.environ['ENUNCY_INNO']}", f"-DPACKAGE={package.as_posix()}", f"-DROOT={ROOT.as_posix()}", f"-DENGINES={(MADE / 'motores.json').as_posix()}",
                        f"-DTO={MADE.as_posix()}", f"-DVERSION={version}", "-DTESTING=1", "-P", str(ROOT / "scripts/instalador/montar.cmake")], check=True, timeout=120)
        # sha256sum -c, fora do Windows, só aceita a linha terminada em \n.
        setup = MADE / f"Enuncy-{version}-instalador.exe"
        assert (MADE / f"{setup.name}.sha256").read_bytes() == f"{hashlib.sha256(setup.read_bytes()).hexdigest()}  {setup.name}\n".encode()


def contents(folder):
    """Cada arquivo com os bytes, a data e a identidade no disco. Um atalho não é seguido."""
    found = {}
    for place, folders, files in os.walk(folder):
        folders[:] = [name for name in folders if not os.path.isjunction(os.path.join(place, name))]
        for name in files:
            path = Path(place) / name
            facts = path.stat()
            found[path.relative_to(folder).as_posix()] = (path.read_bytes(), facts.st_mtime_ns, facts.st_ino)
    return found


def write(folder, files):
    for name, data in files.items():
        path = folder / name
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_bytes(data)


def eventually(check, seconds=20):
    end = time.monotonic() + seconds
    while not check():
        if time.monotonic() > end:
            return False
        time.sleep(0.02)
    return True


class Install(unittest.TestCase):
    def setUp(self):
        self.case = uuid.uuid4().hex[:12]
        # Com espaço e acento, como em uma conta chamada José da Silva.
        # No GitHub a pasta temporária vem encurtada, RUNNER~1, e o Windows diz o caminho inteiro do programa aberto.
        self.root = Path(tempfile.mkdtemp(prefix="Enuncy José da Silva ")).resolve()
        self.addCleanup(shutil.rmtree, self.root, True)
        self.app, self.menu, self.data, self.source = (self.root / name for name in ("Arquivos de Programas/Enuncy", "Menu Iniciar", "Dados/Enuncy", "Baixados"))
        self.menu.mkdir()
        self.source.mkdir()
        self.run = rf"Software\Enuncy H3 {self.case}"
        winreg.CreateKey(winreg.HKEY_CURRENT_USER, self.run).Close()
        self.addCleanup(self.forget, self.run)
        self.addCleanup(self.forget, rf"{UNINSTALL}\Enuncy.Teste.{self.case}_is1")
        # O instalador que cai deixa a cópia temporária dele. Aqui ela some com a pasta do teste.
        self.temporary = self.root / "Temporários"
        self.temporary.mkdir()
        self.environment = os.environ | {"TEMP": str(self.temporary), "TMP": str(self.temporary)} | {"ENUNCY_INSTALLED_DATA": str(self.data), "ENUNCY_INSTALLED_NAME": rf"Local\Enuncy.H3.{self.case}"}
        self.opened = []
        self.addCleanup(self.close_all)
        self.logs = 0

    def forget(self, key):
        try:
            winreg.DeleteKey(winreg.HKEY_CURRENT_USER, key)
        except FileNotFoundError:
            pass

    def listed(self):
        try:
            winreg.OpenKey(winreg.HKEY_CURRENT_USER, rf"{UNINSTALL}\Enuncy.Teste.{self.case}_is1").Close()
            return True
        except FileNotFoundError:
            return False

    def startup(self, value=None):
        with winreg.OpenKey(winreg.HKEY_CURRENT_USER, self.run, 0, winreg.KEY_ALL_ACCESS) as key:
            if value is not None:
                winreg.SetValueEx(key, "Enuncy", 0, winreg.REG_SZ, value)
            try:
                return winreg.QueryValueEx(key, "Enuncy")[0]
            except FileNotFoundError:
                return None

    def bring(self, *engines):
        """A pasta motores ao lado do instalador."""
        shutil.rmtree(self.source / "motores", True)
        for engine in engines:
            write(self.source / "motores" / engine, ENGINES[engine])

    def log(self):
        self.logs += 1
        return self.root / f"registro {self.logs}.txt"

    def install(self, version, *extra, code=0):
        setup = self.source / f"Enuncy-{version}-instalador.exe"
        if not setup.exists():
            shutil.copyfile(MADE / setup.name, setup)
        log = self.log()
        done = subprocess.run([str(setup), *SILENT, f"/LOG={log}", f"/CASE={self.case}", f"/DIR={self.app}", f"/MENU={self.menu}", *extra],
                              env=self.environment, stdin=subprocess.DEVNULL, timeout=90)
        said = log.read_text(encoding="utf-8-sig", errors="replace") if log.exists() else ""
        if code is None:
            self.assertNotEqual(done.returncode, 0, said)
        else:
            self.assertEqual(done.returncode, code, said)
        return said

    def remove(self, *extra, silent=True):
        """O desinstalador continua em uma cópia dele. O registro termina quando ela termina."""
        log = self.log()
        subprocess.run([str(self.app / "unins000.exe"), *(SILENT if silent else []), f"/LOG={log}", f"/RUN={self.run}", *extra],
                       env=self.environment, stdin=subprocess.DEVNULL, timeout=90)
        self.assertTrue(eventually(lambda: log.exists() and "Log closed." in log.read_text(encoding="utf-8-sig", errors="replace"), 60))
        return log.read_text(encoding="utf-8-sig", errors="replace")

    def open(self, state, program=None):
        child = subprocess.Popen([str(program or self.app / "enuncy.exe"), "--open", state], env=self.environment)
        self.opened.append(child)
        user = ctypes.WinDLL("user32")
        user.FindWindowExW.restype = wintypes.HWND
        user.FindWindowExW.argtypes = [wintypes.HWND, wintypes.HWND, wintypes.LPCWSTR, wintypes.LPCWSTR]

        def ready():
            window, owner = None, wintypes.DWORD()
            while window := user.FindWindowExW(None, window, "Enuncy.Host", None):
                user.GetWindowThreadProcessId(wintypes.HWND(window), ctypes.byref(owner))
                if owner.value == child.pid:
                    return True
            return False
        self.assertTrue(eventually(ready))
        return child

    def close_all(self):
        for child in self.opened:
            child.kill()
            child.wait()

    def expected(self, version, *engines):
        wanted = {path.name: path.read_bytes() for path in (MADE / f"pacote-{version}").iterdir()}
        for engine in engines:
            wanted |= {f"motores/{engine}/{name}": data for name, data in ENGINES[engine].items()}
            wanted[f"motores/licencas/{engine}.txt"] = (ROOT / f"scripts/motores/{engine}.txt").read_bytes()
        return wanted

    def check_installed(self, version, *engines):
        """Só o que é do produto, e os dois arquivos do desinstalador."""
        found = {name: facts[0] for name, facts in contents(self.app).items()}
        self.assertEqual({name for name in found if name.startswith("unins")}, {"unins000.exe", "unins000.dat"})
        self.assertEqual({name: data for name, data in found.items() if not name.startswith("unins")}, self.expected(version, *engines))
        self.assertEqual([path.name for path in self.menu.iterdir()], ["Enuncy.lnk"])
        if self.app.is_relative_to(self.root):
            self.assertIn("Arquivos de Programas\\Enuncy\\enuncy.exe".encode("utf-16-le"), (self.menu / "Enuncy.lnk").read_bytes())
        self.assertTrue(self.listed())

    def check_gone(self):
        self.assertFalse(self.app.exists(), contents(self.app).keys())
        self.assertEqual(list(self.menu.iterdir()), [])
        self.assertFalse(self.listed())

    def person(self):
        write(self.data, DATA | HERS)
        return contents(self.data)

    # ---------- instalar ----------

    def test_fresh(self):
        self.bring("fala", "revisor")
        self.install(OLD)
        self.check_installed(OLD, "fala", "revisor")
        # Instalar não cria nada na conta da pessoa.
        self.assertFalse(self.data.exists())
        self.assertIsNone(self.startup())
        self.assertEqual({path.name for path in self.source.iterdir()}, {"motores", f"Enuncy-{OLD}-instalador.exe"})
        self.remove()
        self.check_gone()

    def test_engines_absent(self):
        self.install(OLD)
        self.check_installed(OLD)
        self.bring("fala")
        self.install(OLD)
        self.check_installed(OLD, "fala")
        # Atualizar só o programa não tira o motor que já estava lá.
        self.bring()
        self.install(NEW)
        self.check_installed(NEW, "fala")

    def test_kept(self):
        self.bring("fala", "revisor")
        self.install(OLD)
        own = f'"{self.app / "enuncy.exe"}"'
        self.startup(own)
        before = self.person()
        self.install(OLD)
        self.assertEqual(contents(self.data), before)
        self.install(NEW)
        self.check_installed(NEW, "fala", "revisor")
        self.assertEqual(contents(self.data), before)
        self.assertEqual(self.startup(), own)

    def test_older(self):
        self.bring("fala")
        self.install(NEW)
        before, data = contents(self.app), self.person()
        said = self.install(OLD, code=None)
        self.assertIn("a 1.1.0. Esta é a 1.0.0.", said)
        self.assertEqual(contents(self.app), before)
        self.assertEqual(contents(self.data), data)

    def test_compared(self):
        self.bring("fala", "revisor")
        self.install(OLD)
        model = self.app / "motores/fala/modelo.bin"
        before = contents(self.app)
        # O mesmo tamanho, com outro conteúdo.
        model.write_bytes(b"x" + model.read_bytes()[1:])
        self.install(NEW)
        self.check_installed(NEW, "fala", "revisor")
        after = contents(self.app)
        for engine, files in ENGINES.items():
            for name in files:
                path = f"motores/{engine}/{name}"
                self.assertEqual(after[path] == before[path], path != "motores/fala/modelo.bin", path)

    # ---------- o programa aberto ----------

    def test_busy(self):
        self.install(OLD)
        other = self.root / "Outra cópia/enuncy.exe"
        other.parent.mkdir()
        shutil.copyfile(self.app / "enuncy.exe", other)
        elsewhere = self.open("texto", other)
        before, data = contents(self.app), self.person()
        for state, reason in (("texto", "O Enuncy está em uso"), ("mudo", "O Enuncy está aberto e não respondeu")):
            child = self.open(state)
            self.assertIn(reason, self.install(NEW, code=None))
            self.assertIsNone(child.poll())
            self.assertEqual(contents(self.app), before)
            child.kill()
            child.wait()
        # Sem texto, ele fecha sozinho.
        child = self.open("vazio")
        self.install(NEW)
        self.assertEqual(child.wait(10), 0)
        self.check_installed(NEW)
        self.assertEqual(contents(self.data), data)
        # A cópia de outra pasta não foi incomodada.
        self.assertIsNone(elsewhere.poll())

    # ---------- o que dá errado ----------

    def test_bad_engine(self):
        self.install(OLD)
        before, data = contents(self.app), self.person()
        path = self.source / "motores/fala/modelo.bin"
        self.bring("fala")
        path.unlink()
        self.assertIn("Falta um arquivo", self.install(NEW, code=None))
        self.assertEqual(contents(self.app), before)
        self.bring("fala")
        path.write_bytes(b"curto")
        self.assertIn("não é o esperado", self.install(NEW, code=None))
        self.assertEqual(contents(self.app), before)
        # O tamanho certo com outro conteúdo só aparece na cópia. O arquivo não ganha o nome, e o programa antigo continua inteiro.
        self.bring("fala")
        path.write_bytes(b"x" + path.read_bytes()[1:])
        self.install(NEW, code=None)
        self.assertFalse((self.app / "motores/fala/modelo.bin").exists())
        for name, facts in before.items():
            if not name.startswith("unins"):
                self.assertEqual(contents(self.app)[name], facts, name)
        self.bring("fala")
        self.install(NEW)
        self.check_installed(NEW, "fala")
        self.assertEqual(contents(self.data), data)

    def points(self):
        engines = [f"motores\\{engine}\\{name}".replace("/", "\\") for engine, files in ENGINES.items() for name in files]
        return ["antes", *engines, "AVISOS.txt", "LICENSE.txt", "auxiliar.dll", "igual.dll", "enuncy.exe", "depois"]

    def test_stop_fresh(self):
        self.bring("fala", "revisor")
        data = self.person()
        for point in self.points():
            with self.subTest(point):
                self.install(OLD, f"/STOP={point}", code=77)
                self.assertEqual(contents(self.data), data)
                self.install(OLD)
                self.check_installed(OLD, "fala", "revisor")
                self.remove()
                self.check_gone()
                self.assertEqual(contents(self.data), data)

    def test_stop_update(self):
        self.bring("fala", "revisor")
        data = self.person()
        programs = {version: (MADE / f"pacote-{version}/enuncy.exe").read_bytes() for version in (OLD, NEW)}
        for point in self.points():
            with self.subTest(point):
                self.bring()
                self.install(OLD)
                self.bring("fala", "revisor")
                self.install(NEW, f"/STOP={point}", code=77)
                self.assertEqual(contents(self.data), data)
                # O programa é o antigo ou o novo, nunca um pedaço.
                self.assertEqual((self.app / "enuncy.exe").read_bytes(), programs[NEW if point in ("enuncy.exe", "depois") else OLD])
                self.install(NEW)
                self.check_installed(NEW, "fala", "revisor")
                self.remove()
                self.check_gone()
                self.assertEqual(contents(self.data), data)

    def test_grabbed(self):
        """Outro programa segura um arquivo, antes da conferência e no meio da cópia."""
        self.bring("fala")
        self.install(OLD)
        data = self.person()
        model = self.app / "motores/fala/modelo.bin"
        model.write_bytes(b"x" + model.read_bytes()[1:])
        before = contents(self.app)
        with open(self.app / "auxiliar.dll", "rb"):
            self.assertIn("em uso", self.install(NEW, code=None))
            self.assertEqual(contents(self.app), before)
        for name in (r"motores\fala\modelo.bin", "auxiliar.dll", "enuncy.exe"):
            with self.subTest(name):
                self.install(NEW, f"/GRAB={name}", code=None)
                self.assertEqual((self.app / name).read_bytes(), before[name.replace("\\", "/")][0])
                self.assertEqual(contents(self.data), data)
                self.install(NEW)
                self.check_installed(NEW, "fala")
                self.remove()
                self.check_gone()
                self.install(OLD)
                model.write_bytes(b"x" + model.read_bytes()[1:])

    @unittest.skipUnless("ENUNCY_SMALL_DISK" in os.environ, "precisa de um disco pequeno só para isto, criado por um administrador")
    def test_full(self):
        """O disco enche antes da conferência e em pontos diferentes da cópia. ENUNCY_SMALL_DISK é a raiz dele, vazia."""
        disk = Path(os.environ["ENUNCY_SMALL_DISK"])
        self.app, filler = disk / "Enuncy ação", disk / "cheio.bin"
        self.addCleanup(shutil.rmtree, self.app, True)
        self.addCleanup(filler.unlink, True)
        self.bring("fala")
        self.install(OLD)
        data, before = self.person(), contents(self.app)
        with open(filler, "wb") as file:
            file.truncate(shutil.disk_usage(disk).free - (4 << 20))
        self.assertIn("Falta espaço", self.install(NEW, code=None))
        self.assertEqual(contents(self.app), before)
        filler.unlink()
        self.bring("fala", "revisor")
        failed = 0
        for left in (0, 600, 7740, 7760, 7780, 7800, 7850, 7900):
            with self.subTest(left):
                program = self.expected(OLD)["enuncy.exe"]
                try:
                    self.install(NEW, f"/FILL={left}")
                    program = self.expected(NEW)["enuncy.exe"]
                except AssertionError:
                    failed += 1
                self.assertEqual((self.app / "enuncy.exe").read_bytes(), program)
                self.assertEqual(contents(self.data), data)
                filler.unlink()
                self.install(NEW)
                self.check_installed(NEW, "fala", "revisor")
                self.remove()
                self.assertEqual(contents(self.data), data)
                self.bring("fala")
                self.install(OLD)
                self.bring("fala", "revisor")
        print(f"{failed} de 8 instalações pararam por falta de espaço")
        self.assertGreater(failed, 3)

    # ---------- remover ----------

    def test_remove_keep(self):
        self.bring("fala", "revisor")
        self.install(OLD)
        data = self.person()
        self.startup(f'"{self.app / "enuncy.exe"}"')
        child = self.open("vazio")
        self.remove()
        self.assertEqual(child.wait(10), 0)
        self.check_gone()
        self.assertIsNone(self.startup())
        self.assertEqual(contents(self.data), data)
        # Instalado de novo, encontra tudo. Um arquivo da pessoa na pasta do programa também fica.
        self.install(NEW)
        write(self.app, {"meu.txt": b"da pessoa"})
        self.remove()
        self.assertEqual({name: facts[0] for name, facts in contents(self.app).items()}, {"meu.txt": b"da pessoa"})
        self.assertEqual(contents(self.data), data)

    def test_remove_erase(self):
        self.install(OLD)
        data = self.person()
        self.remove("/DATA=erase")
        self.check_gone()
        self.assertEqual(contents(self.data), {name: facts for name, facts in data.items() if name in HERS})
        # Sem nada da pessoa, a pasta também sai.
        shutil.rmtree(self.data)
        write(self.data, DATA)
        self.install(OLD)
        self.remove("/DATA=erase")
        self.check_gone()
        self.assertFalse(self.data.exists())

    def test_remove_links(self):
        """Um atalho leva a uma pasta de fora, com nomes que o programa conhece. Nada de lá sai."""
        outside = self.root / "De outro"
        write(outside, DATA)
        write(outside, {name.split("/")[1]: data for name, data in DATA.items() if "/" in name})
        before = contents(outside)

        def junction(link):
            link.parent.mkdir(parents=True, exist_ok=True)
            subprocess.run(["cmd", "/c", "mklink", "/J", str(link), str(outside)], check=True, capture_output=True)
        self.install(OLD)
        junction(self.data)
        self.assertIn("Dados: 1", self.remove("/DATA=erase"))
        self.check_gone()
        self.assertEqual(contents(outside), before)
        os.rmdir(self.data)
        self.install(OLD)
        junction(self.data / "historico")
        write(self.data, {"settings.json": b"{}"})
        self.assertIn("Dados: 1", self.remove("/DATA=erase"))
        self.check_gone()
        self.assertEqual(contents(outside), before)
        self.assertFalse((self.data / "settings.json").exists())
        os.rmdir(self.data / "historico")

    def test_remove_other(self):
        """O início com o Windows de outra cópia, ou escrito de outro jeito, não é deste programa."""
        for value in (f'"{self.root / "Outra cópia/enuncy.exe"}"', f'"{self.app / "enuncy.exe"}" --local C:\\motor', str(self.app / "enuncy.exe")):
            with self.subTest(value):
                self.install(OLD)
                self.startup(value)
                self.remove()
                self.check_gone()
                self.assertEqual(self.startup(), value)

    def test_remove_busy(self):
        self.install(OLD)
        own = f'"{self.app / "enuncy.exe"}"'
        self.startup(own)
        before, data = contents(self.app), self.person()
        child = self.open("texto")
        self.assertIn("está em uso", self.remove("/DATA=erase"))
        self.assertIsNone(child.poll())
        self.assertEqual(contents(self.app), before)
        self.assertEqual(contents(self.data), data)
        self.assertEqual(self.startup(), own)
        child.kill()
        child.wait()
        # Outra cópia aberta usa os mesmos dados. O programa sai, e eles ficam.
        other = self.root / "Outra cópia/enuncy.exe"
        other.parent.mkdir()
        shutil.copyfile(self.app / "enuncy.exe", other)
        elsewhere = self.open("texto", other)
        self.assertIn("Dados: 4", self.remove("/DATA=erase"))
        self.check_gone()
        self.assertEqual(contents(self.data), data)
        self.assertIsNone(elsewhere.poll())

    def test_ask(self):
        """A pergunta de verdade, em uma área de trabalho própria: Manter já vem marcado, e só Apagar apaga."""
        if "ENUNCY_ASIDE" not in os.environ:
            self.assertEqual(aside([sys.executable, "-B", __file__, "Install.test_ask"]), 0)
            return
        for choice, press in (("manter", 1), ("cancelar", 2), ("apagar", 1)):
            with self.subTest(choice):
                self.install(OLD)
                before, data = contents(self.app), self.person()
                log = self.log()
                asking = subprocess.Popen([str(self.app / "unins000.exe"), f"/LOG={log}", f"/RUN={self.run}"], env=self.environment)
                # Se algo falhar, a janela não fica para trás. A segunda parte dele é filha da primeira.
                self.addCleanup(lambda process=asking: process.poll() is None and subprocess.run(["taskkill", "/F", "/T", "/PID", str(process.pid)], capture_output=True))
                form = answer_until("Remover o Enuncy")
                self.assertTrue(form, [(window, children(window[0])) for window in windows()])
                radios = {text: child for child, name, text in children(form) if "RadioButton" in name}
                self.assertEqual(set(radios), {"&Manter", "&Apagar"})
                user = ctypes.WinDLL("user32")
                self.assertEqual([user.SendMessageW(wintypes.HWND(radios[name]), 0xF0, 0, 0) for name in ("&Manter", "&Apagar")], [1, 0])
                if choice == "apagar":
                    user.SendMessageW(wintypes.HWND(radios["&Apagar"]), 0xF5, 0, 0)
                wanted = "&Remover" if press == 1 else "Cancelar"
                button = next(child for child, _, text in children(form) if text == wanted)
                user.PostMessageW(wintypes.HWND(button), 0xF5, 0, 0)
                finished = lambda: log.exists() and "Log closed." in log.read_text(encoding="utf-8-sig", errors="replace")  # noqa: E731
                self.assertTrue(eventually(lambda: finished() or bool(dismiss()) and False, 60))
                if choice == "cancelar":
                    self.assertEqual(contents(self.app), before)
                else:
                    self.check_gone()
                self.assertEqual(contents(self.data), {name: facts for name, facts in data.items() if choice != "apagar" or name in HERS})


# ---------- janelas de test_ask ----------

def windows(parent=None):
    user, found = ctypes.WinDLL("user32"), []
    kind = ctypes.WINFUNCTYPE(wintypes.BOOL, wintypes.HWND, wintypes.LPARAM)

    def add(window, _):
        name, text = ctypes.create_unicode_buffer(128), ctypes.create_unicode_buffer(512)
        user.GetClassNameW(wintypes.HWND(window), name, 128)
        user.GetWindowTextW(wintypes.HWND(window), text, 512)
        if parent or user.IsWindowVisible(wintypes.HWND(window)):
            found.append((window, name.value, text.value))
        return True
    call = kind(add)
    if parent:
        user.EnumChildWindows(wintypes.HWND(parent), call, 0)
    else:
        user.EnumWindows(call, 0)
    return found


def children(window):
    return windows(window)


def dismiss():
    """Responde Sim ou OK às caixas do desinstalador, que não são a da pergunta.

    No tema escuro, o Inno desenha a própria caixa. No claro, usa a do Windows, com os botões no idioma dele.
    """
    user = ctypes.WinDLL("user32")
    for window, name, _ in windows():
        if name in ("TTaskDialogForm", "#32770"):
            for button, _, text in children(window):
                if text.replace("&", "") in ("Sim", "Yes", "OK"):
                    user.PostMessageW(wintypes.HWND(button), 0xF5, 0, 0)


def answer_until(title):
    found = []

    def look():
        found[:] = [window for window, name, text in windows() if text == title and name == "TSetupForm"]
        return found or (dismiss() and False)
    return found[0] if eventually(look, 30) else None


def aside(command):
    """Roda o comando em outra área de trabalho. Nada aparece na tela em uso."""
    user, kernel = ctypes.WinDLL("user32", use_last_error=True), ctypes.WinDLL("kernel32", use_last_error=True)

    class Start(ctypes.Structure):
        _fields_ = [("cb", wintypes.DWORD), ("reserved", wintypes.LPWSTR), ("desktop", wintypes.LPWSTR), ("title", wintypes.LPWSTR), ("numbers", wintypes.DWORD * 8),
                    ("show", wintypes.WORD), ("size", wintypes.WORD), ("more", ctypes.c_void_p), ("handles", wintypes.HANDLE * 3)]

    class Made(ctypes.Structure):
        _fields_ = [("process", wintypes.HANDLE), ("thread", wintypes.HANDLE), ("pid", wintypes.DWORD), ("tid", wintypes.DWORD)]
    user.CreateDesktopW.restype = wintypes.HANDLE
    name = f"Enuncy.H3.{os.getpid()}"
    desktop = user.CreateDesktopW(name, None, None, 0, 0x10000000, None)
    if not desktop:
        raise ctypes.WinError(ctypes.get_last_error())
    start, made, code = Start(), Made(), wintypes.DWORD(99)
    start.cb, start.desktop = ctypes.sizeof(Start), "WinSta0\\" + name
    os.environ["ENUNCY_ASIDE"] = "1"
    if not kernel.CreateProcessW(None, ctypes.create_unicode_buffer(subprocess.list2cmdline(command)), None, None, True, 0, None, None, ctypes.byref(start), ctypes.byref(made)):
        raise ctypes.WinError(ctypes.get_last_error())
    kernel.WaitForSingleObject(wintypes.HANDLE(made.process), 150000)
    kernel.GetExitCodeProcess(wintypes.HANDLE(made.process), ctypes.byref(code))
    return code.value


if __name__ == "__main__":
    if sys.argv[1:] == ["--make"]:
        make()
    else:
        unittest.main()
