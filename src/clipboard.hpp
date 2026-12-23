#pragma once
// Área de transferência do Windows. Só a pedido da pessoa, sempre em texto simples.
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#include <optional>
#include <string>
#include <string_view>

namespace enuncy {
// Pede ao Windows que o conteúdo fique fora do histórico e da nuvem. Falso se nada foi copiado.
bool copy_text(HWND owner, std::wstring_view text);
// Vazio se não houver texto ou se outro programa estiver usando a área.
std::optional<std::wstring> paste_text(HWND owner);
} // namespace enuncy
