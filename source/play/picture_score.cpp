#include "play/picture_score.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <functional>
#include <optional>

namespace akira::play {

namespace {

/// What each mark weighs in the balance.
constexpr double imageWeight = 0.40;
constexpr double steadinessWeight = 0.35;
constexpr double reactionWeight = 0.25;

/// Of what a network can be counted on for, the share that leaves room for its bad moments.
constexpr double safeShare = 0.85;

/// Fine steps where little data makes the difference, wider ones where it is hardly seen.
auto bitrates() -> const std::vector<int>&
{
    static const std::vector<int> steps = [] {
        std::vector<int> made;
        for (int kbps = 2000; kbps <= 25000; kbps += kbps < 6000 ? 200 : kbps < 15000 ? 500 : 1000)
            made.push_back(kbps);
        return made;
    }();
    return steps;
}

}

PictureScore::PictureScore(StreamProfile profile, bool fsr4k, const WayRecord& known)
    : profile(profile)
    , fsr4k(fsr4k)
    , screen(screenLines(profile, fsr4k))
    , known(&known)
{
    std::vector<WayRecord::Tally> failed;
    int seenClean = 0;
    for (const WayRecord::Tally& each : known.tallies()) {
        if (each.fails())
            failed.push_back(each);
        else {
            if (each.holds())
                proven = std::max(proven, each.kbps);
            seenClean = std::max(seenClean, std::min(each.kbps, each.peak + each.peak / 4));
        }
    }
    std::ranges::sort(failed, {}, &WayRecord::Tally::kbps);
    if (!failed.empty()) {
        const WayRecord::Tally& least = failed.front();
        broken = least.kbps;
        brokenShare = least.share();
        ceiling = least.stuck > 0 ? std::min(least.stuck, least.kbps) : least.kbps * 6 / 10;
        // Asking for clearly less did not help: giving up more of the picture would be for nothing. A network that
        // fails nearly all the time is another matter, and may still carry much less.
        const auto more = std::ranges::find_if(failed, [&](const WayRecord::Tally& each) { return least.kbps * 4 <= each.kbps * 3; });
        hopeless = proven == 0 && more != failed.end() && least.share() < 0.7 && least.share() >= 0.6 * more->share();
        if (hopeless)
            broken = more->kbps + 1;
    }

    if (proven > 0)
        limit = proven;
    else if (hopeless)
        limit = broken - 1;
    else if (broken > 0)
        limit = std::min(broken - 1, static_cast<int>(ceiling * safeShare));
    else if (known.analysed())
        // The picture hardly moved while it was measured: nothing was shown beyond this.
        limit = std::max(careful(profile, fsr4k), seenClean);
}

auto PictureScore::screenLines(StreamProfile profile, bool fsr4k) -> int
{
    return screenOf(profile) == Screen::Tv ? (fsr4k ? 2160 : 1080) : (fsr4k ? 1080 : 720);
}

auto PictureScore::careful(StreamProfile profile, bool fsr4k) -> int
{
    switch (routeOf(profile)) {
        case StreamProfile::Vpn: return 6000;
        case StreamProfile::Remote: return 8000;
        default: return screenLines(profile, fsr4k) > 720 ? 15000 : 10000;
    }
}

auto PictureScore::candidates(StreamProfile profile, bool fsr4k) -> std::vector<StreamPicture>
{
    const bool tunnel = routeOf(profile) == StreamProfile::Vpn;
    // The tunnel is worked out by the processor of the Switch, which also has the game to show.
    const int most = screenLines(profile, fsr4k) <= 720 ? 15000 : tunnel ? 20000 : 25000;
    struct Size { VideoResolution resolution; int least; int most; };
    std::vector<StreamPicture> found;
    for (const Size& size : {Size{VideoResolution::P540, 2000, 8000}, Size{VideoResolution::P720, 4000, 15000}, Size{VideoResolution::P1080, 8000, 25000}})
        for (const VideoFps fps : {VideoFps::Fps30, VideoFps::Fps60})
            for (const int kbps : bitrates())
                if (kbps >= size.least && kbps <= size.most && kbps <= most)
                    found.push_back(StreamPicture{.resolution = size.resolution, .fps = fps, .bitrate = kbps});
    return found;
}

auto PictureScore::tooHeavy(const StreamPicture& picture) const -> bool
{
    return std::ranges::any_of(known->tallies(), [&](const WayRecord::Tally& each) {
        return each.tooHeavy() && toInt(picture.resolution) >= each.height && toInt(picture.fps) >= each.fps;
    });
}

auto PictureScore::clarity(const StreamPicture& picture) -> double
{
    // What a clean picture needs grows more slowly than its number of points: neighbours look alike.
    constexpr double wanted720 = 3500.0;
    const double points = std::pow(toInt(picture.resolution) / 720.0, 2.0) * toInt(picture.fps) / 60.0;
    // Rises fast, then ever more slowly: each step up is still seen, a little less than the one before.
    return 1.0 - std::exp(-picture.bitrate / (wanted720 * std::pow(points, 0.75)));
}

auto PictureScore::imageOf(const StreamPicture& picture) const -> double
{
    const int height = toInt(picture.resolution);
    // Rebuilding brings back about an eighth of what is missing.
    const double lines = height < screen ? std::min<double>(screen, height * 1.12) : screen;
    const double detail = std::pow(lines / screen, 0.6);
    // Movement at thirty pictures a second is seen to jerk.
    const double movement = picture.fps == VideoFps::Fps60 ? 1.0 : 0.8;
    return clarity(picture) * detail * movement;
}

auto PictureScore::steadinessOf(const StreamPicture& picture) const -> double
{
    // On a network without a fault, more data costs nothing; the worse it is, the more every bit of it may go wrong.
    double trouble = 0.004 * (1.0 - known->grade()) * picture.bitrate / 1000.0;
    if (hopeless)
        trouble += brokenShare;
    else if (proven > 0) {
        trouble += known->lasting() * std::min(1.0, 0.5 + 0.5 * picture.bitrate / proven);
    } else if (broken > 0) {
        const double used = static_cast<double>(picture.bitrate) / std::max(1, ceiling);
        trouble += 0.02 + brokenShare * std::clamp((used - safeShare) / (1.0 - safeShare), 0.0, 1.0);
    }
    // A window that goes wrong is felt well beyond itself.
    return std::clamp(1.0 - 2.5 * trouble, 0.02, 1.0);
}

auto PictureScore::reactionOf(const StreamPicture& picture) const -> double
{
    const double fps = toInt(picture.fps);
    const int height = toInt(picture.resolution);
    double decoding = height >= 1080 ? 10.0 : height >= 720 ? 6.0 : 4.0;
    for (const WayRecord::Tally& each : known->tallies())
        if (each.height == height && each.decodeMs > 0.0)
            decoding = each.decodeMs;
    const double carried = ceiling > 0 ? ceiling : std::max(proven * 2.0, routeOf(profile) == StreamProfile::Local ? 60000.0 : 30000.0);
    const double sending = picture.bitrate / fps / carried * 1000.0;
    const double late = known->reading().roundTrip + 1000.0 / fps + decoding + sending;
    return 1.0 / (1.0 + std::pow(late / 110.0, 2.0));
}

auto PictureScore::rate(const StreamPicture& picture) const -> Rated
{
    const int height = toInt(picture.resolution);
    Rated rated{.picture = picture, .lines = screen, .image = imageOf(picture),
        .steadiness = steadinessOf(picture), .reaction = reactionOf(picture)};
    // The larger the step up, the softer the edges; a picture short of data has blocks, which sharpening would bring out.
    const double clean = clarity(picture);
    const double softened = height < screen ? 30.0 + 40.0 * (static_cast<double>(screen) / height - 1.0) : 20.0;
    rated.sharpening = clean < 0.6 ? 0 : static_cast<int>(std::lround(std::min(65.0, softened) * clean / 5.0)) * 5;
    rated.total = std::pow(rated.image, imageWeight) * std::pow(rated.steadiness, steadinessWeight) * std::pow(rated.reaction, reactionWeight);
    return rated;
}

auto PictureScore::ranked() const -> std::vector<Rated>
{
    std::vector<Rated> found;
    std::optional<StreamPicture> least;
    for (const StreamPicture& each : candidates(profile, fsr4k)) {
        if (!least || each.bitrate < least->bitrate)
            least = each;
        if (allows(each))
            found.push_back(rate(each));
    }
    if (found.empty())
        found.push_back(rate(*least));
    std::ranges::stable_sort(found, std::greater{}, &Rated::total);
    return found;
}

auto PictureScore::allows(const StreamPicture& picture) const -> bool
{
    return (limit == 0 || picture.bitrate <= limit) && !tooHeavy(picture);
}

auto PictureScore::ideal() const -> Rated
{
    const WayRecord nothing;
    PictureScore untroubled(profile, fsr4k, nothing);
    return untroubled.ranked().front();
}

auto PictureScore::level() const -> Level
{
    const double wanted = ideal().picture.bitrate;
    // Only a picture that did not come through shows a limit of the network; the others were just not asked more.
    const double carried = broken > 0 ? std::min(1.0, limit / wanted) : 1.0;
    const double mark = std::pow(known->grade(), 0.6) * std::pow(carried, 0.4) * (hopeless ? 0.5 : 1.0);
    return mark >= 0.90 ? Level::Excellent : mark >= 0.78 ? Level::VeryGood : mark >= 0.64 ? Level::Good : mark >= 0.48 ? Level::Fair : Level::Weak;
}

}
