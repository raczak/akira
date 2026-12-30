#pragma once

#include <chrono>
#include <cstdint>
#include <optional>

namespace akira::platform::couch {

/// Follows the player's own controller as it comes and goes.
///
/// Sliding the Joy-Con off the console turns the handheld pad into pad 1, and a
/// controller that falls asleep vanishes; neither is a second player.
class PadPresence {
public:
    using Clock = std::chrono::steady_clock;
    using Npad = std::uint32_t;

    static constexpr Npad first = 0;
    static constexpr Npad handheld = 0x20;
    static constexpr std::chrono::milliseconds patience{1000};

    struct Seen {
        std::uint32_t mask = 0;
        bool handheld = false;

        auto has(Npad npad) const -> bool { return npad == PadPresence::handheld ? handheld : (mask & (1U << npad)) != 0; }
    };

    enum class Step { Keep, FallBack, Rebind };

    /// @param bound The pad the player chose, or nothing while any pad will do.
    auto follow(const Seen& seen, std::optional<Npad> bound, Clock::time_point now) -> Step
    {
        if (bound)
        {
            if (seen.has(*bound))
            {
                missingSince.reset();
                return Step::Keep;
            }
            if (!missingSince)
                missingSince = now;
            if (now - *missingSince < patience)
                return Step::Keep;
            missingSince.reset();
            left = bound;
            return Step::FallBack;
        }
        return left && seen.has(*left) ? Step::Rebind : Step::Keep;
    }

    /// Whether a pad that just appeared may be somebody else's.
    auto stranger(Npad npad, const Seen& seen, std::optional<Npad> bound) const -> bool
    {
        if (npad == bound || npad == left)
            return false;
        const bool anyPadWillDo = !bound || (*bound == handheld && !seen.handheld);
        return !(npad == first && anyPadWillDo && !seen.handheld);
    }

    auto lost() const -> std::optional<Npad> { return left; }
    void forget()
    {
        left.reset();
        missingSince.reset();
    }

private:
    std::optional<Npad> left;
    std::optional<Clock::time_point> missingSince;
};

}
