#pragma once

#include "audio_converter.hpp"
#include "worker.hpp"

#include <atomic>
#include <condition_variable>
#include <functional>
#include <memory>

namespace enuncy {
enum class CaptureError {
    none, denied, missing, unsupported, lost, stalled, full, discontinuity, indicator, engine, failed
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
    explicit Capture(SourceFactory factory, CaptureLimits limits = {});
    // Aguarda o fechamento por até dois segundos.
    ~Capture();
    Capture(const Capture&) = delete;
    Capture& operator=(const Capture&) = delete;

    // Arma a fila e só então abre a fonte em outra thread.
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
    bool engaged() const { return active() || gate_->busy; }

private:
    struct Run;
    struct Gate {
        std::mutex mutex;
        std::condition_variable_any ready;
        // Impede duas fontes abertas ao mesmo tempo.
        std::atomic<bool> busy = false;
    };
    static void record(std::shared_ptr<Run> run, std::shared_ptr<Gate> gate, SourceFactory factory);
    static CaptureError listen(Run& run, CaptureSource& source, std::optional<AudioConverter>& converter);

    SourceFactory factory_;
    CaptureLimits limits_;
    std::shared_ptr<Gate> gate_ = std::make_shared<Gate>();
    std::shared_ptr<Run> run_;
    Audio audio_;
    CaptureView view_;
};
} // namespace enuncy
