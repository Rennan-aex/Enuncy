#include "tally.hpp"

#include <algorithm>

namespace enuncy {
namespace {
constexpr std::uint64_t totals[] = {50, 100, 250, 500, 750, 1'000, 2'500, 5'000, 10'000, 25'000, 50'000, 100'000, 1'000'000};
constexpr std::uint64_t dailies[] = {250, 500, 750, 1'000, 2'500, 5'000, 10'000};
constexpr std::uint64_t minute_ms = 60'000, hour_ms = 60 * minute_ms;

void add(Sum& sum, const Sum& more) {
    sum.words += more.words;
    sum.dictations += more.dictations;
    sum.speech_ms += more.speech_ms;
    sum.effort_ms += more.effort_ms;
}

std::uint64_t beyond(std::uint64_t now, std::uint64_t before) { return now > before ? now - before : 0; }
} // namespace

Spoken spoken_in(const Draft& draft) {
    Spoken found{draft.serial, draft.document.dictated()};
    for (const auto& s : draft.segments)
        if (!s.waiting && s.text.find_first_not_of(" \t\r\n\f\v") != s.text.npos) found.speech_ms += s.task.end_ms - s.task.begin_ms;
    return found;
}

void Effort::act(Id now, bool open) {
    if (!begun_ && !open) return;
    if (running_ && now > last_) total_ += open_ ? now - last_ : std::min(now - last_, longest_pause);
    last_ = running_ ? std::max(last_, now) : now;
    begun_ = running_ = true;
    open_ = open;
}

void Effort::stop(Id now) {
    act(now, false);
    running_ = false;
}

std::optional<std::uint64_t> pace(std::uint64_t words, std::uint64_t speech_ms) {
    if (!speech_ms) return {};
    return words * minute_ms / speech_ms;
}

std::optional<std::int64_t> saved_ms(const Sum& sum, std::uint64_t typing) {
    if (!typing) return {};
    return static_cast<std::int64_t>(sum.words * minute_ms / typing) - static_cast<std::int64_t>(sum.effort_ms);
}

int week_of(int day) { return day - static_cast<int>(date_of(day).weekday); }
std::span<const std::uint64_t> total_marks() { return totals; }
std::span<const std::uint64_t> day_marks() { return dailies; }

Sum Figures::day(int day) const {
    const auto it = days.find(day);
    return it == days.end() ? Sum{} : it->second;
}

Sum Figures::week(int day) const {
    const auto it = weeks.find(week_of(day));
    return it == weeks.end() ? Sum{} : it->second;
}

std::array<std::uint64_t, 24> Figures::hours_of(int day) const { return day == hours_day ? hours : std::array<std::uint64_t, 24>{}; }

std::uint64_t Figures::streak_at(int today) const { return today <= streak_day + 1 ? streak : 0; }

void expire(Figures& f, Id count, int today, int week_term) {
    const auto purge = [&](std::map<int, Sum>& sums, std::map<int, Id>& counts, Id term) {
        std::erase_if(sums, [&](const auto& one) { const auto at = counts.find(one.first); return at != counts.end() && count >= at->second + term; });
        std::erase_if(counts, [&](const auto& one) { return !sums.contains(one.first); });
    };
    purge(f.days, f.day_counts, day_term);
    if (week_term) purge(f.weeks, f.week_counts, static_cast<Id>(week_term));
    if (f.hours_day && f.hours_day != today) f.hours = {}, f.hours_day = 0;
}

// Soma e devolve o que foi alcançado agora.
std::vector<Prize> Tally::apply(Figures& f, const Event& event) {
    const int day = event.when.day;
    auto& today = f.days[day];
    const auto before = today.words;
    const bool fresh = !before;
    // Os dias com ditado antes deste.
    const auto earlier = fresh ? f.active_days : beyond(f.active_days, 1);
    add(f.total, event.added);
    add(today, event.added);
    add(f.weeks[week_of(day)], event.added);
    if (!f.since) f.since = day;
    for (auto* count : {&f.day_counts[day], &f.week_counts[week_of(day)]}) *count = std::max(*count, event.count);
    if (f.hours_day != day) {
        f.hours = {};
        f.hours_day = day;
    }
    f.hours[static_cast<std::size_t>(std::clamp(event.when.minute / 60, 0, 23))] += event.added.words;

    // Um dia para trás não muda nada. Mais que isso é o relógio que foi corrigido, e a sequência continua dali.
    if (!f.streak || day > f.streak_day + 1) f.streak = 1, f.active_days += fresh, f.streak_day = day;
    else if (day == f.streak_day + 1) ++f.streak, f.active_days += fresh, f.streak_day = day;
    else if (day < f.streak_day - 1) f.streak_day = day;

    const auto raise = [&](Best& best, std::uint64_t value) { if (value > best.value) best = {value, day}; };
    raise(f.steady, f.streak);
    raise(f.longest, event.words);
    if (event.words >= 50 && event.speech_ms >= 20'000) raise(f.fastest, *pace(event.words, event.speech_ms));

    std::vector<Prize> won;
    const auto reach = [&](Mark mark, std::uint64_t value, bool there) {
        if (there && f.reached.try_emplace({mark, value}, day).second) won.push_back({mark, value});
    };
    reach(Mark::first, 1, true);
    reach(Mark::thousand, 1'000, today.words >= 1'000);
    reach(Mark::streak, 7, f.streak >= 7);
    reach(Mark::hour, 1, saved_ms(f.total, event.typing).value_or(0) >= static_cast<std::int64_t>(hour_ms));
    reach(Mark::terms, 100, event.terms >= 100);
    reach(Mark::million, 1'000'000, f.total.words >= 1'000'000);
    for (const auto n : totals) reach(Mark::total, n, f.total.words >= n);
    for (const auto n : dailies) if (before < n && today.words >= n) won.push_back({Mark::day, n});
    if (today.words > f.busiest.value) {
        if (f.busiest.day != day && earlier >= 7) won.push_back({Mark::record, today.words, f.busiest.value});
        f.busiest = {today.words, day};
    }
    return won;
}

void Tally::apply_test(Figures& f, const Best& typing) {
    f.typing = typing;
    if (saved_ms(f.total, typing.value).value_or(0) >= static_cast<std::int64_t>(hour_ms)) f.reached.try_emplace({Mark::hour, 1}, typing.day);
}

void Tally::test(const Best& typing) {
    if (!typing.value || !typing.day) return;
    const bool had = figures_.reached.contains({Mark::hour, 1});
    tested_ = std::pair{typing, ++step_};
    apply_test(figures_, typing);
    // Alcançada aqui, ela não avisa em um ditado depois.
    if (!had && figures_.reached.contains({Mark::hour, 1})) seen_.emplace(Mark::hour, 1, 0);
}

std::optional<Prize> Tally::choose(std::vector<Prize> won, Id serial, int day, bool tell) {
    // O que já foi alcançado uma vez nesta execução não avisa de novo, tenha avisado ou não.
    std::erase_if(won, [&](const Prize& p) {
        const bool daily = p.mark == Mark::day || p.mark == Mark::record;
        return !seen_.emplace(p.mark, p.mark == Mark::record ? 0 : p.value, daily ? day : 0).second;
    });
    if (won.empty() || !tell || told_.contains(serial)) return {};
    // Como nos dias seguidos, voltar um dia não começa outra conta.
    if (day != given_.day && day != given_.day - 1) given_ = {day, 0};
    if (given_.count >= prizes_a_day) return {};
    ++given_.count;
    told_.insert(serial);
    return *std::ranges::min_element(won, [](const Prize& a, const Prize& b) { return a.mark != b.mark ? a.mark < b.mark : a.value > b.value; });
}

bool Tally::holds(const Prize& prize, int day) const {
    if (prize.mark == Mark::day) return figures_.day(day).words >= prize.value;
    if (prize.mark == Mark::record) return figures_.busiest.day == day && figures_.busiest.value > prize.before;
    return figures_.reached.contains({prize.mark, prize.value});
}

// Tira de uma conta que já tem este evento dentro. Os recordes e as primeiras vezes ficam, porque o arquivo não diz o que valia antes.
void Tally::subtract(Figures& f, const Event& event) {
    const auto take = [](Sum& sum, const Sum& less) {
        sum.words = beyond(sum.words, less.words);
        sum.dictations = beyond(sum.dictations, less.dictations);
        sum.speech_ms = beyond(sum.speech_ms, less.speech_ms);
        sum.effort_ms = beyond(sum.effort_ms, less.effort_ms);
    };
    const int day = event.when.day;
    take(f.total, event.added);
    if (const auto it = f.days.find(day); it != f.days.end()) take(it->second, event.added);
    if (const auto it = f.weeks.find(week_of(day)); it != f.weeks.end()) take(it->second, event.added);
    if (f.hours_day == day) {
        auto& hour = f.hours[static_cast<std::size_t>(std::clamp(event.when.minute / 60, 0, 23))];
        hour = beyond(hour, event.added.words);
    }
    std::erase_if(f.reached, [&](const auto& one) { return one.first.first == Mark::total && one.first.second > f.total.words; });
}

void Tally::refresh() {
    figures_ = base_;
    // O teste entra na vez dele, entre os ditados.
    bool waiting = tested_.has_value();
    for (const auto& event : events_) {
        if (waiting && event.step > tested_->second) apply_test(figures_, tested_->first), waiting = false;
        if (event.place == Event::Place::live) apply(figures_, event);
    }
    if (waiting) apply_test(figures_, tested_->first);
    if (term_) enuncy::expire(figures_, term_->count, term_->today, term_->weeks);
}

void Tally::withdraw(Id serial) {
    bool any = false;
    for (const auto& event : events_) if (event.serial == serial) {
        if (!any) ++step_;
        any = true;
        if (event.place == Event::Place::lost) continue;
        if (event.place == Event::Place::sunk) subtract(base_, event);
        undone_.emplace_back(event, step_);
    }
    if (!any) return;
    std::erase_if(events_, [&](const Event& e) { return e.serial == serial; });
    refresh();
}

void Tally::expire(Id count, int today, int week_term) {
    term_ = Term{count, today, week_term};
    const auto before = figures_;
    enuncy::expire(figures_, count, today, week_term);
    if (figures_ != before) ++step_;
}

void Tally::wrote(Id step) {
    wrote_ = std::max(wrote_, step);
    std::erase_if(undone_, [&](const auto& one) { return one.second <= wrote_; });
}

void Tally::rebase(Figures figures, Given given) {
    base_ = std::move(figures);
    // Mudar o arquivo à mão não devolve avisos já dados no dia.
    if (given.day > given_.day || (given.day == given_.day && given.count > given_.count)) given_ = given;
    for (auto& event : events_) if (event.place == Event::Place::live && event.step <= wrote_) event.place = Event::Place::sunk;
    for (const auto& [event, step] : undone_) if (event.step <= wrote_) subtract(base_, event);
    if (tested_ && tested_->second <= wrote_) tested_.reset();
    ++step_;
    refresh();
}

void Tally::clear() {
    for (auto& event : events_) event.place = Event::Place::lost;
    base_ = {};
    undone_.clear();
    tested_.reset();
    ++step_;
    refresh();
}

void Tally::lose() {
    if (tested_ && tested_->second <= wrote_) tested_.reset();
    for (auto& event : events_) if (event.step <= wrote_) event.place = Event::Place::lost;
    base_ = {};
    undone_.clear();
    ++step_;
    refresh();
}

std::optional<Prize> Tally::settle(const Receipt& receipt, const Spoken& spoken, const Around& around) {
    if (receipt.act == Act::undo) {
        if (receipt.outcome == Outcome::undone) withdraw(spoken.serial);
        return {};
    }
    if (around.secret || (receipt.outcome != Outcome::inserted && receipt.outcome != Outcome::copied && receipt.outcome != Outcome::uncertain)) return {};
    // Reaberto, só entra o que passou do que este ditado já somou.
    Sum had;
    for (const auto& e : events_) if (e.serial == spoken.serial) add(had, e.added);
    if (spoken.words <= had.words) return {};
    Event event{spoken.serial, around.now,
                {spoken.words - had.words, had.words ? 0u : 1u, beyond(spoken.speech_ms, had.speech_ms), beyond(around.effort_ms, had.effort_ms)},
                spoken.words, spoken.speech_ms, around.terms, around.typing, around.count, ++step_};
    auto won = apply(figures_, event);
    events_.push_back(std::move(event));
    return choose(std::move(won), spoken.serial, around.now.day, around.tell);
}
} // namespace enuncy
