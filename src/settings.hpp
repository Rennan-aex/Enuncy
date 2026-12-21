#pragma once

#include <array>
#include <filesystem>
#include <optional>
#include <string>

namespace enuncy {
struct Settings {
    std::array<std::string, 4> shortcuts{"Ctrl+Mouse4", "Mouse4", "Mouse5", "Esc"};
    bool suspended = false;
    bool require_pause = false;
    int idle_seconds = 300;
    bool startup = false;
    bool operator==(const Settings&) const = default;
};

struct Profile {
    std::filesystem::path directory;
    std::wstring run_key;
};
Profile user_profile();

class Preferences {
public:
    explicit Preferences(Profile profile);
    const Settings& current() const { return settings_; }
    bool writable() const { return writable_; }
    bool save(const Settings& next);

private:
    Profile profile_;
    Settings settings_;
    std::optional<std::string> original_;
    bool writable_ = false;
};
} // namespace enuncy
