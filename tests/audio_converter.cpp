#include "audio_converter.hpp"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <functional>
#include <iostream>
#include <limits>
#include <numbers>
#include <string_view>

using namespace enuncy;
using namespace std::chrono_literals;
using enum AudioStatus;
using enum SampleEncoding;

namespace {
void check(bool condition, int line) {
    if (!condition) {
        std::cerr << "audio_converter.cpp:" << line << '\n';
        std::abort();
    }
}
#define CHECK(condition) check((condition), __LINE__)

using Bytes = std::vector<std::byte>;
using Signal = std::function<double(std::size_t frame, unsigned channel)>;
using Samples = std::vector<std::int16_t>;

Bytes encode(SourceFormat format, std::size_t frames, const Signal& signal) {
    Bytes bytes;
    const auto append = [&](auto value) {
        const auto at = bytes.size();
        bytes.resize(at + sizeof(value));
        std::memcpy(bytes.data() + at, &value, sizeof(value));
    };
    for (std::size_t i = 0; i < frames; ++i)
        for (unsigned channel = 0; channel < format.channels; ++channel) {
            const double value = signal(i, channel);
            if (format.encoding == pcm16)
                append(static_cast<std::int16_t>(std::lround(std::clamp(value * 32768, -32768.0, 32767.0))));
            else
                append(static_cast<float>(value));
        }
    return bytes;
}

struct Source {
    SourceFormat format;
    AudioQueue queue;
    Generation id;
    AudioConverter converter;
    std::uint64_t position = 9000;  // A fonte pode começar em qualquer posição.
    AudioTime now{1s};

    explicit Source(SourceFormat f, std::size_t capacity = 3000)
        : format(f), queue(capacity), id(queue.open().value()), converter(queue, id, f) {}

    AudioPacket packet(std::size_t frames, std::span<const std::byte> data, bool silent = false) const {
        return {position, now, frames, data, silent};
    }

    void advance(std::size_t frames) {
        position += frames;
        now += std::chrono::microseconds(frames * 1000000 / format.rate);
    }

    AudioResult send(std::size_t frames, std::span<const std::byte> data, bool silent = false) {
        const auto result = converter.push(packet(frames, data, silent));
        advance(frames);
        return result;
    }

    // Tamanhos usados em rodízio, com o último bloco cortado.
    void stream(const Bytes& bytes, std::vector<std::size_t> blocks) {
        const auto width = format.channels * (format.encoding == pcm16 ? 2 : 4);
        const auto total = bytes.size() / width;
        for (std::size_t at = 0, i = 0; at < total; ++i) {
            const auto frames = std::min(blocks[i % blocks.size()], total - at);
            CHECK(send(frames, std::span{bytes}.subspan(at * width, frames * width)).status == ok);
            at += frames;
        }
    }

    // Consome até o resultado final, conferindo sequência, instante e tamanho.
    Samples drain(AudioStatus expected) {
        Samples output;
        AudioFrame frame{};
        AudioResult result{ok};
        for (std::uint64_t index = 0;; ++index) {
            result = queue.take(id, frame);
            if (result.status != ok) break;
            CHECK(output.size() == index * 320);
            CHECK(frame.sequence == index && frame.first_sample == AudioTime{1s} + index * 20ms);
            output.insert(output.end(), frame.samples.begin(), frame.samples.begin() + frame.valid);
        }
        CHECK(result.status == expected);
        CHECK(output.size() == converter.totals().emitted);
        return output;
    }

    Samples finish() {
        CHECK(converter.finish().status == ok);
        CHECK(converter.finish().status == closed);
        return drain(end);
    }
};

Samples convert(SourceFormat format, std::size_t frames, const Signal& signal,
                std::vector<std::size_t> blocks) {
    Source source(format);
    source.stream(encode(format, frames, signal), std::move(blocks));
    auto output = source.finish();
    CHECK(source.converter.totals().received == frames && source.converter.totals().silent == 0);
    return output;
}

bool close(const Samples& a, const Samples& b, int tolerance) {
    return std::equal(a.begin(), a.end(), b.begin(), b.end(),
                      [=](int x, int y) { return std::abs(x - y) <= tolerance; });
}

int peak(const Samples& samples, std::size_t from = 0, std::size_t to = SIZE_MAX) {
    int value = 0;
    for (auto i = from; i < std::min(to, samples.size()); ++i)
        value = std::max(value, std::abs(static_cast<int>(samples[i])));
    return value;
}

Signal sine(unsigned rate, double frequency, double level) {
    return [=](std::size_t i, unsigned) {
        return level * std::sin(2 * std::numbers::pi * frequency * static_cast<double>(i) / rate);
    };
}

void tone(unsigned rate) {
    const SourceFormat format{pcm16, rate, 2};
    const auto signal = sine(rate, 1000, 0.5);
    const auto whole = convert(format, rate, signal, {rate});
    const auto blocks = convert(format, rate, signal, {127, 511});
    CHECK(whole.size() == 50 * 320);
    CHECK(close(whole, blocks, 1));

    int cycles = 0;
    for (std::size_t i = 1; i < whole.size(); ++i) cycles += whole[i - 1] < 0 && whole[i] >= 0;
    CHECK(std::abs(cycles - 1000) <= 1);
    // Longe das bordas, a saída acompanha o tom ideal sem deslocamento.
    const auto ideal = sine(16000, 1000, 0.5);
    for (std::size_t i = 100; i < whole.size() - 100; ++i)
        CHECK(std::abs(whole[i] - ideal(i, 0) * 32768) <= 4);
}

void formats() {
    for (unsigned rate : {44100u, 48000u}) {
        const auto signal = sine(rate, 440, 0.25);
        const auto reference = convert({pcm16, rate, 1}, 5000, signal, {5000});
        CHECK(peak(reference) > 8000);
        for (const auto& format : {SourceFormat{pcm16, rate, 2}, SourceFormat{float32, rate, 1},
                                   SourceFormat{float32, rate, 2}})
            CHECK(close(reference, convert(format, 5000, signal, {1, 480, 7}), 1));
        // Um canal mudo reduz a mistura à metade.
        const auto left = convert({float32, rate, 2}, 5000,
            [&](std::size_t i, unsigned channel) { return channel ? 0 : signal(i, 0); }, {480});
        const auto half = convert({float32, rate, 1}, 5000, sine(rate, 440, 0.125), {480});
        CHECK(close(left, half, 1));
    }
}

void silence() {
    for (unsigned rate : {44100u, 48000u})
        for (auto encoding : {pcm16, float32}) {
            const SourceFormat format{encoding, rate, 2};
            const auto zeros = convert(format, rate, [](std::size_t, unsigned) { return 0.0; }, {127, 511});
            CHECK(zeros.size() == 16000 && peak(zeros) == 0);
        }

    // O conteúdo de um pacote marcado como silêncio não chega à saída.
    const SourceFormat format{float32, 48000, 2};
    const auto loud = encode(format, 4800, [](std::size_t, unsigned) { return 0.5; });
    Source marked(format);
    CHECK(marked.send(4800, loud, true).status == ok);
    CHECK(marked.send(4800, {}, true).status == ok);
    const auto quiet = marked.finish();
    CHECK(quiet.size() == 3200 && peak(quiet) == 0);
    CHECK(marked.converter.totals().silent == 9600);

    // Silêncio no meio ocupa o mesmo tempo que zeros explícitos.
    Source mixed(format), explicit_zeros(format);
    const Bytes zeros(loud.size());
    for (auto* source : {&mixed, &explicit_zeros}) {
        CHECK(source->send(4800, loud).status == ok);
        CHECK((source == &mixed ? source->send(4800, {}, true) : source->send(4800, zeros)).status == ok);
        CHECK(source->send(4800, loud).status == ok);
    }
    const auto output = mixed.finish();
    CHECK(output == explicit_zeros.finish());
    CHECK(output.size() == 4800 && peak(output, 1700, 3100) == 0);
    CHECK(output[800] == 16384 && output[4000] == 16384);
    CHECK(mixed.converter.totals().received == 14400 && mixed.converter.totals().silent == 4800);
}

void opposite() {
    for (unsigned rate : {44100u, 48000u})
        for (auto encoding : {pcm16, float32}) {
            const auto signal = sine(rate, 1000, 0.5);
            const auto output = convert({encoding, rate, 2}, rate,
                [&](std::size_t i, unsigned channel) { return channel ? -signal(i, 0) : signal(i, 0); },
                {127, 511});
            CHECK(output.size() == 16000 && peak(output) == 0);
        }
}

void impulse() {
    for (unsigned rate : {44100u, 48000u}) {
        const auto at = [&](std::size_t target) {
            const Signal signal = [=](std::size_t i, unsigned) { return i == target ? 0.9 : 0.0; };
            const auto whole = convert({float32, rate, 2}, rate, signal, {rate});
            CHECK(whole.size() == 16000);
            CHECK(close(whole, convert({float32, rate, 2}, rate, signal, {127, 511}), 1));
            return whole;
        };
        // Pico esperado do filtro para um único quadro da fonte.
        const double expected = 0.9 * 32768 * 2 * 7450 / rate;
        const auto first = at(0), last = at(rate - 1), middle = at(rate / 2);
        CHECK(std::abs(first[0] - expected) < expected * 0.01);
        CHECK(std::abs(middle[8000] - expected) < expected * 0.01);
        CHECK(peak(first, 0, 1) == peak(first) && peak(first, 100) == 0);
        // O último quadro cai entre as saídas 15.999 e 16.000. A resposta segue o seno cardinal.
        const double offset = rate - 1 - 15999.0 * rate / 16000;
        const double x = 2 * std::numbers::pi * 7450 / rate * offset;
        CHECK(std::abs(last[15999] - expected * std::sin(x) / x) < expected * 0.01);
        CHECK(peak(last, 15999) == peak(last) && peak(last, 0, 15900) == 0);
    }
}

void saturation() {
    for (unsigned rate : {44100u, 48000u}) {
        const auto constant = [&](double left, double right) {
            const auto output = convert({float32, rate, 2}, rate / 10,
                [=](std::size_t, unsigned channel) { return channel ? right : left; }, {480});
            CHECK(output.size() == 1600);
            return output[800];
        };
        CHECK(constant(2, 2) == 32767);
        CHECK(constant(-2, -2) == -32768);
        CHECK(constant(1, 1) == 32767);
        CHECK(constant(-1, -1) == -32768);
        // Excesso que se compensa na mistura não satura antes dela.
        CHECK(constant(1.5, -0.5) == 16384);
        const double huge = std::numeric_limits<float>::max();
        CHECK(constant(huge, huge) == 32767);
    }
}

void alias() {
    for (unsigned rate : {44100u, 48000u})
        for (double frequency : {8500.0, 10000.0, 15000.0}) {
            const auto output = convert({float32, rate, 1}, rate, sine(rate, frequency, 0.5), {480});
            CHECK(peak(output, 100, output.size() - 100) <= 8);
        }
}

void tail() {
    for (unsigned rate : {44100u, 48000u})
        for (std::size_t frames : {std::size_t{1}, std::size_t{2}, std::size_t{127}, std::size_t{128},
                                   std::size_t{129}, std::size_t{961}, std::size_t{44099}}) {
            const SourceFormat format{pcm16, rate, 1};
            Source source(format);
            source.stream(encode(format, frames, [](std::size_t, unsigned) { return 0.5; }), {511, 127});
            // Antes de encerrar, só falta o que depende do atraso do filtro.
            const auto ready = frames <= AudioConverter::delay ? 0
                : ((frames - AudioConverter::delay) * 16000 + rate - 1) / rate;
            CHECK(source.converter.totals().emitted == ready);
            const auto output = source.finish();
            CHECK(output.size() == (frames * 16000 + rate - 1) / rate);
            const auto& totals = source.converter.totals();
            CHECK(totals.received == frames && totals.silent == 0);
            CHECK(totals.tail > 0 && totals.tail <= AudioConverter::delay);
        }
    Source empty({pcm16, 48000, 1});
    CHECK(empty.finish().empty());
    CHECK(empty.converter.totals().tail == 0);
    CHECK(empty.converter.push(empty.packet(1, {}, true)).status == closed);
}

void format() {
    for (const auto& bad : {SourceFormat{static_cast<SampleEncoding>(7), 48000, 2},
                            SourceFormat{pcm16, 0, 2}, SourceFormat{pcm16, 22050, 2},
                            SourceFormat{pcm16, 48000, 0}, SourceFormat{float32, 48000, 3}}) {
        Source source(bad);
        CHECK(source.converter.status().status == bad_format);
        const auto result = source.converter.push(source.packet(1, {}, true));
        CHECK(result.status == bad_format && result.refused == 0u);
        CHECK(source.converter.finish().status == bad_format);
        CHECK(source.drain(bad_format).empty());
    }

    const SourceFormat valid{float32, 48000, 2};
    const auto bytes = encode(valid, 480, [](std::size_t, unsigned) { return 0.5; });
    const auto reject = [&](std::size_t frames, std::span<const std::byte> data, AudioStatus reason) {
        Source source(valid);
        CHECK(source.send(480, bytes).status == ok);
        CHECK(source.converter.push(source.packet(frames, data)).status == reason);
        CHECK(source.converter.totals().received == 480);
        CHECK(source.drain(reason).size() == 160);
    };
    reject(0, {}, bad_size);
    reject(480, std::span{bytes}.first(bytes.size() - 1), bad_size);
    reject(479, bytes, bad_size);
    reject(481, bytes, bad_size);
    for (double value : {std::numeric_limits<double>::quiet_NaN(), std::numeric_limits<double>::infinity()})
        reject(480, encode(valid, 480, [=](std::size_t i, unsigned) { return i == 479 ? value : 0; }),
               bad_format);
}

void gap() {
    const SourceFormat format{pcm16, 44100, 2};
    const auto bytes = encode(format, 4410, sine(44100, 1000, 0.5));
    const auto prefix = convert(format, 4410, sine(44100, 1000, 0.5), {4410});
    CHECK(prefix.size() == 1600);
    const auto broken = [&](const std::function<void(AudioPacket&)>& change) {
        Source source(format);
        // O aviso no primeiro pacote não separa áudio aceito.
        auto packet = source.packet(4410, bytes);
        packet.discontinuity = true;
        CHECK(source.converter.push(packet).status == ok);
        source.advance(4410);
        packet = source.packet(4410, bytes);
        change(packet);
        const auto result = source.converter.push(packet);
        CHECK(result.status == discontinuity && result.refused == 5u);
        CHECK(source.converter.push(source.packet(4410, bytes)).status == discontinuity);
        CHECK(source.converter.finish().status == discontinuity);
        CHECK(!source.queue.open());
        // Todo o áudio anterior à lacuna fica disponível, sem fim normal.
        CHECK(source.drain(discontinuity) == prefix);

        // Um novo trecho recomeça limpo na mesma fila.
        const auto next = source.queue.open().value();
        AudioConverter retry(source.queue, next, format);
        CHECK(retry.push({0, AudioTime{1s}, 4410, bytes}).status == ok);
        CHECK(retry.finish().status == ok);
        CHECK(source.converter.push(source.packet(4410, bytes)).status == discontinuity);
        AudioFrame frame{};
        for (int i = 0; i < 5; ++i) {
            CHECK(source.queue.take(next, frame).status == ok);
            CHECK(std::equal(frame.samples.begin(), frame.samples.end(), prefix.begin() + i * 320));
        }
        CHECK(source.queue.take(next, frame).status == end);
    };
    broken([](AudioPacket& p) { p.position += 1; });
    broken([](AudioPacket& p) { p.position -= 1; });
    broken([](AudioPacket& p) { p.discontinuity = true; });
    broken([](AudioPacket& p) { p.first_sample = AudioTime{1s}; });
    broken([](AudioPacket& p) { p.position += 441; p.silent = true; });
}

void queue() {
    const SourceFormat format{pcm16, 48000, 1};
    const auto bytes = encode(format, 9600, sine(48000, 1000, 0.5));
    Source full_queue(format, 2);
    const auto result = full_queue.converter.push(full_queue.packet(9600, bytes));
    CHECK(result.status == full && result.refused == 2u);
    CHECK(full_queue.converter.finish().status == full);
    AudioFrame frame{};
    for (int i = 0; i < 2; ++i) CHECK(full_queue.queue.take(full_queue.id, frame).status == ok);
    CHECK(full_queue.queue.take(full_queue.id, frame).status == full);

    Source cancelled(format);
    CHECK(cancelled.send(9600, bytes).status == ok);
    CHECK(cancelled.queue.cancel(cancelled.id).status == ok);
    CHECK(cancelled.queue.fail(cancelled.id, discontinuity).status == stale);
    const auto next = cancelled.queue.open().value();
    CHECK(cancelled.send(9600, bytes).status == stale);
    CHECK(cancelled.converter.finish().status == stale);
    CHECK(cancelled.queue.take(next, frame).status == empty);
    CHECK(cancelled.queue.seal(next).status == ok);
    CHECK(cancelled.queue.fail(next, discontinuity).status == closed);
    CHECK(cancelled.queue.take(next, frame).status == end);
}
} // namespace

int main(int argc, char** argv) {
    if (argc != 2) return 1;
    const std::string_view scenario = argv[1];
    if (scenario == "tone_44100") tone(44100);
    else if (scenario == "tone_48000") tone(48000);
    else if (scenario == "formats") formats();
    else if (scenario == "silence") silence();
    else if (scenario == "opposite") opposite();
    else if (scenario == "impulse") impulse();
    else if (scenario == "saturation") saturation();
    else if (scenario == "alias") alias();
    else if (scenario == "tail") tail();
    else if (scenario == "format") format();
    else if (scenario == "gap") gap();
    else if (scenario == "queue") queue();
    else return 1;
}
