#include "capture.hpp"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <stop_token>
#include <thread>

namespace enuncy {
using Clock = std::chrono::steady_clock;

struct Capture::Run {
    explicit Run(CaptureLimits limits) : queue(limits.frames), stall(limits.stall) {}

    AudioQueue queue;
    const std::chrono::milliseconds stall;
    const AudioTime started = Clock::now();
    Generation id = 0;
    std::stop_source stop;
    // Só a thread do host usa estes campos.
    std::optional<AudioStatus> ending;
    std::vector<std::int16_t> samples;

    std::mutex mutex;
    CaptureError error = CaptureError::none;
    bool recording = false, finished = false;
    std::optional<AudioTime> first;
    bool warning = false;
    std::uint64_t position = 0;
};

namespace {
CaptureError translate(AudioStatus status) {
    switch (status) {
    // Fila cancelada pelo host.
    case AudioStatus::ok:
    case AudioStatus::stale: return CaptureError::none;
    case AudioStatus::full: return CaptureError::full;
    case AudioStatus::bad_format: return CaptureError::unsupported;
    case AudioStatus::discontinuity:
    case AudioStatus::bad_time: return CaptureError::discontinuity;
    default: return CaptureError::failed;
    }
}
} // namespace

Capture::Capture(SourceFactory factory, CaptureLimits limits, SourceWarmth warm)
    : factory_(std::move(factory)), limits_(limits), warm_(std::move(warm)) {
    try { hire(); }
    // O início tenta de novo e mostra a falha.
    catch (const std::exception&) {}
}

Capture::~Capture() {
    cancel();
    // Um driver travado não pode impedir a saída. O fim do processo fecha a fonte.
    std::unique_lock lock(booth_->mutex);
    booth_->leaving = true;
    booth_->ready.notify_all();
    booth_->ready.wait_for(lock, std::chrono::seconds(2), [&] { return !booth_->working; });
}

void Capture::hire() {
    std::lock_guard lock(booth_->mutex);
    if (booth_->working) return;
    std::thread(work, booth_, factory_, warm_).detach();
    booth_->working = true;
}

bool Capture::withdraw() {
    std::lock_guard lock(booth_->mutex);
    return std::erase(booth_->line, run_) != 0;
}

void Capture::start() {
    if (run_) return;
    view_ = {CaptureState::opening};
    ++runs_;
    audio_.reset();
    try {
        auto run = std::make_shared<Run>(limits_);
        // Reserva o limite antes de abrir a fonte. Nenhuma cópia por crescimento.
        run->samples.reserve(limits_.samples);
        run->id = run->queue.open().value();
        run_ = run;
        hire();
        std::lock_guard lock(booth_->mutex);
        booth_->line.push_back(std::move(run));
        booth_->ready.notify_all();
    } catch (const std::exception&) {
        run_.reset();
        view_ = {CaptureState::failed, CaptureError::failed};
    }
}

void Capture::stop() {
    if (!run_) return;
    run_->stop.request_stop();
    // A fonte anterior ainda fecha. Este trecho termina vazio sem esperar por ela.
    if (withdraw()) {
        (void)run_->queue.seal(run_->id);
        std::lock_guard lock(run_->mutex);
        run_->finished = true;
    }
    view_.state = CaptureState::stopping;
}

void Capture::cancel() {
    audio_.reset();
    if (!run_) return;
    run_->stop.request_stop();
    withdraw();
    (void)run_->queue.cancel(run_->id);
    run_.reset();
    view_.state = CaptureState::idle;
    view_.peak = 0;
}

const CaptureView& Capture::poll() {
    if (!run_) return view_;
    // Mantém a captura viva até soltar a trava, mesmo ao encerrá-la aqui.
    const auto current = run_;
    auto& run = *current;
    AudioFrame frame;
    int peak = -1;
    while (!run.ending) {
        const auto result = run.queue.take(run.id, frame);
        if (result.status == AudioStatus::empty) break;
        if (result.status != AudioStatus::ok) {
            run.ending = result.status;
            break;
        }
        const auto kept = (std::min)(frame.valid, limits_.samples - run.samples.size());
        run.samples.insert(run.samples.end(), frame.samples.begin(), frame.samples.begin() + kept);
        view_.samples += kept;
        if (kept < frame.valid) view_.limited = true;
        for (std::size_t i = 0; i < kept; ++i)
            peak = (std::max)(peak, std::abs(int{frame.samples[i]}));
    }
    if (peak >= 0) view_.peak = peak;
    if (!run.stop.stop_requested() && run.samples.size() == limits_.samples) view_.limited = true;
    if (view_.limited && !run.stop.stop_requested()) stop();

    std::lock_guard lock(run.mutex);
    if (run.first) {
        view_.latency = std::chrono::duration_cast<std::chrono::milliseconds>(*run.first - run.started);
        view_.initial_warning = run.warning;
        view_.initial_position = run.position;
    }
    if (run.recording && view_.state == CaptureState::opening) view_.state = CaptureState::recording;
    if (run.ending && run.finished) {
        view_.error = run.error;
        if (run.error == CaptureError::none && *run.ending != AudioStatus::end)
            view_.error = CaptureError::failed;
        // O trecho já estava completo quando a falha ocorreu.
        if (view_.limited) view_.error = CaptureError::none;
        view_.state = view_.error == CaptureError::none ? CaptureState::done : CaptureState::failed;
        view_.peak = 0;
        if (view_.state == CaptureState::done && !run.samples.empty())
            audio_ = std::make_shared<const std::vector<std::int16_t>>(std::move(run.samples));
        run_.reset();
    }
    return view_;
}

Audio Capture::copy(std::size_t begin, std::size_t end) const {
    if (!run_ || begin >= end || end > run_->samples.size()) return {};
    const auto first = run_->samples.begin();
    return std::make_shared<const std::vector<std::int16_t>>(first + begin, first + end);
}

CaptureError Capture::listen(Run& run, CaptureSource& source, std::optional<AudioConverter>& converter) {
    const auto opened = Clock::now();
    auto heard = opened;
    AudioTime last{};
    bool started = false;
    while (!run.stop.stop_requested()) {
        auto reading = source.read();
        if (reading.error != CaptureError::none) return reading.error;
        if (!reading.packet) {
            if (Clock::now() - heard >= run.stall) return CaptureError::stalled;
            continue;
        }
        heard = Clock::now();
        auto& packet = *reading.packet;
        // Sem instante confiável, a posição sustenta a continuidade.
        if (!reading.timed)
            packet.first_sample = started ? last + std::chrono::nanoseconds(1) : opened;
        if (!started) {
            std::lock_guard lock(run.mutex);
            run.first = packet.first_sample;
            run.warning = packet.discontinuity;
            run.position = packet.position;
        }
        started = true;
        last = packet.first_sample;
        const auto result = converter->push(packet);
        if (result.status != AudioStatus::ok) return translate(result.status);
    }
    return CaptureError::none;
}

void Capture::work(std::shared_ptr<Booth> booth, SourceFactory factory, SourceWarmth warm) {
    // Sem o preparo, a primeira abertura só pode demorar mais.
    try { if (warm) warm(); }
    catch (...) {}
    std::unique_lock lock(booth->mutex);
    while (true) {
        booth->ready.wait(lock, [&] { return booth->leaving || !booth->line.empty(); });
        if (booth->line.empty()) break;
        const auto run = std::move(booth->line.front());
        booth->line.pop_front();
        booth->busy = true;
        lock.unlock();
        record(*run, factory);
        booth->busy = false;
        {
            std::lock_guard guard(run->mutex);
            run->finished = true;
        }
        lock.lock();
    }
    booth->working = false;
    booth->ready.notify_all();
}

void Capture::record(Run& run, const SourceFactory& factory) {
    auto error = CaptureError::none;
    if (run.stop.stop_requested()) {
        (void)run.queue.seal(run.id);
        return;
    }
    std::unique_ptr<CaptureSource> source;
    std::optional<AudioConverter> converter;
    bool open = false;
    try {
        source = factory();
        SourceFormat format{};
        error = source ? source->open(format) : CaptureError::failed;
        open = error == CaptureError::none;
        if (open) {
            converter.emplace(run.queue, run.id, format);
            error = translate(converter->status().status);
        }
        if (open && error == CaptureError::none) {
            {
                std::lock_guard lock(run.mutex);
                run.recording = true;
            }
            error = listen(run, *source, converter);
        }
    } catch (...) {
        error = CaptureError::failed;
    }

    // Fecha antes de liberar o fim da fila para o host.
    try {
        if (open) source->close();
        source.reset();
    } catch (...) {
        error = CaptureError::failed;
    }
    // Uma falha anterior da fila prevalece sobre estas chamadas.
    if (error != CaptureError::none) {
        if (converter) (void)converter->abort(AudioStatus::source_failed);
        else (void)run.queue.fail(run.id, AudioStatus::source_failed);
    } else if (converter) {
        error = translate(converter->finish().status);
    } else {
        (void)run.queue.seal(run.id);
    }

    std::lock_guard lock(run.mutex);
    run.error = error;
}

struct LevelTest::Run {
    std::stop_source stop;
    std::mutex mutex;
    std::condition_variable ended;
    bool finished = false;
    std::atomic<bool> open = false;
    std::atomic<float> peak = 0;
    std::atomic<CaptureError> error = CaptureError::none;
    // Conta do primeiro instante com a fonte aberta.
    std::atomic<Clock::time_point> until = Clock::time_point{};
};

namespace {
float loudest(const AudioPacket& packet, SampleEncoding encoding) {
    if (packet.silent) return 0;
    float peak = 0;
    if (encoding == SampleEncoding::pcm16) {
        for (std::size_t at = 0; at + 2 <= packet.data.size(); at += 2) {
            std::int16_t value;
            std::memcpy(&value, packet.data.data() + at, 2);
            peak = (std::max)(peak, std::abs(value / 32768.f));
        }
    } else for (std::size_t at = 0; at + 4 <= packet.data.size(); at += 4) {
        float value;
        std::memcpy(&value, packet.data.data() + at, 4);
        if (std::isfinite(value)) peak = (std::max)(peak, std::abs(value));
    }
    return (std::min)(peak, 1.f);
}
} // namespace

void LevelTest::listen(Run& run, const SourceFactory& factory, std::chrono::milliseconds longest) {
    const auto source = factory ? factory() : nullptr;
    SourceFormat format{};
    if (const auto error = source ? source->open(format) : CaptureError::failed; error != CaptureError::none) {
        run.error = error;
        return;
    }
    const auto begun = Clock::now();
    run.until = begun + longest;
    run.open = true;
    auto heard = begun;
    try {
        while (!run.stop.stop_requested() && Clock::now() < begun + longest) {
            const auto reading = source->read();
            if (reading.error != CaptureError::none) {
                run.error = reading.error;
                break;
            }
            // Sem pacote por um tempo, o nível volta a zero.
            if (reading.packet) {
                run.peak = loudest(*reading.packet, format.encoding);
                heard = Clock::now();
            } else if (Clock::now() - heard > std::chrono::milliseconds(200)) run.peak = 0;
        }
    } catch (...) {
        run.error = CaptureError::failed;
    }
    source->close();
    run.peak = 0;
    run.open = false;
}

void LevelTest::start(SourceFactory factory) {
    if (!stop()) return;
    auto run = std::make_shared<Run>();
    run_ = run;
    try {
        std::thread([run, factory = std::move(factory), longest = longest_] {
            try { listen(*run, factory, longest); }
            catch (...) { run->error = CaptureError::failed; }
            std::lock_guard lock(run->mutex);
            run->finished = true;
            run->ended.notify_all();
        }).detach();
    } catch (const std::exception&) {
        run->error = CaptureError::failed;
        run->finished = true;
    }
}

bool LevelTest::stop() {
    if (!run_) return true;
    run_->stop.request_stop();
    std::unique_lock lock(run_->mutex);
    // Uma leitura espera até 20 ms. Mais que isto é um driver travado, que não pode segurar a janela.
    if (!run_->ended.wait_for(lock, std::chrono::milliseconds(500), [&] { return run_->finished; })) return false;
    lock.unlock();
    run_.reset();
    return true;
}

LevelTest::View LevelTest::view() const {
    if (!run_) return {};
    View view;
    {
        std::lock_guard lock(run_->mutex);
        view.running = !run_->finished;
    }
    view.open = run_->open;
    view.peak = run_->peak;
    view.error = run_->error;
    const auto left = view.open ? run_->until.load() - Clock::now() : Clock::duration(longest_);
    view.left = static_cast<int>(std::clamp<long long>(std::chrono::ceil<std::chrono::seconds>(left).count(), 0, 999));
    return view;
}
} // namespace enuncy
