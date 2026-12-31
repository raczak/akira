#include "play/picture_analysis.hpp"

#include <algorithm>
#include <utility>

namespace akira::play {

PictureAnalysis::PictureAnalysis(AutoPicture& automatic, StreamProfile profile)
    : automatic(automatic)
    , profile(profile)
    , way(automatic.current)
{
    if (const auto known = automatic.ways.find(way); known != automatic.ways.end()) {
        before = known->second;
        automatic.ways.erase(known);
    }
    StreamPicture first = automatic.weigh(profile, WayRecord()).picture;
    // A quarter more than is wanted, so that what is chosen has room for the bad moments of the network.
    first.bitrate += first.bitrate / 4;
    tried.push_back(first);
    automatic.trial = tried.back();
}

PictureAnalysis::~PictureAnalysis()
{
    automatic.trial.reset();
    if (over)
        return;
    if (before)
        automatic.ways.insert_or_assign(way, *before);
    else
        automatic.ways.erase(way);
}

auto PictureAnalysis::tally() const -> WayRecord::Tally
{
    const auto known = automatic.ways.find(way);
    return known == automatic.ways.end() ? WayRecord::Tally{} : known->second.of(picture()).value_or(WayRecord::Tally{});
}

auto PictureAnalysis::learn(const LinkWindow& window) -> Step
{
    if (over)
        return Step::Done;
    // What still comes from the picture before says nothing about this one.
    if (window.picture != picture())
        return Step::Measuring;
    automatic.ways[way].add(window, automatic.today());
    const WayRecord::Tally now = tally();
    if (now.tooHeavy() || now.fails())
        return settle();
    if (now.holds()) {
        moved = true;
        return settle();
    }
    if (now.windows < mostWindows)
        return Step::Measuring;
    moved = now.loaded >= WayRecord::enoughLoaded;
    return finish();
}

auto PictureAnalysis::cut() -> Step
{
    if (over)
        return Step::Done;
    // Once can happen on any network; twice with the same picture is an answer.
    if (!std::exchange(wasCut, true))
        return Step::Measuring;
    for (int each = 0; each < WayRecord::enoughForTrouble || (each < mostWindows && !tally().fails()); ++each)
        automatic.ways[way].add(LinkWindow{.picture = picture(), .receivedMbps = picture().bitrate / 2000.0, .picturesLost = 60},
            automatic.today());
    return settle();
}

auto PictureAnalysis::settle() -> Step
{
    const WayRecord& known = automatic.ways[way];
    const StreamPicture next = automatic.weigh(profile, known).picture;
    // Less data than what was shown to come through needs no proof, unless it is the Switch that has more to do.
    const bool shown = std::ranges::any_of(known.tallies(), [&](const WayRecord::Tally& each) {
        return each.holds() && each.kbps >= next.bitrate && (each.height >= toInt(next.resolution) || next.resolution <= VideoResolution::P720);
    });
    if (shown || std::ranges::contains(tried, next) || static_cast<int>(tried.size()) >= mostTries)
        return finish();
    tried.push_back(next);
    automatic.trial = next;
    wasCut = false;
    return Step::Changing;
}

auto PictureAnalysis::finish() -> Step
{
    over = true;
    automatic.ways[way].conclude(automatic.today(), screenOf(profile) == Screen::Tv, moved);
    automatic.keep(profile, automatic.ways[way]);
    automatic.tidy();
    automatic.trial.reset();
    return Step::Done;
}

auto PictureAnalysis::changes() const -> bool
{
    return automatic.choose(profile).picture != picture();
}

auto PictureAnalysis::progress() const -> Progress
{
    const WayRecord::Tally now = tally();
    const int wanted = now.troubled > 1 ? WayRecord::enoughForDoubt : WayRecord::enoughWindows;
    const int missing = std::max(wanted - now.windows, WayRecord::enoughLoaded - now.loaded);
    const int ahead = std::clamp(missing, 0, std::max(0, mostWindows - now.windows));
    return Progress{.attempt = static_cast<int>(tried.size()),
        .percent = std::clamp(100 * (wanted - missing) / wanted, 0, 100),
        .left = ahead * LinkMeter::window,
        .still = now.windows >= stillAfter && now.loaded * 2 < now.windows};
}

}
