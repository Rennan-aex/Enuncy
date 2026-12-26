"""Auditoria de C10, D10 e E10 em cópias Release. Só roda em bancada autorizada.

Uso: python tests/audit.py <pasta do motor> <pasta da voz sintética> [segundos] [--sem-monitor]
     python tests/audit.py <pasta do motor> <pasta da voz sintética> --vivo|--fisico [--ensaio] [--sem-monitor]
     python tests/audit.py <pasta do motor> <pasta da voz sintética> <pasta do revisor> --aceite|--repetir|--destinos|--comandos [--ensaio] [--sem-monitor]

--vivo e --fisico abrem a janela com os passos de tests/live.txt ou tests/physical.txt para a pessoa ditar.
--aceite é a sessão de D10: perfil simulado, os passos de tests/accept.txt e, no fim, os de tests/accept_review.txt com o revisor real.
--repetir é a mesma sessão, só com os passos de tests/accept_again.txt e sem o revisor.
--destinos é a sessão de E10, com os passos de tests/accept_destinations.txt. A pessoa insere nos programas dela, e o revisor real só passa pela parte automática.
--comandos é a segunda parte dela, com os comandos de voz de tests/accept_commands.txt.
--ensaio passa os passos sozinho, sem microfone e sem modelo. Com --aceite, ainda aperta os botões do perfil simulado.

O programa e os observadores rodam como usuário comum. Só tests/monitor.ps1 pede elevação.
A saída traz contagens e caminhos do próprio programa, nunca texto ou áudio.
"""
import calendar
import collections
import hashlib
import json
import os
import re
import shutil
import subprocess
import sys
import time
import uuid
import xml.etree.ElementTree as ET
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
BUILD = ROOT / "out/build/win-x64-release"
PROGRAMS = ["enuncy.exe", "enuncy_whisper.exe", "enuncy_llama.exe", "enuncy_speech.exe", "enuncy_review.exe", "audit_tests.exe"]
CONTROL_BYTES = 12345
# A única escrita esperada: tema, posição, tamanho, modo e a estrela, quando a pessoa muda algum. O nome temporário vira o definitivo.
# Registros que o próprio driver de vídeo mantém. O conteúdo deles é conferido depois.
DRIVER = re.compile(r"\\NVIDIA Corporation\\(ShadowPlay\\CaptureCore\.log|Drs\\nvAppTimestamps)$", re.IGNORECASE)
PAGE = 4096
LOOK = re.compile(r"\\Enuncy\\(editor|profiles)\.json(\.\d+\.tmp)?$", re.IGNORECASE)
# O que o roteiro de E10 deixa nos campos de destino, e as frases dos comandos de voz.
MARKER = "abacaxi lilás 77"
SAID = ["nova linha", "novo parágrafo", "abre aspas", "fecha aspas", "novo item", "apagar frase", "selecionar tudo"]


def digest(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()


def reports():
    """Onde o Windows e o programa poderiam deixar conteúdo."""
    local, data = Path(os.environ["LOCALAPPDATA"]), Path(os.environ["PROGRAMDATA"])
    return [local / "CrashDumps", local / "Microsoft/Windows/WER", data / "Microsoft/Windows/WER", local / "Enuncy",
            Path(os.environ["TEMP"])]


def snapshot(folders):
    files = {}
    closed = []
    for folder in folders:
        for base, _, names in os.walk(folder, onerror=lambda error: closed.append(error.filename)):
            for name in names:
                path = Path(base) / name
                try:
                    state = path.stat()
                except OSError:
                    continue
                files[path] = (state.st_size, state.st_mtime_ns)
    # Pastas ausentes não contam como fechadas.
    return files, [name for name in closed if os.path.exists(name)]


def markers(sounds):
    """Pedaços da voz e do texto sintéticos, nos formatos em que ficam na memória."""
    found = []
    for name in ("curto", "cotidiano", "longo"):
        text = (sounds / f"{name}.a3").read_text(encoding="utf-8").strip()
        # Um trecho longo o bastante para não coincidir com outro arquivo.
        for part in {text[:20], text[-20:]}:
            found += [part.encode("utf-8"), part.encode("utf-16-le")]
        audio = (sounds / f"{name}.pcm").read_bytes()
        for at in range(4, 8):
            begin = len(audio) * at // 10 // 2 * 2
            part = audio[begin:begin + 64]
            if len(set(part)) > 16:
                found.append(part)
    return found


def spoken(script):
    """Começo e fim de cada frase do roteiro. Achá-las num arquivo indicaria texto gravado."""
    phrases = re.findall(r"> ([^¶\r\n]+)", script.read_text(encoding="utf-8"))
    return [part.encode(form) for phrase in phrases for part in {phrase[:20], phrase[-20:]} for form in ("utf-8", "utf-16-le")]


def left_behind():
    """O marcador e as frases dos comandos, como o motor pode escrevê-las. Desfazer é palavra comum demais para procurar."""
    phrases = [MARKER, *SAID, *(phrase.capitalize() for phrase in SAID)]
    return [phrase.encode(form) for phrase in phrases for form in ("utf-8", "utf-16-le")]


def plain_profiles(path):
    """Verdadeiro se o arquivo só tem nomes de programas e sites com uma ação conhecida."""
    try:
        kept = json.loads(path.read_text(encoding="utf-8"))
    except (OSError, ValueError):
        return False
    actions = {"copy", "insert", "send:enter", "send:ctrl+enter", "send:alt+enter"}
    if type(kept) is not dict or set(kept) - {"version", "programs", "sites"} or kept.get("version") not in (1, 2):
        return False
    lists = [kept.get("programs", {}), kept.get("sites", {})]
    if any(type(names) is not dict or set(names.values()) - actions for names in lists):
        return False
    return all(re.fullmatch(r"[\w .+()-]{1,64}", name) and not name.endswith(".") for name in lists[0]) \
        and all(re.fullmatch(r"[a-z0-9.-]+(:\d+)?", name) for name in lists[1])


def plain_look(path):
    """Verdadeiro se o arquivo só tem as escolhas conhecidas da janela, sem lugar para um texto."""
    try:
        look = json.loads(path.read_text(encoding="utf-8"))
    except (OSError, ValueError):
        return False
    numbers = {"version", "width", "height", "x", "y"}
    return set(look) <= numbers | {"theme", "compact", "review", "voice"} and look.get("theme") in ("system", "light", "dark") \
        and all(type(look[name]) is int for name in numbers & set(look)) \
        and all(type(look[name]) is bool for name in {"compact", "review", "voice"} & set(look))


def contains(path, wanted):
    """True, False ou None quando o arquivo não pode ser lido."""
    longest = max(map(len, wanted))
    try:
        with path.open("rb") as file:
            tail = b""
            while block := file.read(1 << 24):
                block = tail + block
                if any(part in block for part in wanted):
                    return True
                tail = block[-longest:]
    except OSError:
        return None
    return False


def ticks(when):
    """Hora do evento em unidades de 100 ns desde 1601, como nos horários de processo."""
    base, _, fraction = when.rstrip("Z").partition(".")
    seconds = calendar.timegm(time.strptime(base, "%Y-%m-%dT%H:%M:%S")) + 11644473600
    return seconds * 10_000_000 + int(fraction[:7].ljust(7, "0") or 0)


def events(path):
    for line in path.read_text(encoding="utf-8-sig").splitlines():
        if not line.strip():
            continue
        event = ET.fromstring(line)
        space = {"e": "http://schemas.microsoft.com/win/2004/08/events/event"}
        system = event.find("e:System", space)
        execution = system.find("e:Execution", space)
        data = {item.get("Name"): (item.text or "").strip() for item in event.iterfind("e:EventData/e:Data", space)}
        pid = data.get("ProcessID") or data.get("ProcessId") or (execution.get("ProcessID") if execution is not None else "0")
        yield int(system.find("e:EventID", space).text), int(pid), data, ticks(system.find("e:TimeCreated", space).get("SystemTime"))


def judge_network(path, processes):
    """Só os dois controles podem aparecer, ambos bloqueados."""
    product = {pid for pid, (_, name) in processes.items() if name.startswith("enuncy")}
    blocked, count, broken, strangers = [], collections.Counter(), 0, 0
    for number, pid, data, _ in events(path):
        if number in (1101, 1102, 1104, 4719):
            broken += 1
            continue
        if pid not in processes:
            strangers += 1
        count["programa" if pid in product else "controle", number] += 1
        if number == 5157 and pid not in product:
            blocked.append((pid, data))
    right = [pid for pid, data in blocked if processes.get(pid) == ("controle", "audit_tests.exe") and
             data.get("DestAddress") == "192.0.2.1" and data.get("DestPort") == "443" and data.get("Protocol") == "6" and
             data.get("Direction") == "%%14593"]
    ours = {str(number): total for (who, number), total in sorted(count.items()) if who == "programa"}
    print(f"rede: controles bloqueados {len(right)} de 2, eventos do programa {ours or 'zero'}, conexões permitidas do controle "
          f"{count['controle', 5156]}, falhas do log {broken}, PIDs desconhecidos {strangers}")
    return len(right) == 2 == len(blocked) and len(set(right)) == 2 and not ours and not count["controle", 5156] \
        and not broken and not strangers


def judge_files(path, processes, lives, needed, look, wanted=()):
    """Escritas por processo. O cache e os registros do driver de vídeo são separados.

    Uma escrita sem abertura vista é do Windows quando vem em páginas inteiras, porque o processo foi
    acompanhado desde o início e só escreve por conta própria no que abriu. Qualquer outro tamanho reprova.
    """
    names, written, changed = {}, collections.defaultdict(list), collections.Counter()
    total = reused = 0
    for number, pid, data, when in events(path):
        if pid not in processes:
            continue
        # O PID pode ter sido de outro programa antes ou depois. A margem cobre a ordem dos registros.
        born, ended = lives[pid]
        if not born - 1_000_000 <= when <= ended + 1_000_000:
            reused += 1
            continue
        total += 1
        target = data.get("FileName") or data.get("FilePath") or ""
        key = pid, data.get("FileObject")
        if number in (12, 30):
            names[key] = target
        if number == 16:
            written[processes[pid][1], names.get(key, "desconhecido")].append((int(data.get("IOSize", "0"), 0), int(data.get("ByteOffset", "0"), 0)))
        elif number in (19, 26, 27, 30):
            changed[processes[pid][1], target or names.get(key, "desconhecido"), number] += 1
    controls = [sum(size for size, _ in parts) for (name, target), parts in written.items()
                if name == "audit_tests.exe" and re.search(r"\\controle-(antes|depois)\.bin$", target)]
    cache, other, looks, system, logs = collections.Counter(), [], collections.Counter(), collections.Counter(), collections.Counter()
    for (name, target), parts in written.items():
        size = sum(part for part, _ in parts)
        if name.startswith("enuncy"):
            if re.search(r"\\NVIDIA[^\\]*\\.*cache", target, re.IGNORECASE):
                cache[name] += size
            elif look and name == "enuncy.exe" and LOOK.search(target) \
                    and all(at == 0 and (part < 512 or part == PAGE) for part, at in parts):
                # O arquivo tem cerca de 100 bytes. O Windows grava a página inteira ao descarregar.
                looks["escritas"] += 1
            elif DRIVER.search(target):
                logs[target] += size
            elif target == "desconhecido" and all(part and part % PAGE == 0 for part, _ in parts):
                system[name] += size
            else:
                other.append((name, target, size))
    for (name, target, number), times in changed.items():
        if look and name == "enuncy.exe" and (LOOK.search(target) or number == 30 and re.search(r"\\Enuncy$", target, re.IGNORECASE)):
            looks[f"evento {number}"] += times
        elif name.startswith("enuncy") and not re.search(r"\\NVIDIA[^\\]*\\.*cache", target, re.IGNORECASE):
            other.append((name, target, f"evento {number} x{times}"))
    opened = collections.Counter(processes[pid][1] for (pid, _) in names)
    print(f"escrita: eventos {total}, de outro programa com o mesmo PID {reused}, controles {controls}, cache do driver {dict(cache) or 'zero'}, outras {len(other)}, "
          f"arquivos abertos {dict(opened)}")
    if look:
        print(f"escolhas da janela em editor.json e profiles.json: {dict(looks) or 'nenhuma'}")
    if system:
        print(f"páginas gravadas pelo Windows em arquivos que o programa não abriu: {dict(system)} bytes")
    for target, size in logs.items():
        # \\Device\\HarddiskVolumeN\\... no volume do sistema.
        found = contains(Path(os.environ["SYSTEMDRIVE"] + "\\" + target.split("\\", 3)[-1]), wanted) if wanted else None
        print(f"registro do driver de vídeo: {target.rsplit(chr(92), 1)[-1]}, {size} bytes, conteúdo {'encontrado' if found else 'sem leitura' if found is None else 'ausente'}")
        if found is not False:
            other.append(("driver", target, "conteúdo não descartado"))
    for name, target, size in other:
        print(f"  {name}: {target} ({size})")
    # Sem aberturas vistas em cada executável, o rastreio não o cobriu.
    covered = all(opened[name] for name in needed)
    return controls == [CONTROL_BYTES, CONTROL_BYTES] and covered and not other


def main():
    options = [item for item in sys.argv[1:] if item.startswith("--")]
    values = [item for item in sys.argv[1:] if not item.startswith("--")]
    again = "--repetir" in options
    commanding = "--comandos" in options
    targeting = "--destinos" in options or commanding
    accepting = "--aceite" in options or again or targeting
    if len(values) not in ((3,) if accepting else (2, 3)) or set(options) - {"--sem-monitor", "--vivo", "--fisico", "--ensaio", "--aceite", "--repetir", "--destinos", "--comandos"}:
        sys.exit(__doc__)
    engine, sounds = Path(values[0]).resolve(), Path(values[1]).resolve()
    seconds = values[2] if len(values) == 3 and not accepting else "60"
    monitored = "--sem-monitor" not in options
    script = ROOT / ("tests/accept_commands.txt" if commanding else "tests/accept_destinations.txt" if targeting else "tests/accept_again.txt" if again else "tests/accept.txt" if accepting else "tests/live.txt" if "--vivo" in options else "tests/physical.txt")
    dictated = accepting or "--vivo" in options or "--fisico" in options
    if dictated and len(values) == 3 and not accepting or "--ensaio" in options and not dictated:
        sys.exit(__doc__)
    channel = uuid.uuid4()
    work = ROOT / f"out/build/auditoria {channel}"
    programs = work / "programas"
    programs.mkdir(parents=True)
    for name in PROGRAMS:
        shutil.copy2(BUILD / name, programs / name)
        assert digest(BUILD / name) == digest(programs / name)
    wanted = markers(sounds)
    ok = True

    # O mesmo exame precisa achar o conteúdo num despejo de verdade.
    dump = work / "controle.dmp"
    made = subprocess.run([programs / "audit_tests.exe", "--dump", sounds, dump]).returncode == 0
    found = made and contains(dump, wanted)
    dump.unlink(missing_ok=True)
    if dictated:
        wanted += spoken(script)
    if targeting:
        wanted += left_behind()
    elif accepting:
        wanted += spoken(ROOT / "tests/accept_review.txt")
    print(f"controle da busca por conteúdo: {'encontrado' if found else 'inválido'}")
    ok &= bool(found)

    watched = [programs, engine, *reports()]
    # Um arquivo novo precisa aparecer na comparação.
    probe = Path(os.environ["TEMP"]) / f"enuncy-controle-{channel}"
    before, closed = snapshot(watched)
    probe.write_bytes(b"controle")
    if monitored:
        monitor = ROOT / "tests/monitor.ps1"
        inner = (f"'-NoProfile','-ExecutionPolicy','Bypass','-File','\"{monitor}\"','-Canal','{channel}','-Pasta','\"{work}\"','-Prazo','3600'")
        asked = subprocess.run(["powershell.exe", "-NoProfile", "-Command",
                                f"Start-Process powershell.exe -Verb RunAs -WindowStyle Hidden -ArgumentList {inner}"])
        limit = time.monotonic() + 180
        while not asked.returncode and not (work / "pronto").exists() and not (work / "encerrado").exists() \
                and time.monotonic() < limit:
            time.sleep(0.25)
        if not (work / "pronto").exists():
            log = work / "monitor.txt"
            print(log.read_text(encoding="utf-8-sig") if log.exists() else "elevação recusada ou sem resposta")
            probe.unlink()
            sys.exit("Monitor indisponível. Rodada anulada.")
    rehearsed = "--ensaio" in options
    # Direto em arquivo. Se este programa cair no meio, as respostas da pessoa continuam lá.
    told = work / "roteiro.txt"
    with told.open("wb") as output:
        ran = subprocess.run([programs / "audit_tests.exe", *(["--rehearse-accept" if rehearsed else "--accept", work, engine, script, "60",
                                                           Path(values[2]).resolve(), sounds] if accepting else
                                                          ["--rehearse" if rehearsed else "--live", work, engine, script, "60"]
                                                          if dictated else ["--audit", work, engine, sounds, seconds]),
                          *(["--blocked"] if monitored else [])],
                         stdout=output, stderr=subprocess.STDOUT)
    print(told.read_text(encoding="utf-8", errors="replace").strip())
    ok &= ran.returncode == 0
    processes, lives, rows = {}, {}, collections.Counter()
    listing = work / "processos.txt"
    for line in listing.read_text(encoding="utf-8").splitlines() if listing.exists() else []:
        phase, pid, name, sessions, vram, gpu, born, ended = line.split("\t")
        lives[int(pid)] = int(born), int(ended)
        processes[int(pid)] = phase, name
        rows[phase, name] += 1
        if name.startswith("enuncy"):
            print(f"  {phase}: {name}, sessões de entrada {sessions}, VRAM {vram} MiB, GPU "
                  # O contador do Windows pode devolver lixo quando o processo cai.
                  f"{format(float(gpu), '.0f') + '%' if float(gpu) < 1000 else 'leitura inválida'}")
    print("processos por fase: " + ", ".join(f"{phase}/{name} {total}" for (phase, name), total in rows.items()))
    idle = not any(name in ("enuncy_speech.exe", "enuncy_review.exe") and phase != "simulado" for phase, name in rows)
    print(f"auxiliares fictícios fora do perfil simulado: {'zero' if idle else 'iniciados'}")
    # O revisor real só pode existir nas partes em que foi pedido.
    asked = not any(name == "enuncy_llama.exe" and "revisor" not in phase for phase, name in rows)
    print(f"revisor real fora das partes com revisor: {'zero' if asked else 'iniciado'}")
    ok &= asked
    ok &= idle and bool(processes)
    if monitored:
        partial = work / "fim.parcial"
        partial.write_text("\n".join(map(str, processes)) + "\n", encoding="ascii")
        partial.rename(work / "fim.txt")
        limit = time.monotonic() + 1800
        while not (work / "encerrado").exists() and time.monotonic() < limit:
            time.sleep(0.5)
        log = (work / "monitor.txt").read_text(encoding="utf-8-sig")
        print(log.strip())
        ok &= log.count("restaurado: sim") == 2 and "restaurado: nao" not in log and "monitor: concluido" in log
        ok &= "relatorios de falha do Windows: 0" in log and "erro provocado: recebido" in log and re.search(r"eventos perdidos: 0\s", log) is not None
        # Cada executável usado precisa ter aberturas vistas.
        needed = PROGRAMS[:-1] if accepting and not rehearsed and not again else ["enuncy.exe"] if rehearsed else ["enuncy.exe", "enuncy_whisper.exe"]
        network, files = work / "rede.xml", work / "arquivos.xml"
        ok &= network.exists() and judge_network(network, processes)
        ok &= files.exists() and judge_files(files, processes, lives, needed, accepting, wanted)
    after, _ = snapshot(watched)
    probe.unlink()
    fresh = [path for path, state in after.items() if before.get(path) != state and path != probe]
    read = {path: contains(path, wanted) for path in fresh}
    states = collections.Counter(read.values())
    ours = [path for path in fresh if "enuncy" in str(path).lower() and not path.is_relative_to(ROOT)
            and not (accepting and LOOK.search(str(path)) and (plain_profiles if path.name.startswith("profiles") else plain_look)(path))]
    print(f"pastas: {len(before)} arquivos comparados, controle {'visto' if probe in after else 'inválido'}, "
          f"subpastas sem acesso {len(closed)}")
    ok &= probe in after
    print(f"arquivos novos ou alterados nas pastas observadas: {len(fresh)}, com conteúdo {states[True]}, sem leitura {states[None]}, "
          f"com nome do programa {len(ours)}, na pasta do programa {sum(path.is_relative_to(programs) for path in fresh)}, "
          f"na pasta do motor {sum(path.is_relative_to(engine) for path in fresh)}")
    for path in ours:
        print(f"  {path}")
    for path in (path for path, state in read.items() if state):
        print(f"  conteúdo em {path}")
    ok &= not states[True] and not ours
    print("AUDITORIA APROVADA" if ok else "AUDITORIA REPROVADA")
    print(f"registros locais em {work}")
    sys.exit(0 if ok else 1)


if __name__ == "__main__":
    main()
