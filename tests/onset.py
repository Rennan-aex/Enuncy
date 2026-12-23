"""Primeira sílaba de C10.6. Só roda em bancada autorizada, com a pessoa presente. Toca som e abre o microfone.

Uso: python tests/onset.py <pasta do motor> <pasta da voz sintética> [repetições]

Calibra e, se passar, mede cada atraso com o programa recém-aberto e na retomada.
"""
import collections
import re
import statistics
import subprocess
import sys
from pathlib import Path

PROGRAM = Path(__file__).resolve().parent.parent / "out/build/win-x64-release/onset_tests.exe"
DELAYS = (0, 100, 300)
FIELDS = ("tipo", "pedido", "real", "primeira", "abrindo", "gravando", "falta", "semelhança", "palavra", "frase")


def run(*arguments):
    done = subprocess.run([PROGRAM, *map(str, arguments)], stdout=subprocess.PIPE, stderr=subprocess.STDOUT, timeout=120)
    return done.returncode, done.stdout.decode("utf-8", "replace")


def spread(values):
    return f"{statistics.median(values):.0f} ({min(values):.0f} a {max(values):.0f})"


def main():
    if len(sys.argv) not in (3, 4):
        sys.exit(__doc__)
    folders = [Path(value).resolve() for value in sys.argv[1:3]]
    times = int(sys.argv[3]) if len(sys.argv) == 4 else 5
    code, text = run(*folders, "--calibrate")
    print(text.strip(), flush=True)
    if code:
        sys.exit("Calibração insuficiente. Nada foi medido.")
    path = re.search(r"caminho mediano ([\d.]+) ms", text).group(1)

    rows, failures = [], 0
    for turn in range(times):
        for at, delay in enumerate(DELAYS):
            # A retomada usa outro atraso, para variar a ordem.
            code, text = run(*folders, path, delay, DELAYS[(at + 1 + turn) % 3])
            found = [dict(zip(FIELDS, line.split("\t")[1:])) for line in text.splitlines() if line.startswith("medida\t")]
            rows += found
            if code or len(found) != 2:
                failures += 1
                print(text.strip(), flush=True)
    groups = collections.defaultdict(list)
    for row in rows:
        groups[row["tipo"], int(row["pedido"])].append(row)
    for (kind, delay), items in sorted(groups.items()):
        # Sem semelhança, a posição do começo não vale.
        good = [row for row in items if float(row["semelhança"]) >= 0.3]
        number = lambda name: [float(row[name]) for row in good]
        if not good:
            print(f"{kind} {delay} ms: nenhuma medida válida")
            continue
        print(f"{kind} {delay} ms: válidas {len(good)} de {len(items)}, atraso real {spread(number('real'))}, "
              f"primeira amostra {spread(number('primeira'))}, indicador abrindo {spread(number('abrindo'))}, "
              f"gravando {spread(number('gravando'))}, "
              # Dizer Gravando antes da primeira amostra esconderia a perda.
              f"gravando cedo demais {sum(float(row['gravando']) < float(row['primeira']) for row in items)}, falta do começo {spread(number('falta'))}, "
              f"com corte {sum(value > 0 for value in number('falta'))}, palavra certa {sum(row['palavra'] == '1' for row in items)}, "
              f"frase certa {sum(row['frase'] == '1' for row in items)}, semelhança mínima {min(number('semelhança')):.2f}")
    print(f"aberturas medidas {len(rows)} de {times * 6}, processos com falha {failures}")
    sys.exit(1 if failures else 0)


if __name__ == "__main__":
    main()
