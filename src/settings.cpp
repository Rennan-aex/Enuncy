#include "settings.hpp"
#include "site.hpp"
#include <windows.h>
#include <shlobj.h>
#include <algorithm>
#include <charconv>
#include <format>
#include <map>
#include <ranges>
#include <string_view>
#include <utility>

namespace enuncy {
namespace {
using namespace std::literals;
using View = std::string_view;
namespace fs = std::filesystem;

bool valid(const Settings& s) {
    if (s.idle_seconds < -1 || s.idle_seconds > 86400) return false;
    constexpr View keys[]{"Mouse4", "Mouse5", "Esc", "Ctrl+Mouse4", "Ctrl+Mouse5",
                          "F8", "F9", "F10", "F11", "F12"};
    for (const auto& key : s.shortcuts) {
        if (std::ranges::find(keys, key) == std::end(keys) ||
            std::ranges::count(s.shortcuts, key) != 1) return false;
    }
    return true;
}

// Flat JSON subset. Keep quotes on tokens to distinguish strings from literals.
void skip_space(View& input) {
    while (!input.empty() && " \r\n\t"sv.find(input.front()) != View::npos)
        input.remove_prefix(1);
}

bool take(View& input, char token) {
    skip_space(input);
    if (input.empty() || input.front() != token) return false;
    input.remove_prefix(1);
    return true;
}

View token(View& input) {
    skip_space(input);
    if (input.starts_with('"')) {
        const auto end = input.find('"', 1);
        if (end == View::npos) return {};
        auto result = input.substr(0, end + 1);
        input.remove_prefix(end + 1);
        return result;
    }
    auto value = input.substr(0, input.find_first_of(",} \r\n\t"));
    input.remove_prefix(value.size());
    return value;
}

using Fields = std::map<View, View>;
std::optional<Fields> object(View& input) {
    if (!take(input, '{')) return {};
    Fields fields;
    do {
        auto name = token(input);
        if (name.size() < 2 || name.front() != '"' || !take(input, ':')) return {};
        auto value = token(input);
        if (value.empty() || !fields.emplace(name.substr(1, name.size()-2), value).second)
            return {};
    } while (take(input, ','));
    if (!take(input, '}')) return {};
    return fields;
}

bool finished(View input) {
    skip_space(input);
    return input.empty();
}

std::optional<Fields> parse(View input) {
    auto fields = object(input);
    return finished(input) ? fields : std::nullopt;
}

bool boolean(Fields& fields, View name, bool& out) {
    out = fields[name] == "true";
    return out || fields[name] == "false";
}

bool integer(View value, int& out) {
    const auto digits = value.starts_with('-') ? value.substr(1) : value;
    if (digits.empty() || (digits.starts_with('0') && value.size() > 1)) return false;
    const auto parsed = std::from_chars(value.data(), value.data()+value.size(), out);
    return parsed.ec == std::errc{} && parsed.ptr == value.data()+value.size();
}

std::optional<Settings> decode(View input) {
    auto parsed = parse(input);
    if (!parsed) return {};
    auto& fields = *parsed;
    Settings s;
    if (!boolean(fields, "suspended", s.suspended)) return {};
    if (fields["version"] == "1" && fields.size() == 2) return s;
    if (fields["version"] != "2" || fields.size() != 9 ||
        !boolean(fields, "startup", s.startup) || !boolean(fields, "requirePause", s.require_pause)) return {};

    if (!integer(fields["idleSeconds"], s.idle_seconds)) return {};

    constexpr View names[]{"start", "pause", "confirm", "cancel"};
    for (size_t i = 0; i < s.shortcuts.size(); ++i) {
        auto key = fields[names[i]];
        if (key.size() < 2 || key.front() != '"') return {};
        s.shortcuts[i] = key.substr(1, key.size()-2);
    }
    if (!valid(s)) return {};
    return s;
}

std::string encode(const Settings& s) {
    return std::format(
        R"({{"version":2,"start":"{}","pause":"{}","confirm":"{}","cancel":"{}",)"
        R"("suspended":{},"requirePause":{},"idleSeconds":{},"startup":{}}})" "\n",
        s.shortcuts[0], s.shortcuts[1], s.shortcuts[2], s.shortcuts[3],
        s.suspended, s.require_pause, s.idle_seconds, s.startup);
}

bool read_file(const fs::path& path, std::optional<std::string>& bytes, DWORD limit = 4096) {
    auto file = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr,
                            OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file == INVALID_HANDLE_VALUE) {
        const auto error = GetLastError();
        return error == ERROR_FILE_NOT_FOUND || error == ERROR_PATH_NOT_FOUND;
    }
    std::string buffer(limit + 1, '\0');
    DWORD size{};
    bool ok = ReadFile(file, buffer.data(), limit + 1, &size, nullptr) && size <= limit;
    CloseHandle(file);
    buffer.resize(size);
    if (ok) bytes = std::move(buffer);
    return ok;
}

bool write_new(const fs::path& path, View data) {
    HANDLE file = CreateFileW(path.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_NEW, 0, nullptr);
    if (file == INVALID_HANDLE_VALUE) return false;
    DWORD written{};
    const bool ok = WriteFile(file, data.data(), static_cast<DWORD>(data.size()), &written, nullptr)
                    && written == data.size() && FlushFileBuffers(file);
    return CloseHandle(file) && ok;
}

// Troca o arquivo inteiro de uma vez, para uma queda não deixar metade.
bool replace_file(const fs::path& path, View data) {
    std::error_code error;
    fs::create_directories(path.parent_path(), error);
    if (error) return false;
    auto temp = path;
    temp += "." + std::to_string(GetCurrentProcessId()) + ".tmp";
    if (write_new(temp, data) &&
        MoveFileExW(temp.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) return true;
    DeleteFileW(temp.c_str());
    return false;
}

constexpr DWORD profiles_limit = 64 * 1024;
// Só o nome de um arquivo do Windows. Uma pasta ou um endereço não passam.
bool plain(std::wstring_view name) {
    return !name.empty() && name.size() < 256 &&
        std::ranges::none_of(name, [](wchar_t c) { return c < L' ' || LR"(\/:*?"<>|)"sv.find(c) != std::wstring_view::npos; });
}
std::optional<std::wstring> unpacked(View bytes) {
    std::wstring text(bytes.size(), L'\0');
    const auto size = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, bytes.data(), static_cast<int>(bytes.size()), text.data(), static_cast<int>(text.size()));
    if (!size) return {};
    text.resize(size);
    return text;
}
std::optional<std::string> packed(std::wstring_view text) {
    std::string bytes(text.size() * 3, '\0');
    const auto size = WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, text.data(), static_cast<int>(text.size()), bytes.data(), static_cast<int>(bytes.size()), nullptr, nullptr);
    if (!size) return {};
    bytes.resize(size);
    return bytes;
}

constexpr Wish wish_list[]{Act::copy, Act::insert, {Act::send, SendKey::enter}, {Act::send, SendKey::ctrl_enter}, {Act::send, SendKey::alt_enter}};
constexpr View wish_names[]{"\"copy\"", "\"insert\"", "\"send:enter\"", "\"send:ctrl+enter\"", "\"send:alt+enter\""};

constexpr DWORD phrases_limit = 64 * 1024;
// Na ordem de Say.
constexpr View say_names[]{"\"line\"", "\"paragraph\"", "\"open\"", "\"close\"", "\"item\"", "\"erase\"", "\"undo\"", "\"all\""};

constexpr View theme_names[]{"\"system\"", "\"light\"", "\"dark\""};

std::optional<Look> decode_look(View input) {
    auto parsed = parse(input);
    if (!parsed) return {};
    auto& fields = *parsed;
    Look look;
    if (fields["version"] != "1" || !boolean(fields, "compact", look.compact) ||
        !integer(fields["width"], look.width) || !integer(fields["height"], look.height) ||
        look.width < 380 || look.width > 900 || (look.height && (look.height < 72 || look.height > 560))) return {};
    const auto theme = std::ranges::find(theme_names, fields["theme"]);
    if (theme == std::end(theme_names)) return {};
    look.theme = static_cast<Theme>(theme - theme_names);
    if (fields.contains("x") || fields.contains("y")) {
        std::array<int, 2> at{};
        if (!integer(fields["x"], at[0]) || !integer(fields["y"], at[1])) return {};
        if (std::ranges::any_of(at, [](int v) { return v < -100000 || v > 100000; })) return {};
        look.anchor = at;
    }
    // Ausente nos arquivos anteriores e em quem nunca ligou.
    const bool review = fields.contains("review");
    if (review && !boolean(fields, "review", look.review)) return {};
    const bool voice = fields.contains("voice");
    if (voice && !boolean(fields, "voice", look.voice)) return {};
    if (fields.size() != (look.anchor ? 7u : 5u) + review + voice) return {};
    return look;
}

std::string encode(const Look& look) {
    auto text = std::format(R"({{"version":1,"theme":{},"compact":{},"width":{},"height":{})",
        theme_names[static_cast<int>(look.theme)], look.compact, look.width, look.height);
    if (look.anchor) text += std::format(R"(,"x":{},"y":{})", (*look.anchor)[0], (*look.anchor)[1]);
    if (look.review) text += R"(,"review":true)";
    if (look.voice) text += R"(,"voice":true)";
    return text + "}\n";
}

// Only change a registration owned by this installation.
bool set_startup(const Profile& profile, bool enable, bool& changed) {
    wchar_t exe[MAX_PATH];
    auto length = GetModuleFileNameW(nullptr, exe, MAX_PATH);
    if (!length || length + 2 >= MAX_PATH || profile.run_key.empty()) return false;
    auto command = L"\""s + exe + L"\"";
    auto bytes = static_cast<DWORD>((command.size()+1)*sizeof(wchar_t));
    HKEY key{};
    auto status = RegOpenKeyExW(HKEY_CURRENT_USER, profile.run_key.c_str(), 0,
                                KEY_QUERY_VALUE | KEY_SET_VALUE, &key);
    if (status == ERROR_FILE_NOT_FOUND) {
        if (!enable) return true;
        status = RegCreateKeyExW(HKEY_CURRENT_USER, profile.run_key.c_str(), 0, nullptr, 0,
                                 KEY_QUERY_VALUE | KEY_SET_VALUE, nullptr, &key, nullptr);
    }
    if (status != ERROR_SUCCESS) return false;
    wchar_t previous[MAX_PATH]{};
    DWORD type{}, size = sizeof(previous);
    status = RegQueryValueExW(key, L"Enuncy", nullptr, &type,
                              reinterpret_cast<BYTE*>(previous), &size);
    if (status == ERROR_FILE_NOT_FOUND) {
        status = ERROR_SUCCESS;
        if (enable) {
            status = RegSetValueExW(key, L"Enuncy", 0, REG_SZ,
                                    reinterpret_cast<const BYTE*>(command.c_str()), bytes);
            changed = status == ERROR_SUCCESS;
        }
    } else if (status == ERROR_SUCCESS) {
        if (type != REG_SZ || size != bytes || memcmp(previous, command.c_str(), bytes))
            status = ERROR_INVALID_DATA;
        else if (!enable) {
            status = RegDeleteValueW(key, L"Enuncy");
            changed = status == ERROR_SUCCESS;
        }
    }
    RegCloseKey(key);
    return status == ERROR_SUCCESS;
}
} // namespace

std::optional<Phrases> read_phrases(const fs::path& path, Phrases::Flaw& flaw) {
    flaw = Phrases::Flaw::none;
    std::optional<std::string> bytes;
    if (path.empty()) return Phrases::standard();
    const bool open = read_file(path, bytes, phrases_limit);
    if (open && !bytes) return Phrases::standard();
    flaw = Phrases::Flaw::unreadable;
    if (!open) return {};
    View input = *bytes;
    // A pessoa edita este arquivo, e alguns editores põem a marca do UTF-8 no começo.
    if (input.starts_with("\xEF\xBB\xBF")) input.remove_prefix(3);
    if (!take(input, '{') || token(input) != "\"version\"" || !take(input, ':') || token(input) != "1" || !take(input, ',') ||
        token(input) != "\"commands\"" || !take(input, ':') || !take(input, '{')) return {};
    Phrases phrases;
    do {
        const auto name = token(input);
        if (name.size() < 2 || name.front() != '"' || !take(input, ':')) return {};
        const auto say = std::ranges::find(say_names, token(input));
        if (say == std::end(say_names)) return {};
        const auto key = name.substr(1, name.size() - 2);
        const auto phrase = unpacked(key);
        if (!phrase && !key.empty()) return {};
        if (const auto wrong = phrases.add(phrase.value_or(L""), static_cast<Say>(say - say_names)); wrong != Phrases::Flaw::none) {
            flaw = wrong;
            return {};
        }
    } while (take(input, ','));
    if (!take(input, '}') || !take(input, '}') || !finished(input)) return {};
    flaw = Phrases::Flaw::none;
    return phrases;
}

Profile user_profile() {
    Profile profile{{}, LR"(Software\Microsoft\Windows\CurrentVersion\Run)"};
    PWSTR folder{};
    if (SUCCEEDED(SHGetKnownFolderPath(FOLDERID_LocalAppData, 0, nullptr, &folder)))
        profile.directory = fs::path(folder) / L"Enuncy";
    CoTaskMemFree(folder);
    return profile;
}

LookFile::LookFile(fs::path path) : path_(std::move(path)) {
    if (path_.empty()) return;
    std::optional<std::string> bytes;
    writable_ = read_file(path_, bytes);
    if (!bytes) return;
    if (const auto look = decode_look(*bytes)) look_ = *look;
    else writable_ = false;
}

bool LookFile::save(const Look& next) {
    if (next.width < 380 || next.width > 900 || (next.height && (next.height < 72 || next.height > 560))) return false;
    look_ = next;
    if (path_.empty()) return true;
    if (!writable_) return false;
    return replace_file(path_, encode(next));
}

bool Profiles::Before::operator()(const std::wstring& a, const std::wstring& b) const {
    return CompareStringOrdinal(a.data(), static_cast<int>(a.size()), b.data(), static_cast<int>(b.size()), TRUE) == CSTR_LESS_THAN;
}

std::optional<Profiles::List> Profiles::decode(View input) {
    List list;
    std::optional<View> version;
    bool programs = false, sites = false, sends = false;
    // Uma ação desconhecida faz o arquivo inteiro deixar de valer.
    const auto wishes = [&](auto&& keep) {
        auto rest = input;
        if (take(rest, '{') && take(rest, '}')) {
            input = rest;
            return true;
        }
        const auto fields = object(input);
        return fields && std::ranges::all_of(*fields, [&](const auto& field) {
            const auto name = unpacked(field.first);
            const auto act = std::ranges::find(wish_names, field.second);
            if (!name || act == std::end(wish_names)) return false;
            const auto wish = wish_list[act - wish_names];
            sends = sends || wish.act == Act::send;
            return keep(*name, wish);
        });
    };
    if (!take(input, '{')) return {};
    do {
        const auto name = token(input);
        if (!take(input, ':')) return {};
        if (name == "\"version\"" && !version) {
            version = token(input);
        } else if (name == "\"programs\"" && !std::exchange(programs, true)) {
            if (!wishes([&](const std::wstring& key, Wish wish) { return plain(key) && list.programs.emplace(key, wish).second; })) return {};
        } else if (name == "\"sites\"" && !std::exchange(sites, true)) {
            if (!wishes([&](const std::wstring& key, Wish wish) { return is_site(key) && list.sites.emplace(key, wish).second; })) return {};
        } else return {};
    } while (take(input, ','));
    if (!programs || !take(input, '}') || !finished(input)) return {};
    // A primeira versão só tinha programas, com copiar e inserir. Enviar nela não foi escrito pelo Enuncy.
    if (version == "1" ? sites || sends : version != "2" || !sites) return {};
    return list;
}

std::string Profiles::encode(const List& list) {
    const auto part = [](const auto& wishes) {
        std::string text;
        for (const auto& [name, wish] : wishes)
            text += std::format(R"({}"{}":{})", text.empty() ? "" : ",", *packed(name), wish_names[std::ranges::find(wish_list, wish) - wish_list]);
        return text;
    };
    return std::format(R"({{"version":2,"programs":{{{}}},"sites":{{{}}}}})" "\n", part(list.programs), part(list.sites));
}

Profiles::Profiles(fs::path path) : path_(std::move(path)) {
    if (path_.empty()) return;
    std::optional<std::string> bytes;
    lasting_ = read_file(path_, bytes, profiles_limit);
    if (!bytes) return;
    if (auto list = decode(*bytes)) list_ = std::move(*list);
    else lasting_ = false;
}

Wish Profiles::action(std::wstring_view program, std::wstring_view site) const {
    if (const auto own = list_.sites.find(std::wstring(site)); own != list_.sites.end()) return own->second;
    const auto it = list_.programs.find(std::wstring(program));
    if (it == list_.programs.end() || (it->second.act == Act::send && (!site.empty() || browses(program)))) return Act::insert;
    return it->second;
}

bool Profiles::choose(std::wstring_view program, std::wstring_view site, Wish wish) {
    if (std::ranges::find(wish_list, wish) == std::end(wish_list)) return false;
    const std::wstring name(site.empty() ? program : site);
    if (site.empty() ? !plain(name) || !packed(name) || (wish.act == Act::send && browses(name)) : !is_site(name)) return false;
    const auto put = [&](List& list) {
        if (site.empty()) list.programs.insert_or_assign(name, wish);
        else list.sites.insert_or_assign(name, wish);
    };
    put(list_);
    if (path_.empty()) return true;
    // A pessoa pode ter mexido no arquivo com o programa aberto. Só esta escolha muda.
    std::optional<std::string> bytes;
    lasting_ = read_file(path_, bytes, profiles_limit);
    auto kept = !lasting_ ? std::nullopt : bytes ? decode(*bytes) : std::optional<List>(std::in_place);
    lasting_ = kept.has_value();
    if (!kept) return false;
    list_.programs.insert(kept->programs.begin(), kept->programs.end());
    list_.sites.insert(kept->sites.begin(), kept->sites.end());
    put(*kept);
    const auto data = encode(*kept);
    lasting_ = data.size() <= profiles_limit && replace_file(path_, data);
    return lasting_;
}

Preferences::Preferences(Profile profile) : profile_(std::move(profile)) {
    if (profile_.directory.empty() ||
        !read_file(profile_.directory / "settings.json", original_)) return;
    if (original_) {
        auto decoded = decode(*original_);
        if (!decoded) return;
        settings_ = *decoded;
    }
    writable_ = true;
}

bool Preferences::save(const Settings& next) {
    if (!writable_ || !valid(next)) return false;
    std::error_code error;
    fs::create_directories(profile_.directory, error);
    if (error) return false;
    auto path = profile_.directory / "settings.json";
    auto temp = profile_.directory / ("settings." + std::to_string(GetCurrentProcessId()) + ".tmp");
    auto data = encode(next);
    bool ok = write_new(temp, data);
    if (!ok && GetLastError() == ERROR_FILE_EXISTS) return false;

    std::optional<std::string> current;
    ok = ok && read_file(path, current) && current == original_;
    bool changed = false;
    if (ok && next.startup != settings_.startup)
        ok = set_startup(profile_, next.startup, changed);
    DWORD flags = MOVEFILE_WRITE_THROUGH;
    if (original_) flags |= MOVEFILE_REPLACE_EXISTING;
    if (!ok || !MoveFileExW(temp.c_str(), path.c_str(), flags)) {
        if (changed && !set_startup(profile_, settings_.startup, changed)) writable_ = false;
        DeleteFileW(temp.c_str());
        return false;
    }
    settings_ = next;
    original_ = std::move(data);
    return true;
}
} // namespace enuncy
