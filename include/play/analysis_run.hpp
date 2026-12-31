#pragma once

#include <chrono>
#include <optional>

#include "play/auto_picture.hpp"
#include "play/picture_analysis.hpp"

namespace akira::play {

/// An analysis from the wish for it to the picture it settles on, across the
/// short cuts that asking the console for another picture takes.
class AnalysisRun {
public:
    using Clock = std::chrono::steady_clock;

    /// The player is told of a cut this long before it comes.
    static constexpr std::chrono::seconds warning{5};
    /// How long the outcome stays over the game.
    static constexpr std::chrono::seconds outcomeLasts{12};

    /// What the player is to be told right now.
    struct Told {
        enum class Phase { Measuring, Changing, Applying, Outcome };

        Phase phase = Phase::Measuring;
        PictureAnalysis::Progress progress;
        /// Until the cut.
        std::chrono::seconds left{0};
        /// The picture that comes, or the one that was settled on.
        AutoPicture::Choice choice;

        friend bool operator==(const Told&, const Told&) = default;
    };

    explicit AnalysisRun(AutoPicture& automatic);

    /// The player asks for one with the next game.
    void ask() { asked = true; }
    void forgetAsking() { asked = false; }

    /// A game is about to start on the way last told to the choice.
    void starting(StreamProfile profile);
    /// The game is on the screen.
    void shown(Clock::time_point now);
    void learn(const LinkWindow& window, Clock::time_point now);
    /// The connection stopped by itself; told once for each time.
    void cut(Clock::time_point now);
    /// Whether the console has to be asked for another picture now.
    [[nodiscard]] auto due(Clock::time_point now) -> bool;
    /// The player leaves or stops it: the next game starts it anew if it is still needed.
    void giveUp();

    auto running() const -> bool { return analysis && !analysis->done(); }
    auto told(Clock::time_point now) const -> std::optional<Told>;

private:
    void follow(PictureAnalysis::Step step, Clock::time_point now);

    AutoPicture& automatic;
    StreamProfile profile = StreamProfile::Local;
    bool asked = false;
    std::optional<PictureAnalysis> analysis;
    std::optional<Clock::time_point> changeAt;
    /// Settled, but the player has not been told yet.
    bool settled = false;
    std::optional<Clock::time_point> outcomeUntil;
};

}
