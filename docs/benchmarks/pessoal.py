"""Campanha pessoal A2 v2. Sem acesso ao microfone."""
import json
import uuid
from array import array
from datetime import date, timedelta
from pathlib import Path

from corpus import FORMATO, autorizar, digest, exigir, ler, pcm, sem_link, tabela

BASE = Path(__file__).with_name("pessoal.txt")
PLANO = {f"p{n:02}": linha.split("|") for n, linha in
         enumerate(BASE.read_text(encoding="utf8").splitlines(), 1)}
TERMO = ("Confirmo que sou o único participante e usarei apenas minha voz e sons próprios. "
         "Autorizo captura, importação, reprodução e referências para avaliação local offline "
         "por 365 dias ou até terminar a avaliação, o que vier antes. Só eu posso acessar. "
         "Sem publicação, treinamento ou clonagem. Posso retirar a autorização fechando a "
         "ferramenta e excluindo a campanha, originais e cópias. Autorizo?")


# Rascunhos derivados exclusivamente dos roteiros públicos.
SUGESTOES = {
    "p01": ("Lei", "README e último commit no GitHub|Não alterar arquivos antes de explicar o problema"),
    "p02": ("No", "Backend em Python|pytest sem cache|Só os três primeiros erros"),
    "p03": ("A", "Dois cadernos|No sábado|Até quarenta e cinco reais"),
    "p04": ("Se", "Build do Docker falhou, conferir variáveis de ambiente|Passou, abrir pull request em rascunho e aguardar revisão"),
    "p05": ("O", "Mudanças no TypeScript|Comparar interfaces antiga e nova|Exemplo com React"),
    "p06": ("A", "Feira em doze de março às oito e meia|Sair quinze minutos antes|Levar uma sacola"),
    "p07": ("Cri", "Função em C++ para ler WAV|Duração em milissegundos|Sem carregar tudo na memória"),
    "p11": ("In", "Duas hipóteses para lentidão da API em Rust|Não aumentar timeout nem reiniciar servidor"),
    "p12": ("A", "Visual Studio Code|Hook de autenticação|Verificar se o token expira depois de vinte minutos"),
    "p13": ("Lem", "Devolver bicicleta em vinte e sete de agosto às dezoito horas|Taxa de doze reais e noventa centavos"),
    "p14": ("Se", "PostgreSQL com índice certo, manter schema|Caso contrário, propor migração reversível e estimar impacto"),
    "p15": ("Ex", "Em JSON|Preservar ordem original das colunas"),
    "p16": ("A", "Falta reservar salão para a festa|Verificar se cabem trinta pessoas sem a mesa do fundo"),
    "p17": ("No", "Windows e CMake|Release com CUDA|Registrar pico de memória da GPU"),
}


def rascunho(i):
    if i not in SUGESTOES:
        return {}
    silaba, fatos = SUGESTOES[i]
    revisao = {
        "p03": "Anota aí, comprar dois cadernos no sábado, por até quarenta e cinco reais.",
        "p15": "Exporte a lista em JSON e preserve a ordem original das colunas.",
        "p16": PLANO[i][1].replace("Hum... será", "Será"),
    }.get(i, PLANO[i][1])
    return dict(primeira_silaba=silaba, fatos=fatos.replace("|", "\n"), revisao=revisao,
                retificacao={"p03": "No sábado", "p15": "Em JSON"}.get(i, ""))


def dados(i):
    n = int(i[1:])
    return ("ajuste" if n <= 10 else "reserva",
            (["cotidiano"]*7 + ["longo", "silencio", "ruido"])[(n-1) % 10])


def gravar(p, itens, novo=False):
    destino = p if novo else p.with_name(uuid.uuid4().hex)
    with destino.open("x", encoding="utf8") as f:
        for item in itens:
            print(json.dumps(item, ensure_ascii=False), file=f)
    if not novo:
        destino.replace(p)


def consentir(r):
    hoje = date.today()
    gravar(r/"Tecnica/autorizacoes.jsonl", [dict(
        id="voz2", termo=TERMO, estado="ativo", finalidade="avaliacao-offline",
        derivados=True, distribuicao=False, data=str(hoje), validade=str(hoje+timedelta(days=365)),
        responsavel="titular", retirada="excluir campanha", fontes=["próprias"],
        avaliadores=["titular"], casos=list(PLANO))], True)


def permissao(r):
    a = tabela(ler(r, "Tecnica/autorizacoes.jsonl"))["voz2"]
    exigir(a["termo"] == TERMO and a["distribuicao"] is False, "Confira a autorização")
    for i in PLANO:
        autorizar(a, i, date.today())


def avaliar(i, bruto):
    classe = dados(i)[1]
    minimo, maximo = {"cotidiano": (5, 30), "longo": (60, 180)}.get(classe, (6, 15))
    exigir(minimo*32000 <= len(bruto) <= maximo*32000 and len(bruto)%2 == 0,
           f"Grave entre {minimo} e {maximo} segundos")
    amostras = array("h", bruto)
    pico = max(map(abs, amostras))
    exigir(pico < 32760, "Possível saturação. Reduza o ganho")
    if classe == "silencio":
        exigir(pico < 3000, "Som forte durante o silêncio")
    else:
        exigir(pico >= (300 if classe == "ruido" else 1500), "Volume muito baixo")
        if classe != "ruido":
            exigir(sum(abs(x) > 250 for x in amostras) > len(amostras)//50,
                   "Pouco sinal. Confira a fala")
    return bruto + bytes(-len(bruto) % 640)


def conferir(casos, fichas):
    exigir(set(casos) == set(PLANO), "plano v2")
    sessoes = {}
    for i, c in casos.items():
        f = fichas[i]
        parte, classe = dados(i)
        exigir((c["particao"], c["classe"]) == (parte, classe) and c["roteiro"] == i
               and c["grupo"] == ("voz2" if classe in ("longo", "cotidiano") else None)
               and c["autorizacao"] == "voz2" and f["estado"] == "conferida"
               and f["proposta"] == PLANO[i] and f["sessao"]
               and sessoes.setdefault(f["sessao"], parte) == parte, "protocolo v2")
    for campo in ("sha256", "origem"):
        itens = casos if campo == "sha256" else fichas
        exigir(len({x[campo] for x in itens.values()}) == len(PLANO), "duplicata")


class Campanha:
    def __init__(self, r):
        self.r = r
        self.t = r/"Tecnica"
        for p in (self.t, r/"Importar", r/"Gravacoes"):
            sem_link(p)
        exigir(not (self.t/"v2.lock").exists(), "Campanha congelada")
        self.sessao = uuid.uuid4().hex
        self.c, self.f = {}, {}
        if (self.t/"autorizacoes.jsonl").exists():
            permissao(r)
        for i in PLANO:
            if (self.t/i).exists():
                permissao(r)
                c, f = json.loads(ler(r, "Tecnica/"+i))
                exigir(c["id"] == f["id"] == i and f["proposta"] == PLANO[i], "Versão")
                avaliar(i, pcm(r, c))
                self.c[i], self.f[i] = c, f
        self.parte = "ajuste" if any(i not in self.c for i in list(PLANO)[:10]) else "reserva"
        self.relatorio()

    def relatorio(self):
        for nome, itens in (("manifesto", self.c), ("fichas", self.f)):
            gravar(self.t/(nome+".jsonl"), itens.values())
        gravar(self.t/"pendencias.jsonl", [dict(id=i, falta="gravar" if i not in self.c
               else "conferir") for i in PLANO if self.f.get(i, {}).get("estado") != "conferida"])

    def salvar(self, i, bruto, origem):
        exigir(not (self.t/"v2.lock").exists(), "Campanha congelada")
        permissao(self.r)
        parte, classe = dados(i)
        exigir(parte == self.parte and i not in self.c, "Abra outra sessão")
        b = avaliar(i, bruto)
        exigir(all(c["sha256"] != digest(b) and self.f[k]["origem"] != origem
                   for k, c in self.c.items()), "Áudio repetido")
        fala = classe in ("cotidiano", "longo")
        proposta = PLANO[i][1] if classe == "cotidiano" else ""
        caminho = f"Gravacoes/{i}-{uuid.uuid4().hex}.pcm"
        c = dict(id=i, tipo="audio", particao=parte, grupo="voz2" if fala else None,
                 classe=classe, formato=FORMATO, duracao_ms=len(b)//32, caminho=caminho,
                 sha256=digest(b), roteiro=i, autorizacao="voz2", literal=proposta,
                 revisao=proposta, fatos=[], retificacao=None)
        f = dict(id=i, sessao=self.sessao, origem=origem, proposta=PLANO[i],
                 estado="proposta", formato_origem=FORMATO, fatos_conferidos=False,
                 variantes_conferidas=False, cenarios=[PLANO[i][0]], regiao="pessoal",
                 ritmo=PLANO[i][0], primeira_silaba="")
        with (self.r/caminho).open("xb") as arq:
            arq.write(b)
        pcm(self.r, c)
        gravar(self.t/i, [[c, f]], True)
        self.c[i], self.f[i] = c, f
        self.relatorio()
