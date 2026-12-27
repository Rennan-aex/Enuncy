#pragma once
#include "engine_files.hpp"

#include <atomic>
#include <functional>
#include <mutex>
#include <optional>
#include <string>
#include <thread>

namespace enuncy {
// none: nenhuma pasta escolhida. foreign: caminho relativo ou de rede. refused: falta um arquivo ou ele não é o do conjunto.
enum class FolderState { none, foreign, waiting, checking, ready, refused, cancelled };

// Uma pasta de motor guardada nas preferências. Só vale depois de todos os hashes conferirem com o conjunto fixado.
// A conferência lê alguns GB, então roda em outra thread, uma de cada vez. Nenhuma chamada daqui espera por ela, só a destruição,
// que a interrompe antes.
class FolderCheck {
public:
    // seal é o que uma conferência anterior deixou. Enquanto tamanhos e datas forem os mesmos, ela continua valendo.
    FolderCheck(std::filesystem::path folder, std::vector<EngineFile> files, std::string seal = {});
    FolderCheck(const FolderCheck&) = delete;
    FolderCheck& operator=(const FolderCheck&) = delete;

    // Verdadeiro se os arquivos são os conferidos. Se não forem, começa uma conferência. Olha só tamanhos e datas.
    bool ready();
    // A próxima chamada de ready recomeça do início.
    void cancel();
    FolderState state() const { return state_; }
    unsigned percent() const { return percent_; }
    // O que guardar para não conferir tudo de novo. Vazio sem uma conferência aceita.
    std::string seal() const;
    // Chamado na thread da conferência quando ela termina.
    void watch(std::function<void()> ended);
    const std::filesystem::path& folder() const { return folder_; }

private:
    enum class Verdict { same, other, unread, stopped };
    // Resumo dos nomes, tamanhos e datas. Vazio se faltar um arquivo ou o tamanho for outro.
    std::optional<std::string> stamp() const;
    Verdict compare(const std::stop_token& stop);
    void check(const std::stop_token& stop, const std::string& stamp);

    const std::filesystem::path folder_;
    const std::vector<EngineFile> files_;
    mutable std::mutex mutex_;
    std::string accepted_, rejected_;
    std::function<void()> ended_;
    std::atomic<FolderState> state_ = FolderState::none;
    std::atomic<unsigned> percent_ = 0;
    // Sai primeiro. A conferência usa tudo o que está acima.
    std::jthread thread_;
};

// Caminho completo em uma unidade deste computador. Um motor nunca é carregado da rede.
bool local_folder(const std::filesystem::path& folder);
} // namespace enuncy
