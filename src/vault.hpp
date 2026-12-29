#pragma once
#include "session.hpp"
#include "settings.hpp"

#include <array>
#include <atomic>
#include <filesystem>
#include <functional>
#include <map>
#include <memory>
#include <mutex>
#include <optional>
#include <set>
#include <string>
#include <vector>

namespace enuncy {
// O que pode ficar no disco com conteúdo da pessoa.
// As estatísticas não têm nenhum texto, mas mostram quanto e quando ela ditou.
enum class Keep { history, drafts, recovery, learning, statistics };
constexpr std::size_t keep_count = 5;
constexpr Keep keeps[]{Keep::history, Keep::drafts, Keep::recovery, Keep::learning, Keep::statistics};
constexpr Store store_of(Keep kind) { return kind == Keep::history ? Store::history : kind == Keep::drafts ? Store::drafts : kind == Keep::recovery ? Store::recovery : kind == Keep::learning ? Store::lessons : Store::statistics; }
// Um rascunho guardado dura no máximo isto, contado da última mudança do texto.
constexpr Id draft_term = 7;
// Uma contagem do aprendizado some depois destes dias sem se repetir. Um par recusado, que começa com x, não tem prazo.
constexpr Id count_term = 30;

// Um ditado confirmado. day conta desde 1970 e minute desde a meia-noite, no relógio deste computador.
struct Entry {
    Id id = 0;
    int day = 0, minute = 0;
    std::wstring program, text;
    // O arquivo em que ele está. Só faz sentido para o cofre.
    std::wstring file{};
    bool operator==(const Entry&) const = default;
};
using History = std::vector<Entry>;

// Um rascunho guardado. count é a contagem de dias da última mudança do texto.
struct Stowed {
    Id id = 0, count = 0;
    std::wstring text;
    bool operator==(const Stowed&) const = default;
};

// Quanto há de um tipo. Nas estatísticas, items são as palavras somadas. shut são os arquivos que não abrem nesta conta ou que não se entendem.
struct Stock {
    std::size_t items = 0, shut = 0;
    std::uint64_t bytes = 0;
    bool operator==(const Stock&) const = default;
};

struct Record;
struct Moment { int day = 0, minute = 0; };
// O dia de um número, para escrever a data.
struct Date { int year = 0; unsigned month = 0, day = 0, weekday = 0; };
Date date_of(int day);

// O relógio deste computador.
Moment local_moment();
struct VaultSetup {
    // O relógio do Windows, se vier vazio.
    std::function<Moment()> clock{};
    // Entra na cifra. Outro valor faz as vezes de outra conta nos testes.
    std::string key = "Enuncy";
};

// Os arquivos cifrados pela conta do Windows. Cada operação espera o disco, então a janela chama por outra thread.
// Nada com nome desconhecido é tocado, e um arquivo que não abre só sai a pedido da pessoa.
class Vault {
public:
    explicit Vault(std::filesystem::path directory, VaultSetup setup = {});
    // Vale na hora, inclusive para o que já está na fila. Desligado, nada mais daquele tipo é gravado.
    void allow(const Settings& settings);
    bool allowed(Keep kind) const { return allowed_[static_cast<std::size_t>(kind)]; }

    // Apaga sobras de gravações interrompidas e o que passou do prazo. Devolve a contagem de dias de hoje.
    Id sweep();
    // Falso se não ficou no disco.
    bool add(Entry entry);
#ifdef SETTINGS_TEST
    // Um dia inteiro de uma vez, para encher o histórico dos testes.
    bool fill(History page) {
        const std::lock_guard guard(lock_);
        const int day = page.front().day;
        const auto date = date_of(day);
        wchar_t name[40]{};
        swprintf_s(name, L"historico\\%04d-%02u-%02u", date.year, date.month, date.day);
        return store(name, {today(), std::move(page)});
    }
#endif
    // Do mais novo para o mais antigo.
    History list();
    // Quantos ditados deixariam de caber neste prazo.
    std::size_t beyond(int days);

    // O que está guardado do tipo. Um arquivo lido aqui é o único que write pode substituir.
    std::vector<Stowed> read(Keep kind);
    // Troca o arquivo inteiro. Lista vazia o apaga.
    bool write(Keep kind, const std::vector<Stowed>& list);

    // Os números, em um arquivo legível que a pessoa pode ter mudado. Sem next, só olha.
    // same: está como na última vez, e não havia nada a gravar. held: em uso, ou o disco recusou. foreign: não se entende, e fica como está.
    // changed: mudou por fora, ou é a primeira leitura, e found diz o que há nele. Vazio é nenhum arquivo. Nada foi gravado.
    enum class Kept { same, wrote, held, foreign, changed };
    struct Numbers { Kept kept = Kept::same; std::shared_ptr<const Record> found; };
    // Com again, a primeira leitura vale de novo.
    Numbers numbers(const Record* next, bool again = false);

    // Os nomes do que não pôde ser apagado, por estar em uso. Um arquivo assim não recebe mais nada, para outra tentativa não levar o que veio depois.
    using Left = std::vector<std::wstring>;
    // Um ditado. O arquivo do dia sai junto com o último.
    Left drop(const Entry& entry);
    // Com seen, só os ditados que a pessoa viu. O que chegou depois do pedido fica.
    Left drop_day(int day, const std::set<Id>* seen = nullptr);
    // Tudo do tipo, inclusive as cópias temporárias e o que não abre.
    Left erase(Keep kind);
    // Só os arquivos destes nomes.
    Left erase(const Left& names);

    // Os arquivos do Enuncy na pasta, com o tamanho somado de cada um.
    std::map<Store, std::uint64_t> weigh();
    Stock stock(Keep kind);

private:
    struct Page { Id birth = 0; History entries; };
    struct Found { std::wstring name; std::uint64_t size = 0; };
    std::vector<Found> files(std::optional<Store> only = {});
    std::filesystem::path at(const std::wstring& name) const { return directory_ / name; }
    std::optional<std::string> open(const std::wstring& name, char mark, std::string* sealed = nullptr);
    std::string seal(char mark, std::string plain);
    std::optional<Page> page(const std::wstring& name);
    bool store(const std::wstring& name, const Page& page);
    std::optional<std::vector<Stowed>> shelf(const std::wstring& name, Keep kind, std::string* sealed = nullptr);
    std::optional<Record> ledger(const std::wstring& name, std::string* plain = nullptr);
    bool remove(const std::wstring& name);
    // O mesmo, a pedido da pessoa.
    bool condemn(const std::wstring& name, Left& left);
    Id today();
    void settle();

    std::filesystem::path directory_;
    VaultSetup setup_;
    std::array<std::atomic<bool>, keep_count> allowed_{};
    std::atomic<int> days_ = 30, weeks_ = 0;
    std::mutex lock_;
    // Como estava cada arquivo de rascunhos que passou por aqui. Mudou por fora, deixa de ser substituível.
    std::array<std::map<std::wstring, std::string>, keep_count> mine_;
    std::set<std::wstring> condemned_;
    // statistics.json como foi lido ou gravado aqui pela última vez. known_ é falso até a primeira leitura.
    std::optional<std::string> numbers_;
    bool known_ = false;
    // Dias contados sem confiar em um salto do relógio. Ver today.
    struct Terms { Id count = 1; int day = 0; Id doubt = 0; bool operator==(const Terms&) const = default; };
    std::optional<Terms> terms_;
};
// Um número que não se repete, nem entre uma abertura e outra.
Id fresh_id();
} // namespace enuncy
