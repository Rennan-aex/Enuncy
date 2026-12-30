#pragma once
#include "engine_files.hpp"

#include <atomic>
#include <functional>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <thread>

namespace enuncy {
// none: nenhuma pasta escolhida. foreign: caminho relativo ou de rede. refused: falta um arquivo ou ele não é o do conjunto.
enum class FolderState { none, foreign, waiting, checking, ready, refused, cancelled };
// Por que uma pasta foi recusada. absent: ela não existe agora. lacking: falta um arquivo, ou o tamanho é outro. other: o conteúdo é outro.
enum class FolderFlaw { none, absent, lacking, other };

// Verdadeiro se só um administrador consegue mudar a pasta, os arquivos ou o caminho até eles: dentro de Arquivos de Programas e
// com as permissões de lá. Na dúvida, falso.
bool guarded_folder(const std::filesystem::path& folder, const std::vector<EngineFile>& files);
struct EnginePlace {
    // Onde a instalação deixou este motor. Só vale enquanto a pessoa não escolheu uma pasta.
    std::filesystem::path installed{};
    bool (*guarded)(const std::filesystem::path&, const std::vector<EngineFile>&) = guarded_folder;
};

// Uma pasta de motor guardada nas preferências. Só vale depois de todos os hashes conferirem com o conjunto fixado.
// Onde a conta comum pode escrever, tamanho e data não provam nada: tudo é lido a cada abertura, e os arquivos ficam presos contra
// troca até o programa fechar ou outra pasta ser aceita.
// A conferência lê alguns GB, então roda em outra thread, uma de cada vez. Nenhuma chamada daqui espera por ela, só a destruição,
// que a interrompe antes.
class FolderCheck {
public:
    // seal é o que uma conferência anterior deixou. Em uma pasta protegida, ela vale enquanto tamanhos e datas forem os mesmos.
    FolderCheck(std::filesystem::path folder, std::vector<EngineFile> files, std::string seal = {}, EnginePlace place = {});
    FolderCheck(const FolderCheck&) = delete;
    FolderCheck& operator=(const FolderCheck&) = delete;

    ~FolderCheck();

    // Verdadeiro se os arquivos são os conferidos. Se não forem, começa uma conferência. Não lê nenhum deles.
    bool ready();
    // O mesmo, com a pasta aceita na mesma consulta. Vazio se ela não vale agora. Com os arquivos presos, é o lugar verdadeiro
    // deles, porque um atalho no caminho ainda poderia mudar.
    std::optional<std::filesystem::path> accepted();
    // A última pasta aceita que continua igual, mesmo com outra conferência em curso. Só para terminar um ditado já começado.
    std::optional<std::filesystem::path> lasting() const;
    // A próxima chamada de ready recomeça do início.
    void cancel();
    // Passa a valer outra pasta, que ainda precisa ser conferida com ready. Vazia, volta a da instalação. A conferência da anterior para sozinha.
    void choose(std::filesystem::path folder, std::string seal = {});
    // Lê tudo de novo, a pedido da pessoa. Se faltar um arquivo, a conferência anterior continua guardada.
    void again();
    FolderState state() const { return state_; }
    FolderFlaw flaw() const { return flaw_; }
    // Os arquivos não são mais os da última conferência aceita.
    bool changed() const { return changed_; }
    // Quando esta execução aceitou a pasta. Vazio se foi uma conferência de antes.
    std::optional<SYSTEMTIME> when() const;
    // A conferência se repete a cada abertura, porque a pasta não está protegida.
    bool repeats() const;
    unsigned percent() const { return percent_; }
    // O que guardar para não conferir tudo de novo. Vazio sem uma conferência aceita.
    std::string seal() const;
    // Chamado na thread da conferência quando ela termina.
    void watch(std::function<void()> ended);
    std::filesystem::path folder() const;

private:
    enum class Verdict { same, other, unread, stopped };
    // Os arquivos abertos sem deixar ninguém escrever, apagar ou renomear, e a pasta onde eles estão de verdade.
    struct Hold;
    // Resumo dos nomes, tamanhos e datas. Vazio se faltar um arquivo ou o tamanho for outro.
    std::optional<std::string> stamp(const std::filesystem::path& folder) const;
    Verdict compare(const std::stop_token& stop, const std::filesystem::path& folder, Hold& hold);
    void check(const std::stop_token& stop, const std::filesystem::path& folder, const std::string& stamp, unsigned turn);
    // Com a trava.
    bool consult();
    void refuse();
    bool shielded() const;

    const std::vector<EngineFile> files_;
    const EnginePlace place_;
    mutable std::mutex mutex_;
    std::filesystem::path folder_;
    // A última aceita nesta execução, com o resumo dela.
    std::filesystem::path good_;
    std::string good_stamp_;
    // Os arquivos de good_. Vazio em uma pasta protegida.
    std::unique_ptr<Hold> held_;
    // Se folder_ está protegida. Vazio antes da primeira pergunta.
    mutable std::optional<bool> shield_;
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
