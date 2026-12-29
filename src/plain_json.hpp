#pragma once
// Leitura dos arquivos em JSON que a pessoa pode abrir e corrigir à mão. Nada é adivinhado.
#include <windows.h>
#include <algorithm>
#include <chrono>
#include <cstdint>
#include <format>
#include <optional>
#include <string>
#include <string_view>

namespace enuncy::plain {
namespace {
// Lê um valor de cada vez. Depois do primeiro erro, nada mais é aceito.
class Reader {
public:
    explicit Reader(std::string_view bytes) : left_(bytes) {}
    bool take(char c) {
        skip();
        if (left_.empty() || left_.front() != c) return false;
        left_.remove_prefix(1);
        return true;
    }
    bool word(std::string_view text) {
        skip();
        if (!left_.starts_with(text)) return false;
        left_.remove_prefix(text.size());
        return true;
    }
    bool finished() { skip(); return left_.empty(); }
    std::optional<std::uint64_t> number(std::uint64_t limit = 999'999'999) {
        skip();
        std::uint64_t value = 0;
        std::size_t size = 0;
        while (size < left_.size() && left_[size] >= '0' && left_[size] <= '9' && size < 16) value = value * 10 + (left_[size++] - '0');
        if (!size || (size > 1 && left_.front() == '0') || value > limit) return {};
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
    std::string_view left_;
};

// Uma data como 2026-12-28, em dias desde 1970. Zero se não for uma.
[[maybe_unused]] int read_day(std::wstring_view text) {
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
[[maybe_unused]] std::string write_day(int day) {
    const std::chrono::year_month_day date{std::chrono::sys_days{std::chrono::days{day}}};
    return std::format("{:04}-{:02}-{:02}", static_cast<int>(date.year()), static_cast<unsigned>(date.month()), static_cast<unsigned>(date.day()));
}
} // namespace
} // namespace enuncy::plain
