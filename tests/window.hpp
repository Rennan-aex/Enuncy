// Apoio comum da prova de D2.
#pragma once
#include "editor.hpp"

#include <algorithm>
#include <atomic>

namespace proof {
using Clock = std::chrono::steady_clock;
inline double ms(Clock::duration time) { return std::chrono::duration<double, std::milli>(time).count(); }

inline constexpr wchar_t short_text[] =
    L"A reunião fictícia ficou para quinta às três da tarde. Conferir a página projetada pelo grupo e separar quinze peças "
    L"para o ensaio da feira de Pedra Clara. Depois disso, enviar o resumo ao João e à Antônia, sem mudar os números.";

inline std::wstring long_text(int words) {
    constexpr const wchar_t* list[]{L"o", L"grupo", L"fictício", L"revisou", L"a", L"página", L"então", L"começou", L"projeto",
        L"às", L"três", L"horas", L"não", L"mudou", L"número", L"algum", L"porque", L"João", L"já", L"tinha", L"conferido"};
    std::wstring value;
    unsigned seed = 20261223;
    for (int i = 0; i < words; ++i) {
        seed = seed * 1664525 + 1013904223;
        value += list[(seed >> 16) % std::size(list)];
        value += i % 80 == 79 ? L"\r" : i % 13 == 12 ? L". " : L" ";
    }
    return value;
}

inline void pump() {
    MSG message{};
    while (PeekMessageW(&message, nullptr, 0, 0, PM_REMOVE)) {
        TranslateMessage(&message);
        DispatchMessageW(&message);
    }
}

struct Summary { double median, p95, worst; };
inline Summary summary(std::vector<double> values) {
    if (values.empty()) return {};
    std::sort(values.begin(), values.end());
    const auto at = [&](double part) { return values[static_cast<std::size_t>(part * (values.size() - 1) + .5)]; };
    return {at(.5), at(.95), values.back()};
}

// O roteiro na tela em uso. Exige autorização e a pessoa avisada.
int live(const std::wstring& scenario, const std::wstring& folder);
} // namespace proof
