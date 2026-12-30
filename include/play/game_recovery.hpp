#pragma once

#include <chrono>
#include <optional>

namespace akira::play {

/// Follows a game whose connection goes quiet, and decides how often Akira
/// starts it again by itself before asking the player.
class GameRecovery {
public:
    using Clock = std::chrono::steady_clock;

    enum class Trouble {
        None,
        /// Nothing arrives, but the session still stands and may come back.
        Silent,
        /// The session was lost and another is being opened.
        Reconnecting,
    };

    /// How many times one game is started again before the player is asked.
    static constexpr int restarts = 3;
    /// How long a game must run for its next loss to count as a new one.
    static constexpr std::chrono::seconds settled{60};
    /// How long the connection was already quiet when the engine says so.
    static constexpr std::chrono::seconds noticedAfter{5};

    /// The player asked for a game: nothing has been spent on it yet.
    void begin();
    void playing(Clock::time_point now);
    void silent(bool quiet, Clock::time_point now);
    void reconnecting(Clock::time_point now);
    /// The stream is gone, whatever comes next.
    void ended();

    auto trouble() const -> Trouble { return state; }
    auto troubledFor(Clock::time_point now) const -> std::chrono::seconds;

    /// Spends one restart.
    /// @return Whether the game should be started again without asking.
    [[nodiscard]] bool restart(Clock::time_point now);
    /// The player starts the game again: no restart is spent, and all are there again.
    void restartAsked();
    int restartsLeft() const { return left; }
    /// Whether the connection being made now is one the player did not ask for.
    bool regaining() const { return again; }

private:
    Trouble state = Trouble::None;
    Clock::time_point since{};
    std::optional<Clock::time_point> playingSince;
    int left = restarts;
    bool again = false;
};

}
