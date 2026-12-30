#pragma once

#include <chrono>
#include <deque>
#include <optional>

namespace akira::play {

/// Notices a connection that stays bad for a while, as opposed to a hiccup,
/// and says so rarely enough to be listened to.
class WeakLink {
public:
    using Clock = std::chrono::steady_clock;

    /// How much of the recent past is judged.
    static constexpr std::chrono::seconds window{12};
    /// How much of it must have been bad.
    static constexpr double share = 0.6;
    /// The start of a game is always a little rough.
    static constexpr std::chrono::seconds grace{15};
    static constexpr std::chrono::minutes between{4};
    static constexpr int most = 3;

    void begin(Clock::time_point now);
    /// The connection stopped altogether: that is another matter, told elsewhere.
    void interrupt() { seen.clear(); }

    /// @param bad Whether the picture suffers from the network right now.
    /// @return Whether to tell the player now.
    [[nodiscard]] bool sample(bool bad, Clock::time_point now);

private:
    struct Moment {
        Clock::time_point at;
        bool bad;
    };

    std::deque<Moment> seen;
    Clock::time_point quietUntil{};
    int told = 0;
};

}
