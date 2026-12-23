#pragma once
// Classes de caracteres do Python, comuns às regras locais e ao filtro do revisor.
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

namespace enuncy {
// \w do Python: letra ou número de qualquer alfabeto, e o sublinhado. A tabela do Windows não tem frações,
// nem algumas letras raras de alfabetos que o português não usa, que ficam fora da comparação.
inline bool is_word(char32_t c) {
    if (c < 128) return (c >= U'a' && c <= U'z') || (c >= U'A' && c <= U'Z') || (c >= U'0' && c <= U'9') || c == U'_';
    if (c >= 0xBC && c <= 0xBE) return true;
    if (c > 0xFFFF) return false;
    const auto unit = static_cast<wchar_t>(c);
    WORD type = 0;
    GetStringTypeW(CT_CTYPE1, &unit, 1, &type);
    return (type & (C1_ALPHA | C1_DIGIT)) != 0;
}
// \s do Python.
inline bool is_space(char32_t c) {
    return (c >= 9 && c <= 13) || (c >= 0x1C && c <= 0x20) || c == 0x85 || c == 0xA0 || c == 0x1680 ||
        (c >= 0x2000 && c <= 0x200A) || c == 0x2028 || c == 0x2029 || c == 0x202F || c == 0x205F || c == 0x3000;
}
} // namespace enuncy
