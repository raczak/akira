#pragma once

#include <chrono>

namespace akira::play {

/// Opens the menu over the game once the player has held long enough.
class MenuHold {
public:
    using Clock = std::chrono::steady_clock;

    /// Longer than any press meant for the game, short enough not to feel broken.
    static constexpr std::chrono::milliseconds buttonTime{1000};
    /// Three fingers never happen by chance, so they need not wait as long.
    static constexpr std::chrono::milliseconds touchTime{350};
    /// When the screen starts telling the player to keep holding.
    static constexpr std::chrono::milliseconds hintAfter{250};

    bool update(bool pressed, Clock::time_point now, std::chrono::milliseconds needed = buttonTime);
    bool held() const { return holding; }
    /// How far along the hold is, from 0 to 1; 0 while it is too short to mention.
    float progress(Clock::time_point now) const;

private:
    Clock::time_point start;
    std::chrono::milliseconds needed = buttonTime;
    bool holding = false;
    bool spent = false;
};

}
