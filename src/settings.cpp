#include "settings.hpp"
#include "disk.hpp"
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
using namespace disk;

constexpr DWORD settings_limit = 16 * 1024;
constexpr View review_names[]{"\"direct\"", "\"rules\"", "\"model\""};
// Ausente no arquivo de quem usa um toque, para as versões anteriores continuarem lendo.
constexpr View starting_names[]{"\"tap\"", "\"hold\"", "\"double\""};
// Na ordem de Power, sem custom.
struct PowerValues { bool preload; int idle_seconds; bool preview, keep_reviewer; };
constexpr PowerValues power_values[]{{false, 0, false, false}, {false, 300, true, true}};
// O último existiu só no formato, sem nunca aparecer nos painéis. É lido como Personalizado, com os valores escritos.
constexpr View power_names[]{"\"economy\"", "\"balanced\"", "\"custom\"", "\"performance\""};

std::optional<std::wstring> unpacked(View bytes);
std::optional<std::string> packed(std::wstring_view text);

// O caminho pode ser relativo ou de rede. Quem recusa é a conferência da pasta, para o resto do arquivo continuar valendo.
bool valid(const EngineFolder& folder) {
    if (folder.path.size() > 1024 || (!folder.path.empty() && !packed(folder.path)) ||
        std::ranges::any_of(folder.path, [](wchar_t c) { return c < L' ' || c == L'"'; })) return false;
    // Sem caminho, a conferência é da pasta que veio com a instalação.
    return folder.seal.empty() || (folder.seal.size() == 64 &&
        folder.seal.find_first_not_of("0123456789abcdef") == std::string::npos);
}

bool valid(const Settings& s) {
    if (s.microphone.size() > 256 || std::ranges::any_of(s.microphone, [](char c) { return c < ' ' || c > '~' || c == '"' || c == '\\'; })) return false;
    if (!valid(s.engine) || !valid(s.reviewer)) return false;
    if (s.idle_seconds < -1 || s.idle_seconds > 86400) return false;
    if (std::ranges::find(history_terms, s.history_days) == std::end(history_terms) || std::ranges::find(statistics_terms, s.statistics_days) == std::end(statistics_terms)) return false;
    return fit(s.shortcuts, s.starting);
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

// O texto entre aspas. Nenhum campo aceita aspas dentro.
std::optional<View> quoted(View value) {
    if (value.size() < 2 || value.front() != '"') return {};
    return value.substr(1, value.size() - 2);
}

// Um caminho, com as barras do JSON.
bool folder(Fields& fields, View name, View seal, EngineFolder& out) {
    const auto text = quoted(fields[name]), mark = quoted(fields[seal]);
    if (!text || !mark) return false;
    std::string plain;
    for (std::size_t i = 0; i < text->size(); ++i) {
        // Uma barra sozinha não é JSON, e não é adivinhada.
        if ((*text)[i] == '\\' && (++i == text->size() || ((*text)[i] != '\\' && (*text)[i] != '/'))) return false;
        plain += (*text)[i];
    }
    const auto wide = unpacked(plain);
    if (!wide && !plain.empty()) return false;
    out = {wide.value_or(L""), std::string(*mark)};
    return true;
}

std::string escaped(const std::wstring& path) {
    std::string text;
    const auto bytes = packed(path).value_or("");
    for (const char c : bytes) text += c == '\\' ? "\\\\" : std::string(1, c);
    return text;
}

struct Decoded { Settings settings; int version; };
std::optional<Decoded> decode(View input) {
    auto parsed = parse(input);
    if (!parsed) return {};
    auto& fields = *parsed;
    Settings s;
    if (!boolean(fields, "suspended", s.suspended)) return {};
    if (fields["version"] == "1" && fields.size() == 2) return Decoded{s, 1};
    const bool older = fields["version"] == "2";
    // Estes só aparecem no arquivo de quem mudou.
    const bool chosen = !older && fields.contains("starting"), early = !older && fields.contains("preload"), resident = !older && fields.contains("keepReviewer"),
        history = !older && fields.contains("history"), days = !older && fields.contains("historyDays"), drafts = !older && fields.contains("drafts"), recovery = !older && fields.contains("recovery"),
        learning = !older && fields.contains("learning"), statistics = !older && fields.contains("statistics"), weeks = !older && fields.contains("statisticsDays"), prizes = !older && fields.contains("statisticsNotes");
    if ((!older && fields["version"] != "3") || fields.size() != (older ? 9u : 17u) + chosen + early + resident + history + days + drafts + recovery + learning + statistics + weeks + prizes ||
        !boolean(fields, "startup", s.startup) || !boolean(fields, "requirePause", s.require_pause)) return {};

    if (!integer(fields["idleSeconds"], s.idle_seconds)) return {};

    constexpr View names[]{"start", "pause", "confirm", "cancel"};
    for (size_t i = 0; i < s.shortcuts.size(); ++i) {
        auto key = fields[names[i]];
        if (key.size() < 2 || key.front() != '"') return {};
        s.shortcuts[i] = key.substr(1, key.size()-2);
    }
    if (older) {
        // O tempo ocioso escolhido antes continua, e não é o de nenhum perfil.
        if (s.idle_seconds != Settings{}.idle_seconds) s.power = Power::custom;
    } else {
        const auto microphone = quoted(fields["microphone"]);
        const auto review = std::ranges::find(review_names, fields["review"]);
        const auto power = std::ranges::find(power_names, fields["power"]);
        if (!microphone || review == std::end(review_names) || power == std::end(power_names) || !boolean(fields, "preview", s.preview) ||
            !folder(fields, "engine", "engineSeal", s.engine) || !folder(fields, "reviewer", "reviewerSeal", s.reviewer)) return {};
        s.microphone = *microphone;
        s.review = static_cast<Reviewing>(review - review_names);
        s.power = static_cast<Power>(std::min<std::ptrdiff_t>(power - power_names, static_cast<int>(Power::custom)));
        if (chosen) {
            const auto starting = std::ranges::find(starting_names, fields["starting"]);
            if (starting == std::end(starting_names)) return {};
            s.starting = static_cast<Starting>(starting - starting_names);
        }
        if (early && !boolean(fields, "preload", s.preload)) return {};
        if (resident && !boolean(fields, "keepReviewer", s.keep_reviewer)) return {};
        if (history && !boolean(fields, "history", s.history)) return {};
        if (days && !integer(fields["historyDays"], s.history_days)) return {};
        if (drafts && !boolean(fields, "drafts", s.drafts)) return {};
        if (recovery && !boolean(fields, "recovery", s.recovery)) return {};
        if (learning && !boolean(fields, "learning", s.learning)) return {};
        if (statistics && !boolean(fields, "statistics", s.statistics)) return {};
        if (weeks && !integer(fields["statisticsDays"], s.statistics_days)) return {};
        if (prizes && !boolean(fields, "statisticsNotes", s.prizes)) return {};
        // Escrito à mão, o nome pode não combinar com os valores. Valem os valores.
        if (s.power != Power::custom && s.power != power_of(s)) s.power = Power::custom;
    }
    if (!valid(s)) return {};
    return Decoded{s, older ? 2 : 3};
}

std::string encode(const Settings& s) {
    return std::format(
        R"({{"version":3,"start":"{}","pause":"{}","confirm":"{}","cancel":"{}",)"
        R"("suspended":{},"requirePause":{},"idleSeconds":{},"startup":{},)"
        R"("microphone":"{}","review":{},"preview":{},"power":{},"engine":"{}","engineSeal":"{}","reviewer":"{}","reviewerSeal":"{}"{}{}{}{}{}{}{}{}{}{}{}}})" "\n",
        s.shortcuts[0], s.shortcuts[1], s.shortcuts[2], s.shortcuts[3],
        s.suspended, s.require_pause, s.idle_seconds, s.startup,
        s.microphone, review_names[static_cast<int>(s.review)], s.preview, power_names[static_cast<int>(s.power)],
        escaped(s.engine.path), s.engine.seal, escaped(s.reviewer.path), s.reviewer.seal,
        s.starting == Starting::tap ? "" : std::format(R"(,"starting":{})", starting_names[static_cast<int>(s.starting)]),
        s.preload ? R"(,"preload":true)" : "", s.keep_reviewer ? "" : R"(,"keepReviewer":false)",
        s.history ? R"(,"history":true)" : "", s.history_days == Settings{}.history_days ? "" : std::format(R"(,"historyDays":{})", s.history_days),
        s.drafts ? R"(,"drafts":true)" : "", s.recovery ? R"(,"recovery":true)" : "", s.learning ? R"(,"learning":true)" : "",
        s.statistics ? R"(,"statistics":true)" : "", s.statistics_days ? std::format(R"(,"statisticsDays":{})", s.statistics_days) : "",
        s.prizes ? "" : R"(,"statisticsNotes":false)");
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

// Copiar, inserir e enviar com cada junção de SendKey, na ordem dela.
constexpr Wish wish_list[]{Act::copy, Act::insert, {Act::send, SendKey::enter}, {Act::send, SendKey::ctrl_enter}, {Act::send, SendKey::alt_enter}, {Act::send, SendKey::ctrl_alt_enter},
    {Act::send, SendKey::shift_enter}, {Act::send, SendKey::ctrl_shift_enter}, {Act::send, SendKey::alt_shift_enter}, {Act::send, SendKey::ctrl_alt_shift_enter}};
constexpr View wish_names[]{"\"copy\"", "\"insert\"", "\"send:enter\"", "\"send:ctrl+enter\"", "\"send:alt+enter\"", "\"send:ctrl+alt+enter\"",
    "\"send:shift+enter\"", "\"send:ctrl+shift+enter\"", "\"send:alt+shift+enter\"", "\"send:ctrl+alt+shift+enter\""};
static_assert(std::size(wish_list) == send_key_count + 2 && std::size(wish_names) == std::size(wish_list));

constexpr DWORD phrases_limit = 64 * 1024;
// Na ordem de Say.
constexpr View say_names[]{"\"line\"", "\"paragraph\"", "\"open\"", "\"close\"", "\"item\"", "\"erase\"", "\"undo\"", "\"all\""};

constexpr View theme_names[]{"\"system\"", "\"light\"", "\"dark\""};
constexpr View placing_names[]{"\"fixed\"", "\"field\"", "\"pointer\""};
// Na ordem de CueGroup.
constexpr View group_names[]{"soundDictation", "soundWindow", "soundWarnings", "soundPanels"};
// Antes dos grupos, cada um dos três primeiros sons tinha a sua chave.
constexpr std::pair<View, std::size_t> older_sounds[]{{"soundReady", 0}, {"soundDelivered", 0}, {"soundAttention", 2}};

std::optional<Look> decode_look(View input) {
    auto parsed = parse(input);
    if (!parsed) return {};
    auto& fields = *parsed;
    Look look;
    if (fields["version"] != "1" || !boolean(fields, "compact", look.compact) ||
        !integer(fields["width"], look.width) || !integer(fields["height"], look.height)) return {};
    const auto theme = std::ranges::find(theme_names, fields["theme"]);
    if (theme == std::end(theme_names)) return {};
    look.theme = static_cast<Theme>(theme - theme_names);
    if (fields.contains("x") || fields.contains("y")) {
        std::array<int, 2> at{};
        if (!integer(fields["x"], at[0]) || !integer(fields["y"], at[1])) return {};
        look.anchor = at;
    }
    // Ausentes nos arquivos anteriores e em quem nunca mudou.
    std::size_t extra = 0;
    const auto chosen = [&](View name, bool& out) { return !fields.contains(name) || (++extra, boolean(fields, name, out)); };
    bool moving = true;
    if (!chosen("review", look.review) || !chosen("voice", look.voice) || !chosen("animations", moving) || !chosen("successNotes", look.notes) || !chosen("openAsLeft", look.as_left)) return {};
    look.still = !moving;
    // Antes, os sons começavam desligados, e o arquivo só dizia os ligados. Com algum ligado, o que ele não diz está desligado.
    const auto on = [&](View name) { return fields.contains(name) && fields[name] == "true"; };
    if (on("sounds") || std::ranges::any_of(group_names, on) || std::ranges::any_of(older_sounds, [&](const auto& one) { return on(one.first); })) look.sounds = false, look.groups = {};
    if (!chosen("sounds", look.sounds)) return {};
    for (std::size_t i = 0; i < look.groups.size(); ++i) if (!chosen(group_names[i], look.groups[i])) return {};
    for (const auto& [name, group] : older_sounds) {
        bool old = false;
        if (!chosen(name, old)) return {};
        if (old) look.sounds = look.groups[group] = true;
    }
    if (fields.contains("opacity") && (++extra, !integer(fields["opacity"], look.opacity))) return {};
    if (fields.contains("placing")) {
        ++extra;
        const auto placing = std::ranges::find(placing_names, fields["placing"]);
        if (placing == std::end(placing_names)) return {};
        look.placing = static_cast<Placing>(placing - placing_names);
    }
    if (fields.size() != (look.anchor ? 7u : 5u) + extra || !valid(look)) return {};
    return look;
}

std::string encode(const Look& look) {
    auto text = std::format(R"({{"version":1,"theme":{},"compact":{},"width":{},"height":{})",
        theme_names[static_cast<int>(look.theme)], look.compact, look.width, look.height);
    if (look.anchor) text += std::format(R"(,"x":{},"y":{})", (*look.anchor)[0], (*look.anchor)[1]);
    if (look.review) text += R"(,"review":true)";
    if (look.voice) text += R"(,"voice":true)";
    if (look.opacity != Look{}.opacity) text += std::format(R"(,"opacity":{})", look.opacity);
    if (look.placing != Placing::fixed) text += std::format(R"(,"placing":{})", placing_names[static_cast<int>(look.placing)]);
    if (look.still) text += R"(,"animations":false)";
    if (!look.notes) text += R"(,"successNotes":false)";
    if (look.as_left) text += R"(,"openAsLeft":true)";
    if (!look.sounds) text += R"(,"sounds":false)";
    for (std::size_t i = 0; i < look.groups.size(); ++i) if (!look.groups[i]) text += std::format(R"(,"{}":false)", group_names[i]);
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
constexpr LocalFile files[]{
    {Store::settings, L"settings.json", L"Atalhos, revisão, prévia, desempenho, microfone e pastas dos motores"},
    {Store::previous, L"settings.v2.json", L"Cópia das preferências antes da mudança de formato"},
    {Store::look, L"editor.json", L"Aparência, posição e tamanho da janela, sons, estrela e comandos de voz"},
    {Store::profiles, L"profiles.json", L"O que confirmar faz em cada programa e site"},
    {Store::phrases, L"commands.json", L"Frases dos comandos de voz, se você mudou alguma"},
    {Store::dictionary, L"dictionary.json", L"Termos do dicionário"},
    {Store::statistics, L"statistics.json", L"Números e datas das estatísticas, sem texto"},
    {Store::transfer, L"importacao", L"Cópia dos arquivos de antes, só enquanto uma importação termina"},
    {Store::history, L"historico", L"Um arquivo cifrado por dia"},
    {Store::drafts, L"rascunhos", L"Rascunhos abertos, cifrados"},
    {Store::recovery, L"recuperacao", L"Ditado em curso, cifrado"},
    {Store::lessons, L"correcoes", L"Pares de palavras que você corrigiu ou recusou, cifrados"},
    {Store::terms, L"prazos", L"Contagem dos dias para apagar no prazo, sem texto"},
};
} // namespace

#ifdef SETTINGS_TEST
void (*passing)(const char*) = nullptr;
#endif

std::span<const LocalFile> local_files() { return files; }

fs::path local_file(const Profile& profile, Store id) {
    if (profile.directory.empty()) return {};
    return profile.directory / std::ranges::find(files, id, &LocalFile::id)->name;
}

std::optional<Store> recognize(std::wstring_view name) {
    const auto number = [](std::wstring_view text) { return !text.empty() && text.find_first_not_of(L"0123456789") == text.npos; };
    constexpr auto end = L".tmp"sv;
    // As versões anteriores escreviam settings.123.tmp.
    constexpr auto old = L"settings."sv;
    if (name.starts_with(old) && name.ends_with(end) && name.size() > old.size() + end.size() &&
        number(name.substr(old.size(), name.size() - old.size() - end.size()))) return Store::settings;
    // A cópia temporária tem o número do processo no fim.
    if (name.ends_with(end)) {
        name.remove_suffix(end.size());
        const auto dot = name.rfind(L'.');
        if (dot == name.npos || !number(name.substr(dot + 1))) return {};
        name = name.substr(0, dot);
    }
    for (const auto& file : files) if (name == file.name) return file.id;
    // Ao lado de um arquivo que não abre nesta conta, o seguinte ganha um número.
    const auto beside = [&](std::wstring_view rest) { return rest.empty() || (rest.size() > 1 && rest.size() < 4 && rest[0] == L'-' && rest[1] != L'0' && number(rest.substr(1))); };
    for (const auto id : {Store::drafts, Store::recovery, Store::lessons, Store::terms}) {
        const std::wstring_view whole = std::ranges::find(files, id, &LocalFile::id)->name;
        if (name.starts_with(whole) && beside(name.substr(whole.size()))) return id;
    }
    // Um dia do histórico, dentro da pasta dele: historico\2026-12-28.
    constexpr auto folder = L"historico\\"sv;
    if (!name.starts_with(folder)) return {};
    name.remove_prefix(folder.size());
    if (name.size() < 10 || name[4] != L'-' || name[7] != L'-' || !number(name.substr(0, 4)) || !number(name.substr(5, 2)) || !number(name.substr(8, 2)) ||
        !beside(name.substr(10))) return {};
    return Store::history;
}

std::optional<Phrases> read_phrases(const fs::path& path, Phrases::Flaw& flaw) {
    flaw = Phrases::Flaw::none;
    std::optional<std::string> bytes;
    if (path.empty()) return Phrases::standard();
    const bool open = read_file(path, bytes, phrases_limit);
    if (open && !bytes) return Phrases::standard();
    flaw = Phrases::Flaw::unreadable;
    return open ? parse_phrases(*bytes, flaw) : std::nullopt;
}
std::optional<Phrases> parse_phrases(View input, Phrases::Flaw& flaw) {
    flaw = Phrases::Flaw::unreadable;
    // A pessoa edita este arquivo, e alguns editores põem a marca do UTF-8 no começo.
    if (input.starts_with("\xEF\xBB\xBF")) input.remove_prefix(3);
    if (!take(input, '{') || token(input) != "\"version\"" || !take(input, ':') || token(input) != "1" || !take(input, ',') ||
        token(input) != "\"commands\"" || !take(input, ':') || !take(input, '{')) return {};
    Phrases phrases;
    // Quem tirou todas as frases nos painéis fica com a lista vazia.
    auto rest = input;
    const bool none = take(rest, '}');
    if (!none) do {
        const auto name = token(input);
        if (name.size() < 2 || name.front() != '"' || !take(input, ':')) return {};
        const auto say = std::ranges::find(say_names, token(input));
        if (say == std::end(say_names)) return {};
        const auto key = name.substr(1, name.size() - 2);
        const auto phrase = unpacked(key);
        if (!phrase && !key.empty()) return {};
        if (const auto wrong = phrases.add(phrase.value_or(L""), static_cast<Say>(say - say_names)); wrong != Phrases::Flaw::none) {
            flaw = wrong == Phrases::Flaw::reserved ? Phrases::Flaw::unreadable : wrong;
            return {};
        }
    } while (take(input, ','));
    if (!take(input, '}') || !take(input, '}') || !finished(input)) return {};
    flaw = Phrases::Flaw::none;
    return phrases;
}

PhraseFile::PhraseFile(fs::path path) : path_(std::move(path)) { reload(); }
bool PhraseFile::reload() {
    auto read = read_phrases(path_, flaw_);
    auto there = read ? std::optional(read->written()) : std::nullopt;
    // O que o disco recusou continua valendo, menos se a pessoa mudou o arquivo depois.
    if (read && !lasting_ && list_ && there == there_) return true;
    there_ = std::move(there);
    list_ = std::move(read);
    lasting_ = true;
    return list_.has_value();
}
bool PhraseFile::change(const std::function<bool(Phrases&)>& edit) {
    if (!path_.empty() && !reload()) return false;
    auto next = *list_;
    if (!edit(next)) return false;
    list_ = std::move(next);
    if (path_.empty()) return true;
    const auto text = write_phrases(*list_);
    lasting_ = text && replace_file(path_, *text);
    return true;
}
std::optional<std::string> write_phrases(const Phrases& phrases) {
    std::string text;
    for (const auto& [phrase, say] : phrases.written()) {
        const auto name = packed(phrase);
        if (!name) return {};
        text += std::format(R"({}"{}":{})", text.empty() ? "" : ",", *name, say_names[static_cast<int>(say)]);
    }
    text = std::format(R"({{"version":1,"commands":{{{}}}}})" "\n", text);
    return text.size() <= phrases_limit ? std::optional(std::move(text)) : std::nullopt;
}
std::string write_settings(const Settings& settings) { return encode(settings); }
std::optional<Settings> parse_settings(View bytes) {
    auto decoded = decode(bytes);
    return decoded ? std::optional(std::move(decoded->settings)) : std::nullopt;
}
std::string write_look(const Look& look) { return encode(look); }
std::optional<Look> parse_look(View bytes) { return decode_look(bytes); }

Profile user_profile() {
    Profile profile{{}, LR"(Software\Microsoft\Windows\CurrentVersion\Run)"};
    PWSTR folder{};
    if (SUCCEEDED(SHGetKnownFolderPath(FOLDERID_LocalAppData, 0, nullptr, &folder)))
        profile.directory = fs::path(folder) / L"Enuncy";
    CoTaskMemFree(folder);
    return profile;
}

Power power_of(const Settings& s) {
    for (int i = 0; i < static_cast<int>(std::size(power_values)); ++i)
        if (const auto& v = power_values[i]; v.preload == s.preload && v.idle_seconds == s.idle_seconds && v.preview == s.preview && v.keep_reviewer == s.keep_reviewer)
            return static_cast<Power>(i);
    return Power::custom;
}

void use_power(Settings& s, Power power) {
    s.power = power;
    if (power == Power::custom) return;
    const auto& v = power_values[static_cast<int>(power)];
    s.preload = v.preload;
    s.idle_seconds = v.idle_seconds;
    s.preview = v.preview;
    s.keep_reviewer = v.keep_reviewer;
}

bool valid(const Look& look) {
    const auto far_off = [](int v) { return v < -100000 || v > 100000; };
    return look.width >= 380 && look.width <= 900 && (!look.height || (look.height >= 72 && look.height <= 560)) && look.opacity >= 50 && look.opacity <= 100 &&
        !(look.anchor && std::ranges::any_of(*look.anchor, far_off));
}

LookFile::LookFile(fs::path path) : path_(std::move(path)) { reload(); }

bool LookFile::reload() {
    if (path_.empty()) return true;
    std::optional<std::string> bytes;
    writable_ = read_file(path_, bytes);
    if (!bytes) return writable_;
    if (const auto look = decode_look(*bytes)) look_ = *look;
    else writable_ = false;
    return writable_;
}

bool LookFile::replaceable() const {
    std::optional<std::string> bytes;
    return writable_ && (path_.empty() || (read_file(path_, bytes) && (!bytes || decode_look(*bytes))));
}

bool LookFile::save(const Look& next) {
    if (!valid(next)) return false;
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

Profiles::Profiles(fs::path path) : path_(std::move(path)) { reload(); }

bool Profiles::reload() {
    if (path_.empty()) return true;
    std::optional<std::string> bytes;
    const bool open = read_file(path_, bytes, profiles_limit);
    auto list = !open ? std::nullopt : bytes ? decode(*bytes) : std::optional<List>(std::in_place);
    // O que foi escolhido com o arquivo bloqueado vale até o programa fechar.
    if (list && !readable_) list_.programs.insert(list->programs.begin(), list->programs.end()), list_.sites.insert(list->sites.begin(), list->sites.end());
    else if (list) {
        list_ = std::move(*list);
        for (const auto& change : owed_) put(list_, change);
    }
    readable_ = list.has_value();
    return lasting_ = readable_ && owed_.empty();
}

Wish Profiles::action(std::wstring_view program, std::wstring_view site) const {
    if (const auto own = list_.sites.find(std::wstring(site)); own != list_.sites.end()) return own->second;
    const auto it = list_.programs.find(std::wstring(program));
    if (it == list_.programs.end() || (it->second.act == Act::send && (!site.empty() || browses(program)))) return Act::insert;
    return it->second;
}

void Profiles::put(List& list, const Change& change) {
    const auto set = [&](auto& wishes) {
        if (change.wish) wishes.insert_or_assign(change.name, *change.wish);
        else wishes.erase(change.name);
    };
    if (change.site) set(list.sites);
    else set(list.programs);
}
bool Profiles::apply(const Change* change) {
    if (path_.empty()) {
        if (change) put(list_, *change);
        return true;
    }
    std::optional<std::string> bytes;
    readable_ = read_file(path_, bytes, profiles_limit);
    auto kept = !readable_ ? std::nullopt : bytes ? decode(*bytes) : std::optional<List>(std::in_place);
    lasting_ = readable_ = kept.has_value();
    if (!kept) return false;
    for (const auto& late : owed_) put(*kept, late);
    if (change) put(*kept, *change);
    // Quem chama já mudou list_. O resto da sessão vence o que está no arquivo.
    list_.programs.insert(kept->programs.begin(), kept->programs.end());
    list_.sites.insert(kept->sites.begin(), kept->sites.end());
    const auto data = encode(*kept);
    lasting_ = data.size() <= profiles_limit && replace_file(path_, data);
    if (lasting_) owed_.clear();
    else if (change) owed_.push_back(*change);
    return lasting_;
}
bool Profiles::save() { return apply(nullptr); }

bool Profiles::choose(std::wstring_view program, std::wstring_view site, Wish wish) {
    if (std::ranges::find(wish_list, wish) == std::end(wish_list)) return false;
    const std::wstring name(site.empty() ? program : site);
    if (site.empty() ? !plain(name) || !packed(name) || (wish.act == Act::send && browses(name)) : !is_site(name)) return false;
    const Change change{name, !site.empty(), wish};
    put(list_, change);
    return apply(&change);
}
bool Profiles::remove(std::wstring_view program, std::wstring_view site) {
    const Change change{std::wstring(site.empty() ? program : site), !site.empty(), {}};
    put(list_, change);
    return apply(&change);
}
std::vector<Profiles::Place> Profiles::places() const { return places(list_); }
std::vector<Profiles::Place> Profiles::places(const List& list) {
    std::vector<Place> all;
    for (const auto& [name, wish] : list.programs) all.push_back({name, false, wish});
    for (const auto& [name, wish] : list.sites) all.push_back({name, true, wish});
    return all;
}
std::optional<std::string> Profiles::write(const std::vector<Place>& places) {
    List list;
    for (const auto& one : places) put(list, {one.name, one.site, one.wish});
    auto text = encode(list);
    return text.size() <= profiles_limit ? std::optional(std::move(text)) : std::nullopt;
}
std::optional<std::vector<Profiles::Place>> Profiles::parse(View bytes) {
    const auto list = decode(bytes);
    return list ? std::optional(places(*list)) : std::nullopt;
}

Preferences::Preferences(Profile profile) : profile_(std::move(profile)) { reload(); }

bool Preferences::reload() {
    settings_ = {};
    original_.reset();
    older_ = writable_ = false;
    if (profile_.directory.empty() ||
        !read_file(local_file(profile_, Store::settings), original_, settings_limit)) return false;
    if (original_) {
        auto decoded = decode(*original_);
        if (!decoded) return false;
        settings_ = decoded->settings;
        older_ = decoded->version < 3;
    }
    return writable_ = true;
}

void Preferences::keep_startup() const {
    bool changed = false;
    if (writable_ && settings_.startup) set_startup(profile_, true, changed);
}

bool Preferences::replaceable() {
    if (!writable_) return false;
    if (older_) return save(Settings(settings_));
    std::optional<std::string> now;
    return read_file(local_file(profile_, Store::settings), now, settings_limit) && now == original_;
}

bool Preferences::save(const Settings& next) {
    if (!writable_ || !valid(next)) return false;
    std::error_code error;
    fs::create_directories(profile_.directory, error);
    if (error) return false;
    const auto path = local_file(profile_, Store::settings);
    // Alguém mexeu no arquivo com o programa aberto. Nada é substituído.
    std::optional<std::string> current;
    if (!read_file(path, current, settings_limit) || current != original_) return false;
    if (older_) {
        const auto backup = local_file(profile_, Store::previous);
        std::optional<std::string> kept;
        // Uma cópia antiga dá lugar à nova. Outra coisa com esse nome não é nossa para apagar.
        if (!read_file(backup, kept, settings_limit) || (kept && !decode(*kept))) return false;
        if (kept != original_ && !replace_file(backup, *original_)) return false;
        pass("kept");
    }
    const auto temp = draft_of(path);
    const auto data = encode(next);
    bool ok = write_draft(temp, data);
    pass("written");
    bool changed = false;
    if (ok && next.startup != settings_.startup)
        ok = set_startup(profile_, next.startup, changed);
    pass("registered");
    if (!ok || !swap_in(temp, path, original_ ? MOVEFILE_REPLACE_EXISTING : 0, 1000)) {
        if (changed && !set_startup(profile_, settings_.startup, changed)) writable_ = false;
        DeleteFileW(temp.c_str());
        return false;
    }
    pass("replaced");
    settings_ = next;
    original_ = data;
    older_ = false;
    return true;
}
} // namespace enuncy
