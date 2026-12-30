#include "play/way_record.hpp"

#include <algorithm>
#include <array>
#include <cmath>

namespace akira::play {

auto WayRecord::Tally::holds() const -> bool
{
    return windows >= enoughWindows && loaded >= enoughLoaded && share() <= cleanShare;
}

auto WayRecord::Tally::fails() const -> bool
{
    return windows >= enoughForTrouble && troubled >= leastTroubled && share() >= troubledShare;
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
    refresh(today);
    if (window.roundTrip > 0.0)
        // Falls at once, rises slowly: the way itself may have grown longer.
        calm = calm <= 0.0 || window.roundTrip < calm ? window.roundTrip : calm + (window.roundTrip - calm) * 0.02;

    const int height = toInt(window.picture.resolution);
    auto tally = std::ranges::find_if(kept, [&](const Tally& each) {
        return each.kbps == window.picture.bitrate && each.height == height;
    });
    if (tally == kept.end())
        tally = kept.insert(kept.end(), Tally{.kbps = window.picture.bitrate, .height = height});
    if (tally->windows >= mostWindows)
        for (int Tally::* count : {&Tally::windows, &Tally::loaded, &Tally::troubled, &Tally::overloaded})
            (*tally).*count /= 2;
    ++tally->windows;
    if (window.receivedMbps * 1000.0 >= 0.6 * window.picture.bitrate)
        ++tally->loaded;
    if (troubled(window))
        ++tally->troubled;
    if (window.overloaded)
        ++tally->overloaded;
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

void WayRecord::refresh(Day today)
{
    std::erase_if(kept, [today](const Tally& each) { return each.fails() && today - each.seen >= secondChance; });
}

auto WayRecord::of(int kbps, int height) const -> std::optional<Tally>
{
    const auto found = std::ranges::find_if(kept, [&](const Tally& each) { return each.kbps == kbps && each.height == height; });
    return found == kept.end() ? std::nullopt : std::optional(*found);
}

auto WayRecord::written() const -> toml::table
{
    toml::array rows;
    for (const Tally& each : kept)
        rows.push_back(toml::array{each.kbps, each.height, each.windows, each.loaded, each.troubled, each.overloaded, each.seen});
    return toml::table{
        {"round_trip", usual.roundTrip},
        {"slow_round_trip", usual.slowRoundTrip},
        {"loss", usual.lossPercent},
        {"received", usual.receivedMbps},
        {"calm", calm},
        {"windows", played},
        {"seen", last},
        {"tallies", std::move(rows)},
    };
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
    if (const toml::array* rows = table["tallies"].as_array())
        for (const toml::node& row : *rows) {
            const toml::array* cells = row.as_array();
            if (!cells || cells->size() != 7)
                continue;
            const auto cell = [cells](std::size_t at) { return (*cells)[at].value_or(std::int64_t{0}); };
            const auto count = [&cell](std::size_t at) { return static_cast<int>(std::clamp<std::int64_t>(cell(at), 0, mostWindows)); };
            if (cell(0) <= 0 || cell(0) > 200000 || cell(1) <= 0 || cell(1) > 4320)
                continue;
            const int windows = count(2);
            record.kept.push_back(Tally{.kbps = static_cast<int>(cell(0)), .height = static_cast<int>(cell(1)), .windows = windows,
                .loaded = std::min(windows, count(3)), .troubled = std::min(windows, count(4)),
                .overloaded = std::min(windows, count(5)), .seen = cell(6)});
        }
    return record;
}

}
