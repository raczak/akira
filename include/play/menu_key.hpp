#pragma once

#include <chrono>
#include <cstdint>
#include <optional>

#include "play/menu_hold.hpp"

namespace akira::play {

/// Tells a press of the button that also opens the menu from a hold.
///
/// The game only learns about a press once it is over: a hold belongs to the
/// menu, and sending it on would open the console's own menu underneath.
class MenuKey {
public:
    using Clock = MenuHold::Clock;

    /// How long the game sees a press that has already ended.
    static constexpr std::chrono::milliseconds tap{100};

    /// @return Whether the game should see the button down now.
    auto update(bool down, Clock::time_point now) -> bool
    {
        if (down)
        {
            if (!since)
                since = now;
            return false;
        }
        if (since && now - *since < MenuHold::buttonTime)
            tapUntil = now + tap;
        since.reset();
        return now < tapUntil;
    }

    void forget()
    {
        since = Clock::time_point{};
        tapUntil = {};
    }

private:
    std::optional<Clock::time_point> since;
    Clock::time_point tapUntil{};
};

/// Keeps buttons that were pressed for the menu from reaching the game
/// when it takes over again: each counts only once it has been let go.
class ReleaseFirst {
public:
    void arm() { armed = true; }

    auto filter(std::uint64_t held) -> std::uint64_t
    {
        kept = armed ? held : kept & held;
        armed = false;
        return held & ~kept;
    }

private:
    bool armed = false;
    std::uint64_t kept = 0;
};

}
