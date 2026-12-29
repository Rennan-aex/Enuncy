#pragma once
#include "learning.hpp"
#include "shortcuts.hpp"
#include "vault.hpp"

#include <condition_variable>
#include <deque>
#include <set>
#include <thread>

namespace enuncy {
// O que se sabe do destino de um ditado, só para decidir se o texto pode ir para o disco.
struct Sight {
    // O campo já foi consultado, ou ainda não há campo nenhum.
    bool ready = false;
    // Era de senha em algum momento.
    bool secret = false;
    // Nome do programa.
    std::wstring name;
};

// Leva ao cofre o que a pessoa escolheu guardar, e devolve à sessão o que estava nele. Nunca confirma, insere ou envia.
// Tudo aqui roda na thread da janela. O disco fica com outra, na ordem dos pedidos.
class Keeper {
public:
    using See = std::function<Sight(Id serial)>;
    // O que a página mostra. Só é lido enquanto ela está aberta.
    struct Shelf {
        std::array<Stock, keep_count> stock{};
        std::map<Store, std::uint64_t> sizes;
        std::shared_ptr<const History> history;
        // O que estava em uso na última vez em que a pessoa mandou apagar.
        Vault::Left busy;
        // Uma gravação não ficou no disco.
        bool failed = false;
    };

    // told avisa, de outra thread, que há resultado para poll.
    Keeper(std::filesystem::path directory, VaultSetup setup, std::function<void()> told);
    // Espera o que está na fila.
    ~Keeper();
    Keeper(const Keeper&) = delete;
    Keeper& operator=(const Keeper&) = delete;

    // As escolhas de agora. O que já estava guardado de um tipo que acabou de ligar volta como rascunho.
    void apply(const Settings& settings, Shortcuts& input);
    // Uma volta da janela. Grava só o que mudou.
    void follow(Shortcuts& input, const See& see, Id now);
    // Há o que gravar, então a janela precisa continuar chamando follow.
    bool pending() const { return dirty_ || flying_ || !awaiting_.empty(); }
    // A entrega viu um campo de senha.
    void refuse(Id serial) { notes_[serial].secret = true; }
    // Antes de os rascunhos saírem da memória. asked diz que a pessoa mandou sair, e não que o Windows está desligando.
    void leave(Shortcuts& input, const See& see, bool asked);
    // Uma data nova aplica o prazo. Chamar de tempos em tempos.
    void daily();
    // O prazo mudou.
    void expire();

    // As contagens do aprendizado. Vazias com ele desligado.
    const Ledger& ledger() const { return ledger_; }
    void teach(Ledger next);
    // A contagem de dias de hoje, que não confia em um salto do relógio.
    Id day() const { return count_; }

    // Lê o que há no disco para as páginas, ou solta tudo.
    void watch(bool open);
    // Algum arquivo mudou fora daqui, como settings.json.
    void look() { push([](Done&) {}, true); }
    // Recolhe o que a outra thread terminou. Falso se nada mudou.
    bool poll();
    const Shelf& shelf() const { return shelf_; }
    // A resposta ao último pedido de apagar, uma vez. Verdadeiro se nada ficou para trás.
    std::optional<bool> take_erased() { return std::exchange(erased_, std::nullopt); }

    void drop(const Entry& entry);
    void drop_day(int day, std::set<Id> seen);
    void erase(Keep kind);
    void erase_all();
    // Tenta outra vez o que estava em uso, ou o que não ficou no disco.
    void retry();
    std::size_t beyond(int days) { return vault_.beyond(days); }
    // Espera a fila esvaziar.
    void settle();

private:
    struct Note {
        // Vazio até o ditado ter algo a guardar.
        Id id = 0;
        bool secret = false;
        // Já foi posto de lado, ou veio do arquivo de rascunhos.
        bool stored = false;
        // Voltou do disco, e a pessoa ainda não o abriu.
        bool unseen = false;
        // O último texto que podia ser guardado.
        std::optional<Stowed> safe;
        // A pessoa mandou apagar este texto. Ele só volta ao disco se mudar.
        std::optional<std::wstring> barred;
    };
    struct Lists { std::vector<Stowed> drafts, recovery; bool operator==(const Lists&) const = default; };
    struct Done { std::optional<bool> wrote; std::optional<Id> count; std::optional<Shelf> shelf; std::optional<Vault::Left> left; std::optional<bool> failed; unsigned epoch = 0; };
    struct Awaiting { Id serial; Entry entry; Id since; };
    Lists gather(Shortcuts& input, const See& see, bool leaving, bool asked);
    void note(Shortcuts& input, const See& see, Id now);
    void send(const Lists& next, Id now);
    void push(std::function<void(Done&)> job, bool history = false);
    void work();
    void bar(Keep kind);
    // Na outra thread.
    void clear(Done& done, bool whole, std::function<Vault::Left()> job);

    Vault vault_;
    std::function<Moment()> clock_;
    std::function<void()> told_;
    std::array<bool, keep_count> on_{};
    Id count_ = 1;
    int day_ = 0;
    std::map<Id, Note> notes_;
    // Rascunhos do disco que não couberam entre os abertos. Continuam nos arquivos.
    std::vector<std::pair<Keep, Stowed>> waiting_;
    // O que está no disco, e o que está a caminho dele.
    Lists have_, sending_;
    Ledger ledger_;
    bool dirty_ = false, flying_ = false;
    unsigned epoch_ = 0;
    Id last_ms_ = 0, patience_ms_ = 0;
    // Ditados que acabaram de ser confirmados, à espera da consulta do campo.
    std::vector<Awaiting> awaiting_;
    // O item de cada ditado no histórico, para o desfazer.
    std::map<Id, Entry> filed_;
    Id order_ = 0, undone_ = 0;
    Shelf shelf_;
    std::optional<bool> erased_;

    // Da outra thread.
    struct Job { std::function<void(Done&)> run; bool history; };
    std::mutex lock_;
    std::condition_variable ready_, idle_;
    std::deque<Job> jobs_;
    std::deque<Done> done_;
    bool stop_ = false, working_ = false, watching_ = false;
    std::vector<Entry> owed_;
    // O que a pessoa mandou apagar e estava em uso. Cada um devolve o que ainda sobrou.
    std::vector<std::pair<std::function<Vault::Left()>, Vault::Left>> again_;
    std::thread thread_;
};
} // namespace enuncy
