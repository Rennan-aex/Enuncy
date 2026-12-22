#include "audio_queue.hpp"

#include <barrier>
#include <cstdlib>
#include <iostream>
#include <stdexcept>
#include <string_view>
#include <thread>

using namespace enuncy;
using namespace std::chrono_literals;
using enum AudioStatus;

namespace {
void check(bool condition, int line) {
    if (!condition) {
        std::cerr << "audio_queue.cpp:" << line << '\n';
        std::abort();
    }
}
#define CHECK(condition) check((condition), __LINE__)

struct Stream {
    AudioQueue queue;
    Generation id;
    AudioTime now{1s};
    AudioFrame frame{};

    Stream() : id(queue.open().value()) {}
    explicit Stream(std::size_t capacity) : queue(capacity), id(queue.open().value()) {}

    AudioResult send(std::size_t index, std::size_t valid = 320) {
        Pcm pcm{};
        for (std::size_t i = 0; i < pcm.size(); ++i)
            pcm[i] = static_cast<std::int16_t>((index * 320 + i) % 32768);
        auto result = queue.offer(id, index, now, std::span{pcm}.first(valid));
        now += 20ms;
        return result;
    }

    void receive(std::size_t index, std::size_t valid = 320) {
        CHECK(queue.take(id, frame).status == ok);
        CHECK(frame.generation == id && frame.sequence == index && frame.valid == valid);
        CHECK(frame.first_sample == AudioTime{1s} + 20ms * static_cast<int>(index));
        for (std::size_t i = 0; i < valid; ++i)
            CHECK(frame.samples[i] == static_cast<int>((320 * index + i) % 32768));
        for (auto i = valid; i < 320; ++i) CHECK(frame.samples[i] == 0);
    }

    void finish() {
        CHECK(queue.take(id, frame).status == end);
        CHECK(queue.take(id, frame).status == closed);
    }

    void failure(AudioResult result, AudioStatus reason, std::size_t index) {
        CHECK(result.status == reason && result.refused == index);
        CHECK(queue.seal(id).status == reason);
        CHECK(send(9).refused == index);
        CHECK(!queue.open());
    }
};

void wrap() {
    Stream s(4);
    CHECK(s.queue.take(s.id, s.frame).status == empty);
    for (int i = 0; i < 4; ++i) CHECK(s.send(i).status == ok);
    s.receive(0);
    s.receive(1);
    CHECK(s.send(4).status == ok && s.send(5, 17).status == ok);
    CHECK(s.queue.seal(s.id).status == ok && s.queue.seal(s.id).status == ok);
    CHECK(s.send(6).status == closed);
    for (int i = 2; i < 5; ++i) s.receive(i);
    s.receive(5, 17);
    s.finish();
    CHECK(s.send(6).status == closed);
}

void overflow() {
    Stream s(4);
    for (int i = 0; i < 4; ++i) CHECK(s.send(i).status == ok);
    s.failure(s.send(4), full, 4);
    for (int i = 0; i < 4; ++i) s.receive(i);
    const auto result = s.queue.take(s.id, s.frame);
    CHECK(result.status == full && result.refused == 4);
    CHECK(s.queue.take(s.id, s.frame).status == full);
}

void invalid(std::string_view scenario) {
    Stream s(4);
    CHECK(s.send(0).status == ok);
    const bool regression = scenario == "regression";
    if (regression) s.now -= 21ms;
    const auto reason = regression ? bad_time : bad_sequence;
    const auto index = regression ? 1u : scenario == "jump" ? 2u : 0u;
    s.failure(s.send(index), reason, index);
    s.receive(0);
    CHECK(s.queue.take(s.id, s.frame).status == reason);
}

void sizes() {
    try {
        AudioQueue zero(0);
        CHECK(false);
    } catch (const std::invalid_argument&) {}
    for (std::size_t size : {0, 321}) {
        Stream s(1);
        std::array<std::int16_t, 321> pcm{};
        s.failure(s.queue.offer(s.id, 0, s.now, std::span{pcm}.first(size)), bad_size, 0);
        CHECK(s.queue.take(s.id, s.frame).status == bad_size);
    }
    Stream s(2);
    CHECK(s.send(0, 1).status == ok);
    s.failure(s.send(1), bad_size, 1);
    s.receive(0, 1);
    CHECK(s.queue.take(s.id, s.frame).status == bad_size);
}

void lifecycle() {
    Stream s(1);
    CHECK(s.queue.seal(s.id).status == ok);
    s.finish();
    const auto old = s.id = s.queue.open().value();
    CHECK(s.send(0).status == ok);
    CHECK(s.queue.cancel(old).status == ok);
    CHECK(s.queue.take(old, s.frame).status == stale);
    s.id = s.queue.open().value();
    CHECK(s.id != old);
    CHECK(s.queue.take(s.id, s.frame).status == empty);
    CHECK(s.queue.offer(old, 1, s.now, Pcm{}).status == stale);
    CHECK(s.queue.seal(old).status == stale && s.queue.cancel(old).status == stale);
    s.now = AudioTime{1s};
    CHECK(s.send(0).status == ok);
    CHECK(s.queue.take(old, s.frame).status == stale);
    CHECK(s.queue.seal(s.id).status == ok);
    s.receive(0);
    s.finish();
}

void delay() {
    Stream s;
    std::barrier gate(2);
    std::jthread producer([&] {
        gate.arrive_and_wait();
        for (int i = 0; i < 2000; ++i) CHECK(s.send(i).status == ok);
        gate.arrive_and_wait();
        for (int i = 2000; i < 3000; ++i) CHECK(s.send(i).status == ok);
        CHECK(s.queue.seal(s.id).status == ok);
    });
    gate.arrive_and_wait();
    gate.arrive_and_wait();
    for (int i = 0; i < 2000; ++i) s.receive(i);
    producer.join();
    for (int i = 2000; i < 3000; ++i) s.receive(i);
    s.finish();
}
} // namespace

int main(int argc, char** argv) {
    if (argc != 2) return 1;
    const std::string_view scenario = argv[1];
    if (scenario == "wrap") wrap();
    else if (scenario == "overflow") overflow();
    else if (scenario == "jump" || scenario == "repeat" || scenario == "regression") invalid(scenario);
    else if (scenario == "sizes") sizes();
    else if (scenario == "lifecycle") lifecycle();
    else if (scenario == "delay") delay();
    else return 1;
}
