#pragma once
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>

namespace enuncy {
// O que falta neste computador para o motor de fala. processor, card e driver não mudam com o programa aberto.
// unread: o Windows não informou a memória da placa.
enum class Lack { none, processor, card, driver, ram, vram, unread };
constexpr bool lasting(Lack lack) { return lack == Lack::processor || lack == Lack::card || lack == Lack::driver; }

// O que o conjunto fixado pede. O que não deu para ler vale como presente: quem decide aí é o motor, na carga.
struct Computer {
    bool avx2 = true, nvidia = true;
    // 52833 é a versão 528.33. Zero é uma placa NVIDIA sem o driver do CUDA.
    std::optional<unsigned> driver{};
};
// Mínimo da NVIDIA para um programa em CUDA 12.x no Windows.
constexpr unsigned oldest_driver = 52833;
Lack judge(const Computer& computer);
// Lê o processador, a lista de placas e a versão de um arquivo. Não carrega nada da NVIDIA. Chamar fora da thread da janela.
Computer this_computer();
// O número do driver nos dois últimos campos da versão do arquivo: 31.0.15.2833 é 528.33.
constexpr unsigned driver_number(unsigned third, unsigned fourth) { return third % 10 * 10000 + fourth; }

struct Adapter {
    unsigned vendor = 0;
    bool software = false;
    std::uint64_t bytes = 0;
};
constexpr unsigned nvidia_vendor = 0x10de;
// A placa que o motor usaria: a NVIDIA com mais memória. Sem nenhuma, a primeira de verdade.
// Em um notebook com duas placas, a primeira da lista costuma ser a do processador.
std::optional<std::size_t> speech_card(std::span<const Adapter> all);
} // namespace enuncy
