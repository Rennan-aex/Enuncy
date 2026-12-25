#include "site.hpp"

#include <algorithm>
#include <cwchar>
#include <optional>

namespace enuncy {
namespace {
std::wstring lower(std::wstring_view text) {
    std::wstring result(text);
    // Só letras sem acento. As outras não passam em is_site.
    for (auto& c : result) if (c >= L'A' && c <= L'Z') c += L'a' - L'A';
    return result;
}
} // namespace

bool is_site(std::wstring_view name) {
    const auto colon = name.find(L':');
    if (colon != name.npos) {
        const auto port = name.substr(colon + 1);
        if (port.empty() || port.size() > 5 || port.front() == L'0' || !std::ranges::all_of(port, [](wchar_t c) { return c >= L'0' && c <= L'9'; })) return false;
        name = name.substr(0, colon);
    }
    if (name.empty() || name.size() > 253) return false;
    // Um nome com letras parecidas de outro alfabeto não passa.
    if (!std::ranges::all_of(name, [](wchar_t c) { return (c >= L'a' && c <= L'z') || (c >= L'0' && c <= L'9') || c == L'-' || c == L'_' || c == L'.'; })) return false;
    return name.front() != L'.' && name.back() != L'.' && name.find(L"..") == name.npos;
}

Site site_of(const std::vector<std::wstring>& addresses) {
    std::optional<std::wstring> found;
    // web: há um endereço da internet. mixed: há mais de um dono no caminho.
    bool web = false, mixed = false, own = false;
    for (const auto& address : addresses) {
        const auto colon = address.find(L':');
        const auto scheme = lower(address.substr(0, colon));
        if (scheme != L"https" && scheme != L"http") {
            // Uma página sem endereço próprio vem de outra. Os demais são telas do próprio programa.
            const bool loose = colon == address.npos || scheme == L"about" || scheme == L"data" || scheme == L"blob" || scheme == L"javascript" || scheme == L"view-source";
            (loose ? mixed : own) = true;
            continue;
        }
        web = true;
        std::wstring name;
        if (address.compare(colon, 3, L"://") == 0) {
            const auto from = colon + 3, to = address.find_first_of(L"/\\?#", from);
            name = lower(address.substr(from, to == address.npos ? to : to - from));
        }
        if (!is_site(name) || (found && *found != name)) mixed = true;
        found = std::move(name);
    }
    if (web && !mixed && !own) return {*found, false};
    return {{}, web || mixed};
}

bool browses(std::wstring_view program) {
    constexpr const wchar_t* known[]{L"chrome", L"msedge", L"firefox", L"brave", L"opera", L"opera_gx", L"vivaldi", L"chromium", L"arc", L"librewolf", L"waterfox",
                                     L"floorp", L"zen", L"thorium", L"iexplore", L"iridium", L"palemoon", L"seamonkey", L"tor", L"duckduckgo", L"yandex", L"browser", L"whale",
                                     L"mullvadbrowser", L"comet", L"dia", L"helium", L"maxthon", L"sidekick", L"epic", L"slimjet", L"falkon", L"basilisk"};
    return std::ranges::any_of(known, [&](std::wstring_view name) { return name.size() == program.size() && !_wcsnicmp(name.data(), program.data(), name.size()); });
}
} // namespace enuncy
