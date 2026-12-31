#pragma once

#include "audio_converter.hpp"
#include "worker.hpp"

#include <atomic>
#include <condition_variable>
#include <deque>
#include <functional>
#include <memory>

namespace enuncy {
enum class CaptureError {
    none, denied, missing, unsupported, lost, stalled, full, discontinuity, indicator, engine, computer, failed
};

struct SourceReading {
    CaptureError error = CaptureError::none;
    // Ausente quando a espera curta termina sem áudio.
    std::optional<AudioPacket> packet = {};
    // Falso quando a fonte não garante o instante do pacote.
    bool timed = true;
};

// Aberta, lida, fechada e destruída na mesma thread de captura.
class CaptureSource {
public:
    virtual ~CaptureSource() = default;
    // Em caso de erro, a própria fonte libera o que tiver aberto.
    virtual CaptureError open(SourceFormat& format) = 0;
    // Espera curta. Os dados valem até a próxima leitura ou o fechamento.
    virtual SourceReading read() = 0;
    // Chamado uma vez por abertura bem-sucedida.
    virtual void close() = 0;
};
using SourceFactory = std::function<std::unique_ptr<CaptureSource>()>;
// Roda uma vez na thread de captura, antes do primeiro ditado e sem abrir a fonte.
using SourceWarmth = std::function<void()>;

// Um aparelho de entrada, com o identificador do Windows.
struct InputDevice {
    std::string id;
    std::wstring name;
    bool operator==(const InputDevice&) const = default;
};
struct Microphones {
    std::vector<InputDevice> list;
    // O nome do padrão do Windows. Vazio se não há nenhum.
    std::wstring usual;
    // O nome do escolhido, mesmo desligado. Vazio se o Windows não o conhece mais.
    std::wstring chosen;
    bool operator==(const Microphones&) const = default;
};
using MicrophoneList = std::function<Microphones(const std::string& chosen)>;

enum class CaptureState { idle, opening, recording, stopping, done, failed };

struct CaptureView {
    CaptureState state = CaptureState::idle;
    CaptureError error = CaptureError::none;
    std::uint64_t samples = 0;
    // Maior módulo entre as amostras da última consulta com áudio.
    int peak = 0;
    // Do comando de início até o instante da primeira amostra.
    std::optional<std::chrono::milliseconds> latency = {};
    // Aviso de descontinuidade e posição inicial do primeiro pacote.
    bool initial_warning = false;
    std::uint64_t initial_position = 0;
    // O trecho atingiu o limite. A fonte fecha e o áudio aceito continua válido.
    bool limited = false;
};

struct CaptureLimits {
    std::size_t frames = 3000;
    std::chrono::milliseconds stall{5000};
    std::size_t samples = segment_limit;
};

// Uso exclusivo da thread do host. Nenhum comando espera pela fonte.
class Capture {
public:
    // A thread de captura nasce aqui. O Windows só inicia uma thread quando a trava do carregador está livre, e com o
    // processador cheio uma thread do driver de vídeo pode segurá-la por segundos.
    explicit Capture(SourceFactory factory, CaptureLimits limits = {}, SourceWarmth warm = {});
    // Aguarda o fechamento por até dois segundos.
    ~Capture();
    Capture(const Capture&) = delete;
    Capture& operator=(const Capture&) = delete;

    // Arma a fila e só então pede à thread de captura que abra a fonte.
    void start();
    // Fecha a fonte e mantém o áudio aceito até a drenagem.
    void stop();
    // Fecha a fonte e descarta o áudio.
    void cancel();
    // Drena a fila, mede e guarda até o limite do trecho. Só termina com a fonte fechada.
    const CaptureView& poll();
    // Entrega uma vez o áudio de uma captura concluída.
    Audio take() { return std::move(audio_); }
    // Copia as amostras [begin, end) já aceitas da captura em curso. Nulo se não existirem.
    Audio copy(std::size_t begin, std::size_t end) const;
    const CaptureView& view() const { return view_; }
    bool active() const { return run_ != nullptr; }
    // Verdadeiro também enquanto uma captura cancelada ainda fecha a fonte.
    bool engaged() const { return active() || booth_->busy; }
    // Quantas vezes o microfone foi pedido.
    std::uint64_t runs() const { return runs_; }

private:
    struct Run;
    // Entre o host e a thread de captura, que atende um pedido por vez. Assim não há duas fontes abertas.
    struct Booth {
        std::mutex mutex;
        std::condition_variable ready;
        std::deque<std::shared_ptr<Run>> line;
        bool working = false, leaving = false;
        std::atomic<bool> busy = false;
    };
    void hire();
    // Tira da fila um pedido que ainda não começou.
    bool withdraw();
    static void work(std::shared_ptr<Booth> booth, SourceFactory factory, SourceWarmth warm);
    static void record(Run& run, const SourceFactory& factory);
    static CaptureError listen(Run& run, CaptureSource& source, std::optional<AudioConverter>& converter);

    SourceFactory factory_;
    CaptureLimits limits_;
    SourceWarmth warm_;
    std::shared_ptr<Booth> booth_ = std::make_shared<Booth>();
    std::shared_ptr<Run> run_;
    Audio audio_;
    CaptureView view_;
    std::uint64_t runs_ = 0;
};

// O teste de nível. Abre a fonte, olha cada pacote e guarda só o maior valor dele. Nenhuma amostra fica em lugar nenhum.
// A própria thread fecha no prazo, mesmo que a janela trave.
class LevelTest {
public:
    explicit LevelTest(std::chrono::milliseconds longest = std::chrono::seconds(10)) : longest_(longest) {}
    ~LevelTest() { stop(); }
    LevelTest(const LevelTest&) = delete;
    LevelTest& operator=(const LevelTest&) = delete;

    void start(SourceFactory factory);
    // Pede o fechamento e espera um pouco por ele, para um ditado não encontrar a fonte aberta. Falso se ela ainda não fechou.
    bool stop();
    struct View {
        // Da ordem de abrir até o fechamento.
        bool running = false;
        bool open = false;
        // Maior módulo do último pacote, de 0 a 1.
        float peak = 0;
        // Segundos que faltam, arredondados para cima.
        int left = 0;
        CaptureError error = CaptureError::none;
    };
    View view() const;

private:
    struct Run;
    static void listen(Run& run, const SourceFactory& factory, std::chrono::milliseconds longest);
    std::chrono::milliseconds longest_;
    std::shared_ptr<Run> run_;
};
} // namespace enuncy
