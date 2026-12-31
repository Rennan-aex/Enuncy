#pragma once
#include "computer.hpp"
#include "preview.hpp"
#include <atomic>
#include <filesystem>
#include <functional>
#include <future>
#include <mutex>
#include <thread>
#include <utility>

namespace enuncy {
struct Memory {
    std::optional<Id> ram, vram;
};
enum class Margin { sufficient, insufficient, unknown };
Memory available_memory();
std::optional<Id> dedicated_usage(unsigned long pid);
// A memória do computador agora, em MiB. ours é o Enuncy com os auxiliares dele. Sem leitura da placa, não há vram.
struct Burden {
    struct Part { Id total = 0, used = 0, ours = 0; bool operator==(const Part&) const = default; };
    std::optional<Part> ram, vram;
    bool operator==(const Burden&) const = default;
};
// Pode demorar. Chamar fora da thread da janela.
Burden current_burden();
// Folga mínima, em MiB, que deve restar depois da carga.
constexpr Id ram_floor = 2048, vram_floor = 1024;
// Uma falta conhecida prevalece. Sem algum dos valores, a margem fica indeterminada.
Margin margin(Memory available, std::optional<Id> ram_mib, std::optional<Id> vram_mib);

// Pico previsto de um processo, em MiB. Ausente significa não medido e impede a carga.
// Zero de VRAM só vale para motor em CPU.
struct Estimate {
    std::optional<Id> ram, vram;
};
Estimate operator+(const Estimate& a, const Estimate& b);
// Um perfil por conjunto de motor e modelos. Quem monta o host o define com picos medidos.
struct MemoryProfile {
    // preview é o acréscimo da prévia ao pico da fala.
    Estimate speech, preview, review;
};
// Auxiliares fictícios em CPU. Não serve para modelos reais.
constexpr MemoryProfile simulated_profile{{16, 0}, {0, 0}, {16, 0}};
// whisper.cpp b5907 com CUDA, Turbo FP16 e Large v3 Q8_0. Picos medidos em C9 até o limite de dez minutos,
// arredondados para cima em múltiplos de 64. Sem revisor medido, a revisão é dispensada.
constexpr MemoryProfile turbo_profile{{704, 1920}, {64, 0}, {}};
constexpr MemoryProfile large_profile{{704, 2240}, {64, 0}, {}};
// llama.cpp b13519 com CUDA e Qwen3-4B-Instruct-2507 Q4_K_M. Picos da A4, arredondados do mesmo modo e
// confirmados em D9 com o Turbo na mesma placa.
constexpr Estimate qwen_review{2944, 3200};

// Tudo que muda com o motor. O executável nunca é trocado sem o perfil medido dele.
struct SpeechSetup {
    SpeechSetup(MemoryProfile memory = simulated_profile, SpeechHelper process = {})
        : profile(memory), helper(std::move(process)) {}
    MemoryProfile profile;
    SpeechHelper helper;
    // Revisor. present só existe com um modelo real, pedido por argumento de execução.
    struct Review {
        ReviewHelper helper{};
        std::function<bool()> present{};
        std::function<std::optional<std::filesystem::path>()> folder{};
    } review{};
    // Nome do modelo real mostrado à pessoa. Vazio nos auxiliares fictícios.
    std::wstring model{};
    // Consultada antes de cada abertura da fonte. Vazia quando não há o que conferir.
    std::function<bool()> present{};
    // A pasta aceita neste instante, no lugar da que está no comando. Vazio quando ela não muda com o programa aberto.
    // Sem pasta aceita, nenhum auxiliar é criado.
    std::function<std::optional<std::filesystem::path>()> folder{};
    // O que este computador tem, consultado uma vez. Vazia, nada é conferido antes de abrir a fonte.
    std::function<Computer()> computer{};
};

class Idle {
    std::optional<Id> since_;
    bool manual_ = false;
public:
    void request() { manual_ = true; }
    bool pending() const { return manual_; }
    bool release(Id now_ms, int seconds, bool busy, bool loaded) {
        if (busy) {
            since_.reset();
            return false;
        }
        if (!loaded) {
            manual_ = false;
            since_.reset();
            return false;
        }
        if (!since_) since_ = now_ms;
        if (!manual_ && (seconds < 0 || now_ms - *since_ < Id(seconds) * 1000)) return false;
        manual_ = false;
        since_.reset();
        return true;
    }
};

class Resources {
public:
    explicit Resources(Memory (*probe)() = available_memory, SpeechSetup setup = {})
        : probe_(probe), setup_(std::move(setup)) {}
    // Falso se faltar um arquivo do motor.
    bool present() const { return !setup_.present || setup_.present(); }
    // Confere o computador em outra thread, uma vez, e chama ended nela.
    void inspect(std::function<void()> ended);
    // O que falta para falar agora. Espera a primeira conferência. Só mede a memória de novo se ela faltou na última vez.
    Lack lack();
    // O que a primeira conferência achou. Não espera. Vazio enquanto ela não termina.
    std::optional<Lack> found() const;
    // Falso se este computador nunca vai carregar o motor, ou se ainda não se sabe.
    bool capable() const { const auto known = found(); return known && !lasting(*known); }
    Response run(Task task, const std::string& text, std::stop_token stop, unsigned timeout,
                 const Audio& audio = {});
    // Cria o auxiliar de fala e inicia a carga em outra thread. Não espera.
    // Com previews, o mesmo auxiliar atende janelas até a pausa.
    void prepare(bool previews = false);
    // Substitui a janela que ainda espera. Sem efeito no modo direto.
    void offer(PreviewWindow window);
    std::optional<PreviewReply> reply();
    bool preview_failed();
    // Interrompe a prévia antes da drenagem. Não espera.
    void settle();
    // Encerra o auxiliar preparado que ainda não recebeu um trecho. Não espera. O que a pessoa pediu para carregar fica.
    void discard();
    // Deixa a fala pronta a pedido da pessoa, sem microfone. O próximo prepare aproveita, e maintain libera como o revisor.
    void load(bool previews);
    // O mesmo depois de uma fala, para a próxima não esperar. Se não couber, ninguém é avisado, e o próximo prepare tenta.
    void keep(bool previews);
    // Verdadeiro uma vez depois de o auxiliar atender uma fala, que é quando ele sai. Um pedido para liberar vence.
    bool spent() { return spent_.exchange(false) && !idle_.pending(); }
    // O que foi pedido com load e nenhuma fala usou ainda. failed só existe até a próxima consulta.
    enum class Held { none, starting, ready, failed };
    Held held();
    // Verdadeiro uma vez se o pedido não coube na memória ou o auxiliar não abriu.
    bool take_failed() { held(); return std::exchange(failed_, false); }
    // Algum modelo espera a próxima fala.
    bool loaded() { return held() != Held::none || resident_; }
    void request() { idle_.request(); }
    // keep_reviewer falso tira o revisor da memória assim que ele termina.
    bool maintain(Id now, int seconds, bool busy, bool keep_reviewer = true);
private:
    // Memória prometida a um processo que ainda pode não aparecer na consulta.
    using Claim = std::shared_ptr<Estimate>;
    struct Prepared {
        // O processo sai antes de a promessa terminar.
        Claim claim;
        Transcriber speech;
    };
    // Vazio sem margem.
    Claim claim(const Estimate& need);
    // Sem margem para a fala, dispensa o revisor residente e consulta de novo.
    Claim admit(const Estimate& need);
    // Se a fala cabe na memória livre, e o que falta.
    Lack measure();
    // O comando com a pasta aceita agora. Vazio se não há uma.
    template<class Command> static std::optional<Command> located(const Command& helper, const std::function<std::optional<std::filesystem::path>()>& folder) {
        if (!folder) return helper;
        const auto now = folder();
        if (!now || helper.arguments.size() < 2) return {};
        auto next = helper;
        next.arguments[1] = now->wstring();
        return next;
    }
    // Com a trava.
    void start(bool previews);
    void drop();

    Memory (*probe_)();
    const SpeechSetup setup_;
    const MemoryProfile& profile_ = setup_.profile;
    std::mutex claims_mutex_;
    Estimate claimed_{0, 0};
    // Uma revisão em curso retém a trava até terminar.
    std::mutex reviewer_mutex_;
    Reviewer reviewer_;
    std::wstring reviewer_folder_;
    std::atomic<bool> resident_ = false;
    // prepare e discard usam a thread do host. run retira o auxiliar na fila de fala.
    std::mutex mutex_;
    std::future<Prepared> prepared_;
    std::shared_ptr<PreviewFeed> feed_;
    std::shared_future<void> closing_;
    bool dismiss();
    // O auxiliar preparado espera a próxima fala, e nenhuma o usou ainda. asked_ diz que foi a pessoa que pediu.
    bool kept_ = false, asked_ = false, failed_ = false;
    std::atomic<bool> spent_ = false;
    std::shared_ptr<std::atomic<Held>> state_;
    std::wstring prepared_folder_;
    Idle idle_;
    std::future<bool> releasing_;
    // A memória faltou na última vez.
    std::atomic<bool> short_ = false;
    // Sai primeiro. A conferência usa tudo o que está acima.
    std::shared_future<Lack> inspected_;
    std::jthread inspector_;
};
} // namespace enuncy
