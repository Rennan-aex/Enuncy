#pragma once
#define WIN32_LEAN_AND_MEAN
#include <windows.h>

// Ordens da bancada e estado do ocupante, em memória compartilhada.
struct Occupancy {
    // MiB a manter e cálculo contínuo.
    volatile LONG target, compute;
    volatile LONG ready, held, dispatches;
    // Duração de um cálculo com a placa livre, em microssegundos.
    volatile LONG slice;
};
constexpr LONG occupier_step = 16;
enum : int { occupier_done, occupier_usage, occupier_device, occupier_memory };
