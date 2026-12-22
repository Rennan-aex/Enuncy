#include "preview.hpp"

namespace enuncy {
void Preview::begin(Id draft, Id version, Id begin_ms) {
    end();
    key_ = {draft, version, begin_ms, 0};
    active_ = true;
}

std::optional<std::size_t> Preview::due(std::uint64_t samples) {
    const auto mark = samples / preview_step;
    if (!active_ || failed_ || mark <= key_.sequence) return {};
    key_.sequence = mark;
    return static_cast<std::size_t>(mark * preview_step);
}

bool Preview::accept(PreviewReply reply) {
    const auto& key = reply.key;
    if (!active_ || failed_ || key.draft != key_.draft || key.version != key_.version ||
        key.begin_ms != key_.begin_ms || key.sequence <= shown_ || key.sequence > key_.sequence) return false;
    shown_ = key.sequence;
    text_ = std::move(reply.text);
    return true;
}

void Preview::fail() {
    if (!active_) return;
    failed_ = true;
    // Um texto parado pareceria atual.
    text_.clear();
}

void PreviewFeed::offer(PreviewWindow window) {
    {
        std::lock_guard lock(mutex_);
        if (failed_ || pause_.stop_requested()) return;
        waiting_ = std::move(window);
    }
    ready_.notify_one();
}

std::optional<PreviewReply> PreviewFeed::take() {
    std::lock_guard lock(mutex_);
    return std::exchange(reply_, std::nullopt);
}

void PreviewFeed::settle() {
    pause_.request_stop();
    std::lock_guard lock(mutex_);
    waiting_.reset();
    reply_.reset();
}

void PreviewFeed::drop() {
    drop_.request_stop();
    settle();
}

bool PreviewFeed::failed() const {
    std::lock_guard lock(mutex_);
    return failed_;
}

bool PreviewFeed::serve(Transcriber& speech) {
    const auto pause = pause_.get_token();
    while (speech) {
        PreviewWindow window;
        {
            std::unique_lock lock(mutex_);
            if (!ready_.wait(lock, pause, [&] { return waiting_.has_value(); }) || pause.stop_requested())
                return true;
            window = std::move(*waiting_);
            waiting_.reset();
        }
        std::string text;
        if (speech.preview(window, pause, drop_.get_token(), text) != Failure::none) break;
        std::lock_guard lock(mutex_);
        // Sem texto, a prévia anterior continua.
        if (!text.empty() && !pause.stop_requested()) reply_ = PreviewReply{window.key, std::move(text)};
    }
    refuse();
    return false;
}

void PreviewFeed::refuse() {
    std::lock_guard lock(mutex_);
    failed_ = true;
    waiting_.reset();
    reply_.reset();
}
} // namespace enuncy
