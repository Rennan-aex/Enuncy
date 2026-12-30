// Privacidade, histórico e rascunhos no disco, de F8. As janelas ficam em uma área de trabalho própria, com pasta e registro do teste.
// Os textos são fictícios, e o relógio e a chave da cifra são do teste quando ele precisa mudar os dois.
#include <d3d11.h>
#include <dxgi1_2.h>
#include <shellscalingapi.h>
#include <wrl/client.h>

#include <bit>
#include "aside.hpp"
#include "opened.hpp"
#include "outside.hpp"
#include "panel_window.hpp"
#include "transfer.hpp"
#include "tally_file.hpp"
#include "vault.hpp"
#include "word_file.hpp"

namespace {
constexpr Keep kinds[]{Keep::history, Keep::drafts, Keep::recovery, Keep::learning};
fs::path file(Store id) { return folder->file(id); }
const fs::path& home() { return folder->profile.directory; }
// 24 de dezembro de 2026.
constexpr int eve = 20811;
std::atomic<int> today = eve;
VaultSetup timed(const char* key = "Enuncy") { return {[] { return Moment{today, 600}; }, key}; }
Settings keeping(bool history, bool drafts, bool recovery, int days = 30) {
    Settings s;
    // A contagem do aprendizado segue as outras, para os mesmos testes valerem para ela.
    s.learning = drafts;
    s.history = history; s.drafts = drafts; s.recovery = recovery; s.history_days = days;
    return s;
}
Entry entry(int day, int minute, const wchar_t* text) { return {fresh_id(), day, minute, L"Bloco de Notas", text}; }
// Todos os arquivos da pasta, com o caminho a partir dela.
std::map<std::wstring, std::string> disk() {
    std::map<std::wstring, std::string> all;
    std::error_code error;
    for (fs::recursive_directory_iterator it(home(), error), end; !error && it != end; it.increment(error)) {
        std::error_code gone;
        // fs::relative consulta o disco e lança uma exceção se o arquivo estiver sendo apagado.
        if (it->is_regular_file(gone)) all[it->path().lexically_relative(home()).wstring()] = read_bytes(it->path());
    }
    return all;
}
void restore(const std::map<std::wstring, std::string>& files) {
    fs::remove_all(home());
    fs::create_directories(home() / L"historico");
    for (const auto& [name, bytes] : files) write_bytes(home() / name, bytes);
}
bool on_paper(Store id) { return std::ranges::any_of(disk(), [&](const auto& f) { return recognize(f.first) == id; }); }
// A frase aparece em algum arquivo, em qualquer das escritas do Windows.
bool legible(std::wstring_view text) {
    const auto narrow_one = narrow(text);
    const std::string wide(reinterpret_cast<const char*>(text.data()), text.size() * 2);
    return std::ranges::any_of(disk(), [&](const auto& f) { return f.second.find(narrow_one) != f.second.npos || f.second.find(wide) != f.second.npos; });
}
std::vector<std::wstring> texts(const History& list) {
    std::vector<std::wstring> all;
    for (const auto& e : list) all.push_back(e.text);
    return all;
}
using Texts = std::vector<std::wstring>;
Texts texts(const std::vector<Stowed>& list) {
    Texts all;
    for (const auto& e : list) all.push_back(e.text);
    return all;
}
// O que o cofre leria agora, com a mesma conta.
Texts stowed(Keep kind) { Vault vault(home(), timed()); return texts(vault.read(kind)); }
Texts filed() { Vault vault(home(), timed()); return texts(vault.list()); }

// ---------- o cofre, sem janela ----------

bool sealed() {
    const auto history = L"Marina confirmou a bancada de granito", draft = L"Medidas da estante de pinho", current = L"Ligar para a marcenaria amanhã";
    {
        Vault vault(home(), timed());
        vault.allow(keeping(true, true, true));
        CHECK(vault.add(entry(eve, 852, history)) && vault.add(entry(eve, 853, L"Segundo ditado do dia")));
        CHECK(vault.write(Keep::drafts, {{1, 1, draft}}) && vault.write(Keep::recovery, {{2, 1, current}}));
    }
    CHECK(disk().size() == 4 && disk().contains(L"historico\\2026-12-24") && disk().contains(L"rascunhos") && disk().contains(L"recuperacao") && disk().contains(L"prazos"));
    for (const auto* text : {history, draft, current, L"Segundo ditado", L"Bloco de Notas", L"Marina", L"estante"}) CHECK(!legible(text));
    for (const auto& [name, bytes] : disk()) CHECK(recognize(name));
    CHECK((filed() == Texts{L"Segundo ditado do dia", history}) && stowed(Keep::drafts) == Texts{draft} && stowed(Keep::recovery) == Texts{current});

    // Com outra chave, que faz as vezes de outra conta, nada abre, nada trava e nada muda.
    const auto before = disk();
    {
        Vault other(home(), timed("outra conta"));
        other.allow(keeping(true, true, true));
        other.sweep();
        CHECK(other.list().empty() && other.read(Keep::drafts).empty() && other.read(Keep::recovery).empty());
        CHECK(other.stock(Keep::history).shut == 1 && other.stock(Keep::drafts).shut == 1 && other.stock(Keep::history).items == 0 && other.stock(Keep::history).bytes);
        CHECK(disk() == before);
        // O que é novo vai para outro arquivo, ao lado.
        CHECK(other.add(entry(eve, 900, L"da outra conta")) && other.write(Keep::drafts, {{3, 1, L"rascunho da outra"}}) && other.write(Keep::recovery, {}));
        CHECK(texts(other.list()) == Texts{L"da outra conta"});
        // Um rascunho a menos só leva o arquivo dela.
        CHECK(other.write(Keep::drafts, {}) && disk().contains(L"historico\\2026-12-24-2") && !disk().contains(L"rascunhos-2"));
        CHECK(other.drop_day(eve).empty());
        for (const auto& [name, bytes] : before) CHECK(disk().contains(name) && (name == L"prazos" || disk().at(name) == bytes));
        CHECK(disk().size() == before.size());
    }
    CHECK((filed() == Texts{L"Segundo ditado do dia", history}));

    // Vazio, cortado, trocado ou de outro tipo: também fica como está, e a gravação nova não o substitui.
    const auto good = before.at(L"rascunhos");
    auto flipped = good;
    flipped[good.size() / 2] ^= 1;
    for (const auto& bad : {std::string(), std::string("qualquer coisa"), good.substr(0, good.size() / 2), flipped, before.at(L"recuperacao")}) {
        write_bytes(home() / L"rascunhos", bad);
        Vault vault(home(), timed());
        vault.allow(keeping(true, true, true));
        CHECK(vault.read(Keep::drafts).empty() && vault.stock(Keep::drafts).shut == 1);
        CHECK(vault.write(Keep::drafts, {{4, 1, L"novo"}}) && read_bytes(home() / L"rascunhos") == bad && stowed(Keep::drafts) == Texts{L"novo"});
        CHECK(vault.write(Keep::drafts, {}) && read_bytes(home() / L"rascunhos") == bad && !fs::exists(home() / L"rascunhos-2"));
    }
    // Mudado por fora depois de lido, também não é substituído.
    write_bytes(home() / L"rascunhos", good);
    {
        Vault vault(home(), timed());
        vault.allow(keeping(true, true, true));
        CHECK(vault.read(Keep::drafts).size() == 1);
        write_bytes(home() / L"rascunhos", before.at(L"recuperacao"));
        CHECK(vault.write(Keep::drafts, {{1, 1, L"mudado"}}) && read_bytes(home() / L"rascunhos") == before.at(L"recuperacao") && vault.write(Keep::drafts, {}) && fs::exists(home() / L"rascunhos"));
    }
    // Com um arquivo de rascunhos que ninguém leu, escrever não passa por cima dele.
    fs::remove(home() / L"rascunhos-2");
    write_bytes(home() / L"rascunhos", good);
    {
        Vault vault(home(), timed());
        vault.allow(keeping(true, true, true));
        CHECK(vault.write(Keep::drafts, {{5, 1, L"sem ler antes"}}) && read_bytes(home() / L"rascunhos") == good && stowed(Keep::drafts).size() == 2);
    }
    return true;
}

HANDLE hold(const fs::path& path, DWORD share = FILE_SHARE_READ) { return CreateFileW(path.c_str(), GENERIC_READ, share, nullptr, OPEN_EXISTING, 0, nullptr); }
bool absent(const fs::path& path) { return GetFileAttributesW(path.c_str()) == INVALID_FILE_ATTRIBUTES; }

// Desligado, o cofre recusa por conta própria, mesmo que alguém peça.
bool shut() {
    Vault vault(home(), timed());
    for (int only = -1; only < 3; ++only) {
        vault.allow(keeping(only == 0, only == 1, only == 2));
        vault.add(entry(eve, 600, L"nunca"));
        vault.write(Keep::drafts, {{1, 1, L"nunca"}});
        vault.write(Keep::recovery, {{2, 1, L"nunca"}});
        CHECK(on_paper(Store::history) == (only == 0) && on_paper(Store::drafts) == (only == 1) && on_paper(Store::recovery) == (only == 2));
        for (const auto kind : {Keep::history, Keep::drafts, Keep::recovery}) CHECK(vault.erase(kind).empty());
    }
    return true;
}
bool erased() {
    CHECK(shut());
    today = eve;
    Vault vault(home(), timed());
    vault.allow(keeping(true, true, true));
    const auto fill = [&] {
        for (const int day : {eve - 1, eve}) for (int i = 0; i < 3; ++i) if (!vault.add(entry(day, 600 + i, (std::to_wstring(day) + L" " + std::to_wstring(i)).c_str()))) return false;
        return vault.write(Keep::drafts, {{1, 1, L"um"}, {2, 1, L"dois"}}) && vault.write(Keep::recovery, {{3, 1, L"três"}}) && vault.write(Keep::learning, {{4, 1, L"c\t1\tmas\tmais"}});
    };
    const auto day_file = [](int day) { return home() / (L"historico\\" + std::format(L"2026-12-{}", 24 + day - eve)); };
    CHECK(fill() && vault.list().size() == 6);
    // Um item, e os vizinhos ficam. O último do dia leva o arquivo junto.
    const auto list = vault.list();
    CHECK(vault.drop(list[1]).empty() && vault.list().size() == 5 && vault.list()[1] == list[2]);
    CHECK(vault.drop(list[1]).empty() && vault.list().size() == 5);
    CHECK(vault.drop(list[0]).empty() && vault.drop(list[2]).empty() && absent(day_file(eve)) && vault.list().size() == 3);
    // Um dia, com a cópia temporária que uma queda deixou. O dia ao lado fica.
    CHECK(vault.add(entry(eve, 700, L"de hoje")));
    write_bytes(day_file(eve - 1) += L".99999999.tmp", "metade");
    // Um arquivo do mesmo dia que não abre, e que a pessoa não vê, também fica.
    const auto locked_file = day_file(eve - 1) += L"-2";
    write_bytes(locked_file, "de outra conta");
    // Só o que a pessoa viu sai com o dia.
    {
        const auto day = vault.list();
        std::set<Id> known;
        for (const auto& one : day) if (one.day == eve - 1 && known.size() < 2) known.insert(one.id);
        CHECK(vault.drop_day(eve - 1, &known).empty() && vault.list().size() == day.size() - 2);
    }
    CHECK(vault.drop_day(eve - 1).empty() && texts(vault.list()) == Texts{L"de hoje"} && disk().size() == 6 && read_bytes(locked_file) == "de outra conta");
    fs::remove(locked_file);
    // Um tipo, e os outros ficam. Uma cópia temporária e um arquivo que não abre saem junto. O que não é do Enuncy, não.
    for (const auto kind : kinds) {
        for (const auto each : kinds) vault.erase(each);
        CHECK(fill());
        const auto name = std::ranges::find(local_files(), store_of(kind), &LocalFile::id)->name;
        const auto base = kind == Keep::history ? home() / name / L"2026-12-20" : home() / name;
        write_bytes(fs::path(base) += L".99999999.tmp", "metade");
        write_bytes(fs::path(base) += L"-7", "de outra conta");
        write_bytes(home() / L"historico\\notas da pessoa.txt", "não é do Enuncy");
        write_bytes(home() / L"rascunhos.bak", "não é do Enuncy");
        CHECK(vault.erase(kind).empty());
        for (const auto each : kinds) CHECK(on_paper(store_of(each)) == (each != kind));
        CHECK(fs::exists(home() / L"historico\\notas da pessoa.txt") && fs::exists(home() / L"rascunhos.bak"));
        fs::remove(home() / L"historico\\notas da pessoa.txt");
        fs::remove(home() / L"rascunhos.bak");
    }
    for (const auto each : kinds) CHECK(vault.erase(each).empty());
    CHECK(!fs::exists(home() / L"historico"));

    // Em uso por outro programa, com ou sem licença para apagar, o arquivo é informado e nunca dado como apagado.
    for (const DWORD share : {DWORD{FILE_SHARE_READ}, DWORD{0}}) {
        CHECK(fill());
        const auto held = hold(day_file(eve), share);
        const auto left = vault.erase(Keep::history);
        CHECK(held != INVALID_HANDLE_VALUE && left == Vault::Left{L"historico\\2026-12-24"} && !absent(day_file(eve)) && absent(day_file(eve - 1)));
        // O que chega depois vai para outro arquivo, para a nova tentativa não o levar.
        CHECK(vault.add(entry(eve, 900, L"depois")) && fs::exists(home() / L"historico\\2026-12-24-2"));
        CHECK(vault.erase(left) == left);
        CloseHandle(held);
        CHECK(vault.add(entry(eve, 901, L"depois ainda")));
        CHECK(vault.erase(left).empty() && absent(day_file(eve)) && (texts(vault.list()) == Texts{L"depois ainda", L"depois"}));
        vault.erase(Keep::history);
        // Um item de um arquivo preso também não é dado como apagado.
        CHECK(fill());
        const auto items = vault.list();
        const auto again = hold(day_file(eve));
        CHECK(vault.drop(items[0]).size() == 1 && vault.list().size() == 6 && vault.drop_day(eve).size() == 1);
        CloseHandle(again);
        CHECK(vault.erase({L"historico\\2026-12-24"}).empty() && vault.list().size() == 3);
        for (const auto each : kinds) CHECK(vault.erase(each).empty());
    }
    // Os rascunhos também esperam quem os prende, sem criar outra versão.
    CHECK(vault.write(Keep::drafts, {{1, 1, L"um"}}));
    const auto held = hold(home() / L"rascunhos");
    CHECK(!vault.write(Keep::drafts, {{1, 1, L"um e meio"}}) && !vault.write(Keep::drafts, {}));
    CloseHandle(held);
    CHECK(vault.write(Keep::drafts, {{1, 1, L"um e meio"}}) && stowed(Keep::drafts) == Texts{L"um e meio"} && vault.write(Keep::drafts, {}) && !on_paper(Store::drafts));
    // Desligado, nada mais entra, nem o que já estava a caminho.
    vault.allow(keeping(false, false, false));
    CHECK(vault.add(entry(eve, 1, L"não")) && vault.write(Keep::drafts, {{1, 1, L"não"}}) && vault.write(Keep::recovery, {{1, 1, L"não"}}));
    vault.sweep();
    CHECK(disk().empty());
    return true;
}

bool expire() {
    const auto open = [](int day, int days = 7) {
        today = day;
        Vault vault(home(), timed());
        vault.allow(keeping(true, true, true, days));
        vault.sweep();
        return vault.list().size();
    };
    const auto put = [](int day, const wchar_t* text) {
        today = day;
        Vault vault(home(), timed());
        vault.allow(keeping(true, true, true, 7));
        vault.sweep();
        return vault.add(entry(day, 600, text));
    };
    const auto clear = [] { fs::remove_all(home()); fs::create_directories(home()); };
    // Um por dia, por vinte dias. Ficam os sete últimos.
    for (int i = 0; i < 20; ++i) CHECK(put(eve + i, std::to_wstring(i).c_str()) && filed().size() == std::min<std::size_t>(i + 1, 7));
    CHECK(filed().front() == L"19" && filed().back() == L"13");
    // O computador ficou um mês desligado. O salto só vale inteiro na data seguinte.
    CHECK(open(eve + 50) == 6 && open(eve + 50) == 6 && open(eve + 51) == 0);
    // Relógio adiantado por engano e corrigido: o que ainda vale continua.
    clear();
    CHECK(put(eve, L"vale") && open(eve + 400) == 1 && open(eve + 1) == 1 && open(eve + 2) == 1);
    // Atrasado de propósito, dia após dia, ele não prolonga sem limite.
    clear();
    CHECK(put(eve, L"vale"));
    int left = 0;
    for (int i = 1; i <= 20 && open(eve - i); ++i) left = i;
    CHECK(left == 6);
    // Um dia que se repete depois de o relógio voltar não herda a idade do outro.
    clear();
    CHECK(put(eve, L"antes"));
    for (int i = 1; i <= 5; ++i) CHECK(open(eve + i) == 1);
    CHECK(put(eve, L"de novo") && filed().size() == 2 && open(eve + 1) == 1 && filed() == Texts{L"de novo"});
    // Até apagar não tem prazo, e trocar o prazo conta desde a gravação.
    clear();
    CHECK(put(eve, L"longo"));
    for (int i = 1; i <= 40; ++i) CHECK(open(eve + i, 0) == 1);
    {
        Vault vault(home(), timed());
        vault.allow(keeping(true, true, true, 0));
        CHECK(vault.beyond(30) == 1 && vault.beyond(90) == 0 && vault.beyond(0) == 0 && vault.list().size() == 1);
    }
    CHECK(open(eve + 40, 90) == 1 && open(eve + 40, 30) == 0);
    // Sem a contagem, ou com ela estragada, nada que ainda vale sai.
    clear();
    CHECK(put(eve, L"primeiro") && put(eve + 3, L"segundo"));
    for (const auto* bytes : {"", "estragado"}) {
        if (*bytes) write_bytes(home() / L"prazos", bytes);
        else fs::remove(home() / L"prazos");
        CHECK(open(eve + 4) == 2 && (!*bytes || read_bytes(home() / L"prazos") == bytes));
    }
    // Os rascunhos duram sete dias desde a última mudança. A recuperação, até o ditado terminar.
    clear();
    today = eve;
    {
        Vault vault(home(), timed());
        vault.allow(keeping(false, true, true));
        const auto count = vault.sweep();
        CHECK(vault.write(Keep::drafts, {{1, count, L"velho"}, {2, count + 3, L"mudado depois"}}) && vault.write(Keep::recovery, {{3, count, L"em curso"}}));
    }
    for (int i = 1; i <= 6; ++i) { open(eve + i); CHECK(stowed(Keep::drafts).size() == 2); }
    open(eve + 7);
    CHECK(stowed(Keep::drafts) == Texts{L"mudado depois"} && stowed(Keep::recovery) == Texts{L"em curso"});
    // O programa aberto por dias aplica o prazo em cada data nova, sem reescrever o que não mudou.
    for (int i = 8; i <= 10; ++i) open(eve + i);
    CHECK(!on_paper(Store::drafts) && stowed(Keep::recovery) == Texts{L"em curso"});
    // A contagem das correções dura 30 dias desde a última. O par que a pessoa recusou fica, para não perguntar de novo.
    clear();
    today = eve;
    {
        Vault vault(home(), timed());
        vault.allow(keeping(false, true, true));
        const auto count = vault.sweep();
        CHECK(vault.write(Keep::learning, {{1, count, L"c\t1\tmas\tmais"}, {2, count + 3, L"r\t1\tcloud\tClaude"}, {3, count, L"x\t1\tRenan\tRennan"}}));
    }
    for (int i = 1; i <= 29; ++i) open(eve + i);
    CHECK(stowed(Keep::learning).size() == 3);
    open(eve + 30);
    CHECK((stowed(Keep::learning) == Texts{L"r\t1\tcloud\tClaude", L"x\t1\tRenan\tRennan"}));
    for (int i = 31; i <= 33; ++i) open(eve + i);
    CHECK(stowed(Keep::learning) == Texts{L"x\t1\tRenan\tRennan"});
    // Uma sobra de um processo que caiu sai ao abrir.
    write_bytes(home() / L"rascunhos.99999999.tmp", "metade");
    open(eve + 10);
    CHECK(!fs::exists(home() / L"rascunhos.99999999.tmp"));
    return true;
}

// Uma queda em cada passo das gravações. O último estado gravado volta inteiro.
int steps_left = 0;
int fall(int argc, wchar_t** argv) {
    if (argc < 5) return 1;
    steps_left = _wtoi(argv[3]);
    today = eve;
    Vault vault(argv[4], timed());
    vault.allow(keeping(true, true, true));
    vault.sweep();
    vault.read(Keep::drafts);
    vault.read(Keep::recovery);
    passing = [](const char*) { if (!steps_left--) TerminateProcess(GetCurrentProcess(), 77); };
    const auto step = [] { passing(""); };
    bool ok = vault.add(entry(eve, 700, L"terceiro"));
    step();
    // O ditado em curso é posto de lado: entra em um arquivo antes de sair do outro.
    ok &= vault.write(Keep::drafts, {{1, 1, L"guardado"}, {2, 1, L"em curso"}});
    step();
    ok &= vault.write(Keep::recovery, {});
    step();
    ok &= vault.drop(vault.list().back()).empty();
    step();
    ok &= vault.erase(Keep::history).empty();
    step();
    return ok ? 0 : 1;
}
bool falls() {
    today = eve;
    {
        Vault vault(home(), timed());
        vault.allow(keeping(true, true, true));
        CHECK(vault.add(entry(eve, 600, L"primeiro")) && vault.add(entry(eve, 601, L"segundo")) && vault.write(Keep::drafts, {{1, 1, L"guardado"}}) && vault.write(Keep::recovery, {{2, 1, L"em curso"}}));
    }
    const auto start = disk();
    wchar_t self[32768];
    GetModuleFileNameW(nullptr, self, 32768);
    std::set<Texts> seen_lists;
    int step = 0;
    for (bool finished = false; !finished; ++step) {
        CHECK(step < 60);
        restore(start);
        auto line = L"\"" + std::wstring(self) + L"\" fall x " + std::to_wstring(step) + L" \"" + home().wstring() + L"\"";
        STARTUPINFOW info{sizeof(info)};
        PROCESS_INFORMATION child{};
        CHECK(CreateProcessW(nullptr, line.data(), nullptr, nullptr, FALSE, CREATE_NO_WINDOW, nullptr, nullptr, &info, &child));
        WaitForSingleObject(child.hProcess, INFINITE);
        DWORD code = 0;
        GetExitCodeProcess(child.hProcess, &code);
        CloseHandle(child.hThread);
        CloseHandle(child.hProcess);
        CHECK(code == 0 || code == 77);
        finished = code == 0;
        for (const auto& [name, bytes] : disk()) CHECK(recognize(name));
        const auto list = filed();
        seen_lists.insert(list);
        CHECK((list == Texts{L"segundo", L"primeiro"}) || (list == Texts{L"terceiro", L"segundo", L"primeiro"}) || (list == Texts{L"terceiro", L"segundo"}) || list.empty());
        // O texto está em um dos dois, sempre.
        const auto drafts = stowed(Keep::drafts), recovery = stowed(Keep::recovery);
        CHECK(std::ranges::count(drafts, L"guardado") == 1 && std::ranges::count(drafts, L"em curso") + std::ranges::count(recovery, L"em curso") >= 1);
        // A próxima abertura limpa as sobras e grava.
        Vault vault(home(), timed());
        vault.allow(keeping(true, true, true));
        vault.sweep();
        for (const auto& [name, bytes] : disk()) CHECK(!name.ends_with(L".tmp"));
        CHECK(vault.add(entry(eve, 800, L"depois")) && texts(vault.list()).front() == L"depois" && vault.list().size() == list.size() + 1);
    }
    std::printf("%d passos\n", step);
    CHECK(seen_lists.size() == 4 && step >= 12);
    return true;
}
#include "privacy_app.hpp"
#include "learn_app.hpp"
#include "transfer_page.hpp"
#include "stats_app.hpp"
#include "figures_app.hpp"
#include "typing_app.hpp"
#include "prize_app.hpp"
#include "privacy_live.hpp"
#include "learn_live.hpp"
#include "transfer_live.hpp"
#include "stats_live.hpp"
#include "figures_live.hpp"
#include "typing_live.hpp"
#include "prize_live.hpp"
#include "small_live.hpp"
} // namespace

int wmain(int argc, wchar_t** argv) {
    setvbuf(stdout, nullptr, _IONBF, 0);
    if (argc < 2) return 1;
    const std::wstring_view first = argv[1];
    if (first == L"fall") return fall(argc, argv);
    if (first == L"fall-numbers") return stats::fall(argc, argv);
    // Na tela em uso, só com autorização. "rehearse" é o ensaio, em uma área criada por quem chama.
    if (argc == 3 && (first == L"live" || first == L"rehearse" || first == L"brief-live" || first == L"brief-rehearse" || first == L"learn-live" || first == L"learn-rehearse" || first == L"learn-notes-live" || first == L"learn-notes-rehearse" || first == L"transfer-live" || first == L"transfer-guest-live" || first == L"transfer-guest-rehearse" || first == L"stats-live" || first == L"stats-rehearse" || first == L"figures-live" || first == L"figures-rehearse" || first == L"typing-live" || first == L"typing-rehearse" || first == L"prize-live" || first == L"small-live" || first == L"small-you-live" || first == L"small-rehearse" || first == L"small-frames-live" || first == L"small-frames-rehearse" || first == L"rooms-live" || first == L"rooms-you-live" || first == L"rooms-rehearse" || first == L"prize-rehearse" || first == L"transfer-rehearse")) {
        const bool rehearsing = first.ends_with(L"rehearse");
        wchar_t desk[128]{};
        const bool in_use = !GetUserObjectInformationW(GetThreadDesktop(GetCurrentThreadId()), UOI_NAME, desk, sizeof(desk), nullptr) || !_wcsicmp(desk, L"Default");
        if (in_use == rehearsing) return 3;
        SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
        Folder mine;
        folder = &mine;
        const int result = first.starts_with(L"small") || first.starts_with(L"rooms") ? live::moved::play(argv[2], rehearsing, first.ends_with(L"you-live"), first.starts_with(L"rooms"), first.starts_with(L"small-frames")) : first.starts_with(L"prize") ? live::prized::play(argv[2], rehearsing) : first.starts_with(L"typing") ? live::typed::play(argv[2], rehearsing) : first.starts_with(L"figures") ? live::figured::play(argv[2], rehearsing) : first.starts_with(L"stats") ? live::numbers::play(argv[2], rehearsing) : first.starts_with(L"transfer") ? live::transfer::play(argv[2], rehearsing, first.starts_with(L"transfer-guest")) : first.starts_with(L"learn") ? live::learning::play(argv[2], rehearsing, !first.starts_with(L"learn-notes")) : live::play(argv[2], rehearsing, first.starts_with(L"brief"));
        return until(exited) ? result : 1;
    }
    if (first != L"run" && first != L"direct") return aside(L"\""s + argv[1] + L"\" ");
    if (argc < 3) return 1;
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    const std::pair<std::wstring_view, bool (*)()> scenarios[] = {{L"privacy_sealed", sealed}, {L"privacy_erase_files", erased}, {L"privacy_expire", expire}, {L"privacy_crash_files", falls},
        {L"privacy_default", untouched}, {L"privacy_each", each}, {L"privacy_secret", secrets}, {L"privacy_crash", crashed},
        {L"privacy_switches", switches}, {L"privacy_erase", wiped}, {L"history_use", searched}, {L"privacy_list", listed_files}, {L"privacy_foreign", foreign}, {L"privacy_locked", locked_out},
        {L"learn_off", learning::off}, {L"learn_note", learning::note}, {L"learn_doubt", learning::doubt}, {L"learn_secret", learning::secret}, {L"learn_tired", learning::tired}, {L"learn_page", learning::page}, {L"learn_late", learning::late},
        {L"transfer_warning", carrying_over::warning}, {L"transfer_use", carrying_over::use}, {L"transfer_off", carrying_over::safe},
        {L"stats_off", stats::off}, {L"stats_file", stats::kept}, {L"stats_foreign", stats::foreign}, {L"stats_crash", stats::falls}, {L"stats_busy", stats::held}, {L"stats_secret", stats::secret}, {L"stats_erase", stats::erased}, {L"stats_expire", stats::expired}, {L"stats_transfer", stats::carried},
        {L"figures_page", figured::page}, {L"figures_total", figured::total}, {L"figures_prizes", figured::prizes}, {L"figures_years", figured::years}, {L"figures_live", figured::live}, {L"figures_reader", figured::reader}, {L"figures_states", figured::states}, {L"figures_idle", figured::idle},
        {L"typing_score", typed::score}, {L"typing_limits", typed::limits}, {L"saved_time", typed::gain}, {L"typing_records", typed::records}, {L"typing_private", typed::secret}, {L"typing_page", typed::page}, {L"typing_kept", typed::kept},
        {L"prize_note", prized::note}, {L"prize_note_small", prized::note_small}, {L"prize_quiet", prized::still}, {L"prize_mic", prized::microphone}, {L"prize_pair", prized::pair}, {L"prize_limit", prized::limit}, {L"prize_sound", prized::sound}};
    for (const auto& [key, scenario] : scenarios) if (key == argv[2]) {
        Folder mine;
        folder = &mine;
        const bool ok = scenario();
        const bool clean = until(exited);
        if (!clean) std::fprintf(stderr, "saída com processo\n");
        return ok && clean ? 0 : 1;
    }
    return 1;
}
