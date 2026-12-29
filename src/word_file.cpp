#include "word_file.hpp"
#include "disk.hpp"
#include "plain_json.hpp"

#include <algorithm>
#include <format>
#include <utility>

namespace enuncy {
namespace {
using View = std::string_view;
using namespace plain;
// Cinco mil termos com dez variantes de 64 letras cabem com folga.
constexpr DWORD words_limit = 16 * 1024 * 1024;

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
