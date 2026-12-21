#include "settings.hpp"
#include <windows.h>
#include <shlobj.h>
#include <algorithm>
#include <charconv>
#include <format>
#include <map>
#include <ranges>
#include <string_view>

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

std::optional<Settings> decode(View input) {
    if (!take(input, '{')) return {};
    std::map<View, View> fields;
    do {
        auto name = token(input);
        if (name.size() < 2 || name.front() != '"' || !take(input, ':')) return {};
        auto value = token(input);
        if (value.empty() || !fields.emplace(name.substr(1, name.size()-2), value).second)
            return {};
    } while (take(input, ','));
    if (!take(input, '}')) return {};
    skip_space(input);
    if (!input.empty()) return {};

    Settings s;
    auto boolean = [&](View name, bool& out) {
        out = fields[name] == "true";
        return out || fields[name] == "false";
    };
    if (!boolean("suspended", s.suspended)) return {};
    if (fields["version"] == "1" && fields.size() == 2) return s;
    if (fields["version"] != "2" || fields.size() != 9 ||
        !boolean("startup", s.startup) || !boolean("requirePause", s.require_pause)) return {};

    auto idle = fields["idleSeconds"];
    if (idle.empty() || (idle.starts_with('0') && idle.size() > 1) || idle.starts_with("-0"))
        return {};
    auto parsed = std::from_chars(idle.data(), idle.data()+idle.size(), s.idle_seconds);
    if (parsed.ec != std::errc{} || parsed.ptr != idle.data()+idle.size()) return {};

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

bool read_file(const fs::path& path, std::optional<std::string>& bytes) {
    auto file = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr,
                            OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file == INVALID_HANDLE_VALUE) {
        const auto error = GetLastError();
        return error == ERROR_FILE_NOT_FOUND || error == ERROR_PATH_NOT_FOUND;
    }
    char buffer[4097];
    DWORD size{};
    bool ok = ReadFile(file, buffer, sizeof(buffer), &size, nullptr) && size < sizeof(buffer);
    CloseHandle(file);
    if (ok) bytes.emplace(buffer, size);
    return ok;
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

Profile user_profile() {
    Profile profile{{}, LR"(Software\Microsoft\Windows\CurrentVersion\Run)"};
    PWSTR folder{};
    if (SUCCEEDED(SHGetKnownFolderPath(FOLDERID_LocalAppData, 0, nullptr, &folder)))
        profile.directory = fs::path(folder) / L"Enuncy";
    CoTaskMemFree(folder);
    return profile;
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
    HANDLE file = CreateFileW(temp.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_NEW, 0, nullptr);
    if (file == INVALID_HANDLE_VALUE) return false;
    DWORD written{};
    bool ok = WriteFile(file, data.data(), static_cast<DWORD>(data.size()), &written, nullptr)
              && written == data.size() && FlushFileBuffers(file);
    ok = CloseHandle(file) && ok;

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
