#include "play/auto_picture.hpp"

#include <algorithm>
#include <chrono>
#include <utility>

#include "settings/settings_store.hpp"

namespace akira::play {

namespace {

constexpr auto rung(VideoResolution resolution, VideoFps fps, int bitrate) -> StreamPicture
{
    return StreamPicture{.resolution = resolution, .fps = fps, .bitrate = bitrate};
}

}

AutoPicture::AutoPicture(settings::SettingsStore& store, bool fsr4k)
    : store(store)
    , fsr4k(fsr4k)
{
    read(store.loaded());
    store.attach(*this);
}

AutoPicture::~AutoPicture()
{
    store.detach(*this);
}

auto AutoPicture::routeName(StreamProfile way) -> std::string
{
    switch (routeOf(way)) {
        case StreamProfile::Remote: return "remote";
        case StreamProfile::Vpn: return "vpn";
        default: return "local";
    }
}

auto AutoPicture::today() const -> Day
{
    return pretended.value_or(
        std::chrono::floor<std::chrono::days>(std::chrono::system_clock::now()).time_since_epoch().count());
}

auto AutoPicture::ladder(StreamProfile profile, bool fsr4k) -> std::vector<StreamPicture>
{
    using enum VideoResolution;
    // Sixty pictures a second as soon as possible: each one is on the screen half as late as at thirty.
    std::vector<StreamPicture> rungs{
        rung(P540, VideoFps::Fps30, 2500),
        rung(P540, VideoFps::Fps60, 4000),
        rung(P720, VideoFps::Fps60, 6000),
        rung(P720, VideoFps::Fps60, 8000),
        rung(P720, VideoFps::Fps60, 10000),
    };
    if (screenOf(profile) == Screen::Tv || fsr4k) {
        rungs.push_back(rung(P1080, VideoFps::Fps60, 12000));
        rungs.push_back(rung(P1080, VideoFps::Fps60, 15000));
        // The tunnel is worked out by the processor of the console: more would cost more than it shows.
        if (routeOf(profile) != StreamProfile::Vpn)
            rungs.push_back(rung(P1080, VideoFps::Fps60, 20000));
    } else
        rungs.push_back(rung(P720, VideoFps::Fps60, 12000));
    return rungs;
}

auto AutoPicture::careful(StreamProfile profile, bool fsr4k) -> int
{
    switch (routeOf(profile)) {
        case StreamProfile::Vpn: return 6000;
        case StreamProfile::Remote: return 8000;
        default: return screenOf(profile) == Screen::Tv || fsr4k ? 15000 : 10000;
    }
}

void AutoPicture::enter(StreamProfile way, std::string network)
{
    const std::string route = routeName(way);
    current = route + "/" + (network.empty() ? "unknown" : std::move(network));
    latest[route] = current;
}

void AutoPicture::learn(const LinkWindow& window)
{
    if (current.empty())
        return;
    ways[current].add(window, today());
    while (ways.size() > mostWays) {
        const auto oldest = std::ranges::min_element(ways, {}, [this](const auto& way) {
            return std::pair(way.first == current, way.second.seen());
        });
        ways.erase(oldest);
    }
}

void AutoPicture::forget(StreamProfile way)
{
    if (const auto found = latest.find(routeName(way)); found != latest.end())
        ways.erase(found->second);
}

auto AutoPicture::record(StreamProfile way) const -> const WayRecord*
{
    const auto key = latest.find(routeName(way));
    if (key == latest.end())
        return nullptr;
    const auto found = ways.find(key->second);
    return found == ways.end() ? nullptr : &found->second;
}

auto AutoPicture::choose(StreamProfile profile) const -> Choice
{
    const std::vector<StreamPicture> rungs = ladder(profile, fsr4k);
    WayRecord known;
    if (const WayRecord* const found = record(profile))
        known = *found;
    known.refresh(today());

    int proven = 0;
    int heavy = 0;
    std::vector<WayRecord::Tally> failed;
    for (const WayRecord::Tally& each : known.tallies()) {
        if (each.tooHeavy())
            heavy = heavy == 0 ? each.height : std::min(heavy, each.height);
        if (each.holds())
            proven = std::max(proven, each.kbps);
        else if (each.fails())
            failed.push_back(each);
    }
    std::ranges::sort(failed, {}, &WayRecord::Tally::kbps);

    const auto light = [heavy](const StreamPicture& each) { return heavy == 0 || toInt(each.resolution) < heavy; };
    const auto highest = [&](auto&& allowed) {
        const auto found = std::ranges::find_if(rungs.rbegin(), rungs.rend(), allowed);
        return found == rungs.rend() ? 0 : static_cast<int>(rungs.rend() - found) - 1;
    };
    // Asking for clearly less did not help: giving up more of the picture would be for nothing. A network that
    // fails nearly all the time is another matter, and may still carry much less.
    const auto more = failed.empty() ? failed.end() : std::ranges::find_if(failed, [&](const WayRecord::Tally& each) {
        return failed.front().kbps * 10 <= each.kbps * 7;
    });
    const bool unsteady = proven == 0 && more != failed.end() && failed.front().share() < 0.7
        && failed.front().share() >= 0.75 * more->share();
    const int broken = failed.empty() ? 0 : unsteady ? more->kbps + 1 : failed.front().kbps;
    const auto allowed = [&](const StreamPicture& each) { return light(each) && (broken == 0 || each.bitrate < broken); };

    const int start = careful(profile, fsr4k);
    int chosen = highest([&](const StreamPicture& each) { return allowed(each) && each.bitrate <= std::max(start, proven); });
    if (proven >= rungs[static_cast<std::size_t>(chosen)].bitrate && chosen + 1 < static_cast<int>(rungs.size())
        && allowed(rungs[static_cast<std::size_t>(chosen) + 1]))
        ++chosen;

    const StreamPicture& picture = rungs[static_cast<std::size_t>(chosen)];
    const int lines = screenOf(profile) == Screen::Tv ? (fsr4k ? 2160 : 1080) : (fsr4k ? 1080 : 720);
    Choice choice{.picture = picture,
        .screenLines = lines,
        .reading = known.reading(),
        .minutes = known.minutes()};
    const WayRecord::Tally tally = known.of(picture.bitrate, toInt(picture.resolution)).value_or(WayRecord::Tally{});
    const bool measured = tally.windows >= WayRecord::enoughWindows
        && (tally.loaded >= WayRecord::enoughLoaded || tally.windows >= 3 * WayRecord::enoughWindows);
    choice.progress = std::min(100, std::min(tally.windows * 100 / WayRecord::enoughWindows, tally.loaded * 100 / WayRecord::enoughLoaded));
    using Why = Choice::Why;
    if (unsteady)
        choice.why = Why::Unsteady;
    else if (measured || proven >= picture.bitrate) {
        choice.progress = 100;
        const bool top = chosen + 1 == static_cast<int>(rungs.size());
        choice.why = top ? Why::Best : !light(rungs[static_cast<std::size_t>(chosen) + 1]) ? Why::SwitchLimit : Why::NetworkLimit;
    } else if (known.tallies().empty())
        choice.why = Why::Starting;
    else
        choice.why = proven > 0 ? Why::Trying : Why::Learning;
    return choice;
}

void AutoPicture::write(toml::table& config) const
{
    if (!on && ways.empty())
        return;
    toml::table table;
    table.insert("enabled", on);
    toml::table known;
    for (const auto& [name, way] : ways)
        known.insert(name, way.written());
    table.insert("ways", std::move(known));
    toml::table used;
    for (const auto& [route, name] : latest)
        used.insert(route, name);
    table.insert("latest", std::move(used));
    config.insert("auto_picture", std::move(table));
}

void AutoPicture::read(const toml::table& config)
{
    const auto table = config["auto_picture"];
    on = table["enabled"].value_or(false);
    if (const toml::table* known = table["ways"].as_table())
        for (const auto& [name, way] : *known)
            if (const toml::table* kept = way.as_table(); kept && ways.size() < mostWays)
                ways.emplace(std::string(name.str()), WayRecord::read(*kept));
    if (const toml::table* used = table["latest"].as_table())
        for (const auto& [route, name] : *used)
            if (const auto kept = name.value<std::string>())
                latest.emplace(std::string(route.str()), *kept);
}

}
