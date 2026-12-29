#include "word_file.hpp"
#include "disk.hpp"

#include <algorithm>
#include <chrono>
#include <format>
#include <utility>

namespace enuncy {
namespace {
using View = std::string_view;
// Cinco mil termos com dez variantes de 64 letras cabem com folga.
constexpr DWORD words_limit = 16 * 1024 * 1024;

// Lê um valor de cada vez. Depois do primeiro erro, nada mais é aceito.
class Reader {
public:
    explicit Reader(View bytes) : left_(bytes) {}
    bool take(char c) {
        skip();
        if (left_.empty() || left_.front() != c) return false;
        left_.remove_prefix(1);
        return true;
    }
    bool word(View text) {
        skip();
        if (!left_.starts_with(text)) return false;
        left_.remove_prefix(text.size());
        return true;
    }
    bool finished() { skip(); return left_.empty(); }
    std::optional<std::uint64_t> number() {
        skip();
        std::uint64_t value = 0;
        std::size_t size = 0;
        while (size < left_.size() && left_[size] >= '0' && left_[size] <= '9' && size < 10) value = value * 10 + (left_[size++] - '0');
        if (!size || (size > 1 && left_.front() == '0') || value > 999'999'999) return {};
        left_.remove_prefix(size);
        return value;
    }
    std::optional<std::wstring> text() {
        if (!take('"')) return {};
        std::wstring out;
        std::string plain;
        // Os bytes seguidos viram letras juntos, para uma letra de vários bytes não se partir.
        const auto flush = [&] {
            if (plain.empty()) return true;
            const auto size = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, plain.data(), static_cast<int>(plain.size()), nullptr, 0);
            if (!size) return false;
            const auto old = out.size();
            out.resize(old + size);
            MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, plain.data(), static_cast<int>(plain.size()), out.data() + old, size);
            plain.clear();
            return true;
        };
        while (!left_.empty()) {
            const char c = left_.front();
            left_.remove_prefix(1);
            if (c == '"') {
                if (!flush()) return {};
                // Um código \u pode ter deixado metade de um par.
                for (std::size_t i = 0; i < out.size(); ++i) {
                    if (IS_LOW_SURROGATE(out[i])) return {};
                    if (IS_HIGH_SURROGATE(out[i]) && (++i == out.size() || !IS_LOW_SURROGATE(out[i]))) return {};
                }
                return out;
            }
            if (static_cast<unsigned char>(c) < 32) return {};
            if (c != '\\') { plain += c; continue; }
            if (left_.empty()) return {};
            const char code = left_.front();
            left_.remove_prefix(1);
            if (code == '"' || code == '\\' || code == '/') { plain += code; continue; }
            if (code != 'u' || left_.size() < 4 || !flush()) return {};
            unsigned value = 0;
            for (const char h : left_.substr(0, 4)) {
                const int digit = h >= '0' && h <= '9' ? h - '0' : h >= 'a' && h <= 'f' ? h - 'a' + 10 : h >= 'A' && h <= 'F' ? h - 'A' + 10 : -1;
                if (digit < 0) return {};
                value = value * 16 + digit;
            }
            left_.remove_prefix(4);
            out += static_cast<wchar_t>(value);
        }
        return {};
    }

private:
    void skip() { while (!left_.empty() && (left_.front() == ' ' || left_.front() == '\t' || left_.front() == '\r' || left_.front() == '\n')) left_.remove_prefix(1); }
    View left_;
};

// Uma data como 2026-12-28, em dias desde 1970. Zero se não for uma.
int read_day(std::wstring_view text) {
    if (text.size() != 10 || text[4] != L'-' || text[7] != L'-') return 0;
    int parts[3]{};
    for (std::size_t i = 0, part = 0; i < text.size(); ++i) {
        if (i == 4 || i == 7) { ++part; continue; }
        if (text[i] < L'0' || text[i] > L'9') return 0;
        parts[part] = parts[part] * 10 + (text[i] - L'0');
    }
    const std::chrono::year_month_day date{std::chrono::year{parts[0]}, std::chrono::month{static_cast<unsigned>(parts[1])}, std::chrono::day{static_cast<unsigned>(parts[2])}};
    return date.ok() ? std::max(0, static_cast<int>(std::chrono::sys_days{date}.time_since_epoch().count())) : 0;
}
std::string write_day(int day) {
    const std::chrono::year_month_day date{std::chrono::sys_days{std::chrono::days{day}}};
    return std::format("{:04}-{:02}-{:02}", static_cast<int>(date.year()), static_cast<unsigned>(date.month()), static_cast<unsigned>(date.day()));
}

std::optional<Term> read_term(Reader& in) {
    Term term;
    if (!in.take('{')) return {};
    std::vector<std::wstring> seen;
    do {
        const auto name = in.text();
        if (!name || std::ranges::find(seen, *name) != seen.end() || !in.take(':')) return {};
        seen.push_back(*name);
        if (*name == L"term" || *name == L"program") {
            auto text = in.text();
            if (!text || (*name == L"program" && (text->empty() || text->size() > 260))) return {};
            (*name == L"term" ? term.spelling : term.program) = std::move(*text);
        } else if (*name == L"heard") {
            if (!in.take('[')) return {};
            if (in.take(']')) continue;
            do {
                auto text = in.text();
                if (!text || term.heard.size() == heard_limit) return {};
                term.heard.push_back(std::move(*text));
            } while (in.take(','));
            if (!in.take(']')) return {};
        } else if (*name == L"paused") {
            if (in.word("true")) term.paused = true;
            else if (!in.word("false")) return {};
        } else if (*name == L"uses") {
            const auto uses = in.number();
            if (!uses) return {};
            term.uses = *uses;
        } else if (*name == L"learned") {
            const auto text = in.text();
            const auto day = text ? read_day(*text) : 0;
            if (!day) return {};
            term.learned = day;
        } else return {};
    } while (in.take(','));
    return in.take('}') ? std::optional(std::move(term)) : std::nullopt;
}

// Falso se o texto não puder ser escrito inteiro.
bool write_text(std::string& out, std::wstring_view text) {
    std::string bytes(text.size() * 3, '\0');
    const auto size = text.empty() ? 0 : WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, text.data(), static_cast<int>(text.size()), bytes.data(), static_cast<int>(bytes.size()), nullptr, nullptr);
    if (!size) return false;
    out += '"';
    for (const char c : View(bytes).substr(0, size)) {
        if (c == '"' || c == '\\') out += '\\';
        out += c;
    }
    out += '"';
    return true;
}
} // namespace

std::optional<Words> decode_words(View bytes) {
    // A pessoa edita este arquivo, e alguns editores põem a marca do UTF-8 no começo.
    if (bytes.starts_with("\xEF\xBB\xBF")) bytes.remove_prefix(3);
    Reader in(bytes);
    if (!in.take('{') || in.text() != L"version" || !in.take(':') || in.number() != 1 || !in.take(',') || in.text() != L"terms" || !in.take(':') || !in.take('[')) return {};
    std::vector<Term> list;
    if (!in.take(']')) {
        do {
            auto term = read_term(in);
            if (!term || list.size() == term_limit) return {};
            list.push_back(std::move(*term));
        } while (in.take(','));
        if (!in.take(']')) return {};
    }
    if (!in.take('}') || !in.finished()) return {};
    return Words::of(std::move(list));
}

// Um termo por linha, para ser lido e corrigido à mão.
std::optional<std::string> encode_words(const Words& words) {
    std::string out = R"({"version":1,"terms":[)";
    bool first = true;
    for (const auto& term : words.list()) {
        out += first ? "\n{\"term\":" : ",\n{\"term\":";
        first = false;
        if (!write_text(out, term.spelling)) return {};
        if (!term.heard.empty()) {
            out += ",\"heard\":[";
            for (std::size_t i = 0; i < term.heard.size(); ++i) {
                if (i) out += ',';
                if (!write_text(out, term.heard[i])) return {};
            }
            out += ']';
        }
        if (!term.program.empty()) {
            out += ",\"program\":";
            if (!write_text(out, term.program)) return {};
        }
        if (term.paused) out += ",\"paused\":true";
        if (term.uses) out += ",\"uses\":" + std::to_string(term.uses);
        // Só nos termos aprendidos. Os outros ficam como antes.
        if (term.learned) out += ",\"learned\":\"" + write_day(term.learned) + '"';
        out += '}';
    }
    return out + (first ? "]}\n" : "\n]}\n");
}

WordFile::WordFile(std::filesystem::path path) : path_(std::move(path)) {
    adopt({});
    reload();
}
void WordFile::adopt(Words words) {
    words_ = std::make_shared<const Words>(std::move(words));
    speller_ = std::make_shared<const Speller>(*words_);
}
bool WordFile::reload() {
    if (path_.empty()) return true;
    std::optional<std::string> bytes;
    const bool open = disk::read_file(path_, bytes, words_limit);
    // Igual ao da última vez. O que o disco recusou continua valendo.
    if (open && words_ && bytes == there_) return true;
    auto read = open ? bytes ? decode_words(*bytes) : Words() : std::nullopt;
    there_ = std::move(bytes);
    lasting_ = true;
    if (read) adopt(std::move(*read));
    else words_.reset(), speller_.reset();
    return words_ != nullptr;
}
bool WordFile::pay(Words& words) const {
    bool any = false;
    for (const auto& [spelling, uses] : owed_) if (const auto at = words.find(spelling)) words.count(*at, uses), any = true;
    return any;
}
bool WordFile::write(const Words& words) {
    if (path_.empty()) return true;
    auto text = encode_words(words);
    if (!text || text->size() > words_limit || !disk::replace_file(path_, *text)) return false;
    there_ = std::move(text);
    return true;
}
bool WordFile::change(const std::function<bool(Words&)>& edit) {
    if (!reload()) return false;
    auto next = *words_;
    if (!edit(next)) return false;
    pay(next);
    owed_.clear();
    lasting_ = write(next);
    adopt(std::move(next));
    return true;
}
bool WordFile::save() {
    if (!reload()) return false;
    return lasting_ || (lasting_ = write(*words_));
}
void WordFile::used(const std::vector<std::wstring>& spellings) { for (const auto& one : spellings) ++owed_[one]; }
void WordFile::settle() {
    if (owed_.empty()) return;
    if (!reload()) return owed_.clear();
    auto next = *words_;
    const bool known = pay(next);
    if (!known) return owed_.clear();
    if (!write(next)) return;
    owed_.clear();
    lasting_ = true;
    adopt(std::move(next));
}
} // namespace enuncy
