#include "play/analysis_run.hpp"

#include <algorithm>
#include <utility>

namespace akira::play {

AnalysisRun::AnalysisRun(AutoPicture& automatic)
    : automatic(automatic)
{
}

void AnalysisRun::starting(StreamProfile way)
{
    // Another way to the console is another matter.
    if (analysis && (way != profile || !automatic.enabled()))
        giveUp();
    profile = way;
    changeAt.reset();
    if (settled)
        analysis.reset();
    const bool wanted = std::exchange(asked, false);
    if (analysis || settled || !automatic.enabled() || !(wanted || automatic.needsAnalysis(way)))
        return;
    outcomeUntil.reset();
    analysis.emplace(automatic, way);
}

void AnalysisRun::shown(Clock::time_point now)
{
    if (std::exchange(settled, false))
        outcomeUntil = now + outcomeLasts;
}

void AnalysisRun::learn(const LinkWindow& window, Clock::time_point now)
{
    if (!running())
        automatic.learn(window);
    else if (!changeAt)
        follow(analysis->learn(window), now);
}

void AnalysisRun::cut(Clock::time_point now)
{
    if (running() && !changeAt)
        follow(analysis->cut(), now);
}

void AnalysisRun::follow(PictureAnalysis::Step step, Clock::time_point now)
{
    switch (step) {
        case PictureAnalysis::Step::Measuring: return;
        case PictureAnalysis::Step::Changing: changeAt = now + warning; return;
        case PictureAnalysis::Step::Done: break;
    }
    if (analysis->changes()) {
        settled = true;
        changeAt = now + warning;
        return;
    }
    analysis.reset();
    outcomeUntil = now + outcomeLasts;
}

auto AnalysisRun::due(Clock::time_point now) -> bool
{
    // Turned off while it ran: the player wants none of it.
    if (!automatic.enabled())
        giveUp();
    if (!changeAt || now < *changeAt)
        return false;
    changeAt.reset();
    if (settled)
        analysis.reset();
    return true;
}

void AnalysisRun::giveUp()
{
    analysis.reset();
    changeAt.reset();
    outcomeUntil.reset();
    settled = false;
}

auto AnalysisRun::told(Clock::time_point now) const -> std::optional<Told>
{
    using Phase = Told::Phase;
    if (changeAt)
        return Told{.phase = settled ? Phase::Applying : Phase::Changing,
            .left = std::max(std::chrono::seconds(0), std::chrono::ceil<std::chrono::seconds>(*changeAt - now)),
            .choice = automatic.asked(profile)};
    if (running())
        return Told{.phase = Phase::Measuring, .progress = analysis->progress(), .choice = automatic.asked(profile)};
    if (outcomeUntil && now < *outcomeUntil)
        return Told{.phase = Phase::Outcome, .choice = automatic.choose(profile)};
    return std::nullopt;
}

}
