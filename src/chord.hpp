#pragma once
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>

#include <array>
#include <optional>
#include <string>
#include <string_view>

namespace enuncy {
// Como a tecla de iniciar começa um ditado. hold grava enquanto ela está presa, e twice pede dois toques rápidos.
enum class Starting { tap, hold, twice };

// Uma tecla ou um botão lateral do mouse, com os modificadores. key é um VK_, e mods usa MOD_CONTROL, MOD_ALT, MOD_SHIFT e MOD_WIN.
struct Chord {
    UINT mods = 0, key = 0;
    bool mouse() const { return key == VK_XBUTTON1 || key == VK_XBUTTON2; }
    bool operator==(const Chord&) const = default;
};
// O nome guardado, como Ctrl+Shift+M ou Mouse4. Vazio se não é um nome que o Enuncy escreve.
std::optional<Chord> read_chord(std::string_view name);
std::string write_chord(const Chord& chord);
// Como a pessoa lê, com espaços.
std::wstring show_chord(const Chord& chord);
std::wstring show_chord(std::string_view name);

// Por que esta combinação não serve para tecla nenhuma. Vazio se serve.
std::wstring unfit(const Chord& chord);
// O mesmo, para uma das quatro teclas, contando as outras três e o jeito de iniciar. Não sabe se outro programa já a usa.
std::wstring objection(const Chord& chord, std::size_t which, const std::array<std::string, 4>& keys, Starting starting);
// As quatro juntas podem ficar guardadas.
bool fit(const std::array<std::string, 4>& keys, Starting starting);
extern const std::array<const wchar_t*, 4> key_titles;
} // namespace enuncy
