#include "chord.hpp"

#include <algorithm>

namespace enuncy {
namespace {
struct Modifier { UINT bit; std::string_view name; const wchar_t* shown; };
// A ordem em que o nome é escrito.
constexpr Modifier modifiers[]{{MOD_CONTROL, "Ctrl", L"Ctrl"}, {MOD_ALT, "Alt", L"Alt"}, {MOD_SHIFT, "Shift", L"Shift"}, {MOD_WIN, "Win", L"Win"}};

bool function(UINT key) { return key >= VK_F1 && key <= VK_F24; }
bool plain(UINT key) { return (key >= 'A' && key <= 'Z') || (key >= '0' && key <= '9'); }

std::string name_of(UINT key) {
    if (plain(key)) return std::string(1, static_cast<char>(key));
    if (function(key)) return "F" + std::to_string(key - VK_F1 + 1);
    if (key == VK_ESCAPE) return "Esc";
    if (key == VK_XBUTTON1) return "Mouse4";
    return key == VK_XBUTTON2 ? "Mouse5" : "";
}

// As da janela do ditado. O texto usa Ctrl+Z, e Ctrl+Shift+Z refaz.
constexpr Chord taken[]{{MOD_CONTROL, VK_SPACE}, {MOD_CONTROL, VK_RETURN}, {MOD_CONTROL, VK_F2}, {MOD_CONTROL | MOD_SHIFT, 'Z'}};
constexpr wchar_t still[] = L" A tecla de antes continua valendo.";
} // namespace

const std::array<const wchar_t*, 4> key_titles{L"Iniciar um ditado", L"Pausar e retomar", L"Confirmar", L"Cancelar"};

std::optional<Chord> read_chord(std::string_view name) {
    Chord chord;
    const auto whole = name;
    for (const auto& m : modifiers)
        if (name.size() > m.name.size() && name.starts_with(m.name) && name[m.name.size()] == '+') {
            chord.mods |= m.bit;
            name.remove_prefix(m.name.size() + 1);
        }
    for (UINT key = 1; key < 256 && !chord.key; ++key) if (!name.empty() && name_of(key) == name) chord.key = key;
    if (!chord.key || write_chord(chord) != whole) return {};
    return chord;
}

std::string write_chord(const Chord& chord) {
    std::string text;
    for (const auto& m : modifiers) if (chord.mods & m.bit) (text += m.name) += '+';
    return text + name_of(chord.key);
}

std::wstring show_chord(const Chord& chord) {
    std::wstring text;
    for (const auto& m : modifiers) if (chord.mods & m.bit) (text += m.shown) += L" + ";
    if (chord.key == VK_SPACE) return text + L"Espaço";
    if (chord.key == VK_RETURN) return text + L"Enter";
    if (chord.mouse()) return text + (chord.key == VK_XBUTTON1 ? L"Mouse 4" : L"Mouse 5");
    const auto name = name_of(chord.key);
    return text.append(name.begin(), name.end());
}

std::wstring show_chord(std::string_view name) {
    const auto chord = read_chord(name);
    return chord ? show_chord(*chord) : std::wstring(name.begin(), name.end());
}

std::wstring unfit(const Chord& chord) {
    if (chord.mods & MOD_WIN) return L"Combinações com a tecla Windows são do sistema.";
    if ((chord.mods & MOD_CONTROL) && (chord.mods & MOD_ALT)) return L"Ctrl + Alt é o AltGr do teclado brasileiro, usado para escrever.";
    if (chord == Chord{MOD_ALT, VK_F4}) return L"Alt + F4 fecha programas no Windows.";
    if (std::ranges::find(taken, chord) != std::end(taken)) return show_chord(chord) + L" já é usado pela janela do ditado.";
    // Sozinho, é a tecla que cancela.
    if (chord == Chord{0, VK_ESCAPE}) return {};
    if (!function(chord.key) && !plain(chord.key) && !chord.mouse())
        return L"Esta tecla não serve. Use F1 a F24, um botão lateral, ou letra e número com dois modificadores.";
    if (plain(chord.key) && chord.mods != (MOD_CONTROL | MOD_SHIFT) && chord.mods != (MOD_ALT | MOD_SHIFT))
        return show_chord(chord) + L" impediria o uso normal da tecla. Junte dois modificadores, como Ctrl + Shift + " + show_chord(Chord{0, chord.key}) + L".";
    return {};
}

std::wstring objection(const Chord& chord, std::size_t which, const std::array<std::string, 4>& keys, Starting starting) {
    if (auto why = unfit(chord); !why.empty()) return why;
    if (chord.mouse() && !which && starting == Starting::twice) return L"Toque duplo só vale em tecla do teclado. Mude antes o jeito de iniciar.";
    const auto name = write_chord(chord);
    for (std::size_t i = 0; i < keys.size(); ++i)
        if (i != which && keys[i] == name) return show_chord(chord) + L" já é de " + key_titles[i] + L"." + still;
    return {};
}

bool fit(const std::array<std::string, 4>& keys, Starting starting) {
    for (std::size_t i = 0; i < keys.size(); ++i) {
        const auto chord = read_chord(keys[i]);
        if (!chord || !objection(*chord, i, keys, starting).empty()) return false;
    }
    return true;
}
} // namespace enuncy
