#include "play/way_record.hpp"

#include <algorithm>
#include <array>
#include <cmath>

namespace akira::play {

auto WayRecord::Tally::holds() const -> bool
{
    return windows >= enoughWindows && loaded >= enoughLoaded && share() < troubledShare;
}

auto WayRecord::Tally::fails() const -> bool
{
    const double often = share();
    return troubled >= leastTroubled
        && ((windows >= enoughForTrouble && often >= hardlyClean) || (windows >= enoughWindows && often >= oftenTroubled)
            || (windows >= enoughForDoubt && often >= troubledShare));
}

auto WayRecord::Tally::tooHeavy() const -> bool
{
    return windows >= enoughForTrouble && overloaded * 5 >= windows;
}

auto WayRecord::troubled(const LinkWindow& window) const -> bool
{
    constexpr double feltLag = 40.0;
    return window.picturesLost >= 2 || window.lossPercent >= 2.0
        || (calm > 0.0 && window.slowRoundTrip > calm * 1.5 && window.slowRoundTrip > calm + feltLag);
}

void WayRecord::add(const LinkWindow& window, Day today)
{
    if (window.roundTrip > 0.0)
        // Falls at once, rises slowly: the way itself may have grown longer.
        calm = calm <= 0.0 || window.roundTrip < calm ? window.roundTrip : calm + (window.roundTrip - calm) * 0.02;

    const int height = toInt(window.picture.resolution);
    auto tally = std::ranges::find_if(kept, [&](const Tally& each) {
        return each.kbps == window.picture.bitrate && each.height == height && each.fps == toInt(window.picture.fps);
    });
    if (tally == kept.end())
        tally = kept.insert(kept.end(), Tally{.kbps = window.picture.bitrate, .height = height, .fps = toInt(window.picture.fps)});
    if (tally->windows >= mostWindows)
        for (int Tally::* count : {&Tally::windows, &Tally::loaded, &Tally::troubled, &Tally::overloaded})
            (*tally).*count /= 2;
    ++tally->windows;
    if (window.receivedMbps * 1000.0 >= 0.6 * window.picture.bitrate)
        ++tally->loaded;
    const int received = static_cast<int>(std::lround(window.receivedMbps * 1000.0));
    if (troubled(window)) {
        ++tally->troubled;
        tally->stuck += (received - tally->stuck) / tally->troubled;
    } else
        tally->peak = std::max(tally->peak, received);
    if (window.overloaded)
        ++tally->overloaded;
    if (window.decodeMs > 0.0)
        tally->decodeMs = tally->decodeMs <= 0.0 ? window.decodeMs : tally->decodeMs + (window.decodeMs - tally->decodeMs) * 0.1;
    tally->seen = today;

    // The newest proof wins over an older one that says the contrary.
    const Tally now = *tally;
    if (now.holds())
        std::erase_if(kept, [&](const Tally& each) { return each.kbps < now.kbps && each.fails(); });
    else if (now.fails())
        std::erase_if(kept, [&](const Tally& each) { return each.kbps > now.kbps && each.holds(); });

    const double weight = played < enoughWindows ? 1.0 / static_cast<double>(played + 1) : 1.0 / enoughWindows;
    const auto follow = [weight](double& value, double seen) { value += (seen - value) * weight; };
    if (window.roundTrip > 0.0) {
        follow(usual.roundTrip, window.roundTrip);
        follow(usual.slowRoundTrip, window.slowRoundTrip);
    }
    follow(usual.lossPercent, window.lossPercent);
    follow(usual.receivedMbps, window.receivedMbps);
    ++played;
    last = today;
}

void WayRecord::follow(const LinkWindow& window, Day today)
{
    if (since.windows >= mostSince)
        for (int Tally::* count : {&Tally::windows, &Tally::troubled})
            (since.*count) /= 2;
    ++since.windows;
    if (troubled(window))
        ++since.troubled;
    last = today;
}

auto WayRecord::roomForTv() const -> bool
{
    return done && !onTv && std::ranges::none_of(kept, [](const Tally& each) { return each.fails() || each.tooHeavy(); });
}

void WayRecord::conclude(Day today, bool tv, bool moved)
{
    done = today;
    onTv = tv;
    still = !moved;
    since = Tally{};
}

auto WayRecord::of(const StreamPicture& picture) const -> std::optional<Tally>
{
    const auto found = std::ranges::find_if(kept, [&](const Tally& each) {
        return each.kbps == picture.bitrate && each.height == toInt(picture.resolution) && each.fps == toInt(picture.fps);
    });
    return found == kept.end() ? std::nullopt : std::optional(*found);
}

auto WayRecord::written() const -> toml::table
{
    toml::array rows;
    for (const Tally& each : kept)
        rows.push_back(toml::array{each.kbps, each.height, each.fps, each.windows, each.loaded, each.troubled, each.overloaded,
            each.peak, each.stuck, std::lround(each.decodeMs * 10.0), each.seen});
    toml::table table{
        {"round_trip", usual.roundTrip},
        {"slow_round_trip", usual.slowRoundTrip},
        {"loss", usual.lossPercent},
        {"received", usual.receivedMbps},
        {"calm", calm},
        {"windows", played},
        {"seen", last},
        {"tallies", std::move(rows)},
    };
    if (done) {
        table.insert("analysed", *done);
        table.insert("on_tv", onTv);
        table.insert("still", still);
        table.insert("since", toml::array{since.windows, since.troubled});
        for (const bool tv : {false, true})
            if (const auto& picture = choice(tv))
                table.insert(tv ? "chosen_tv" : "chosen", toml::array{toInt(picture->resolution), toInt(picture->fps), picture->bitrate});
    }
    return table;
}

auto WayRecord::read(const toml::table& table) -> WayRecord
{
    // The file may have been edited by hand: nothing in it may break a decision.
    const auto number = [&table](const char* key) {
        const double value = table[key].value_or(0.0);
        return std::isfinite(value) ? std::clamp(value, 0.0, 100000.0) : 0.0;
    };
    WayRecord record;
    record.usual = Reading{.roundTrip = number("round_trip"), .slowRoundTrip = number("slow_round_trip"),
        .lossPercent = number("loss"), .receivedMbps = number("received")};
    record.calm = number("calm");
    record.played = std::max<std::int64_t>(0, table["windows"].value_or(std::int64_t{0}));
    record.last = table["seen"].value_or(std::int64_t{0});
    record.done = table["analysed"].value<std::int64_t>();
    record.onTv = table["on_tv"].value_or(false);
    record.still = table["still"].value_or(false);
    for (const bool tv : {false, true})
        if (const toml::array* kept = table[tv ? "chosen_tv" : "chosen"].as_array(); kept && kept->size() == 3)
            record.choose(tv, StreamPicture{.resolution = resolutionFromHeight(static_cast<int>((*kept)[0].value_or(720))),
                .fps = (*kept)[1].value_or(60) > 30 ? VideoFps::Fps60 : VideoFps::Fps30,
                .bitrate = std::clamp((*kept)[2].value_or(6000), 2000, 25000)});
    if (const toml::array* games = table["since"].as_array(); games && games->size() == 2) {
        record.since.windows = std::clamp((*games)[0].value_or(0), 0, mostSince);
        record.since.troubled = std::clamp((*games)[1].value_or(0), 0, record.since.windows);
    }
    if (const toml::array* rows = table["tallies"].as_array())
        for (const toml::node& row : *rows) {
            const toml::array* cells = row.as_array();
            if (!cells || cells->size() != 11)
                continue;
            const auto cell = [cells](std::size_t at, std::int64_t most) {
                return static_cast<int>(std::clamp<std::int64_t>((*cells)[at].value_or(std::int64_t{0}), 0, most));
            };
            constexpr int mostKbps = 200000;
            const Tally tally{.kbps = cell(0, mostKbps), .height = cell(1, 4320), .fps = cell(2, 120), .windows = cell(3, mostWindows),
                .loaded = std::min(cell(3, mostWindows), cell(4, mostWindows)), .troubled = std::min(cell(3, mostWindows), cell(5, mostWindows)),
                .overloaded = std::min(cell(3, mostWindows), cell(6, mostWindows)), .peak = cell(7, mostKbps), .stuck = cell(8, mostKbps),
                .decodeMs = cell(9, 10000) / 10.0, .seen = (*cells)[10].value_or(std::int64_t{0})};
            if (tally.kbps > 0 && tally.height > 0 && tally.fps > 0)
                record.kept.push_back(tally);
        }
    return record;
}

}
