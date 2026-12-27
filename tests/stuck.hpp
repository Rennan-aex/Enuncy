#pragma once
#include <windows.h>
#include <dbghelp.h>

#include <cstdio>

#pragma comment(lib, "dbghelp.lib")

// Uma janela que não responde só conta o motivo enquanto está parada. Escreve onde está a thread dela, para a falha no CI bastar.
inline void tell_stuck(HWND window) {
    DWORD process = 0;
    const DWORD id = GetWindowThreadProcessId(window, &process);
    if (!id || process != GetCurrentProcessId() || id == GetCurrentThreadId()) return;
    const HANDLE thread = OpenThread(THREAD_SUSPEND_RESUME | THREAD_GET_CONTEXT | THREAD_QUERY_INFORMATION, FALSE, id);
    if (!thread) return;
    DWORD64 at[64]{};
    int count = 0;
    // Com a thread suspensa não se pode pedir memória, porque ela pode ser a dona da trava.
    if (SuspendThread(thread) != DWORD(-1)) {
        alignas(16) CONTEXT context{};
        context.ContextFlags = CONTEXT_FULL;
        if (GetThreadContext(thread, &context)) {
            while (count < 64 && context.Rip) {
                at[count++] = context.Rip;
                DWORD64 base = 0, frame = 0;
                void* data = nullptr;
                if (const auto entry = RtlLookupFunctionEntry(context.Rip, &base, nullptr)) RtlVirtualUnwind(UNW_FLAG_NHANDLER, base, context.Rip, entry, &context, &data, &frame, nullptr);
                else {
                    context.Rip = *reinterpret_cast<const DWORD64*>(context.Rsp);
                    context.Rsp += 8;
                }
            }
        }
        ResumeThread(thread);
    }
    CloseHandle(thread);
    const HANDLE self = GetCurrentProcess();
    SymSetOptions(SYMOPT_UNDNAME | SYMOPT_DEFERRED_LOADS);
    SymInitialize(self, nullptr, TRUE);
    std::fprintf(stderr, "\na janela não responde, e a thread dela está em:\n");
    for (int i = 0; i < count; ++i) {
        alignas(SYMBOL_INFO) char room[sizeof(SYMBOL_INFO) + 256]{};
        const auto symbol = reinterpret_cast<SYMBOL_INFO*>(room);
        symbol->SizeOfStruct = sizeof(SYMBOL_INFO);
        symbol->MaxNameLen = 255;
        DWORD64 past = 0;
        HMODULE module = nullptr;
        char path[MAX_PATH] = "?";
        GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, reinterpret_cast<const char*>(at[i]), &module);
        if (module) GetModuleFileNameA(module, path, MAX_PATH);
        const char* name = path;
        for (const char* c = path; *c; ++c) if (*c == '\\') name = c + 1;
        const bool known = SymFromAddr(self, at[i], &past, symbol);
        std::fprintf(stderr, "  %s!%s+0x%llx\n", name, known ? symbol->Name : "", known ? past : at[i] - reinterpret_cast<DWORD64>(module));
    }
    SymCleanup(self);
}
