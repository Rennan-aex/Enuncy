"""Executor interno da A4. Acionado por rodadas-v2 sob monitor WFP."""
import ctypes as ct
import json
import os
import re
import secrets
import sys
from collections import defaultdict
from pathlib import Path

import a4
import executor
from corpus import digest, exigir, ler, raiz_local, sem_link
from preparar_a4 import BASE, DIR, conferir_dlls, sha
from pessoal import permissao


def salvar(p, dados):
    with p.open("x", encoding="utf8") as f:
        json.dump(dados, f, ensure_ascii=False, allow_nan=False)


def matriz():
    lotes = defaultdict(list)
    for fundo in ("normal", "carga"):
        for rodada, perfil, modo, fonte, caso in a4.plano():
            nome = f"{fundo}-{perfil}-{modo}-{fonte}-{rodada}"
            if rodada < 3:
                nome += "-" + caso
            lotes[nome].append(dict(fundo=fundo, rodada=rodada, perfil=perfil,
                                    modo=modo, fonte=fonte, caso=caso, aquecimento=False))
    return dict(sorted(lotes.items(), key=lambda kv: (
        kv[1][0]["fundo"] != "normal", kv[1][0]["perfil"] == "cpu",
        kv[1][0]["rodada"], a4.PERFIS.index(kv[1][0]["perfil"]))))


def tentativas(itens, dados):
    if itens[0]["rodada"] >= 3:
        aquecer = next(x for x in itens if dados["casos"][x["caso"]]["classe"] == "cotidiano"
                       and dados["casos"][x["caso"]]["textos"][x["fonte"]].strip())
        itens = [dict(aquecer, aquecimento=True), *itens]
    for x in itens:
        c = dados["casos"][x["caso"]]
        yield dict(x, **c, bruto=c["textos"][x["fonte"]], serie=dados["serie"])


def origem(tecnica):
    opcoes = []
    for pasta in tecnica.glob("a3-*"):
        arq = "normal-large-integral-vad-3-0.json"
        if (pasta/arq).is_file() and (pasta/arq.replace("large", "turbo16")).is_file():
            sem_link(pasta)
            sid = json.loads(ler(pasta, arq))["sessao"]
            exigir(re.fullmatch("[a-f0-9-]{36}", sid), "origem")
            opcoes.append((tecnica/("auditoria-" + sid), pasta))
    exigir(len(opcoes) == 1, "origem A3 ausente ou ambígua")
    casos, selo, textos = a4.congeladas(*opcoes[0])
    return selo, {i: dict(classe=c["classe"], literal=c["literal"], fatos=c["fatos"],
                          retificacao=c["retificacao"],
                          textos={k: textos[k, i] for k in a4.FONTES}) for i, c in casos.items()}


def assinatura(dados):
    return digest(json.dumps(dados, sort_keys=True).encode())


def preparar(pasta, build, camadas):
    selo, casos = origem(pasta.parent)
    fontes = {p.name: sha(p) for p in DIR.iterdir() if p.suffix in (".py", ".cpp", ".ps1")}
    dados = dict(selo=selo, casos=casos, fontes=fontes, python=sha(Path(sys.executable)),
                 ambiente=digest(ler(pasta.parent, "ambiente.json")),
                 inventario=digest(ler(build, "build.json")), camadas=camadas)
    dados["serie"] = assinatura(dados)
    salvar(pasta/"dados.json", dados)
    progresso = pasta.parent/("progresso-a4-" + dados["serie"])
    progresso.mkdir(exist_ok=True)
    sem_link(progresso)
    pendentes = []
    diarios = {}
    for nome, itens in matriz().items():
        if (progresso/("medidas-"+nome+".json")).exists():
            recuperar(progresso, pasta, nome, itens, dados, diarios)
        else:
            pendentes.append(nome)
    salvar(pasta/"fila.json", dict(serie=dados["serie"], lotes=pendentes))


def recuperar(progresso, atual, nome, itens, dados, diarios=None):
    etapa = "medidas-" + nome
    recibo = json.loads(ler(progresso, etapa+".json"))
    exigir(recibo["etapa"] == etapa and re.fullmatch("[a-f0-9-]{36}", recibo["sessao"]), "recibo")
    pasta = atual.parent/("auditoria-" + recibo["sessao"])
    sem_link(pasta)
    if diarios is None:
        diarios = {}
    if pasta not in diarios:
        linhas = [s.partition(" ")[2] for s in ler(pasta, "monitor.txt").decode().splitlines()]
        diarios[pasta] = linhas, {s: i for i, s in enumerate(linhas) if " PID " in s}
    diario, posicoes = diarios[pasta]
    exigir((pasta == atual or diario[-1] == "RESTAURADO") and "controle OK" in diario,
           "restauração ou controle")
    arquivos = {}
    for chave in (etapa+".txt", etapa+"-erro.txt", "medidas/"+nome+".json",
                  "medidas/"+nome+".jsonl"):
        b = ler(pasta, chave)
        exigir(digest(b) == recibo["arquivos"][chave.replace("/", chr(92))].lower(), "hash")
        arquivos[chave] = b
    pid = arquivos[etapa+".txt"].splitlines()[0].decode()
    exigir(re.fullmatch("PID [1-9][0-9]*", pid), "PID")
    pos = posicoes[etapa+" "+pid]
    exigir(diario[pos+1:pos+4] == ["Saida 0", "EVENTOS "+pid[4:]+" 0 0", etapa+" OK"], "WFP")
    linhas = [json.loads(s) for s in arquivos["medidas/"+nome+".jsonl"].splitlines()]
    final, recursos = linhas.pop(), linhas.pop()
    exigir(not recursos["falha"] and recursos["recursos"] and final["carga_ms"] >= 0, "recursos")
    for x, esperado in zip(linhas, tentativas(itens, dados), strict=True):
        exigir(all(x[k] == v for k, v in esperado.items()) and x["resultado"] == "ok"
               and x["fim_ms"] >= x["inicio_ms"] >= 0 and x["pausa_ms"] >= 0, "tentativa")
    return linhas, recursos["recursos"], final["carga_ms"]


class Motor:
    def __init__(self, build, perfil, camadas):
        self.build, self.perfil, self.camadas = build, perfil, camadas

    def abrir(self, arquivo=None):
        d = self.build/("cpu" if self.perfil == "cpu" else "cuda")
        self.busca = os.add_dll_directory(str(d))
        if self.camadas:
            self.cuda = ct.CDLL(str(d/"ggml-cuda.dll"))
        self.lib = lib = ct.CDLL(str(d/"a4.dll"))
        lib.abrir.argtypes = [ct.c_char_p, ct.c_int, ct.c_char_p]
        lib.gerar.argtypes = [ct.c_char_p, ct.c_char_p, ct.c_int]
        lib.fechar.argtypes = []
        lib.fechar.restype = None
        nome = "pequeno" if self.perfil == "cpu" else self.perfil
        peso = self.build.parent/(arquivo or nome+".gguf")
        sem_link(peso)
        codigo = lib.abrir(bytes(peso), self.camadas, bytes(d))
        exigir(codigo == 0, f"carga {codigo}")
        lib.formato.argtypes = []
        lib.formato.restype = ct.c_char_p
        self.template = lib.formato().decode()
        exigir(all(t in self.template for t in ("<|im_start|>", "<|im_end|>", "assistant")),
               "template de conversa")
        if self.perfil in ("pequeno", "cpu", "grande"):
            exigir("enable_thinking" in self.template, "modo sem raciocínio")
        return lambda s: a4.gerar(lib, s, self.perfil)

    def fechar(self):
        self.lib.fechar()
        self.busca.close()


def executar(pasta, build, nome):
    dados = json.loads(ler(pasta, "dados.json"))
    serie = dados.pop("serie")
    exigir(serie == assinatura(dados) and serie == json.loads(ler(pasta, "fila.json"))["serie"]
           and dados["inventario"] == digest(ler(build, "build.json"))
           and dados["selo"] == digest(ler(pasta.parent, "v2.lock")), "série")
    dados["serie"] = serie
    permissao(pasta.parent.parent)
    exigir(all(sha(DIR/k) == v for k, v in dados["fontes"].items()), "fontes alteradas")
    itens = matriz()[nome]
    perfil = itens[0]["perfil"]
    motor = Motor(build, perfil, dados["camadas"][perfil])
    ambiente = json.loads(ler(pasta, "medidas/"+nome+".json").decode("utf-8-sig"))
    with (pasta/"medidas"/(nome+".jsonl")).open("x", encoding="utf8") as f:
        def gravar(obj):
            print(json.dumps(obj, allow_nan=False), file=f, flush=True)
        carga = a4.medir_lote(ambiente, motor.abrir, motor.fechar, tentativas(itens, dados), gravar)
        gravar(dict(carga_ms=carga))


def main(acao, destino, compilacao, *args):
    pasta, build = map(raiz_local, (destino, compilacao))
    exigir(pasta.parent.name == "Tecnica" and build.parent == raiz_local(BASE), "local")
    if acao == "ausente":
        conferir_dlls(build, json.loads(ler(build, "build.json")))
        motor = Motor(build, "cpu", 0)
        try:
            motor.abrir("ausente.gguf")
        except FileNotFoundError as erro:
            exigir(Path(erro.filename) == build.parent/"ausente.gguf", "controle ausente")
            return
        raise ValueError("controle ausente")
    if acao == "prova":
        conferir_dlls(build, json.loads(ler(build, "build.json")))
        perfil, camadas = args
        motor = Motor(build, perfil, int(camadas))
        gerar = motor.abrir()
        try:
            teste = a4.revisar("Marque terça. Não, quarta.", "incremental", gerar)
            exigir(teste["invalidado"], "prova")
            teste["preservou_quarta"] = "quarta" in teste["revisao"].lower()
            teste["template"] = motor.template
            teste["camadas"] = motor.camadas
            salvar(pasta/("prova-"+perfil+".json"), teste)
        finally:
            motor.fechar()
    elif acao == "preparar":
        preparar(pasta, build, dict(zip(a4.PERFIS, map(int, args), strict=True)))
    elif acao == "lote":
        executar(pasta, build, args[0])
    elif acao == "resumo":
        from resumo_a4 import concluir
        concluir(pasta, secrets.randbits(128))
    else:
        raise ValueError("ação")


if __name__ == "__main__":
    sys.addaudithook(executor.bloquear)
    print("PID", os.getpid(), flush=True)
    main(*sys.argv[1:])
    exigir(not executor.tentativas, "rede")
