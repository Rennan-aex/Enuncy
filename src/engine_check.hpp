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
// Por que uma pasta foi recusada. absent: ela não existe agora. lacking: falta um arquivo, ou o tamanho é outro. other: o conteúdo é outro.
enum class FolderFlaw { none, absent, lacking, other };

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
    // O mesmo, com a pasta aceita na mesma consulta. Vazio se ela não vale agora.
    std::optional<std::filesystem::path> accepted();
    // A última pasta aceita que continua igual, mesmo com outra conferência em curso. Só para terminar um ditado já começado.
    std::optional<std::filesystem::path> lasting() const;
    // A próxima chamada de ready recomeça do início.
    void cancel();
    // Passa a valer outra pasta, que ainda precisa ser conferida com ready. A conferência da anterior para sozinha.
    void choose(std::filesystem::path folder, std::string seal = {});
    // Lê tudo de novo, a pedido da pessoa. Se faltar um arquivo, a conferência anterior continua guardada.
    void again();
    FolderState state() const { return state_; }
    FolderFlaw flaw() const { return flaw_; }
    // Os arquivos não são mais os da última conferência aceita.
    bool changed() const { return changed_; }
    // Quando esta execução aceitou a pasta. Vazio se foi uma conferência de antes.
    std::optional<SYSTEMTIME> when() const;
    unsigned percent() const { return percent_; }
    // O que guardar para não conferir tudo de novo. Vazio sem uma conferência aceita.
    std::string seal() const;
    // Chamado na thread da conferência quando ela termina.
    void watch(std::function<void()> ended);
    std::filesystem::path folder() const;

private:
    enum class Verdict { same, other, unread, stopped };
    // Resumo dos nomes, tamanhos e datas. Vazio se faltar um arquivo ou o tamanho for outro.
    std::optional<std::string> stamp(const std::filesystem::path& folder) const;
    Verdict compare(const std::stop_token& stop, const std::filesystem::path& folder);
    void check(const std::stop_token& stop, const std::filesystem::path& folder, const std::string& stamp, unsigned turn);
    // Com a trava.
    bool consult();
    void refuse();

    const std::vector<EngineFile> files_;
    mutable std::mutex mutex_;
    std::filesystem::path folder_;
    // A última aceita nesta execução, com o resumo dela.
    std::filesystem::path good_;
    std::string good_stamp_;
    std::optional<SYSTEMTIME> when_;
    // Uma conferência ainda não terminou, mesmo que a pasta já seja outra. turn_ muda a cada pasta escolhida.
    bool running_ = false;
    unsigned turn_ = 0;
    std::string accepted_, rejected_;
    std::function<void()> ended_;
    std::atomic<FolderState> state_ = FolderState::none;
    std::atomic<FolderFlaw> flaw_ = FolderFlaw::none;
    std::atomic<bool> changed_ = false;
    std::atomic<unsigned> percent_ = 0;
    // Sai primeiro. A conferência usa tudo o que está acima.
    std::jthread thread_;
};

// Caminho completo em uma unidade deste computador. Um motor nunca é carregado da rede.
bool local_folder(const std::filesystem::path& folder);
} // namespace enuncy
