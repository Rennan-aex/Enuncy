"""Procura testes que só passam em um computador rápido.

Copia o código para out/build/slow, põe paradas curtas nos pontos em que o CI costuma demorar, compila em Release e roda
os testes uma vez com cada parada. Um teste que cai aqui depende do tempo e pode falhar no CI. O código do projeto não muda.

Use no terminal x64 do Visual Studio, na raiz: python scripts/slow_tests.py [argumentos do ctest, como -L "^F5$"]
"""
import os
import re
import shutil
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
COPY = ROOT / "out/build/slow"
HEADER = """#pragma once
#include <chrono>
#include <cstdlib>
#include <thread>
#pragma warning(disable : 4996)
inline void slow(const char* point) {
    if (const char* ms = std::getenv(point)) std::this_thread::sleep_for(std::chrono::milliseconds(std::atoi(ms)));
}
"""
# Ponto, milissegundos, arquivo, trecho de referência e o que entra no lugar dele.
POINTS = [
    ("SLOW_OPEN", 300, "tests/fake_source.hpp", "        ++device_.opens;", '        slow("SLOW_OPEN"); ++device_.opens;'),
    ("SLOW_CLOSE", 300, "tests/fake_source.hpp", "        open_ = false;\n        ++device_.closes;",
     '        slow("SLOW_CLOSE"); open_ = false;\n        ++device_.closes;'),
    ("SLOW_COUNT", 300, "src/worker.cpp", "        observe(process.value);", '        slow("SLOW_COUNT"); observe(process.value);'),
    ("SLOW_START", 300, "src/helper.cpp", "int main() {", 'int main() {\n    slow("SLOW_START");'),
    ("SLOW_EXIT", 300, "src/helper.cpp", '    slow("SLOW_START");',
     '    slow("SLOW_START"); struct Exit { ~Exit() { slow("SLOW_EXIT"); } } leaving;'),
    ("SLOW_TITLE", 60, "tests/opened.hpp", "    if (window) editor = window;", '    if (window) editor = window;\n    slow("SLOW_TITLE");'),
    # O auxiliar seguinte abre logo depois de uma frase. O teste não pode tomá-lo por um processo inesperado.
    ("SLOW_NEXT", 100, "src/resources.cpp", "            // O anterior libera a memória antes da consulta.", '            slow("SLOW_NEXT");'),
    # A janela dos painéis já está à vista, mas ainda não responde a quem lê a tela.
    ("SLOW_PAINT", 2500, "src/panel_window.cpp", "        ShowWindow(window_, SW_SHOWNORMAL);",
     '        ShowWindow(window_, SW_SHOWNORMAL); slow("SLOW_PAINT");'),
    # A mudança de um destino é gravada dentro do pedido da automação. O teste não pode desistir antes.
    ("SLOW_KEEP", 2500, "src/settings.cpp", "    const auto data = encode(*kept);", '    slow("SLOW_KEEP"); const auto data = encode(*kept);'),
    # Uma mudança no dicionário também é gravada dentro do pedido da automação.
    ("SLOW_WORDS", 2500, "src/word_file.cpp", "    auto text = encode_words(words);", '    slow("SLOW_WORDS"); auto text = encode_words(words);'),
    # A importação grava tudo dentro do pedido da automação.
    ("SLOW_CARRY", 2500, "src/transfer.cpp", "    bool whole = true;\n    for (const auto& [id, data] : files) {",
     '    slow("SLOW_CARRY"); bool whole = true;\n    for (const auto& [id, data] : files) {'),
    # settings.json não pode ser lido enquanto é trocado. O teste não pode tomar o padrão pelo que está lá.
    ("SLOW_SWAP", 120, "src/settings.cpp", "    bool changed = false;\n    if (ok && next.startup",
     '    const auto held = std::getenv("SLOW_SWAP") ? CreateFileW(path.c_str(), GENERIC_READ, 0, nullptr, OPEN_EXISTING, 0, nullptr) : INVALID_HANDLE_VALUE;\n'
     '    slow("SLOW_SWAP");\n    if (held != INVALID_HANDLE_VALUE) CloseHandle(held);\n    bool changed = false;\n    if (ok && next.startup'),
    # O arquivo dos números chega ao disco antes de a página saber. O teste não pode clicar no que ainda não apareceu.
    ("SLOW_FILED", 700, "src/keeper.cpp", "        done.numbers = vault_.numbers(&record);", '        done.numbers = vault_.numbers(&record); slow("SLOW_FILED");'),
    # Apagar de novo termina depois do clique. O teste não pode soltar o arquivo antes disso.
    ("SLOW_GONE", 400, "src/vault.cpp", "    const auto end = GetTickCount64() + 150;", '    slow("SLOW_GONE"); const auto end = GetTickCount64() + 150;'),
    # Depois de gravar os números, a página ainda lê o arquivo para medir. O teste não pode mudá-lo sem conferir que conseguiu.
    ("SLOW_WEIGH", 400, "src/vault.cpp", "    Stock stock;\n",
     '    Stock stock;\n    const auto weighed = std::getenv("SLOW_WEIGH") && kind == Keep::statistics ? CreateFileW(at(statistics).c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, 0, nullptr) : INVALID_HANDLE_VALUE;\n'
     '    if (weighed != INVALID_HANDLE_VALUE) { slow("SLOW_WEIGH"); CloseHandle(weighed); }\n'),
    # Fazer um som pela primeira vez demora, e o microfone pode abrir enquanto isso. Ele não pode sair depois.
    ("SLOW_SOUND", 150, "src/sound.cpp", "                if (wave.empty()) wave = cue_wave(static_cast<Cue>(next));",
     '                if (wave.empty()) { slow("SLOW_SOUND"); wave = cue_wave(static_cast<Cue>(next)); }'),
]
# Os que não abrem microfone falso, auxiliar nem janela do programa inteiro. Uma parada não muda nada neles.
UNTOUCHED = "^(motors|changes|document|delivery|insertion|targets|destination|shortcuts|settings|audio_converter|audio_queue|measure|setup|session|core|window)_|_parity$"


def copy_tree():
    source = COPY / "src"
    listed = subprocess.run(["git", "ls-files", "-z", "--cached", "--others", "--exclude-standard"], cwd=ROOT, check=True, capture_output=True)
    names = {name for name in listed.stdout.decode("utf-8").split("\0") if name and (ROOT / name).is_file()}
    if source.exists():
        shutil.rmtree(source)
    for name in names:
        (source / name).parent.mkdir(parents=True, exist_ok=True)
        shutil.copyfile(ROOT / name, source / name)
    (source / "src/slow.hpp").write_text(HEADER, encoding="utf-8")
    for point, _, name, old, new in POINTS:
        path = source / name
        text = path.read_text(encoding="utf-8")
        if text.count(old) != 1:
            raise SystemExit(f"{point}: o trecho mudou em {name}. Atualize scripts/slow_tests.py.")
        text = text.replace(old, new)
        if '#include "slow.hpp"' not in text:
            # Antes do primeiro include, mas depois de um eventual #pragma once.
            text = re.sub(r"(?m)^#include", '#include "slow.hpp"\n#include', text, count=1)
        path.write_text(text, encoding="utf-8")
    return source


def main():
    source, build = copy_tree(), COPY / "build"
    subprocess.run(["cmake", "--preset", "win-x64-release", "-B", str(build)], cwd=source, check=True, stdout=subprocess.DEVNULL)
    subprocess.run(["cmake", "--build", str(build)], cwd=source, check=True, stdout=subprocess.DEVNULL)
    chosen = sys.argv[1:] or ["-E", UNTOUCHED]
    failed = False
    for point, ms, *_ in POINTS:
        done = subprocess.run(["ctest", "--parallel", "4", "--output-on-failure", "--no-tests=error", *chosen], cwd=build,
                              env=os.environ | {point: str(ms)}, capture_output=True)
        text = done.stdout.decode("utf-8", "replace")
        (COPY / f"{point}.log").write_text(text, encoding="utf-8")
        failed |= done.returncode != 0
        print(f"{point} {ms} ms:", (re.findall(r".*tests passed.*", text) or ["sem resultado"])[0], flush=True)
        for line in re.findall(r"Test +#\d+: (\S+) .*\*\*\*", text):
            print("   ", line)
    print("Registros em", COPY)
    return failed


if __name__ == "__main__":
    sys.exit(main())
