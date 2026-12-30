#pragma once
// A contagem das estatísticas, como em docs/plans/g0.md. Só números e datas, em memória, sem nenhum texto.
// Vem sempre depois da entrega e não muda nada nela. Na dúvida, conta de menos.
#include "session.hpp"
#include "vault.hpp"

#include <array>
#include <cstdint>
#include <map>
#include <optional>
#include <set>
#include <span>
#include <tuple>
#include <utility>
#include <vector>

namespace enuncy {
// O que um ditado tem de fala agora. O número dele continua igual depois de reaberto.
struct Spoken {
    Id serial = 0;
    std::uint64_t words = 0;
    // Microfone aberto nos trechos que viraram texto.
    Id speech_ms = 0;
};
Spoken spoken_in(const Draft& draft);

// O tempo de um ditado, do microfone aberto até o resultado. Usa um relógio que não muda com a hora do Windows.
class Effort {
public:
    // Uma parada maior que esta conta como esta. Com o microfone aberto não há parada.
    static constexpr Id longest_pause = 30'000;
    // Tecla, fala ou texto que chegou. open diz se o microfone fica aberto daqui em diante. O que vem antes do primeiro microfone não conta.
    void act(Id now, bool open);
    // O resultado da entrega. O tempo volta a correr no próximo act.
    void stop(Id now);
    Id total() const { return total_; }

private:
    Id total_ = 0, last_ = 0;
    bool begun_ = false, running_ = false, open_ = false;
};

struct Sum {
    std::uint64_t words = 0, dictations = 0, speech_ms = 0, effort_ms = 0;
    bool operator==(const Sum&) const = default;
};
// Palavras por minuto. Vazio sem tempo de fala.
std::optional<std::uint64_t> pace(std::uint64_t words, std::uint64_t speech_ms);
// Quanto digitar levaria a mais que ditar, em estimativa. Vazio sem o teste de digitação, e negativo quando ditar demorou mais.
std::optional<std::int64_t> saved_ms(const Sum& sum, std::uint64_t typing);
// O domingo da semana de um dia.
int week_of(int day);

// Na ordem de quem avisa primeiro. Os seis do começo acontecem uma vez na vida.
enum class Mark { million, thousand, terms, streak, first, hour, total, day, record };
struct Prize {
    Mark mark = Mark::first;
    // O número do marco, ou as palavras do dia no recorde.
    std::uint64_t value = 0;
    // Só no recorde: o melhor dia anterior.
    std::uint64_t before = 0;
    bool operator==(const Prize&) const = default;
};
std::span<const std::uint64_t> total_marks();
std::span<const std::uint64_t> day_marks();

// Um recorde e o dia dele. Dia zero é nenhum.
struct Best {
    std::uint64_t value = 0;
    int day = 0;
    bool operator==(const Best&) const = default;
};

// Tudo o que a contagem sabe.
struct Figures {
    Sum total;
    std::map<int, Sum> days;
    // Pelo domingo de cada semana.
    std::map<int, Sum> weeks;
    // Palavras por hora de um dia só, o último em que algo entrou.
    std::array<std::uint64_t, 24> hours{};
    int hours_day = 0;
    // Dias com ditado. Um dia para trás do último não entra.
    std::uint64_t active_days = 0;
    std::uint64_t streak = 0;
    int streak_day = 0;
    // Palavras em um ditado, palavras por minuto, palavras em um dia e dias seguidos.
    Best longest, fastest, busiest, steady;
    // Palavras por minuto no último teste de digitação, e o dia dele. Nada do que foi digitado.
    Best typing;
    // Os marcos de uma vez na vida e os do total, com o dia. Os do dia saem das palavras do dia.
    std::map<std::pair<Mark, std::uint64_t>, int> reached;
    // O dia do primeiro ditado contado. Zero sem nenhum.
    int since = 0;
    // A contagem de dias, a do cofre, na última soma de cada dia e de cada semana. Decide o que já passou do prazo.
    std::map<int, Id> day_counts, week_counts;

    Sum day(int day) const;
    Sum week(int day) const;
    std::array<std::uint64_t, 24> hours_of(int day) const;
    // Dias seguidos até hoje. Zero se ontem faltou.
    std::uint64_t streak_at(int today) const;
    bool operator==(const Figures&) const = default;
};
// Um dia dura isto, e uma semana, o prazo que a pessoa escolheu, contados da última soma. Zero é até ela apagar.
constexpr Id day_term = 56;
// Tira o que passou do prazo, e as horas de um dia que não é hoje. O total, os recordes e os marcos ficam.
void expire(Figures& figures, Id count, int today, int week_term);

// Os avisos dados em um dia.
struct Given {
    int day = 0;
    unsigned count = 0;
    bool operator==(const Given&) const = default;
};
constexpr unsigned prizes_a_day = 3;

// O que cerca uma confirmação.
struct Around {
    // O relógio do computador.
    Moment now;
    Id effort_ms = 0;
    // O destino é ou foi um campo de senha.
    bool secret = false;
    // Termos aprendidos no dicionário.
    std::uint64_t terms = 0;
    // Palavras por minuto no teste de digitação. Zero sem ele.
    std::uint64_t typing = 0;
    // A contagem de dias do cofre.
    Id count = 0;
    // Falso se um aviso não teria como aparecer agora. O que foi alcançado não avisa depois, e nenhuma vez do dia é gasta.
    bool tell = true;
};

// Um para cada execução do programa. O número de um ditado não pode se repetir enquanto ele vive.
class Tally {
public:
    explicit Tally(Figures base = {}, Given given = {}) : base_(std::move(base)), figures_(base_), given_(given) {}
    // Como uma entrega terminou, com o ditado como ficou. Devolve a conquista a avisar, se houver.
    std::optional<Prize> settle(const Receipt& receipt, const Spoken& spoken, const Around& around);
    const Figures& figures() const { return figures_; }
    const Given& given() const { return given_; }
    // Falso se desfazer tirou da conta o que esta conquista festejou.
    bool holds(const Prize& prize, int day) const;

    // O prazo de agora. Vale também para o que for refeito depois.
    void expire(Id count, int today, int week_term);
    // Muda a cada soma, desfazer ou prazo que tirou algo. O que está no disco é o de um destes números.
    Id step() const { return step_; }
    // O disco ficou com a conta como estava neste número.
    void wrote(Id step);
    // O arquivo mudou por fora, e vale o que está nele. O que ainda não tinha ido para lá soma por cima.
    void rebase(Figures figures, Given given);
    // A pessoa apagou os números. Um ditado já contado não conta de novo por ser reaberto.
    void clear();
    // O arquivo sumiu. O que ainda não tinha ido para lá continua valendo.
    void lose();
    // Um teste de digitação. Vale o último, em toda a conta. O que já passou de uma hora poupada vira o marco agora, sem aviso.
    void test(const Best& typing);

private:
    // O que uma confirmação somou.
    struct Event {
        Id serial = 0;
        Moment when;
        Sum added;
        // O ditado inteiro, para os recordes.
        std::uint64_t words = 0;
        Id speech_ms = 0;
        std::uint64_t terms = 0, typing = 0;
        Id count = 0, step = 0;
        // live: soma por cima de base_. sunk: já está dentro de base_. lost: saiu com o arquivo, e só evita contar outra vez.
        enum class Place { live, sunk, lost } place = Place::live;
    };
    static void apply_test(Figures& figures, const Best& typing);
    static std::vector<Prize> apply(Figures& figures, const Event& event);
    std::optional<Prize> choose(std::vector<Prize> won, Id serial, int day, bool tell);
    void withdraw(Id serial);
    static void subtract(Figures& figures, const Event& event);
    // base_ mais os eventos, com o prazo.
    void refresh();

    // figures_ é sempre base_ mais os eventos vivos, na ordem. Desfazer tira os de um ditado e refaz a conta.
    Figures base_, figures_;
    std::vector<Event> events_;
    // Desfeitos que o disco ainda soma, com o número de quando saíram.
    std::vector<std::pair<Event, Id>> undone_;
    // O teste feito nesta execução, com o número dele. Vazio se vale o de base_.
    std::optional<std::pair<Best, Id>> tested_;
    Id step_ = 0, wrote_ = 0;
    struct Term { Id count = 0; int today = 0, weeks = 0; };
    std::optional<Term> term_;
    // Desfazer não devolve um aviso já dado.
    Given given_;
    std::set<Id> told_;
    std::set<std::tuple<Mark, std::uint64_t, int>> seen_;
};
} // namespace enuncy
