#include "vault.hpp"
#include "disk.hpp"
#include "tally_file.hpp"
#include <windows.h>
#include <bcrypt.h>
#include <dpapi.h>
#include <algorithm>
#include <charconv>
#include <chrono>
#include <format>
#include <ranges>

namespace enuncy {
namespace {
using namespace disk;
using namespace std::literals;
constexpr DWORD page_limit = 64u * 1024 * 1024;
constexpr auto head = "ENUNCY1"sv;
// Nomes ao lado de um arquivo que não abre.
constexpr int besides = 99;
const std::wstring statistics = L"statistics.json";

// O texto sem cifra não fica na memória depois do uso.
struct Wipe {
    std::string& text;
    ~Wipe() { if (!text.empty()) SecureZeroMemory(text.data(), text.size()); }
};

struct Writer {
    std::string out;
    template<class T> void number(T value) { out.append(reinterpret_cast<const char*>(&value), sizeof value); }
    void text(std::wstring_view value) {
        number(static_cast<std::uint32_t>(value.size()));
        out.append(reinterpret_cast<const char*>(value.data()), value.size() * sizeof(wchar_t));
    }
};
struct Reader {
    std::string_view in;
    bool ok = true;
    template<class T> T number() {
        T value{};
        if (!(ok = ok && in.size() >= sizeof value)) return {};
        memcpy(&value, in.data(), sizeof value);
        in.remove_prefix(sizeof value);
        return value;
    }
    std::wstring text() {
        const std::size_t size = number<std::uint32_t>();
        if (!(ok = ok && in.size() / sizeof(wchar_t) >= size)) return {};
        std::wstring value(size, L'\0');
        memcpy(value.data(), in.data(), size * sizeof(wchar_t));
        in.remove_prefix(size * sizeof(wchar_t));
        return value;
    }
    bool whole() const { return ok && in.empty(); }
};

std::wstring named(int day) {
    const auto date = date_of(day);
    return std::format(L"historico\\{:04}-{:02}-{:02}", date.year, date.month, date.day);
}
std::wstring beside(const std::wstring& name, int at) { return at < 2 ? name : name + L"-" + std::to_wstring(at); }
bool temporary(std::wstring_view name) { return name.ends_with(L".tmp"); }
const wchar_t* base(Keep kind) { return kind == Keep::drafts ? L"rascunhos" : kind == Keep::recovery ? L"recuperacao" : L"correcoes"; }
char mark_of(Keep kind) { return kind == Keep::history ? 'H' : kind == Keep::drafts ? 'D' : kind == Keep::recovery ? 'R' : 'L'; }
// Venceu, no fim da contagem de dias dada.
bool lapsed(Keep kind, const Stowed& kept, Id count) { return kind == Keep::drafts ? count >= kept.count + draft_term : !kept.text.starts_with(L'x') && count >= kept.count + count_term; }
bool there(const fs::path& path) { return GetFileAttributesW(path.c_str()) != INVALID_FILE_ATTRIBUTES; }

// Não existe mais ao sair daqui. Um antivírus pode segurar o arquivo por um instante.
bool gone(const fs::path& path) {
    const auto end = GetTickCount64() + 150;
    for (;;) {
        if (DeleteFileW(path.c_str())) {
            // Aberto por outro programa que aceita a exclusão, o arquivo só sai quando ele fechar.
            if (!there(path)) return true;
        } else if (const auto error = GetLastError(); error == ERROR_FILE_NOT_FOUND || error == ERROR_PATH_NOT_FOUND) return true;
        if (GetTickCount64() >= end) {
            pass("stuck");
            return false;
        }
        Sleep(10);
    }
}
// O processo que gravava esta cópia ainda existe.
bool alive(std::wstring_view name) {
    name.remove_suffix(4);
    const auto number = std::wstring(name.substr(name.rfind(L'.') + 1));
    const auto id = std::wcstoul(number.c_str(), nullptr, 10);
    const auto process = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION | SYNCHRONIZE, FALSE, id);
    if (!process) return GetLastError() == ERROR_ACCESS_DENIED;
    const bool running = WaitForSingleObject(process, 0) == WAIT_TIMEOUT;
    CloseHandle(process);
    return running;
}
} // namespace

Moment local_moment() {
    SYSTEMTIME now{};
    GetLocalTime(&now);
    const std::chrono::year_month_day date{std::chrono::year{now.wYear}, std::chrono::month{now.wMonth}, std::chrono::day{now.wDay}};
    return {static_cast<int>(std::chrono::sys_days{date}.time_since_epoch().count()), now.wHour * 60 + now.wMinute};
}

Date date_of(int day) {
    const std::chrono::sys_days when{std::chrono::days{day}};
    const std::chrono::year_month_day date{when};
    return {static_cast<int>(date.year()), static_cast<unsigned>(date.month()), static_cast<unsigned>(date.day()), std::chrono::weekday{when}.c_encoding()};
}

Id fresh_id() {
    Id id = 0;
    while (!id) if (BCryptGenRandom(nullptr, reinterpret_cast<PUCHAR>(&id), sizeof id, BCRYPT_USE_SYSTEM_PREFERRED_RNG) < 0) id = GetTickCount64() << 20 ^ GetCurrentProcessId();
    return id;
}

Vault::Vault(fs::path directory, VaultSetup setup) : directory_(std::move(directory)), setup_(std::move(setup)) {
    if (!setup_.clock) setup_.clock = local_moment;
}

void Vault::allow(const Settings& settings) {
    allowed_[0] = settings.history;
    allowed_[1] = settings.drafts;
    allowed_[2] = settings.recovery;
    allowed_[3] = settings.learning;
    allowed_[4] = settings.statistics;
    days_ = settings.history_days;
    weeks_ = settings.statistics_days;
}

// ---------- arquivos ----------

std::vector<Vault::Found> Vault::files(std::optional<Store> only) {
    std::vector<Found> list;
    if (directory_.empty()) return list;
    for (const auto& folder : {std::wstring{}, L"historico\\"s}) {
        WIN32_FIND_DATAW data{};
        const auto search = FindFirstFileW((directory_ / folder / L"*").c_str(), &data);
        if (search == INVALID_HANDLE_VALUE) continue;
        do {
            if (data.dwFileAttributes & (FILE_ATTRIBUTE_DIRECTORY | FILE_ATTRIBUTE_REPARSE_POINT)) continue;
            const auto name = folder + data.cFileName;
            if (const auto id = recognize(name); id && (!only || id == only)) list.push_back({name, ULARGE_INTEGER{{data.nFileSizeLow, data.nFileSizeHigh}}.QuadPart});
        } while (FindNextFileW(search, &data));
        FindClose(search);
    }
    std::ranges::sort(list, {}, &Found::name);
    return list;
}

std::string Vault::seal(char mark, std::string plain) {
    const Wipe wipe{plain};
    auto key = setup_.key + mark;
    DATA_BLOB in{static_cast<DWORD>(plain.size()), reinterpret_cast<BYTE*>(plain.data())}, salt{static_cast<DWORD>(key.size()), reinterpret_cast<BYTE*>(key.data())}, out{};
    if (!CryptProtectData(&in, nullptr, &salt, nullptr, nullptr, CRYPTPROTECT_UI_FORBIDDEN, &out)) return {};
    std::string bytes(head);
    bytes += mark;
    bytes.append(reinterpret_cast<const char*>(out.pbData), out.cbData);
    LocalFree(out.pbData);
    return bytes;
}

std::optional<std::string> Vault::open(const std::wstring& name, char mark, std::string* sealed) {
    std::optional<std::string> bytes;
    if (!read_file(at(name), bytes, page_limit) || !bytes || !bytes->starts_with(head) || bytes->size() <= head.size() + 1 || (*bytes)[head.size()] != mark) return {};
    auto key = setup_.key + mark;
    DATA_BLOB in{static_cast<DWORD>(bytes->size() - head.size() - 1), reinterpret_cast<BYTE*>(bytes->data() + head.size() + 1)},
        salt{static_cast<DWORD>(key.size()), reinterpret_cast<BYTE*>(key.data())}, out{};
    if (!CryptUnprotectData(&in, nullptr, &salt, nullptr, nullptr, CRYPTPROTECT_UI_FORBIDDEN, &out)) return {};
    std::string plain(reinterpret_cast<const char*>(out.pbData), out.cbData);
    SecureZeroMemory(out.pbData, out.cbData);
    LocalFree(out.pbData);
    if (sealed) *sealed = std::move(*bytes);
    return plain;
}

std::optional<Vault::Page> Vault::page(const std::wstring& name) {
    auto plain = open(name, 'H');
    if (!plain) return {};
    const Wipe wipe{*plain};
    Reader in{*plain};
    if (in.number<std::uint32_t>() != 1) return {};
    Page page;
    page.birth = in.number<Id>();
    const auto day = in.number<std::int32_t>();
    const auto size = in.number<std::uint32_t>();
    for (std::uint32_t i = 0; i < size && in.ok; ++i) {
        Entry entry;
        entry.id = in.number<Id>();
        entry.day = day;
        entry.minute = in.number<std::int32_t>();
        entry.program = in.text();
        entry.text = in.text();
        entry.file = name;
        page.entries.push_back(std::move(entry));
    }
    if (!in.whole()) return {};
    return page;
}

bool Vault::store(const std::wstring& name, const Page& page) {
    Writer out;
    std::size_t size = 32;
    for (const auto& entry : page.entries) size += 24 + (entry.program.size() + entry.text.size()) * sizeof(wchar_t);
    // De uma vez, para não deixar cópias pelo caminho.
    out.out.reserve(size);
    out.number(std::uint32_t{1});
    out.number(page.birth);
    out.number(static_cast<std::int32_t>(page.entries.front().day));
    out.number(static_cast<std::uint32_t>(page.entries.size()));
    for (const auto& entry : page.entries) {
        out.number(entry.id);
        out.number(static_cast<std::int32_t>(entry.minute));
        out.text(entry.program);
        out.text(entry.text);
    }
    const auto bytes = seal('H', std::move(out.out));
    return !bytes.empty() && bytes.size() <= page_limit && replace_file(at(name), bytes);
}

std::optional<std::vector<Stowed>> Vault::shelf(const std::wstring& name, Keep kind, std::string* sealed) {
    auto plain = open(name, mark_of(kind), sealed);
    if (!plain) return {};
    const Wipe wipe{*plain};
    Reader in{*plain};
    if (in.number<std::uint32_t>() != 1) return {};
    std::vector<Stowed> list;
    const auto size = in.number<std::uint32_t>();
    for (std::uint32_t i = 0; i < size && in.ok; ++i) {
        Stowed kept;
        kept.id = in.number<Id>();
        kept.count = in.number<Id>();
        kept.text = in.text();
        list.push_back(std::move(kept));
    }
    if (!in.whole()) return {};
    return list;
}

bool Vault::remove(const std::wstring& name) { return gone(at(name)); }
bool Vault::condemn(const std::wstring& name, Left& left) {
    if (remove(name)) return condemned_.erase(name), true;
    condemned_.insert(name);
    left.push_back(name);
    return false;
}

// ---------- prazo ----------

// O relógio pode estar errado, então cada data nova vale um dia. Um salto para a frente só conta inteiro
// quando a data seguinte confirma que ele não voltou. Voltar o relógio também soma um, para o prazo não parar.
Id Vault::today() {
    const int now = setup_.clock().day;
    if (directory_.empty()) return 1;
    auto terms = terms_;
    std::wstring target;
    if (!terms) {
        // Legível ou livre. O que não se entende fica onde está.
        for (int i = 1; i <= besides; ++i) {
            const auto name = beside(L"prazos", i);
            std::optional<std::string> bytes;
            if (!read_file(at(name), bytes)) continue;
            if (!bytes) break;
            Terms read;
            unsigned long long count = 0, doubt = 0;
            int day = 0, end = 0;
            if (sscanf_s(bytes->c_str(), "{\"version\":1,\"count\":%llu,\"day\":%d,\"doubt\":%llu}%n", &count, &day, &doubt, &end) != 3 || !count || !end) continue;
            read = {count, day, doubt};
            if (!terms || read.count > terms->count) terms = read;
        }
        if (!terms) {
            // Sem a contagem, ela recomeça pelo que há de mais novo.
            Terms made{1, now, 0};
            for (const auto& file : files(Store::history)) if (!temporary(file.name)) if (const auto p = page(file.name); p && !p->entries.empty() && p->birth >= made.count) made = {p->birth, p->entries.front().day, 0};
            for (const auto kind : {Keep::drafts, Keep::recovery, Keep::learning}) for (const auto& file : files(store_of(kind))) if (!temporary(file.name))
                if (const auto list = shelf(file.name, kind)) for (const auto& kept : *list) if (kept.count > made.count) made = {kept.count, now, 0};
            if (const auto record = ledger(statistics)) for (const auto* counts : {&record->figures.day_counts, &record->figures.week_counts}) for (const auto& [day, count] : *counts) if (count > made.count) made = {count, now, 0};
            terms = made;
        }
    }
    if (const auto passed = std::int64_t{now} - terms->day; passed) {
        terms->count += 1 + (passed > 0 ? terms->doubt : 0);
        terms->doubt = passed > 1 ? static_cast<Id>(passed - 1) : 0;
        terms->day = now;
    }
    if (terms != terms_) {
        terms_ = terms;
        settle();
    }
    return terms_->count;
}

// A contagem só existe no disco se houver o que contar.
void Vault::settle() {
    if (!terms_) return;
    const bool wanted = std::ranges::any_of(allowed_, [](const auto& on) { return on.load(); }) || !files(Store::history).empty() || !files(Store::drafts).empty() || !files(Store::recovery).empty() || !files(Store::lessons).empty() || !files(Store::statistics).empty();
    const auto text = std::format("{{\"version\":1,\"count\":{},\"day\":{},\"doubt\":{}}}\n", terms_->count, terms_->day, terms_->doubt);
    for (int i = 1; i <= besides; ++i) {
        const auto name = beside(L"prazos", i);
        std::optional<std::string> bytes;
        if (!read_file(at(name), bytes) || (bytes && !bytes->starts_with("{\"version\":1,\"count\":"))) continue;
        if (wanted && bytes != text) replace_file(at(name), text);
        else if (!wanted && bytes) remove(name);
        return;
    }
}

Id Vault::sweep() {
    const std::lock_guard guard(lock_);
    if (directory_.empty()) return 1;
    for (const auto& file : files()) if (temporary(file.name) && !alive(file.name)) remove(file.name);
    const auto count = today();
    if (const auto days = static_cast<Id>(days_.load())) for (const auto& file : files(Store::history)) {
        if (temporary(file.name)) continue;
        const auto page = this->page(file.name);
        if (page && count >= page->birth + days) remove(file.name);
    }
    for (const auto kind : {Keep::drafts, Keep::learning}) for (const auto& file : files(store_of(kind))) {
        if (temporary(file.name)) continue;
        std::string sealed;
        auto list = shelf(file.name, kind, &sealed);
        const auto old = [&](const Stowed& kept) { return lapsed(kind, kept, count); };
        if (!list || std::ranges::none_of(*list, old)) continue;
        auto& mine = mine_[static_cast<std::size_t>(kind)];
        const auto known = mine.find(file.name);
        const bool ours = known != mine.end() && known->second == sealed;
        std::erase_if(*list, old);
        Writer out;
        out.number(std::uint32_t{1});
        out.number(static_cast<std::uint32_t>(list->size()));
        for (const auto& kept : *list) { out.number(kept.id); out.number(kept.count); out.text(kept.text); }
        const auto bytes = seal(mark_of(kind), std::move(out.out));
        if (list->empty() ? remove(file.name) : !bytes.empty() && replace_file(at(file.name), bytes)) if (ours) { if (list->empty()) mine.erase(known); else known->second = bytes; }
    }
    std::string bytes;
    if (auto record = ledger(statistics, &bytes)) {
        const auto before = record->figures;
        expire(record->figures, count, setup_.clock().day, weeks_.load());
        if (record->figures != before) {
            auto next = encode_record(*record);
            if (const bool ours = numbers_ == bytes; replace_file(at(statistics), next) && ours) numbers_ = std::move(next);
        }
    }
    settle();
    return count;
}

std::size_t Vault::beyond(int days) {
    const std::lock_guard guard(lock_);
    if (!days || directory_.empty()) return 0;
    const auto count = today();
    std::size_t total = 0;
    for (const auto& file : files(Store::history)) if (!temporary(file.name)) if (const auto page = this->page(file.name); page && count >= page->birth + days) total += page->entries.size();
    return total;
}

// ---------- histórico ----------

bool Vault::add(Entry entry) {
    const std::lock_guard guard(lock_);
    if (!allowed(Keep::history) || directory_.empty()) return true;
    const auto birth = today();
    const auto name = named(entry.day);
    for (int i = 1; i <= besides; ++i) {
        const auto file = beside(name, i);
        if (condemned_.contains(file)) continue;
        Page page{birth, {}};
        if (there(at(file))) {
            // De outra conta, em uso, ou de um dia igual em outra passagem do relógio: fica como está.
            auto found = this->page(file);
            if (!found || found->birth != birth || found->entries.empty() || found->entries.front().day != entry.day) continue;
            page = std::move(*found);
        }
        // Desfeita e confirmada de novo, ou tentada outra vez depois de uma falha.
        std::erase_if(page.entries, [&](const Entry& e) { return e.id == entry.id; });
        page.entries.push_back(std::move(entry));
        if (!allowed(Keep::history)) return true;
        const bool kept = store(file, page);
        entry = std::move(page.entries.back());
        if (kept) return true;
        // Só um arquivo grande demais pede outro. As outras falhas valem para qualquer nome.
        if (page.entries.size() == 1 || !there(at(file))) return false;
        std::size_t size = 0;
        for (const auto& e : page.entries) size += (e.program.size() + e.text.size()) * sizeof(wchar_t);
        if (size < page_limit / 2) return false;
    }
    return false;
}

History Vault::list() {
    const std::lock_guard guard(lock_);
    std::vector<std::pair<Id, History>> pages;
    for (const auto& file : files(Store::history)) if (!temporary(file.name)) if (auto page = this->page(file.name); page && !page->entries.empty()) pages.emplace_back(page->birth, std::move(page->entries));
    std::ranges::sort(pages, [](const auto& a, const auto& b) {
        const auto x = std::tuple(a.second.front().day, a.first, a.second.front().file.size(), a.second.front().file);
        return x > std::tuple(b.second.front().day, b.first, b.second.front().file.size(), b.second.front().file);
    });
    History all;
    for (auto at = pages.begin(); at != pages.end();) {
        // O mesmo dia pode estar em dois arquivos, se um esteve preso por um instante.
        const auto from = all.size();
        const auto day = at->second.front().day;
        const auto birth = at->first;
        for (; at != pages.end() && at->first == birth && at->second.front().day == day; ++at) for (auto& entry : at->second | std::views::reverse) all.push_back(std::move(entry));
        std::stable_sort(all.begin() + from, all.end(), [](const Entry& a, const Entry& b) { return a.minute > b.minute; });
    }
    return all;
}

Vault::Left Vault::drop(const Entry& entry) {
    const std::lock_guard guard(lock_);
    for (const auto& file : files(Store::history)) {
        if (temporary(file.name) || (!entry.file.empty() && file.name != entry.file)) continue;
        auto page = this->page(file.name);
        if (!page) { if (!entry.file.empty()) return {file.name}; continue; }
        if (!std::erase_if(page->entries, [&](const Entry& e) { return e.id == entry.id; })) continue;
        const bool done = page->entries.empty() ? remove(file.name) : store(file.name, *page);
        settle();
        return done ? Left{} : Left{file.name};
    }
    return {};
}

Vault::Left Vault::drop_day(int day, const std::set<Id>* seen) {
    const std::lock_guard guard(lock_);
    const auto name = named(day);
    Left left;
    // Só o que a pessoa vê sai junto com o dia. O que não abre continua.
    for (const auto& file : files(Store::history)) {
        if (!file.name.starts_with(name)) continue;
        std::optional<std::string> bytes;
        const bool busy = !read_file(at(file.name), bytes, page_limit);
        if (busy || temporary(file.name)) { condemn(file.name, left); continue; }
        auto page = this->page(file.name);
        if (!page) continue;
        if (seen) std::erase_if(page->entries, [&](const Entry& e) { return seen->contains(e.id); });
        if (!seen || page->entries.empty()) condemn(file.name, left);
        else if (!store(file.name, *page)) left.push_back(file.name);
    }
    settle();
    return left;
}

// ---------- rascunhos ----------

std::vector<Stowed> Vault::read(Keep kind) {
    const std::lock_guard guard(lock_);
    std::vector<Stowed> all;
    auto& mine = mine_[static_cast<std::size_t>(kind)];
    for (const auto& file : files(store_of(kind))) {
        if (temporary(file.name)) continue;
        std::string sealed;
        auto list = shelf(file.name, kind, &sealed);
        if (!list) continue;
        mine[file.name] = std::move(sealed);
        for (auto& kept : *list) if (std::ranges::find(all, kept.id, &Stowed::id) == all.end()) all.push_back(std::move(kept));
    }
    return all;
}

bool Vault::write(Keep kind, const std::vector<Stowed>& list) {
    const std::lock_guard guard(lock_);
    if (!allowed(kind) || directory_.empty()) return true;
    today();
    auto& mine = mine_[static_cast<std::size_t>(kind)];
    // Presa por outro programa, a gravação espera. Mudar de nome deixaria duas versões do mesmo rascunho.
    enum class State { free, ours, foreign, held };
    const auto look = [&](const std::wstring& name) {
        const auto known = mine.find(name);
        if (!there(at(name))) return State::free;
        if (condemned_.contains(name)) return State::foreign;
        if (known == mine.end()) return State::foreign;
        std::optional<std::string> bytes;
        if (!read_file(at(name), bytes, page_limit)) return State::held;
        return !bytes ? State::free : *bytes == known->second ? State::ours : State::foreign;
    };
    std::wstring target;
    if (!list.empty()) {
        Writer out;
        std::size_t size = 8;
        for (const auto& kept : list) size += 20 + kept.text.size() * sizeof(wchar_t);
        out.out.reserve(size);
        out.number(std::uint32_t{1});
        out.number(static_cast<std::uint32_t>(list.size()));
        for (const auto& kept : list) { out.number(kept.id); out.number(kept.count); out.text(kept.text); }
        auto bytes = seal(mark_of(kind), std::move(out.out));
        if (bytes.empty() || bytes.size() > page_limit) return false;
        for (int i = 1; i <= besides && target.empty(); ++i) {
            const auto name = beside(base(kind), i);
            const auto state = look(name);
            if (state == State::held) return false;
            if (state != State::foreign) target = name;
        }
        if (target.empty() || !allowed(kind) || !replace_file(at(target), bytes)) return false;
        mine[target] = std::move(bytes);
    }
    bool clean = true;
    for (auto it = mine.begin(); it != mine.end();) {
        if (it->first == target) { ++it; continue; }
        // Mudado por fora, não é mais o que foi lido.
        const auto state = look(it->first);
        if (state == State::held || (state == State::ours && !remove(it->first))) { clean = false; ++it; }
        else it = mine.erase(it);
    }
    settle();
    return clean;
}

// ---------- estatísticas ----------

std::optional<Record> Vault::ledger(const std::wstring& name, std::string* plain) {
    std::optional<std::string> bytes;
    if (!read_file(at(name), bytes, static_cast<DWORD>(record_limit)) || !bytes) return {};
    auto record = decode_record(*bytes);
    if (plain) *plain = std::move(*bytes);
    return record;
}

Vault::Numbers Vault::numbers(const Record* next, bool again) {
    const std::lock_guard guard(lock_);
    if (again) known_ = false;
    if (!allowed(Keep::statistics) || directory_.empty()) return {};
    if (next) today();
    const auto path = at(statistics);
    // A pessoa mandou apagar, e outro programa segurava o arquivo. Nada vai para ele antes de ele sair.
    if (condemned_.contains(statistics)) return {Kept::held, {}};
    WIN32_FILE_ATTRIBUTE_DATA about{};
    if (GetFileAttributesExW(path.c_str(), GetFileExInfoStandard, &about) && (about.nFileSizeHigh || about.nFileSizeLow > record_limit)) return {Kept::foreign, {}};
    std::optional<std::string> bytes;
    if (!read_file(path, bytes, static_cast<DWORD>(record_limit))) return {Kept::held, {}};
    if (!known_ || bytes != numbers_) {
        std::shared_ptr<const Record> found;
        if (bytes) {
            auto record = decode_record(*bytes);
            if (!record) return {Kept::foreign, {}};
            found = std::make_shared<const Record>(std::move(*record));
        }
        known_ = true;
        numbers_ = std::move(bytes);
        return {Kept::changed, std::move(found)};
    }
    if (!next) return {};
    auto text = encode_record(*next);
    if (text == numbers_) return {Kept::wrote, {}};
    if (!allowed(Keep::statistics)) return {};
    if (text.size() > record_limit || !replace_file(path, text)) return {Kept::held, {}};
    numbers_ = std::move(text);
    settle();
    return {Kept::wrote, {}};
}

// ---------- apagar e medir ----------

Vault::Left Vault::erase(Keep kind) {
    const std::lock_guard guard(lock_);
    Left left;
    for (const auto& file : files(store_of(kind))) condemn(file.name, left);
    if (kind == Keep::statistics) numbers_.reset(), known_ = true;
    if (kind == Keep::history) RemoveDirectoryW(at(L"historico").c_str());
    settle();
    return left;
}

Vault::Left Vault::erase(const Left& names) {
    const std::lock_guard guard(lock_);
    Left left;
    for (const auto& name : names) if (const auto store = recognize(name); store && *store >= Store::history) {
        condemn(name, left);
        if (*store == Store::statistics) numbers_.reset(), known_ = true;
    }
    RemoveDirectoryW(at(L"historico").c_str());
    settle();
    return left;
}

std::map<Store, std::uint64_t> Vault::weigh() {
    std::map<Store, std::uint64_t> sizes;
    for (const auto& file : files()) sizes[*recognize(file.name)] += file.size;
    return sizes;
}

Stock Vault::stock(Keep kind) {
    const std::lock_guard guard(lock_);
    Stock stock;
    for (const auto& file : files(store_of(kind))) {
        stock.bytes += file.size;
        if (temporary(file.name)) continue;
        std::optional<std::size_t> size;
        if (kind == Keep::statistics) { if (const auto record = ledger(file.name)) size = static_cast<std::size_t>(record->figures.total.words); }
        else if (kind == Keep::history) { if (const auto page = this->page(file.name)) size = page->entries.size(); }
        else if (const auto list = shelf(file.name, kind)) size = list->size();
        if (size) stock.items += *size;
        else ++stock.shut;
    }
    return stock;
}
} // namespace enuncy
