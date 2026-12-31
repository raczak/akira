#pragma once

#include <chrono>

#include "play/connect_flow.hpp"

namespace akira::play {

/// A game that was running and is being started again: why, what the player is
/// told meanwhile, and when they may stop it.
class ComeBack {
public:
    using Clock = std::chrono::steady_clock;

    enum class Why {
        /// The analysis found the best picture.
        BestPicture,
        /// The analysis tries another picture.
        OtherPicture,
        /// The player asked for an analysis.
        Analysis,
        /// The player changed the picture.
        Settings,
        /// The player took the picture that asks less of the network.
        Lighter,
        Television,
        Vpn,
        /// The console took the code that was typed, for a game that has not played yet.
        Pin,
        /// The connection was lost, or the player wants the game back.
        Connection,
    };

    /// The thumb is still on the buttons of the game: nothing it presses may stop
    /// the return before this long.
    static constexpr std::chrono::seconds unstoppable{10};
    /// A console that was playing a moment ago is neither asleep nor starting up,
    /// so a silence shorter than this says nothing about it.
    static constexpr std::chrono::seconds quiet{20};

    ComeBack(Why why, Clock::time_point since);

    auto why() const -> Why { return reason; }
    /// Whether the app cut the game itself, while the connection was fine.
    auto deliberate() const -> bool;
    auto titleKey() const -> const char*;
    auto promiseKey() const -> const char*;
    auto stoppable(Clock::time_point now) const -> bool { return now - since >= unstoppable; }
    /// What the connection says, without what cannot be true of a console that was playing.
    auto told(ConnectFlow::Ring ring, ConnectFlow::Notice notice, Clock::time_point now) const -> ConnectFlow::Ring;

private:
    Why reason;
    Clock::time_point since;
};

}
