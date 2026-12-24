#pragma once
// Área de transferência do Windows. Copiar e colar são pedidos da pessoa, sempre em texto simples.
// Inserir usa a área por um instante e devolve o que estava nela.
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#include <atomic>
#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace enuncy {
// Pede ao Windows que o conteúdo fique fora do histórico e da nuvem. Falso se nada foi copiado.
bool copy_text(HWND owner, std::wstring_view text);
// Vazio se não houver texto ou se outro programa estiver usando a área.
std::optional<std::wstring> paste_text(HWND owner);

// O que estava na área, copiado para a memória.
struct Kept {
    struct Item {
        UINT format = 0;
        std::vector<unsigned char> data;
        std::shared_ptr<HENHMETAFILE__> picture;
    };
    std::vector<Item> items;
    // Falso se algo não pode voltar igual, ou se a área não abriu. Então ela não deve ser usada.
    bool whole = false;
    // Muda a cada cópia de qualquer programa.
    DWORD sequence = 0;
};
// Pode esperar o programa que copiou, então não serve para a thread da janela.
Kept keep_clipboard();
bool same_content(const Kept& a, const Kept& b);

// Empresta a área para um texto. Ele só é entregue quando alguém pede, e assim se sabe quem leu e quando.
// Pertence à thread que a criou, que precisa atender mensagens.
class Board {
public:
    // Lido também pela thread que confere o destino.
    struct Loan {
        std::atomic<bool> taken = false;
        // Processo que leu. Zero se ele não se identificou.
        std::atomic<DWORD> reader = 0;
        std::atomic<std::uint64_t> taken_ms = 0;
        // Lido antes de colar, então por outro programa.
        std::atomic<bool> early = false;
        // Colar já foi pedido ao destino, que ainda pode vir buscar o texto.
        std::atomic<bool> pasted = false;
    };
    Board();
    ~Board();
    Board(const Board&) = delete;
    Board& operator=(const Board&) = delete;
    // Falso, sem mudar nada, se alguém copiou algo depois de sequence.
    bool offer(std::wstring_view text, DWORD sequence);
    // Verdadeiro enquanto ninguém copiou outra coisa.
    bool owns() const { return window_ && GetClipboardOwner() == window_; }
    const std::shared_ptr<Loan>& loan() const { return loan_; }
    // Falso se outro programa está com a área aberta. Vale tentar de novo.
    bool give_back(const Kept& kept);

private:
    static LRESULT CALLBACK route(HWND window, UINT message, WPARAM w, LPARAM l);
    HWND window_{};
    std::wstring text_;
    std::shared_ptr<Loan> loan_;
};
} // namespace enuncy
