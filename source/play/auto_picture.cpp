#include "play/auto_picture.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <utility>

#include "settings/settings_store.hpp"

namespace akira::play {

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

void AutoPicture::enter(StreamProfile way, std::string network)
{
    here = std::move(network);
    usual = routeOf(way);
    // A network that cannot be told is taken for the last one: measuring it once more would be for nothing.
    current = place(way);
    latest[routeName(way)] = current;
}

void AutoPicture::learn(const LinkWindow& window)
{
    if (const auto known = ways.find(current); known != ways.end() && known->second.analysed())
        known->second.follow(window, today());
}

void AutoPicture::tidy()
{
    while (ways.size() > mostWays) {
        const auto oldest = std::ranges::min_element(ways, {}, [this](const auto& way) {
            return std::pair(way.first == current, way.second.seen());
        });
        ways.erase(oldest);
    }
}

void AutoPicture::keep(StreamProfile way, WayRecord& known) const
{
    for (const Screen screen : {Screen::Handheld, Screen::Tv})
        known.choose(screen == Screen::Tv, weigh(shownOn(way, screen), known).picture);
}

auto AutoPicture::look(std::string network) -> bool
{
    if (network == here)
        return false;
    here = std::move(network);
    return true;
}

auto AutoPicture::place(StreamProfile way) const -> std::string
{
    const std::string route = routeName(way);
    if (!here.empty())
        return route + "/" + here;
    // Without a network to go by, the one last used says the most.
    const auto last = latest.find(route);
    return last != latest.end() ? last->second : route + "/unknown";
}

auto AutoPicture::record(StreamProfile way) const -> const WayRecord*
{
    const auto found = ways.find(place(way));
    return found == ways.end() ? nullptr : &found->second;
}

auto AutoPicture::weigh(StreamProfile profile, const WayRecord& known) const -> Choice
{
    const PictureScore score(profile, fsr4k, known);
    const std::optional<StreamPicture>& kept = known.choice(screenOf(profile) == Screen::Tv);
    const PictureScore::Rated best = kept ? score.rate(*kept) : score.ranked().front();
    const StreamPicture ideal = score.ideal().picture;
    // A step or two below the best cannot be seen.
    const bool full = best.picture.resolution == ideal.resolution && best.picture.fps == ideal.fps
        && best.picture.bitrate * 10 >= ideal.bitrate * 9;
    const auto percent = [](double mark) { return static_cast<int>(std::lround(mark * 100.0)); };
    using Why = Choice::Why;
    Choice choice{.picture = best.picture,
        .screenLines = best.lines,
        .sharpening = best.sharpening,
        .image = percent(best.image),
        .steadiness = percent(best.steadiness),
        .reaction = percent(best.reaction),
        .why = score.unsteady() ? Why::Unsteady
            : full ? Why::Best
            : score.tooHeavy(ideal) ? Why::SwitchLimit
                                    : Why::NetworkLimit,
        .level = score.level(),
        .partial = known.partial(),
        .reading = known.reading(),
        .minutes = known.minutes(),
        .roomForMore = screenOf(profile) == Screen::Tv && known.roomForTv() && !full,
        .worse = known.worse() && !score.unsteady()};
    if (known.analysed())
        choice.age = std::max<Day>(0, today() - *known.analysed());
    return choice;
}

auto AutoPicture::choose(StreamProfile profile) const -> Choice
{
    const WayRecord* const found = record(profile);
    if (found && found->analysed())
        return weigh(profile, *found);
    Choice first = weigh(profile, WayRecord());
    first.why = Choice::Why::Unknown;
    return first;
}

auto AutoPicture::asked(StreamProfile profile) const -> Choice
{
    if (!trial)
        return choose(profile);
    const WayRecord* const found = record(profile);
    Choice tried = weigh(profile, found ? *found : WayRecord());
    tried.picture = *trial;
    tried.why = Choice::Why::Trying;
    return tried;
}

auto AutoPicture::used(StreamProfile profile) const -> std::optional<Choice>
{
    if (!on)
        return std::nullopt;
    Choice choice = asked(profile);
    return choice.why == Choice::Why::Unknown ? std::nullopt : std::optional(std::move(choice));
}

auto AutoPicture::ranking(StreamProfile profile) const -> std::vector<PictureScore::Rated>
{
    const WayRecord* const found = record(profile);
    const WayRecord known = found ? *found : WayRecord();
    return PictureScore(profile, fsr4k, known).ranked();
}

void AutoPicture::write(toml::table& config) const
{
    if (!on && latest.empty())
        return;
    toml::table table;
    table.insert("enabled", on);
    table.insert("usual", routeName(usual));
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
    const std::string route = table["usual"].value_or(std::string());
    for (const StreamProfile each : {StreamProfile::Remote, StreamProfile::Vpn})
        if (route == routeName(each))
            usual = each;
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
