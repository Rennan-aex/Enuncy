#include "transfer.hpp"
#include "disk.hpp"
#include "protocol.hpp"

#include <algorithm>
#include <charconv>
#include <cwctype>
#include <format>
#include <ranges>
#include <unordered_map>

namespace enuncy {
namespace {
using View = std::string_view;
using Wide = std::wstring_view;
using Place = Profiles::Place;
using namespace std::literals;
using namespace disk;

constexpr std::size_t at(Cargo what) { return static_cast<std::size_t>(what); }

std::optional<std::wstring> to_wide(View bytes) {
    if (bytes.empty()) return std::wstring();
    std::wstring text(bytes.size(), L'\0');
    const auto size = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, bytes.data(), static_cast<int>(bytes.size()), text.data(), static_cast<int>(text.size()));
    if (!size) return {};
    text.resize(size);
    return text;
}
std::string to_bytes(Wide text) {
    if (text.empty()) return {};
    std::string bytes(text.size() * 3, '\0');
    bytes.resize(WideCharToMultiByte(CP_UTF8, 0, text.data(), static_cast<int>(text.size()), bytes.data(), static_cast<int>(bytes.size()), nullptr, nullptr));
    return bytes;
}
// Não aparece na tela, ou troca a ordem das letras vizinhas. Quebra de linha e tabulação só valem entre os campos.
bool hidden(wchar_t c) {
    return (c < 32 && c != L'\n' && c != L'\r' && c != L'\t') || (c >= 0x7F && c < 0xA0) || (c >= 0x202A && c <= 0x202E) || (c >= 0x2066 && c <= 0x2069) || c == 0x2028 || c == 0x2029 || c == 0xFEFF;
}
bool clean(Wide text) { return std::ranges::none_of(text, hidden); }

// ---------- o arquivo ----------

// Só separa os campos do primeiro nível. O conteúdo de cada um é de quem lê o arquivo dele.
class Outer {
public:
    explicit Outer(View bytes) : left_(bytes) {}
    bool take(char c) {
        skip();
        if (left_.empty() || left_.front() != c) return false;
        left_.remove_prefix(1);
        return true;
    }
    std::optional<View> name() {
        skip();
        const auto whole = value();
        if (!whole || whole->size() < 2 || whole->front() != '"') return {};
        return whole->substr(1, whole->size() - 2);
    }
    bool finished() { skip(); return left_.empty(); }
    // O próximo valor inteiro, sem interpretar. Vazio se ele não fecha ou se é fundo demais.
    std::optional<View> value() {
        skip();
        std::string open;
        std::size_t i = 0;
        for (; i < left_.size(); ++i) {
            const char c = left_[i];
            if (c == '"') {
                for (++i; i < left_.size() && left_[i] != '"'; ++i) {
                    if (static_cast<unsigned char>(left_[i]) < 32) return {};
                    if (left_[i] == '\\') ++i;
                }
                if (i >= left_.size()) return {};
                if (open.empty()) { ++i; break; }
            } else if (c == '{' || c == '[') {
                if (open.size() == deepest) return {};
                open += c;
            } else if (c == '}' || c == ']') {
                if (open.empty()) break;
                if (open.back() != (c == '}' ? '{' : '[')) return {};
                open.pop_back();
                if (open.empty()) { ++i; break; }
            } else if (open.empty() && (c == ',' || c == ' ' || c == '\n' || c == '\r' || c == '\t')) break;
        }
        if (!i || !open.empty()) return {};
        const auto whole = left_.substr(0, i);
        left_.remove_prefix(i);
        return whole;
    }

private:
    static constexpr std::size_t deepest = 6;
    void skip() { while (!left_.empty() && " \t\r\n"sv.find(left_.front()) != View::npos) left_.remove_prefix(1); }
    View left_;
};

// O que é deste computador sai antes de escrever, e é ignorado ao ler.
Settings portable(Settings s) {
    const Settings usual;
    s.engine = usual.engine;
    s.reviewer = usual.reviewer;
    s.microphone = usual.microphone;
    s.suspended = usual.suspended;
    s.history_days = usual.history_days;
    s.statistics_days = usual.statistics_days;
    s.prizes = usual.prizes;
    return s;
}
Look portable(Look look) {
    look.anchor.reset();
    return look;
}

// ---------- a conta ----------

// Uma lista de termos que cresce, com o dono de cada palavra à mão.
class Gathering {
public:
    explicit Gathering(std::vector<Term> list) : list_(std::move(list)) {
        for (std::size_t i = 0; i < list_.size(); ++i) {
            claim(list_[i].spelling, i, true);
            for (const auto& text : list_[i].heard) claim(text, i, false);
        }
    }
    void add(const Term& next, const Phrases& commands, Change& change) {
        const auto key = word_key(next.spelling);
        // A frase de comando vale mais, venha ela daqui ou do arquivo.
        if (commands.reserves(next.spelling)) return change.clashes.push_back({Clash::Kind::command, next.spelling});
        const auto here = known(key);
        if (!here) {
            if (const auto* owner = rival(key, next, list_.size())) return change.clashes.push_back({Clash::Kind::whole, next.spelling, owner->spelling});
            auto fresh = next;
            fresh.heard.clear();
            list_.push_back(std::move(fresh));
            claim(next.spelling, list_.size() - 1, true);
            ++change.in;
        }
        const auto place = here.value_or(list_.size() - 1);
        const auto fresh = [&](const std::wstring& text) { return !has(word_key(text), place); };
        // Em outro lugar, a variante passaria a valer onde o arquivo não disse.
        if (here && CompareStringOrdinal(list_[place].program.c_str(), -1, next.program.c_str(), -1, TRUE) != CSTR_EQUAL) {
            if (std::ranges::any_of(next.heard, fresh)) change.clashes.push_back({Clash::Kind::scope, list_[place].spelling, list_[place].program});
            return;
        }
        bool grew = false;
        for (const auto& text : next.heard) {
            const auto heard = word_key(text);
            if (!fresh(text)) continue;
            if (commands.reserves(text)) change.clashes.push_back({Clash::Kind::command, text});
            else if (const auto* owner = rival(heard, list_[place], place)) change.clashes.push_back({Clash::Kind::taken, text, owner->spelling});
            else if (list_[place].heard.size() == heard_limit) {
                change.clashes.push_back({Clash::Kind::crowded, text, list_[place].spelling});
                break;
            } else {
                list_[place].heard.push_back(text);
                claim(text, place, false);
                grew = true;
            }
        }
        if (here && grew) ++change.more;
    }
    std::vector<Term>& list() { return list_; }

private:
    struct Claim { std::size_t term; bool own; };
    void claim(const std::wstring& text, std::size_t term, bool own) { owners_[word_key(text)].push_back({term, own}); }
    std::optional<std::size_t> known(const std::wstring& key) const {
        if (const auto it = owners_.find(key); it != owners_.end()) for (const auto& one : it->second) if (one.own) return one.term;
        return {};
    }
    bool has(const std::wstring& key, std::size_t term) const {
        const auto it = owners_.find(key);
        return it != owners_.end() && std::ranges::any_of(it->second, [&](const Claim& one) { return one.term == term; });
    }
    const Term* rival(const std::wstring& key, const Term& next, std::size_t self) const {
        if (const auto it = owners_.find(key); it != owners_.end()) for (const auto& one : it->second) if (one.term != self && meet(list_[one.term], next)) return &list_[one.term];
        return nullptr;
    }
    std::vector<Term> list_;
    std::unordered_map<std::wstring, std::vector<Claim>> owners_;
};

void settle(Change& change, bool differs) {
    if (change.state == Change::State::changes && !differs) change.state = Change::State::same;
}

std::wstring thousands(std::size_t n) {
    auto text = std::to_wstring(n);
    for (auto i = static_cast<int>(text.size()) - 3; i > 0; i -= 3) text.insert(i, L".");
    return text;
}
std::wstring bold(const std::wstring& text) { return L"**" + text + L"**"; }
// "a, b e c".
std::wstring listed(const std::vector<std::wstring>& list) {
    std::wstring text;
    for (std::size_t i = 0; i < list.size(); ++i) text += (!i ? L"" : i + 1 < list.size() ? L", " : L" e ") + list[i];
    return text;
}
void raise(std::wstring& text) { if (!text.empty()) CharUpperBuffW(text.data(), 1); }

std::wstring clash_name(const Clash& one) {
    using Kind = Clash::Kind;
    switch (one.kind) {
    case Kind::taken: return L"a variante " + bold(one.text) + L" já é de " + bold(one.owner);
    case Kind::whole: return L"o termo " + bold(one.text) + L" já é variante de " + bold(one.owner);
    case Kind::scope: return L"o termo " + bold(one.text) + (one.owner.empty() ? L" aqui vale em todos os programas" : L" aqui só vale em " + bold(one.owner));
    case Kind::crowded: return L"o termo " + bold(one.owner) + L" já tem " + std::to_wstring(heard_limit) + L" variantes";
    case Kind::command: return bold(one.text) + L" é uma frase de comando";
    case Kind::action: return L"a frase " + bold(one.text) + L" já é de " + bold(one.owner);
    case Kind::term: return L"a frase " + bold(one.text) + L" está no seu dicionário";
    default: return bold(one.text) + L" já tem outra escolha";
    }
}
std::wstring clash_text(const std::vector<Clash>& clashes) {
    if (clashes.empty()) return {};
    if (clashes.size() == 1) {
        const auto kind = clashes[0].kind;
        const bool hers = kind == Clash::Kind::taken || kind == Clash::Kind::action || kind == Clash::Kind::place;
        return L" 1 conflito: " + clash_name(clashes[0]) + (kind == Clash::Kind::command || kind == Clash::Kind::term ? L", e não entra." : hers ? L", e a sua fica." : L", e o seu fica como está.");
    }
    constexpr std::size_t shown = 3;
    std::wstring text = L" " + thousands(clashes.size()) + L" conflitos, e o que já é seu fica: ";
    for (std::size_t i = 0; i < std::min(shown, clashes.size()); ++i) text += (i ? L"; " : L"") + clash_name(clashes[i]);
    return text + (clashes.size() > shown ? L"; e mais " + thousands(clashes.size() - shown) + L"." : L".");
}

// ---------- o disco ----------

// Os únicos arquivos que uma importação toca.
constexpr Store carried[]{Store::settings, Store::look, Store::phrases, Store::profiles, Store::dictionary};
constexpr DWORD file_limit = 16 * 1024 * 1024, journal_limit = 20 * 1024 * 1024;
constexpr View journal_mark = "enuncy importacao 1\n";

Id digest(View data) {
    ipc::Totals sum;
    sum.add(data);
    return sum.digest;
}
struct Before {
    Store id;
    // Como estava. Vazio se não existia.
    std::optional<std::string> old;
    // O que a importação ia gravar, só para reconhecer.
    std::size_t size = 0;
    Id mark = 0;
};
const wchar_t* name_of(Store id) { return std::ranges::find(local_files(), id, &LocalFile::id)->name; }

std::string write_journal(const std::vector<Before>& list) {
    std::string text(journal_mark);
    for (const auto& one : list) {
        text += std::format("{} {} {} {}\n", static_cast<int>(one.id), one.old ? std::to_string(one.old->size()) : "-", one.size, one.mark);
        if (one.old) text += *one.old;
    }
    return text + std::format("fim {}", digest(text));
}
std::optional<std::vector<Before>> read_journal(View text) {
    const auto end = text.rfind("fim ");
    if (!text.starts_with(journal_mark) || end == View::npos || text.substr(end + 4) != std::to_string(digest(text.substr(0, end)))) return {};
    text = text.substr(journal_mark.size(), end - journal_mark.size());
    const auto number = [&](char stop, auto& out) {
        const auto size = text.find(stop);
        if (size == View::npos) return false;
        const auto parsed = std::from_chars(text.data(), text.data() + size, out);
        const bool ok = parsed.ec == std::errc{} && parsed.ptr == text.data() + size;
        text.remove_prefix(size + 1);
        return ok;
    };
    std::vector<Before> list;
    while (!text.empty()) {
        int id = 0;
        Before one{};
        std::size_t old = 0;
        if (!number(' ', id)) return {};
        const bool absent = text.starts_with("- ");
        if (absent) text.remove_prefix(2);
        else if (!number(' ', old)) return {};
        if (!number(' ', one.size) || !number('\n', one.mark) || old > text.size()) return {};
        one.id = static_cast<Store>(id);
        if (std::ranges::find(carried, one.id) == std::end(carried)) return {};
        if (!absent) one.old = std::string(text.substr(0, old));
        text.remove_prefix(old);
        list.push_back(std::move(one));
    }
    return list;
}

// Devolve cada arquivo que ainda está como a importação deixou. Outro conteúdo é de quem mexeu nele depois, e fica.
bool put_back(const std::filesystem::path& directory, const std::vector<Before>& list) {
    bool whole = true;
    for (const auto& one : list) {
        const auto path = directory / name_of(one.id);
        std::optional<std::string> now;
        if (!read_file(path, now, file_limit)) { whole = false; continue; }
        if (now == one.old || !now || now->size() != one.size || digest(*now) != one.mark) continue;
        if (!one.old) {
            whole &= DeleteFileW(path.c_str()) != FALSE;
            continue;
        }
        const auto temp = draft_of(path);
        if (write_draft(temp, *one.old) && swap_in(temp, path, MOVEFILE_REPLACE_EXISTING, 1000)) continue;
        DeleteFileW(temp.c_str());
        whole = false;
    }
    return whole;
}

// A cópia de antes, presa enquanto a importação ou a volta acontece. Outro Enuncy que abrir agora espera por ela.
class Journal {
public:
    explicit Journal(const std::filesystem::path& path) {
        const auto end = GetTickCount64() + 2000;
        while ((file_ = CreateFileW(path.c_str(), GENERIC_READ | DELETE, 0, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr)) == INVALID_HANDLE_VALUE) {
            error_ = GetLastError();
            if ((error_ != ERROR_SHARING_VIOLATION && error_ != ERROR_ACCESS_DENIED) || GetTickCount64() >= end) return;
            Sleep(10);
        }
    }
    ~Journal() { if (open()) CloseHandle(file_); }
    Journal(const Journal&) = delete;
    Journal& operator=(const Journal&) = delete;
    bool open() const { return file_ != INVALID_HANDLE_VALUE; }
    bool absent() const { return !open() && (error_ == ERROR_FILE_NOT_FOUND || error_ == ERROR_PATH_NOT_FOUND); }
    std::optional<std::string> read() const {
        LARGE_INTEGER length{};
        if (!GetFileSizeEx(file_, &length) || length.QuadPart > journal_limit) return {};
        std::string bytes(static_cast<std::size_t>(length.QuadPart), '\0');
        DWORD size = 0;
        if (!ReadFile(file_, bytes.data(), static_cast<DWORD>(bytes.size()), &size, nullptr) || size != bytes.size()) return {};
        return bytes;
    }
    // O arquivo some quando este objeto sai. É aqui que a importação passa a valer.
    bool drop() {
        FILE_DISPOSITION_INFO gone{TRUE};
        const bool done = SetFileInformationByHandle(file_, FileDispositionInfo, &gone, sizeof(gone)) != FALSE;
        CloseHandle(std::exchange(file_, INVALID_HANDLE_VALUE));
        return done;
    }

private:
    HANDLE file_ = INVALID_HANDLE_VALUE;
    DWORD error_ = 0;
};
} // namespace

bool Belongings::has(Cargo what) const {
    switch (what) {
    case Cargo::preferences: return settings && look;
    case Cargo::commands: return phrases.has_value();
    case Cargo::places: return places.has_value();
    default: return words != nullptr;
    }
}

std::optional<std::string> pack(const Belongings& here, const std::array<bool, cargo_count>& chosen) {
    std::string text = R"({"enuncy":"transfer","version":1)";
    const auto add = [&](const char* name, std::string body) {
        while (body.ends_with('\n')) body.pop_back();
        text += std::format(",\n\"{}\":{}", name, body);
    };
    const auto goes = [&](Cargo what) { return chosen[at(what)] && here.has(what); };
    if (goes(Cargo::preferences)) {
        add("settings", write_settings(portable(*here.settings)));
        add("look", write_look(portable(*here.look)));
    }
    if (goes(Cargo::commands)) {
        const auto body = write_phrases(*here.phrases);
        if (!body) return {};
        add("commands", *body);
    }
    if (goes(Cargo::places)) {
        const auto body = Profiles::write(*here.places);
        if (!body) return {};
        add("places", *body);
    }
    if (goes(Cargo::dictionary)) {
        const auto body = encode_words(*here.words);
        if (!body) return {};
        add("dictionary", *body);
    }
    text += "}\n";
    // Um arquivo que não abriria do outro lado não é salvo.
    Refused why{};
    return unpack(text, why) ? std::optional(std::move(text)) : std::nullopt;
}

std::optional<Belongings> unpack(View bytes, Refused& why) {
    why = Refused::large;
    if (bytes.size() > transfer_limit) return {};
    why = Refused::broken;
    if (bytes.starts_with("\xEF\xBB\xBF")) bytes.remove_prefix(3);
    if (const auto wide = to_wide(bytes); !wide || !clean(*wide)) return {};
    Outer in(bytes);
    if (!in.take('{') || in.name() != "enuncy" || !in.take(':') || in.value() != "\"transfer\"" || !in.take(',') || in.name() != "version" || !in.take(':')) return {};
    const auto version = in.value();
    if (!version || version->empty() || version->front() == '0' || version->size() > 9 || version->find_first_not_of("0123456789") != View::npos) return {};
    if (*version != "1") {
        why = Refused::newer;
        return {};
    }
    Belongings found;
    while (in.take(',')) {
        const auto name = in.name();
        if (!name || !in.take(':')) return {};
        const auto body = in.value();
        if (!body) return {};
        if (*name == "settings" && !found.settings) {
            found.settings = parse_settings(*body);
            if (!found.settings) return {};
            found.settings = portable(*found.settings);
        } else if (*name == "look" && !found.look) {
            found.look = parse_look(*body);
            if (!found.look) return {};
            found.look = portable(*found.look);
        } else if (*name == "commands" && !found.phrases) {
            auto flaw = Phrases::Flaw::none;
            found.phrases = parse_phrases(*body, flaw);
            if (!found.phrases) return {};
        } else if (*name == "places" && !found.places) {
            found.places = Profiles::parse(*body);
            if (!found.places) return {};
        } else if (*name == "dictionary" && !found.words) {
            auto words = decode_words(*body);
            // Um código \u pode esconder o que não se vê no arquivo.
            if (!words || !std::ranges::all_of(words->list(), [](const Term& t) { return clean(t.spelling) && clean(t.program) && std::ranges::all_of(t.heard, clean); })) return {};
            found.words = std::make_shared<const Words>(std::move(*words));
        } else return {};
    }
    if (!in.take('}') || !in.finished() || found.settings.has_value() != found.look.has_value()) return {};
    if (!found.settings && !found.phrases && !found.places && !found.words) return {};
    why = Refused::none;
    return found;
}

std::optional<Belongings> unpack_file(const std::filesystem::path& path, Refused& why) {
    std::optional<std::string> bytes;
    if (read_file(path, bytes, transfer_limit) && bytes) return unpack(*bytes, why);
    std::error_code error;
    const auto size = std::filesystem::file_size(path, error);
    why = !error && size > transfer_limit ? Refused::large : Refused::unread;
    return {};
}

Plan plan_import(const Belongings& theirs, const Belongings& here, bool replace) {
    using State = Change::State;
    Plan plan{.replace = replace};
    for (std::size_t i = 0; i < cargo_count; ++i) {
        const auto what = static_cast<Cargo>(i);
        plan.changes[i].state = !theirs.has(what) ? State::absent : !here.has(what) ? State::locked : State::changes;
    }
    const auto change = [&](Cargo what) -> Change& { return plan.changes[at(what)]; };
    const auto moves = [&](Cargo what) { return change(what).state == State::changes; };

    if (auto& c = change(Cargo::preferences); moves(Cargo::preferences)) {
        if (replace) {
            const auto& from = *theirs.settings;
            auto next = *here.settings;
            next.shortcuts = from.shortcuts;
            next.starting = from.starting;
            next.require_pause = from.require_pause;
            next.preload = from.preload;
            next.keep_reviewer = from.keep_reviewer;
            next.preview = from.preview;
            next.idle_seconds = from.idle_seconds;
            next.power = from.power;
            auto look = *theirs.look;
            // A posição é deste computador. A estrela e os comandos de voz só mudam pela mão da pessoa.
            look.anchor = here.look->anchor;
            look.review = here.look->review;
            look.voice = here.look->voice;
            const auto& now = *here.settings;
            c.keys = next.shortcuts != now.shortcuts || next.starting != now.starting;
            c.pause = next.require_pause != now.require_pause;
            c.power = next.power != now.power || next.preload != now.preload || next.keep_reviewer != now.keep_reviewer || next.preview != now.preview || next.idle_seconds != now.idle_seconds;
            c.theme = look.theme != here.look->theme;
            c.sounds = look.sounds != here.look->sounds || look.groups != here.look->groups;
            auto rest = look;
            rest.theme = here.look->theme;
            rest.sounds = here.look->sounds;
            rest.groups = here.look->groups;
            c.look = rest != *here.look;
            if (next != now) plan.files.emplace_back(Store::settings, write_settings(next));
            if (look != *here.look) plan.files.emplace_back(Store::look, write_look(look));
            settle(c, next != now || look != *here.look);
        } else c.state = State::same;
    }

    // As frases antes dos termos, porque elas valem mais.
    auto phrases = here.phrases;
    if (auto& c = change(Cargo::commands); moves(Cargo::commands)) {
        // Só o que continua no dicionário daqui segura uma frase.
        std::vector<std::pair<std::wstring, std::wstring>> kept;
        if (here.words && !(replace && theirs.words)) for (const auto& term : here.words->list()) {
            const auto hold = [&](const std::wstring& text) { if (const auto own = theirs.phrases->owner(text)) kept.emplace_back(text, term.spelling); };
            hold(term.spelling);
            for (const auto& text : term.heard) hold(text);
        }
        Phrases next = replace ? Phrases{} : *here.phrases;
        Phrases held;
        for (const auto& [text, owner] : kept) held.add(text, Say::line);
        for (const auto& [text, say] : theirs.phrases->written()) {
            const auto owner = next.owner(text);
            if (owner == say) continue;
            if (owner) c.clashes.push_back({Clash::Kind::action, text, say_name(*owner)});
            else if (held.owner(text) && !here.phrases->owner(text)) c.clashes.push_back({Clash::Kind::term, text});
            else if (next.add(text, say) == Phrases::Flaw::none) ++c.in;
        }
        c.out = replace ? here.phrases->written().size() : 0;
        const auto body = write_phrases(next);
        if (!body) c.state = State::large;
        else {
            const bool differs = next != *here.phrases;
            settle(c, differs || !c.clashes.empty());
            if (differs) plan.files.emplace_back(Store::phrases, *body);
            phrases = std::move(next);
        }
    }

    if (auto& c = change(Cargo::places); moves(Cargo::places)) {
        auto next = replace ? std::vector<Place>{} : *here.places;
        const auto same = [](const Place& a, const Place& b) { return a.site == b.site && CompareStringOrdinal(a.name.c_str(), -1, b.name.c_str(), -1, TRUE) == CSTR_EQUAL; };
        for (auto one : *theirs.places) {
            const bool sent = one.wish.act == Act::send;
            if (sent) one.wish = Act::insert;
            const auto mine = std::ranges::find_if(next, [&](const Place& p) { return same(p, one); });
            if (mine != next.end()) {
                // Quem já envia aqui continua, e isso não é um conflito com o arquivo.
                if (!sent && mine->wish != one.wish) c.clashes.push_back({Clash::Kind::place, one.name});
                continue;
            }
            c.sends |= sent;
            c.inserts &= one.wish.act == Act::insert;
            c.sites += one.site;
            ++c.in;
            next.push_back(std::move(one));
        }
        c.out = replace ? here.places->size() : 0;
        const auto body = Profiles::write(next);
        if (!body) c.state = State::large;
        else {
            const bool differs = body != Profiles::write(*here.places);
            settle(c, differs || !c.clashes.empty());
            if (differs) plan.files.emplace_back(Store::profiles, *body);
        }
    }

    if (auto& c = change(Cargo::dictionary); moves(Cargo::dictionary)) {
        Gathering all(replace ? std::vector<Term>{} : here.words->list());
        const Phrases commands = phrases ? *phrases : Phrases{};
        for (const auto& term : theirs.words->list()) all.add(term, commands, c);
        c.out = replace ? here.words->list().size() : 0;
        if (all.list().size() > term_limit) {
            c.in = all.list().size();
            c.state = State::full;
        } else if (const auto next = Words::of(std::move(all.list())); next) {
            const bool differs = !(*next == *here.words);
            settle(c, differs || !c.clashes.empty());
            if (differs) if (auto body = encode_words(*next)) plan.files.emplace_back(Store::dictionary, std::move(*body));
        } else c = {.state = State::large};
    }

    // O que o arquivo tinha ligado e aqui não está.
    const auto rests = [&](bool there, bool on, Resting what) { if (there && !on) plan.resting.push_back(what); };
    rests(theirs.phrases || (theirs.look && theirs.look->voice), here.look && here.look->voice, Resting::voice);
    rests(change(Cargo::places).sends, false, Resting::send);
    if (theirs.settings && theirs.look) {
        const Settings from = *theirs.settings, now = here.settings.value_or(Settings{});
        rests(theirs.look->review && from.review == Reviewing::model, here.look && here.look->review && now.review == Reviewing::model, Resting::review);
        rests(from.history, now.history, Resting::history);
        rests(from.drafts, now.drafts, Resting::drafts);
        rests(from.recovery, now.recovery, Resting::recovery);
        rests(from.learning, now.learning, Resting::learning);
        rests(from.statistics, now.statistics, Resting::statistics);
        rests(from.startup, now.startup, Resting::startup);
    }
    return plan;
}

std::wstring describe(const Plan& plan, Cargo what) {
    using State = Change::State;
    const auto& c = plan.of(what);
    switch (c.state) {
    case State::absent: return L"Não está no arquivo.";
    case State::locked: return L"Não muda. O arquivo daqui não foi entendido e fica como está.";
    case State::full: return L"Não muda. Juntos seriam " + thousands(c.in) + L" termos, e o limite é " + thousands(term_limit) + L".";
    case State::large: return L"Não muda. A lista ficaria maior do que o Enuncy aceita.";
    case State::same: return what == Cargo::preferences && !plan.replace ? L"Não mudam." : plan.replace ? L"Nada muda. Já é igual ao arquivo." : L"Nada muda. Você já tem tudo o que está no arquivo.";
    default: break;
    }
    const auto enters = [](std::size_t n, const wchar_t* one, const wchar_t* more) { return (n == 1 ? L"Entra 1" : L"Entram " + thousands(n)) + (n == 1 ? one : more); };
    // "Seus 16 termos saem. Entram 15."
    const auto swapped = [&](const wchar_t* gone, const wchar_t* all_gone, const wchar_t* one, const wchar_t* more) {
        if (!c.out) return enters(c.in, one, more);
        return (c.out == 1 ? std::wstring(gone) : L"Seus " + thousands(c.out) + all_gone) + (c.in ? enters(c.in, L"", L"") : L"Nenhum entra");
    };
    std::wstring text;
    if (what == Cargo::preferences) {
        std::vector<std::wstring> list;
        if (c.theme) list.push_back(L"tema");
        if (c.look) list.push_back(L"aparência");
        if (c.sounds) list.push_back(L"sons");
        if (c.keys) list.push_back(L"teclas");
        if (c.pause) list.push_back(L"pausa antes de confirmar");
        if (c.power) list.push_back(L"perfil de desempenho");
        text = listed(list) + (list.size() > 1 || (list.size() == 1 && (c.sounds || c.keys)) ? L" mudam." : L" muda.");
        raise(text);
        return text;
    }
    if (what == Cargo::commands) {
        if (plan.replace) text = L"As frases passam a ser as do arquivo.";
        else if (c.in) text = enters(c.in, L" frase", L" frases") + L".";
        else text = L"Nenhuma frase nova.";
    } else if (what == Cargo::places) {
        const bool sites = c.in && c.sites == c.in, programs = c.in && !c.sites;
        const auto* one = sites ? L" site" : programs ? L" programa" : L" destino";
        const auto* more = sites ? L" sites" : programs ? L" programas" : L" destinos";
        if (plan.replace) text = swapped(L"O seu sai. ", L" saem. ", one, more);
        else text = c.in ? enters(c.in, one, more) : L"Nenhum destino novo";
        if (c.in && c.inserts) text += L", com " + bold(L"Inserir");
        text += c.sends ? L". O envio não é importado." : L".";
    } else {
        if (plan.replace) text = swapped(L"Seu termo sai. ", L" termos saem. ", L" termo", L" termos") + L".";
        else {
            if (c.in) text = enters(c.in, L" termo", L" termos") + L".";
            if (c.more) text += (text.empty() ? L"" : L" ") + (c.more == 1 ? std::wstring(L"1 termo seu ganha") : thousands(c.more) + L" termos seus ganham") + L" variantes.";
            if (text.empty()) text = L"Nenhum termo novo.";
        }
    }
    return text + clash_text(c.clashes);
}

std::wstring conclude(const Plan& plan) {
    std::vector<std::wstring> list;
    if (!plan.replace) {
        const auto& words = plan.of(Cargo::dictionary);
        const auto& phrases = plan.of(Cargo::commands);
        const auto& places = plan.of(Cargo::places);
        const auto say = [&](std::size_t n, const wchar_t* one, const wchar_t* more) { if (n) list.push_back(thousands(n) + (n == 1 ? one : more)); };
        const auto entered = [](const Change& c) { return c.state == Change::State::changes ? c.in : 0; };
        say(entered(words), L" termo entrou", L" termos entraram");
        say(words.state == Change::State::changes ? words.more : 0, L" termo ganhou variantes", L" termos ganharam variantes");
        say(entered(phrases), L" frase mudou", L" frases mudaram");
        say(entered(places), L" destino entrou", L" destinos entraram");
    }
    auto text = (list.empty() ? L"Os itens do arquivo ficaram no lugar dos seus" : listed(list)) + L".";
    if (plan.resting.empty()) return text;
    list.clear();
    constexpr const wchar_t* names[]{L"comandos de voz", L"envio automático", L"revisor", L"histórico", L"rascunhos", L"recuperação", L"aprendizado", L"estatísticas", L"início com o Windows"};
    for (const auto one : plan.resting) list.push_back(names[static_cast<int>(one)]);
    auto rest = listed(list);
    raise(rest);
    const auto only = plan.resting.front();
    const bool many = plan.resting.size() > 1 || only == Resting::voice || only == Resting::drafts;
    return text + L" " + rest + (plan.resting.size() == 1 && only == Resting::statistics ? L" continuam desligadas" : many ? L" continuam desligados" : only == Resting::recovery ? L" continua desligada" : L" continua desligado") + L" até você ligar.";
}

Carried carry_out(const std::filesystem::path& directory, const std::vector<std::pair<Store, std::string>>& files) {
    if (files.empty()) return Carried::done;
    const auto path = directory / name_of(Store::transfer);
    std::error_code error;
    // Uma cópia que ficou de antes ainda tem algo a devolver, e não pode dar lugar a outra.
    if (directory.empty() || std::filesystem::exists(path, error) || error) return Carried::stuck;
    std::vector<Before> list;
    for (const auto& [id, data] : files) {
        Before one{.id = id, .size = data.size(), .mark = digest(data)};
        if (std::ranges::find(carried, id) == std::end(carried) || !read_file(directory / name_of(id), one.old, file_limit)) return Carried::undone;
        list.push_back(std::move(one));
    }
    if (!replace_file(path, write_journal(list))) return Carried::undone;
    pass("copied");
    Journal journal(path);
    if (!journal.open()) {
        DeleteFileW(path.c_str());
        return Carried::undone;
    }
    bool whole = true;
    for (const auto& [id, data] : files) {
        whole = replace_file(directory / name_of(id), data);
        pass("carried");
        if (!whole) break;
    }
    if (whole && journal.drop()) {
        pass("finished");
        return Carried::done;
    }
    if (!put_back(directory, list)) return Carried::stuck;
    if (journal.open()) journal.drop();
    return Carried::undone;
}

bool recover_import(const std::filesystem::path& directory) {
    if (directory.empty()) return true;
    Journal journal(directory / name_of(Store::transfer));
    if (!journal.open()) return journal.absent();
    const auto bytes = journal.read();
    const auto list = bytes ? read_journal(*bytes) : std::nullopt;
    // Uma cópia que não se entende fica como está, e os arquivos também.
    if (!list || !put_back(directory, *list)) return false;
    pass("returned");
    return journal.drop();
}

std::string history_text(const History& list) {
    std::wstring text = L"\uFEFFHistórico do Enuncy\r\n";
    int day = -1;
    for (const auto& one : list) {
        if (one.day != day) {
            day = one.day;
            const auto date = date_of(day);
            text += std::format(L"\r\n{:02}/{:02}/{:04}\r\n", date.day, date.month, date.year);
        }
        text += std::format(L"\r\n{:02}:{:02}", one.minute / 60, one.minute % 60) + (one.program.empty() ? L"" : L", " + one.program) + L"\r\n";
        for (const auto c : one.text) if (c == L'\n') text += L"\r\n"; else if (c != L'\r') text += c;
        text += L"\r\n";
    }
    return to_bytes(text);
}

bool save_file(const std::filesystem::path& path, View bytes, const std::filesystem::path& directory) {
    std::error_code error;
    if (path.empty()) return false;
    // Um nome nosso, na nossa pasta, apagaria o que o programa guarda.
    if (!directory.empty() && std::filesystem::equivalent(path.parent_path(), directory, error) && !error) {
        // O Windows não diferencia maiúsculas em nomes de arquivo, e os nossos só têm minúsculas.
        auto name = path.filename().wstring();
        CharLowerBuffW(name.data(), static_cast<DWORD>(name.size()));
        if (recognize(name)) return false;
    }
    return replace_file(path, bytes);
}
} // namespace enuncy
