#include "audio_queue.hpp"

#include <algorithm>
#include <stdexcept>

namespace enuncy {
using enum AudioStatus;

AudioQueue::AudioQueue(std::size_t capacity) : ring_(capacity) {
    if (!capacity) throw std::invalid_argument("zero audio capacity");
}

std::optional<Generation> AudioQueue::open() {
    std::lock_guard lock(mutex_);
    if (active_ && !drained_) return {};
    active_ = true;
    sealed_ = drained_ = partial_ = false;
    result_ = {ok};
    next_ = 0;
    head_ = count_ = 0;
    return ++generation_;
}

AudioResult AudioQueue::offer(Generation id, std::uint64_t sequence,
                              AudioTime first_sample, std::span<const std::int16_t> samples) {
    std::lock_guard lock(mutex_);
    if (!active_ || id != generation_) return {stale};
    if (sealed_) return result_.refused ? result_ : AudioResult{closed};

    const auto fail = [&](AudioStatus reason) {
        sealed_ = true;
        result_ = {reason, sequence};
        return result_;
    };
    if (sequence != next_) return fail(bad_sequence);
    if (next_ && first_sample <= last_) return fail(bad_time);
    if (partial_ || samples.empty() || samples.size() > Pcm{}.size()) return fail(bad_size);
    if (count_ == ring_.size()) return fail(full);

    auto& slot = ring_[(head_ + count_) % ring_.size()];
    slot = {id, sequence, first_sample, samples.size(), {}};
    std::copy(samples.begin(), samples.end(), slot.samples.begin());
    partial_ = samples.size() < slot.samples.size();
    last_ = first_sample;
    ++count_;
    ++next_;
    return {ok};
}

AudioResult AudioQueue::seal(Generation id) {
    std::lock_guard lock(mutex_);
    if (!active_ || id != generation_) return {stale};
    sealed_ = true;
    return result_;
}

AudioResult AudioQueue::fail(Generation id, AudioStatus reason) {
    std::lock_guard lock(mutex_);
    if (!active_ || id != generation_) return {stale};
    if (sealed_) return result_.refused ? result_ : AudioResult{closed};
    sealed_ = true;
    result_ = {reason, next_};
    return result_;
}

AudioResult AudioQueue::take(Generation id, AudioFrame& output) {
    std::lock_guard lock(mutex_);
    if (!active_ || id != generation_) return {stale};
    if (count_) {
        output = ring_[head_];
        ring_[head_] = {};
        head_ = (head_ + 1) % ring_.size();
        --count_;
        return {ok};
    }
    if (!sealed_) return {empty};
    if (drained_) return result_.refused ? result_ : AudioResult{closed};
    drained_ = true;
    return result_.refused ? result_ : AudioResult{end};
}

AudioResult AudioQueue::cancel(Generation id) {
    std::lock_guard lock(mutex_);
    if (!active_ || id != generation_) return {stale};
    active_ = false;
    std::fill(ring_.begin(), ring_.end(), AudioFrame{});
    count_ = 0;
    return {ok};
}
} // namespace enuncy
