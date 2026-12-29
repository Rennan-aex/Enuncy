#include "tally_file.hpp"
#include "plain_json.hpp"

#include <algorithm>
#include <array>
#include <format>

namespace enuncy {
namespace {
using namespace plain;
using Wide = std::wstring_view;
// Trinta anos em milissegundos. Acima disto não é uma contagem de verdade, e as contas não passam do limite do número.
constexpr std::uint64_t most = 1'000'000'000'000;
// Palavras por minuto. Ninguém digita tão depressa.
constexpr std::uint64_t fastest_typing = 10'000;

// As primeiras vezes, com o nome no arquivo e o número do marco.
struct First { Mark mark; std::uint64_t value; const char* name; };
constexpr First firsts[]{{Mark::first, 1, "first"}, {Mark::thousand, 1'000, "thousand"}, {Mark::streak, 7, "streak"}, {Mark::hour, 1, "hour"}, {Mark::terms, 100, "terms"}, {Mark::million, 1'000'000, "million"}};
constexpr const char* sum_names[]{"words", "dictations", "speechMs", "effortMs"};
constexpr std::uint64_t Sum::* sum_fields[]{&Sum::words, &Sum::dictations, &Sum::speech_ms, &Sum::effort_ms};
constexpr const char* best_names[]{"longest", "fastest", "busiest", "steady"};
constexpr Best Figures::* best_fields[]{&Figures::longest, &Figures::fastest, &Figures::busiest, &Figures::steady};

bool same(Wide name, std::string_view plain) { return std::ranges::equal(name, plain, [](wchar_t a, char b) { return a == static_cast<wchar_t>(b); }); }

// Um objeto, com os campos em qualquer ordem e nenhum repetido. field recebe o nome e lê o valor.
template<class Field> bool object(Reader& in, Field field) {
    if (!in.take('{')) return false;
    if (in.take('}')) return true;
    std::vector<std::wstring> seen;
    do {
        const auto name = in.text();
        if (!name || std::ranges::find(seen, *name) != seen.end() || !in.take(':') || !field(*name)) return false;
        seen.push_back(*name);
    } while (in.take(','));
    return in.take('}');
}
bool number(Reader& in, std::uint64_t& out, std::uint64_t limit = most) {
    const auto value = in.number(limit);
    if (value) out = *value;
    return value.has_value();
}
bool date(Reader& in, int& out) {
    const auto text = in.text();
    out = text ? read_day(*text) : 0;
    return out != 0;
}
// Um dos quatro números de uma soma. found marca os que vieram.
bool part(Reader& in, Wide name, Sum& sum, unsigned& found) {
    for (std::size_t i = 0; i < 4; ++i) if (same(name, sum_names[i])) return found |= 1u << i, number(in, sum.*sum_fields[i]);
    return false;
}
constexpr unsigned all_parts = 15;

bool sums(Reader& in, std::map<int, Sum>& out, std::map<int, Id>& counts, bool weeks) {
    if (!in.take('[')) return false;
    if (in.take(']')) return true;
    do {
        int day = 0;
        Sum sum;
        std::uint64_t count = 0;
        unsigned found = 0;
        if (!object(in, [&](Wide name) { return name == L"day" ? date(in, day) : name == L"count" ? number(in, count) : part(in, name, sum, found); }) ||
            !day || !count || found != all_parts || (weeks && week_of(day) != day) || !out.emplace(day, sum).second) return false;
        counts[day] = count;
    } while (in.take(','));
    return in.take(']');
}

std::string text_of(const Sum& sum) {
    std::string out;
    for (std::size_t i = 0; i < 4; ++i) out += std::format("{}\"{}\":{}", i ? "," : "", sum_names[i], sum.*sum_fields[i]);
    return out;
}
std::string text_of(const std::map<int, Sum>& sums, const std::map<int, Id>& counts) {
    std::string out = "[";
    for (const auto& [day, sum] : sums) {
        const auto count = counts.find(day);
        out += std::format("{}\n{{\"day\":\"{}\",{},\"count\":{}}}", out.size() > 1 ? "," : "", write_day(day), text_of(sum), std::max<Id>(1, count == counts.end() ? 1 : count->second));
    }
    return out + "]";
}
} // namespace

std::optional<Record> decode_record(std::string_view bytes) {
    // A pessoa pode corrigir este arquivo, e alguns editores põem a marca do UTF-8 no começo.
    if (bytes.starts_with("\xEF\xBB\xBF")) bytes.remove_prefix(3);
    if (bytes.size() > record_limit) return {};
    Reader in(bytes);
    Record record;
    auto& f = record.figures;
    unsigned found = 0;
    bool version = false;
    const bool whole = object(in, [&](Wide name) {
        std::uint64_t value = 0;
        // Uma versão nova pode ter outro sentido para o mesmo campo, então ela vem antes de tudo.
        if (!version) return version = name == L"version" && in.number() == 1;
        if (name == L"since") return date(in, f.since);
        if (name == L"activeDays") return number(in, f.active_days);
        if (name == L"streak") return object(in, [&](Wide one) { return one == L"days" ? number(in, f.streak) : one == L"day" && date(in, f.streak_day); }) && f.streak && f.streak_day;
        if (name == L"records") return object(in, [&](Wide one) {
            for (std::size_t i = 0; i < 4; ++i) if (same(one, best_names[i])) {
                auto& best = f.*best_fields[i];
                return object(in, [&](Wide what) { return what == L"value" ? number(in, best.value) : what == L"day" && date(in, best.day); }) && best.value && best.day;
            }
            return false;
        });
        if (name == L"typing") return object(in, [&](Wide one) { return one == L"speed" ? number(in, f.typing.value, fastest_typing) : one == L"day" && date(in, f.typing.day); }) && f.typing.value && f.typing.day;
        if (name == L"firsts") return object(in, [&](Wide one) {
            const auto first = std::ranges::find_if(firsts, [&](const First& known) { return same(one, known.name); });
            return first != std::end(firsts) && date(in, f.reached[{first->mark, first->value}]);
        });
        if (name == L"marks") return object(in, [&](Wide one) {
            const auto mark = std::ranges::find_if(total_marks(), [&](std::uint64_t known) { return same(one, std::to_string(known)); });
            return mark != total_marks().end() && date(in, f.reached[{Mark::total, *mark}]);
        });
        if (name == L"notices") return object(in, [&](Wide one) {
            if (one == L"day") return date(in, record.given.day);
            const bool good = one == L"count" && number(in, value, prizes_a_day);
            record.given.count = static_cast<unsigned>(value);
            return good;
        }) && record.given.day;
        if (name == L"today") return object(in, [&](Wide one) {
            if (one == L"day") return date(in, f.hours_day);
            if (one != L"hours" || !in.take('[')) return false;
            for (std::size_t i = 0; i < f.hours.size(); ++i) if ((i && !in.take(',')) || !number(in, f.hours[i])) return false;
            return in.take(']');
        }) && f.hours_day;
        if (name == L"days") return sums(in, f.days, f.day_counts, false);
        if (name == L"weeks") return sums(in, f.weeks, f.week_counts, true);
        return part(in, name, f.total, found);
    });
    if (!whole || !in.finished() || found != all_parts) return {};
    return record;
}

// Um dia e uma semana por linha, para ser lido.
std::string encode_record(const Record& record) {
    const auto& f = record.figures;
    std::string out = "{\"version\":1";
    if (f.since) out += std::format(",\n\"since\":\"{}\"", write_day(f.since));
    out += ",\n" + text_of(f.total);
    if (f.active_days) out += std::format(",\n\"activeDays\":{}", f.active_days);
    if (f.streak && f.streak_day) out += std::format(",\n\"streak\":{{\"days\":{},\"day\":\"{}\"}}", f.streak, write_day(f.streak_day));
    const auto list = [&](const char* name, const std::string& inside) { if (!inside.empty()) out += std::format(",\n\"{}\":{{{}}}", name, inside.substr(1)); };
    std::string inside;
    for (std::size_t i = 0; i < 4; ++i) if (const auto& best = f.*best_fields[i]; best.value && best.day) inside += std::format(",\"{}\":{{\"value\":{},\"day\":\"{}\"}}", best_names[i], best.value, write_day(best.day));
    list("records", inside);
    if (f.typing.value && f.typing.day) out += std::format(",\n\"typing\":{{\"speed\":{},\"day\":\"{}\"}}", std::min(f.typing.value, fastest_typing), write_day(f.typing.day));
    inside.clear();
    for (const auto& first : firsts) if (const auto at = f.reached.find({first.mark, first.value}); at != f.reached.end()) inside += std::format(",\"{}\":\"{}\"", first.name, write_day(at->second));
    list("firsts", inside);
    inside.clear();
    for (const auto n : total_marks()) if (const auto at = f.reached.find({Mark::total, n}); at != f.reached.end()) inside += std::format(",\"{}\":\"{}\"", n, write_day(at->second));
    list("marks", inside);
    if (record.given.day) out += std::format(",\n\"notices\":{{\"day\":\"{}\",\"count\":{}}}", write_day(record.given.day), record.given.count);
    if (f.hours_day) {
        inside.clear();
        for (const auto n : f.hours) inside += std::format(",{}", n);
        out += std::format(",\n\"today\":{{\"day\":\"{}\",\"hours\":[{}]}}", write_day(f.hours_day), inside.substr(1));
    }
    return out + ",\n\"days\":" + text_of(f.days, f.day_counts) + ",\n\"weeks\":" + text_of(f.weeks, f.week_counts) + "}\n";
}
} // namespace enuncy
