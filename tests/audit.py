"""Auditoria de C10, D10, E10, F13 e G7 em cópias Release. Só roda em bancada autorizada.

Uso: python tests/audit.py <pasta do motor> <pasta da voz sintética> [segundos] [--sem-monitor]
     python tests/audit.py <pasta do motor> <pasta da voz sintética> --vivo|--fisico [--ensaio] [--sem-monitor]
     python tests/audit.py <pasta do motor> <pasta da voz sintética> <pasta do revisor> --aceite|--repetir|--destinos|--comandos|--paineis [--ensaio] [--sem-monitor]
     python tests/audit.py <pasta do motor> <pasta da voz sintética> --estatisticas [--repetir] [--copia=<pasta do usuário>]... [--ensaio] [--sem-monitor]

--vivo e --fisico abrem a janela com os passos de tests/live.txt ou tests/physical.txt para a pessoa ditar.
--aceite é a sessão de D10: perfil simulado, os passos de tests/accept.txt e, no fim, os de tests/accept_review.txt com o revisor real.
--repetir é a mesma sessão, só com os passos de tests/accept_again.txt e sem o revisor.
--destinos é a sessão de E10, com os passos de tests/accept_destinations.txt. A pessoa insere nos programas dela, e o revisor real só passa pela parte automática.
--comandos é a segunda parte dela, com os comandos de voz de tests/accept_commands.txt.
--paineis é a de F13, com quatro contas de teste: sem nenhum arquivo e tudo desligado, com arquivos das versões anteriores, com tudo ligado, e a da
sessão da pessoa, com os passos de tests/accept_panels.txt. --partes=desligado,antiga,ligado,sessao escolhe quais.
--estatisticas é a de G7, sem o revisor: tudo desligado, uma cópia de cada pasta de --copia, tudo ligado e a sessão de tests/accept_figures.txt.
As partes são desligado, copia, ligado e sessao. A pasta copiada só é lida.
--instalado=<pasta> audita os executáveis de uma instalação, de onde estão. Só o auditor sai da pasta da compilação.
--ensaio passa os passos sozinho, sem microfone e sem modelo. Com --aceite, ainda aperta os botões do perfil simulado.

Em todos os modos, o programa usa uma pasta do usuário criada para a rodada. A pasta de verdade só é comparada antes e depois, sem ser lida.
O valor do início com o Windows é o único que não tem cópia de teste. Ele também é comparado.

O programa e os observadores rodam como usuário comum. Só tests/monitor.ps1 pede elevação.
A saída traz contagens e caminhos do próprio programa, nunca texto ou áudio.
"""
import calendar
import collections
import contextlib
import datetime
import hashlib
import json
import os
import re
import shutil
import subprocess
import sys
import threading
import time
import uuid
import xml.etree.ElementTree as ET
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
BUILD = ROOT / "out/build/win-x64-release"
PROGRAMS = ["enuncy.exe", "enuncy_whisper.exe", "enuncy_llama.exe", "enuncy_speech.exe", "enuncy_review.exe", "audit_tests.exe"]
# Os que a instalação tem.
SHIPPED = PROGRAMS[:3]
CONTROL_BYTES = 12345
# Registros que o próprio driver de vídeo mantém. O conteúdo deles é conferido depois.
DRIVER = re.compile(r"\\NVIDIA Corporation\\(ShadowPlay\\CaptureCore\.log|Drs\\nvAppTimestamps)$", re.IGNORECASE)
# O cache de sombreadores, que o driver e o Windows gravam por conta própria.
# Em uma conta nova, o driver da NVIDIA cria a pasta do cache e um arquivo de sondagem, que ele apaga sem escrever nada.
PROBE = re.compile(r"\\(locallow|locallow\\NVIDIA|Local\\NVIDIA|Local\\[0-9a-f]{16}\.nvph)", re.IGNORECASE)
# A janela de salvar é do Windows, e em uma conta nova ela monta o cache de ícones. O conteúdo é procurado nele em judge_end.
ICONS = re.compile(r"\\Local\\Microsoft(\\Windows(\\Caches|\\Explorer(\\iconcache_\w+\.db)?)?)?", re.IGNORECASE)
CACHE = r"\\(NVIDIA[^\\]*\\.*cache|D3DSCache\\)"
PAGE = 4096
# IRP_PAGING_IO, a marca do Windows em uma escrita do gerenciador de memória.
PAGING = 0x2
# Os arquivos que o programa pode gravar saem de local_files(), a mesma lista da página Privacidade.
LISTED = re.compile(r'\{Store::(\w+), L"([^"]+)", L"[^"]+"\}')
# Escolhas da pessoa, sem lugar para um ditado. O resto da lista só pode existir com alguma chave ligada.
CHOICES = {"settings", "previous", "look", "profiles", "phrases"}
SEALED = {"history", "drafts", "recovery", "lessons"}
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


def stores():
    """Nome de cada arquivo do programa, por tipo, como o próprio programa os lista."""
    found = dict(LISTED.findall((ROOT / "src/settings.cpp").read_text(encoding="utf-8")))
    # Sem estes, a leitura da lista falhou e nada poderia ser julgado.
    assert CHOICES | SEALED | {"dictionary", "statistics", "transfer", "terms"} == set(found), "local_files() mudou. Ensine o arquivo novo à auditoria."
    return found


def kind_of(name):
    """O tipo de um arquivo da pasta do programa, pelas regras de recognize(). Vazio para qualquer outro."""
    name = name.replace("/", "\\")
    if re.fullmatch(r"settings\.\d+\.tmp", name):
        return "settings"
    name = re.sub(r"\.\d+\.tmp$", "", name)
    beside = r"(-[1-9]\d?)?"
    for kind, known in stores().items():
        pattern = re.escape(known)
        if kind == "history":
            pattern += r"\\\d{4}-\d\d-\d\d" + beside
        elif kind in SEALED | {"terms"}:
            pattern += beside
        if re.fullmatch(pattern, name):
            return kind
    return None


def readable(data, least=16):
    """Verdadeiro se há um trecho de texto. A cifra dá letras seguidas por acaso, mas não tantas."""
    letter = rb"[\x20-\x7e]|\xc3[\x80-\xbf]"
    wide = rb"[\x20-\x7e\xa0-\xff]\x00"
    return re.search(rb"(?:%b){%d,}" % (letter, least), data) is not None or re.search(rb"(?:%b){%d,}" % (wide, least // 2), data) is not None


def strict(pairs):
    """Um campo repetido esconderia um valor de quem lê o arquivo."""
    assert len(pairs) == len({name for name, _ in pairs})
    return dict(pairs)


SOUNDS = {"soundDictation", "soundWindow", "soundWarnings", "soundPanels", "soundReady", "soundDelivered", "soundAttention"}


def numbers(rest):
    """Verdadeiro se statistics.json só tem os campos previstos, cada um com um número ou uma data."""
    def count(value):
        return type(value) is int and 0 <= value <= 10 ** 12

    def date(value):
        try:
            return type(value) is str and re.fullmatch(r"\d{4}-\d\d-\d\d", value) is not None and datetime.date.fromisoformat(value) is not None
        except ValueError:
            return False

    def fields(value, wanted, whole=True):
        return type(value) is dict and (set(value) == set(wanted) if whole else set(value) <= set(wanted)) and all(wanted[name](one) for name, one in value.items())
    total = {"words": count, "dictations": count, "speechMs": count, "effortMs": count}
    best = {"value": count, "day": date}
    marks = {str(n): date for n in (50, 100, 250, 500, 750, 1000, 2500, 5000, 10000, 25000, 50000, 100000, 1000000)}
    dated = {"day": date, **total, "count": count}
    optional = {
        "since": date, "activeDays": count, "streak": lambda v: fields(v, {"days": count, "day": date}),
        "records": lambda v: fields(v, {name: lambda one: fields(one, best) for name in ("longest", "fastest", "busiest", "steady")}, False),
        "typing": lambda v: fields(v, {"speed": count, "day": date}),
        "firsts": lambda v: fields(v, dict.fromkeys(("first", "thousand", "streak", "hour", "terms", "million"), date), False),
        "marks": lambda v: fields(v, marks, False), "notices": lambda v: fields(v, {"day": date, "count": count}),
        "today": lambda v: fields(v, {"day": date, "hours": lambda h: type(h) is list and len(h) == 24 and all(map(count, h))}),
        "days": lambda v: type(v) is list and all(fields(one, dated) for one in v), "weeks": lambda v: type(v) is list and all(fields(one, dated) for one in v)}
    return set(total) <= set(rest) and fields(rest, {**total, **optional}, False)


def plain(kind, data):
    """Verdadeiro se um arquivo legível só tem o que a função dele pede."""
    if kind == "terms":
        return re.fullmatch(rb'\{"version":1,"count":\d+,"day":\d+,"doubt":\d+\}\s*', data) is not None
    try:
        kept = json.loads(data.decode("utf-8-sig"), object_pairs_hook=strict)
    except (ValueError, AssertionError):
        return False
    if type(kept) is not dict or type(kept.get("version")) is not int:
        return False
    rest = {name: value for name, value in kept.items() if name != "version"}

    def only(flags=(), numbers=(), choices=None, texts=None):
        choices, texts = choices or {}, texts or {}
        return all(type(value) is bool if name in flags else type(value) is int if name in numbers else value in choices[name] if name in choices
                   else type(value) is str and re.fullmatch(texts[name], value) is not None if name in texts else False for name, value in rest.items())
    if kind in ("settings", "previous"):
        key, folder = r"[A-Za-z0-9+]{0,40}", r"([A-Za-z]:[\\/][^\r\n]{0,300})?"
        return only({"suspended", "requirePause", "startup", "preview", "preload", "keepReviewer", "history", "drafts", "recovery", "learning", "statistics", "statisticsNotes"}, {"idleSeconds", "historyDays", "statisticsDays"},
                    {"review": ("direct", "rules", "model"), "power": ("economy", "balanced", "custom", "performance"), "starting": ("tap", "hold", "double")},
                    {"start": key, "pause": key, "confirm": key, "cancel": key, "microphone": r"[!-~]{0,300}", "engine": folder, "reviewer": folder,
                     "engineSeal": r"[0-9a-f]{0,128}", "reviewerSeal": r"[0-9a-f]{0,128}"})
    if kind == "look":
        return only({"compact", "review", "voice", "animations", "successNotes", "openAsLeft", "sounds"} | SOUNDS, {"width", "height", "x", "y", "opacity"},
                    {"theme": ("system", "light", "dark"), "placing": ("fixed", "field", "pointer")})
    if kind == "profiles":
        keys = ("", "ctrl+", "alt+", "shift+", "ctrl+alt+", "ctrl+shift+", "alt+shift+", "ctrl+alt+shift+")
        actions = {"copy", "insert", *(f"send:{held}enter" for held in keys)}
        lists = [rest.pop("programs", {}), rest.pop("sites", {})]
        return not rest and all(type(names) is dict and set(map(str, names.values())) <= actions for names in lists) \
            and all(re.fullmatch(r"[\w .+()-]{1,64}", name) and not name.endswith(".") for name in lists[0]) \
            and all(re.fullmatch(r"[a-z0-9.-]+(:\d+)?", name) for name in lists[1])
    if kind == "phrases":
        said = rest.pop("commands", None)
        return not rest and type(said) is dict and all(0 < len(name) <= 40 for name in said) \
            and set(map(str, said.values())) <= {"line", "paragraph", "open", "close", "item", "erase", "undo", "all"}
    if kind == "statistics":
        return numbers(rest)
    # O dicionário é legível por decisão do projeto: termos, variantes, programa e uso. Uma frase inteira não cabe nele.
    if kind == "dictionary":
        terms = rest.pop("terms", None)
        fields = {"term": str, "heard": list, "program": str, "paused": bool, "uses": int, "learned": str}
        return not rest and type(terms) is list and all(
            type(term) is dict and all(type(value) is fields.get(name) for name, value in term.items()) and 0 < len(term.get("term", "")) <= 64
            and all(type(one) is str and 0 < len(one) <= 64 for one in term.get("heard", [])) for term in terms)
    return False


def judge_folder(folder, off, phrases, names=()):
    """O que ficou na pasta do programa. Devolve as falhas, em palavras.

    off exige que nada do que guarda conteúdo exista. phrases são os ditados, e names os termos, que só o dicionário pode ter.
    """
    faults, sizes = [], collections.Counter()
    for path in sorted(folder.rglob("*")):
        if path.is_dir():
            if path != folder / "historico":
                faults.append(f"pasta não prevista: {path.relative_to(folder)}")
            continue
        name = str(path.relative_to(folder))
        kind = kind_of(name)
        if not kind:
            faults.append(f"arquivo não previsto: {name}")
            continue
        try:
            data = path.read_bytes()
        except OSError:
            faults.append(f"sem leitura: {name}")
            continue
        sizes[kind] += len(data)
        # Apagar tudo deixa o dicionário no lugar, sem nenhum termo.
        blank = kind == "dictionary" and plain(kind, data) and not json.loads(data)["terms"]
        if off and kind not in CHOICES and not blank:
            faults.append(f"guarda conteúdo com tudo desligado: {name}")
        # Só existe enquanto uma importação não termina, e nenhuma está em curso no fim.
        if kind == "transfer" or name.endswith(".tmp"):
            faults.append(f"sobra de gravação: {name}")
        elif kind in SEALED:
            if not data.startswith(b"ENUNCY1") or len(data) < 100 or readable(data[8:]):
                faults.append(f"texto legível em arquivo cifrado: {name}")
        elif not plain(kind, data):
            faults.append(f"conteúdo fora do previsto: {name}")
        if holds(data, phrases):
            faults.append(f"frase de um ditado em {name}")
        if kind != "dictionary" and holds(data, names):
            faults.append(f"termo do dicionário em {name}")
    return faults, sizes


def encoded(texts):
    """Cada texto como está, em minúsculas e em maiúsculas, nos formatos em que um arquivo o teria."""
    return {form.encode(code) for text in texts for form in (text, text.lower(), text.upper(), text.capitalize()) for code in ("utf-8", "utf-16-le")} \
        | {json.dumps(text)[1:-1].encode() for text in texts}


def holds(data, texts):
    return any(part in data for part in encoded(texts))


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


def judge_network(path, processes, controls=2):
    """Só os controles, dois por rodada, podem aparecer, todos bloqueados."""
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
    print(f"rede: controles bloqueados {len(right)} de {controls}, eventos do programa {ours or 'zero'}, conexões permitidas do controle "
          f"{count['controle', 5156]}, falhas do log {broken}, PIDs desconhecidos {strangers}")
    return len(right) == controls == len(blocked) and len(set(right)) == controls and not ours and not count["controle", 5156] \
        and not broken and not strangers


def settled(target, born):
    """Verdadeiro se o arquivo existe e não muda desde antes de born, em FILETIME."""
    # Uma biblioteca de tipos é pedida pelo número dela dentro do arquivo, como em nome.dll\5.
    place = re.sub(r"(\.dll)\\\d+$", r"\1", target.split("\\", 3)[-1], flags=re.IGNORECASE)
    try:
        changed = os.stat(os.environ.get("SYSTEMDRIVE", "C:") + "\\" + place).st_mtime
    except (OSError, ValueError):
        return False
    return (changed + 11644473600) * 10_000_000 < born


def judge_files(path, processes, lives, needed, home, off=True, wanted=(), saving=False):
    """Escritas por processo. O cache e os registros do driver de vídeo são separados.

    Uma escrita sem abertura vista é do Windows quando vem em páginas inteiras, porque o processo foi
    acompanhado desde o início e só escreve por conta própria no que abriu. Qualquer outro tamanho reprova.
    O número de uma abertura já fechada também volta em páginas de outro arquivo. Vale só se o Windows marcou a escrita
    como paginação e o arquivo do nome antigo não muda desde antes de o programa abrir.
    home é a pasta do usuário da bancada. Só enuncy.exe grava nela, e só os arquivos de local_files(). Com off, só os de escolhas.
    saving aceita também o que a pessoa mandou salvar em Documentos.
    """
    names, written, changed = {}, collections.defaultdict(list), collections.Counter()
    total = reused = icons = 0
    opener = {}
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
            written[processes[pid][1], names.get(key, "desconhecido")].append((int(data.get("IOSize", "0"), 0), bool(int(data.get("IOFlags", "0"), 0) & PAGING)))
            opener[processes[pid][1]] = min(born, opener.get(processes[pid][1], born))
        elif number in (19, 26, 27, 30):
            changed[processes[pid][1], target or names.get(key, "desconhecido"), number] += 1
    controls = [sum(size for size, _ in parts) for (name, target), parts in written.items()
                if name == "audit_tests.exe" and re.search(r"\\controle-(antes|depois)\.bin$", target)]
    cache, other, own, system, logs = collections.Counter(), [], collections.Counter(), collections.Counter(), collections.Counter()
    base = (str(home / "AppData/Local/Enuncy")[2:]).lower()

    def shell(name, target):
        """Verdadeiro para o cache de ícones da conta da rodada, na parte em que a pessoa usa a janela de salvar."""
        at = target.lower().find(str(home / "AppData")[2:].lower())
        return saving and name == "enuncy.exe" and at >= 0 and ICONS.fullmatch(target[at + len(str(home / "AppData")[2:]):]) is not None

    def listed(name, target):
        """O tipo do arquivo, se este programa pode gravá-lo neste estado."""
        # \\Device\\HarddiskVolumeN\\pasta. O volume não importa, porque a pasta da bancada tem nome único.
        at = target.lower().find(base)
        if name == "enuncy.exe" and saving and str(home / "Documents")[2:].lower() + "\\" in target.lower():
            return "salvo pela pessoa"
        if name != "enuncy.exe" or at < 0:
            return None
        rest = target[at + len(base):].strip("\\")
        # A pasta do programa e a do histórico são criadas e removidas sem conteúdo.
        if rest.lower() in ("", "historico"):
            return "pasta" if not rest or not off else None
        kind = kind_of(rest)
        return kind if kind and (not off or kind in CHOICES) else None
    for (name, target), parts in written.items():
        size = sum(part for part, _ in parts)
        if name.startswith("enuncy"):
            if re.search(CACHE, target, re.IGNORECASE):
                cache[name] += size
            elif kind := listed(name, target):
                own[kind] += 1
            elif DRIVER.search(target):
                logs[target] += size
            elif shell(name, target):
                icons += size
            # Uma pasta não recebe páginas. O número dela foi reaproveitado por um arquivo cuja abertura não foi vista.
            elif (target == "desconhecido" or os.path.isdir(os.environ.get("SYSTEMDRIVE", "C:") + "\\" + target.split("\\", 3)[-1])) and all(part and part % PAGE == 0 for part, _ in parts):
                system[name] += size
            elif all(part and part % PAGE == 0 and paged for part, paged in parts) and settled(target, opener[name]):
                system[name] += size
            else:
                other.append((name, target, size))
    for (name, target, number), times in changed.items():
        if listed(name, target) or shell(name, target):
            continue
        # Só criar e apagar, e só na conta da rodada. Uma escrita já entrou em outras, acima.
        at = target.lower().find(str(home / "AppData")[2:].lower())
        if name.startswith("enuncy") and number in (26, 30) and at >= 0 and PROBE.fullmatch(target[at + len(str(home / "AppData")[2:]):]):
            continue
        if name.startswith("enuncy") and not re.search(CACHE, target, re.IGNORECASE):
            other.append((name, target, f"evento {number} x{times}"))
    opened = collections.Counter(processes[pid][1] for (pid, _) in names)
    print(f"escrita: eventos {total}, de outro programa com o mesmo PID {reused}, controles {controls}, cache do driver {dict(cache) or 'zero'}, outras {len(other)}, "
          f"arquivos abertos {dict(opened)}")
    print(f"arquivos do programa gravados, por tipo: {dict(own) or 'nenhum'}")
    if system:
        print(f"páginas gravadas pelo Windows em arquivos que o programa não abriu: {dict(system)} bytes")
    if icons:
        print(f"cache de ícones da janela de salvar: {icons} bytes")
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


# Os textos que tests/audit.cpp digita, e o que o dicionário da conta com tudo ligado tem.
TYPED = ["O sanfoneiro guardou a marimba no galpão.", "A jangada voltou carregada de carambola."]
TERMS = ["Zuleikha", "Zuleica"]
# Os nomes que a sessão ensina, com o que o motor costuma escrever.
TAUGHT = ["Thayná", "Tainá", "Taynná", "Kauê", "Cauê"]


def account(home, part, engine="", reviewer="", source=None):
    """Uma pasta do usuário só da rodada, com os arquivos que cada parte pede. source é a pasta de usuário que a parte copia."""
    for name in ("AppData/Local", "AppData/Roaming", "Documents", "Desktop"):
        (home / name).mkdir(parents=True)
    folder = home / "AppData/Local/Enuncy"
    if source:
        shutil.copytree(source / "AppData/Local/Enuncy", folder)
        return folder
    if part not in ("antiga", "ligado", "sessao", "numeros"):
        return folder
    folder.mkdir()

    def put(name, value):
        (folder / name).write_text(json.dumps(value, ensure_ascii=False, separators=(",", ":")) + "\n", encoding="utf-8", newline="\n")
    keys = {"start": "Ctrl+Mouse4", "pause": "Mouse4", "confirm": "Mouse5", "cancel": "Esc"}
    if part == "antiga":
        # Como os blocos D e E os deixavam.
        put("settings.json", {"version": 2, **keys, "suspended": False, "requirePause": True, "idleSeconds": 120, "startup": False})
        put("editor.json", {"version": 1, "theme": "dark", "compact": False, "width": 520, "height": 0, "x": 300, "y": 200, "review": True})
        put("profiles.json", {"version": 1, "programs": {"notepad.exe": "copy"}})
        return folder
    kept = {"version": 3, **keys, "suspended": False, "requirePause": False, "idleSeconds": 300, "startup": False, "microphone": "", "review": "direct", "preview": True,
            "power": "balanced", "engine": str(engine), "engineSeal": "", "reviewer": str(reviewer), "reviewerSeal": ""}
    if part in ("ligado", "numeros"):
        # Na sessão das estatísticas, quem liga a chave delas é a pessoa. O resto já está ligado, para a auditoria ver tudo junto.
        kept.update({"history": True, "drafts": True, "recovery": True, "learning": True, "statistics": part == "ligado"})
        put("dictionary.json", {"version": 1, "terms": [{"term": TERMS[0], "heard": [TERMS[1]]}]})
    if part == "numeros":
        # Sons ligados, e o último tamanho grande, para a sessão mostrar que o ditado começa na janela pequena mesmo assim.
        put("editor.json", {"version": 1, "theme": "system", "compact": False, "width": 660, "height": 0, "sounds": True,
                            "soundDictation": True, "soundWindow": True, "soundWarnings": True, "soundPanels": True})
    put("settings.json", kept)
    return folder


def keeping(folder, names=("history", "drafts", "recovery", "learning", "statistics")):
    """Verdadeiro se alguma destas chaves de Privacidade está ligada no arquivo."""
    try:
        kept = json.loads((folder / "settings.json").read_text(encoding="utf-8"))
    except (OSError, ValueError):
        return False
    return any(kept.get(name) is True for name in names)


class Vigil:
    """Olha a pasta de teste durante a rodada. Uma falha só conta se continuar na olhada seguinte, porque uma gravação pode estar no meio."""

    def __init__(self, folder, phrases, names):
        self.folder, self.phrases, self.names = folder, phrases, names
        self.seen, self.faults, self.last, self.looks, self.kept, self.counted = set(), set(), set(), 0, False, False
        self.stopping = threading.Event()
        self.thread = threading.Thread(target=self.run, daemon=True)

    def look(self):
        faults, sizes = judge_folder(self.folder, True, self.phrases, self.names)
        # Lida depois da pasta. Quem ligou uma chave no meio desta olhada já está coberto.
        self.kept |= keeping(self.folder)
        self.counted |= keeping(self.folder, ("statistics",))
        now = {fault for fault in faults if not fault.startswith("sobra de gravação") and not (self.kept and fault.startswith("guarda conteúdo"))}
        if "statistics" in sizes and not self.counted:
            now.add("statistics.json com a chave das estatísticas desligada")
        self.faults |= now & self.last
        self.last = now
        self.seen |= set(sizes)
        self.looks += 1

    def run(self):
        while not self.stopping.wait(1):
            # Um arquivo pode sair entre a lista e a leitura.
            with contextlib.suppress(OSError):
                self.look()

    def __enter__(self):
        self.thread.start()
        return self

    def __exit__(self, *_):
        self.stopping.set()
        self.thread.join()


def startup():
    """O valor do início com o Windows, só para comparar. Vazio se não existe."""
    import winreg
    try:
        with winreg.OpenKey(winreg.HKEY_CURRENT_USER, r"Software\Microsoft\Windows\CurrentVersion\Run") as key:
            return winreg.QueryValueEx(key, "Enuncy")
    except OSError:
        return None


def tallied(told):
    """O que o roteiro disse em cada passo: palavras no campo, e palavras e ditados do arquivo, ou None se ele não existe."""
    found = re.findall(r"^conta (\d+): no campo (\d+), statistics\.json: (?:palavras (-?\d+), ditados (-?\d+)|não existe)", told, re.MULTILINE)
    # Com o monitor, um aviso vem antes do primeiro passo e usa o número dele. Vale a última linha de cada um.
    return [(int(field), (int(words), int(times)) if words else None) for _, field, words, times in {row[0]: row for row in found}.values()]


# O que cada passo de tests/accept_figures.txt faz com o total: soma o que entrou no campo, não muda ou volta a zero.
# Antes de a pessoa ligar a chave, e logo depois de apagar, o arquivo não existe.
STEPS = "nada antes liga soma igual igual igual soma soma igual igual igual zera soma zera soma".split()
# E os de tests/accept_figures_again.txt, só com o que mudou depois da primeira sessão.
AGAIN = "nada liga soma igual igual soma".split()


def judge_tally(rows, steps=STEPS):
    """Compara, passo a passo, o arquivo com as palavras que entraram no campo. Devolve as falhas, em palavras."""
    if len(rows) != len(steps):
        return [f"a sessão tem {len(rows)} passos de {len(steps)}"]
    faults, total, times = [], 0, 0
    for at, (does, (field, kept)) in enumerate(zip(steps, rows), 1):
        if does == "zera":
            total = times = 0
        elif does == "soma":
            total, times = total + field, times + 1
            if not field:
                faults.append(f"passo {at}: nada entrou no campo")
        # Zerado pode ser sem arquivo ou com zero palavra.
        if (kept or (0, 0)) != (total, times):
            faults.append(f"passo {at}: esperadas {total} palavras em {times} ditados, no arquivo {kept or 'nada'}")
        if does in ("nada", "antes", "zera") and kept:
            faults.append(f"passo {at}: statistics.json existe")
    return faults


def judge_end(part, folder, phrases, vigil, rehearsed=False, source=None, told="", steps=STEPS):
    """O que ficou em uma conta de teste depois da rodada."""
    if source or part == "numeros":
        faults, sizes = judge_folder(folder, False, phrases, TERMS)
        faults += [f"durante a rodada, {fault}" for fault in vigil.faults]
        if source:
            old = source / "AppData/Local/Enuncy"
            for path in sorted(old.glob("*.json")):
                was, now = json.loads(path.read_text(encoding="utf-8")), json.loads((folder / path.name).read_text(encoding="utf-8"))
                faults += [f"{path.name} mudou em {name}" for name, value in was.items() if now.get(name) != value]
            if "statistics" in sizes:
                faults.append("statistics.json apareceu sem ninguém ligar a chave")
        elif not rehearsed:
            faults += [f"não apareceu em disco durante a sessão: {name}" for name in ("history", "statistics") if name not in vigil.seen]
            faults += judge_tally(tallied(told), steps)
        print(f"conta {part}: arquivos no fim {dict(sizes) or 'nenhum'}, vistos durante a rodada {sorted(vigil.seen) or 'nenhum'} em {vigil.looks} olhadas, falhas {len(faults)}")
        for fault in faults:
            print(f"  {fault}")
        return not faults
    # A sessão termina com tudo apagado. Os outros arquivos da conta só podem ser os que a pessoa mandou salvar.
    faults, sizes = judge_folder(folder, part != "ligado", phrases, TAUGHT if part == "sessao" else TERMS)
    if part == "sessao":
        # A contagem dos prazos não tem texto, e existe enquanto uma chave estiver ligada.
        faults = [fault for fault in faults if fault != "guarda conteúdo com tudo desligado: prazos"]
        # O ensaio pula os passos, e nada chega a ser guardado.
        faults += [f"não apareceu em disco durante a sessão: {name}" for name in ("history", "lessons", "dictionary") if name not in vigil.seen and not rehearsed]
    if part == "ligado":
        faults += [f"não apareceu em disco com tudo ligado: {name}" for name in ("history", "drafts", "recovery", "dictionary") if name not in vigil.seen]
    if part == "antiga" and (folder / "profiles.json").read_bytes().find(b"notepad.exe") < 0:
        faults.append("a escolha antiga de um programa se perdeu")
    faults += [f"durante a rodada, {fault}" for fault in vigil.faults]
    home = folder.parent.parent.parent
    saved = 0
    for path in home.rglob("*"):
        if not path.is_file() or path.is_relative_to(folder):
            continue
        place = str(path.relative_to(home))
        if part == "sessao" and path.parent == home / "Documents":
            saved += 1
            if contains(path, encoded([*phrases, *TAUGHT])) is not False:
                faults.append(f"conteúdo apagado no arquivo salvo pela pessoa: {place}")
        elif not re.search(CACHE, "\\" + place, re.IGNORECASE) and not (part == "sessao" and ICONS.fullmatch(place.removeprefix("AppData"))):
            faults.append(f"arquivo fora da pasta do programa: {place}")
        elif contains(path, encoded(phrases)) is not False:
            faults.append(f"conteúdo no cache: {place}")
    print(f"conta {part}: arquivos no fim {dict(sizes) or 'nenhum'}, vistos durante a rodada {sorted(vigil.seen) or 'nenhum'} em {vigil.looks} olhadas, "
          f"salvos pela pessoa {saved}, falhas {len(faults)}")
    for fault in faults:
        print(f"  {fault}")
    return not faults


def main():
    options = [item for item in sys.argv[1:] if item.startswith("--")]
    values = [item for item in sys.argv[1:] if not item.startswith("--")]
    again = "--repetir" in options
    commanding = "--comandos" in options
    figuring = "--estatisticas" in options
    paneling = "--paineis" in options or figuring
    chosen = [item for item in options if item.startswith("--partes=")]
    copies = [Path(item.partition("=")[2]).resolve() for item in options if item.startswith("--copia=")]
    places = [Path(item.partition("=")[2]).resolve() for item in options if item.startswith("--instalado=")]
    options = [item for item in options if item not in chosen and not item.startswith(("--copia=", "--instalado="))]
    installed = places[0] if len(places) == 1 else None
    if places and not (installed and all((installed / name).is_file() for name in SHIPPED)):
        sys.exit(__doc__)
    known = ["desligado", "copia" if figuring else "antiga", "ligado", "sessao"]
    parts = chosen[0].partition("=")[2].split(",") if chosen else known if paneling else ["perfil"]
    targeting = "--destinos" in options or commanding or paneling
    accepting = "--aceite" in options or again or targeting
    if len(values) not in ((2,) if figuring else (3,) if accepting else (2, 3)) or set(options) - {"--sem-monitor", "--vivo", "--fisico", "--ensaio", "--aceite", "--repetir", "--destinos", "--comandos", "--paineis", "--estatisticas"} \
            or len(chosen) > (1 if paneling else 0) or paneling and not set(parts) <= set(known) or bool(copies) > figuring \
            or figuring and ("--paineis" in options or "copia" in parts and not copies) or not all((copy / "AppData/Local/Enuncy").is_dir() for copy in copies):
        sys.exit(__doc__)
    engine, sounds = Path(values[0]).resolve(), Path(values[1]).resolve()
    seconds = values[2] if len(values) == 3 and not accepting else "60"
    monitored = "--sem-monitor" not in options
    script = ROOT / ("tests/accept_figures_again.txt" if figuring and again else "tests/accept_figures.txt" if figuring else "tests/accept_panels.txt" if paneling else "tests/accept_commands.txt" if commanding else "tests/accept_destinations.txt" if targeting else "tests/accept_again.txt" if again else "tests/accept.txt" if accepting else "tests/live.txt" if "--vivo" in options else "tests/physical.txt")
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
    if installed:
        os.environ["ENUNCY_INSTALADO"] = str(installed)
        print("programa instalado: " + ", ".join(f"{name} {digest(installed / name)[:16]}" for name in SHIPPED))
    wanted = markers(sounds)
    ok = True

    # O mesmo exame precisa achar o conteúdo num despejo de verdade.
    dump = work / "controle.dmp"
    made = subprocess.run([programs / "audit_tests.exe", "--dump", sounds, dump]).returncode == 0
    found = made and contains(dump, wanted)
    dump.unlink(missing_ok=True)
    if dictated:
        wanted += spoken(script)
    # Frases inteiras e, na busca final, as palavras que só elas têm.
    phrases = [*re.findall(r"> ([^¶\r\n]+)", script.read_text(encoding="utf-8")), *TYPED] if paneling else []
    phrases += {word for phrase in phrases for word in re.findall(r"\w{8,}", phrase)}
    if paneling:
        wanted += [text.encode(code) for text in TYPED for code in ("utf-8", "utf-16-le")] + [MARKER.encode(code) for code in ("utf-8", "utf-16-le")]
    elif targeting:
        wanted += left_behind()
    elif accepting:
        wanted += spoken(ROOT / "tests/accept_review.txt")
    print(f"controle da busca por conteúdo: {'encontrado' if found else 'inválido'}")
    ok &= bool(found)

    watched = [programs, engine, *([installed] if installed else []), *reports()]
    # Um arquivo novo precisa aparecer na comparação.
    probe = Path(os.environ["TEMP"]) / f"enuncy-controle-{channel}"
    before, closed = snapshot(watched)
    real = Path(os.environ["LOCALAPPDATA"]) / "Enuncy"
    kept, began = snapshot([real])[0], startup()
    probe.write_bytes(b"controle")
    if monitored:
        monitor = ROOT / "tests/monitor.ps1"
        inner = (f"'-NoProfile','-ExecutionPolicy','Bypass','-File','\"{monitor}\"','-Canal','{channel}','-Pasta','\"{work}\"','-Prazo','3600'"
                 + (f",'-Instalado','\"{installed}\"'" if installed else ""))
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
    everyone, turns = {}, []
    rounds = [(f"copia {at}", copy) for at, copy in enumerate(copies, 1)]
    # A sessão das estatísticas tem outra conta e outro julgamento.
    listed = [pair for part in parts for pair in (rounds if part == "copia" else [("numeros" if figuring and part == "sessao" else part, None)])]
    reviewer = Path(values[2]).resolve() if accepting and not figuring else ""
    for part, source in listed:
        output, home = work / part, work / f"conta {part}"
        output.mkdir()
        folder = account(home, part, engine, reviewer, source)
        environment = {**os.environ, "USERPROFILE": str(home), "LOCALAPPDATA": str(home / "AppData/Local")}
        # Direto em arquivo. Se este programa cair no meio, as respostas da pessoa continuam lá.
        told = output / "roteiro.txt"
        given = script if part in ("perfil", "sessao", "numeros") else "=" if part == "antiga" or source else "-"
        mode = ("--rehearse-panels" if rehearsed else "--panels") if paneling else "--rehearse-accept" if rehearsed else "--accept"
        print(f"== {part}", flush=True)
        with told.open("wb") as saved, Vigil(folder, phrases, TAUGHT if part == "sessao" else TERMS) as vigil:
            ran = subprocess.run([programs / "audit_tests.exe", *([mode, output, engine, given, "60", reviewer or "-", sounds] if accepting else
                                                               ["--rehearse" if rehearsed else "--live", output, engine, script, "60"]
                                                               if dictated else ["--audit", output, engine, sounds, seconds]),
                                  *(["--blocked"] if monitored else [])],
                                 stdout=saved, stderr=subprocess.STDOUT, env=environment)
        print(told.read_text(encoding="utf-8", errors="replace").strip())
        ok &= ran.returncode == 0
        processes, lives, rows = {}, {}, collections.Counter()
        listing = output / "processos.txt"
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
        ok &= asked and idle and bool(processes)
        ok &= judge_end(part, folder, phrases, vigil, rehearsed, source, told.read_text(encoding="utf-8", errors="replace"), AGAIN if again else STEPS)
        # Um PID pode voltar em outra conta. Se um dos donos é do programa, ele responde pelo evento.
        for pid, owner in processes.items():
            if pid not in everyone or owner[1].startswith("enuncy"):
                everyone[pid] = owner
        # Cada executável usado precisa ter aberturas vistas.
        needed = ["enuncy.exe"] if rehearsed or part == "antiga" or source else ["enuncy.exe", "enuncy_whisper.exe"] if figuring else ["enuncy.exe", "enuncy_whisper.exe", "enuncy_llama.exe"] if paneling \
            else PROGRAMS[:-1] if accepting and not again else ["enuncy.exe", "enuncy_whisper.exe"]
        turns.append((part, processes, lives, needed, home))
    if monitored:
        partial = work / "fim.parcial"
        partial.write_text("\n".join(map(str, everyone)) + "\n", encoding="ascii")
        partial.rename(work / "fim.txt")
        limit = time.monotonic() + 1800
        while not (work / "encerrado").exists() and time.monotonic() < limit:
            time.sleep(0.5)
        log = (work / "monitor.txt").read_text(encoding="utf-8-sig")
        print(log.strip())
        ok &= log.count("restaurado: sim") == 2 and "restaurado: nao" not in log and "monitor: concluido" in log
        ok &= "relatorios de falha do Windows: 0" in log and "erro provocado: recebido" in log and re.search(r"eventos perdidos: 0\s", log) is not None
        network, files = work / "rede.xml", work / "arquivos.xml"
        ok &= network.exists() and judge_network(network, everyone, 2 * len(turns))
        for part, processes, lives, needed, home in turns:
            print(f"== {part}")
            ok &= files.exists() and judge_files(files, processes, lives, needed, home, part in ("desligado", "antiga"), wanted, part == "sessao")
    same = snapshot([real])[0] == kept and startup() == began
    print(f"pasta de verdade e início com o Windows: {'intactos' if same else 'MUDARAM'}")
    ok &= same
    after, _ = snapshot(watched)
    probe.unlink()
    fresh = [path for path, state in after.items() if before.get(path) != state and path != probe]
    read = {path: contains(path, wanted) for path in fresh}
    states = collections.Counter(read.values())
    ours = [path for path in fresh if "enuncy" in str(path).lower() and not path.is_relative_to(ROOT)]
    if installed:
        ok &= not any(path.is_relative_to(installed) for path in fresh)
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
