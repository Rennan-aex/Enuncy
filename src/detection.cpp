#include "detection.hpp"

#include <algorithm>
#include <exception>

namespace enuncy {
Detection detect(std::span<const std::int16_t> audio, const Detector& detector, std::size_t margin) {
    try {
        const auto found = detector(audio);
        if (!found) return {Voice::failed};
        Detection result{Voice::absent};
        std::size_t last = 0;
        for (const auto& voice : *found) {
            if (voice.begin < last || voice.begin >= voice.end || voice.end > audio.size())
                return {Voice::failed};
            last = voice.end;
            const auto begin = voice.begin - (std::min)(voice.begin, margin);
            const auto end = voice.end + (std::min)(audio.size() - voice.end, margin);
            auto& joined = result.intervals;
            if (!joined.empty() && begin <= joined.back().end) joined.back().end = end;
            else joined.push_back({begin, end});
        }
        if (!result.intervals.empty()) result.voice = Voice::present;
        return result;
    } catch (const std::exception&) {
        return {Voice::failed};
    }
}
} // namespace enuncy
