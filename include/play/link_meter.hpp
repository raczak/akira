#pragma once

#include <chrono>
#include <cstdint>
#include <optional>
#include <vector>

#include "play/stream_picture.hpp"
#include "play/stream_stats.hpp"

namespace akira::play {

/// What the way to the console did over a few seconds of play.
struct LinkWindow {
    StreamPicture picture;
    double receivedMbps = 0.0;
    /// The usual round trip, and one that only a tenth of the samples went over, in milliseconds.
    double roundTrip = 0.0;
    double slowRoundTrip = 0.0;
    double lossPercent = 0.0;
    std::uint64_t picturesLost = 0;
    double decodeMs = 0.0;
    /// The Switch itself could not keep up with the pictures.
    bool overloaded = false;
};

/// Turns the running numbers of a game into windows that can be compared.
class LinkMeter {
public:
    using Clock = std::chrono::steady_clock;

    static constexpr std::chrono::seconds window{5};
    /// The start of a game says more about the start than about the network.
    static constexpr std::chrono::seconds grace{10};
    static constexpr std::size_t leastSamples = 6;
    /// Akira was put aside meanwhile, and the numbers of before and after do not belong together.
    static constexpr std::chrono::seconds longestGap{2};

    void begin(Clock::time_point now);
    /// What was being measured is not worth keeping: the connection stopped, or the picture did.
    void interrupt(Clock::time_point now);

    [[nodiscard]] auto sample(const StreamStats& stats, Clock::time_point now) -> std::optional<LinkWindow>;

private:
    void restart();
    auto closed(const StreamStats& last) const -> LinkWindow;

    Clock::time_point quietUntil{};
    std::optional<Clock::time_point> since;
    Clock::time_point seen{};
    std::uint64_t lostBefore = 0;
    std::uint64_t dropsBefore = 0;
    std::uint64_t picturesBefore = 0;
    std::vector<double> trips;
    double received = 0.0;
    double loss = 0.0;
    double decoding = 0.0;
    std::size_t samples = 0;
};

}
