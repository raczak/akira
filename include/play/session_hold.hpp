#pragma once

#include <chrono>
#include <optional>
#include <string>
#include <string_view>

namespace akira::play {

/// Remembers the last console this app had a session with. A console keeps a
/// session whose client went away for about a minute and answers "in use"
/// meanwhile, which is not another player.
class SessionHold {
public:
    using Clock = std::chrono::steady_clock;

    /// How long an "in use" answer is worth waiting out.
    static constexpr std::chrono::seconds patience{90};

    void left(std::string console, Clock::time_point now) { last = Left{ .console = std::move(console), .at = now }; }

    [[nodiscard]] bool holds(std::string_view console, Clock::time_point now) const
    {
        return last && last->console == console && now - last->at < patience;
    }

private:
    struct Left {
        std::string console;
        Clock::time_point at;
    };

    std::optional<Left> last;
};

}
