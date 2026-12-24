#include "capture.hpp"

#include <algorithm>
#include <cstdlib>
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
} // namespace enuncy
