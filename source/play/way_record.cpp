#include "play/way_record.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <numeric>

namespace akira::play {

namespace {

/// The value that much of the way up when all are put in order.
auto placed(std::vector<double> values, double share) -> double
{
    if (values.empty())
        return 0.0;
    const auto at = values.begin() + static_cast<std::ptrdiff_t>(std::lround(share * static_cast<double>(values.size() - 1)));
    std::ranges::nth_element(values, at);
    return *at;
}

/// The mean once the worst tenth is left out.
auto trimmed(std::vector<double> values) -> double
{
    if (values.empty())
        return 0.0;
    std::ranges::sort(values);
    values.resize(std::max<std::size_t>(1, values.size() - (values.size() + 9) / 10));
    double sum = 0.0;
    for (const double each : values)
        sum += each;
    return sum / static_cast<double>(values.size());
}

}

auto WayRecord::Tally::holds() const -> bool
{
    return loaded >= enoughLoaded
        && ((windows >= enoughWindows && troubled <= 1) || (windows >= enoughForDoubt && lasting() < troubledShare));
}

auto WayRecord::Tally::lasting() const -> double
{
    return windows > spellWindows ? static_cast<double>(std::max(0, troubled - spell)) / (windows - spellWindows) : share();
}

auto WayRecord::Tally::fails() const -> bool
{
    const double often = lasting();
    return troubled >= leastTroubled
        && ((windows >= enoughForTrouble && share() >= hardlyClean) || (windows >= enoughWindows && often >= oftenTroubled)
            || (windows >= enoughForDoubt && often >= troubledShare));
}

auto WayRecord::Tally::tooHeavy() const -> bool
{
    return windows >= enoughForWeight && overloaded * 5 >= windows;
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
    const bool bad = troubled(window);
    if (bad)
        ++tally->troubled;
    samples.push_back(Sample{.kbps = tally->kbps, .height = height, .fps = tally->fps, .received = window.receivedMbps,
        .trip = window.roundTrip, .slowTrip = window.slowRoundTrip, .loss = window.lossPercent, .bad = bad});
    std::vector<double> through;
    std::vector<int> faults;
    for (const Sample& each : samples) {
        if (each.kbps != tally->kbps || each.height != height || each.fps != tally->fps)
            continue;
        faults.push_back(each.bad ? 1 : 0);
        if (each.bad == bad)
            through.push_back(each.received * 1000.0);
    }
    if (faults.size() >= spellWindows)
        tally->spell = std::max(tally->spell, std::accumulate(faults.end() - spellWindows, faults.end(), 0));
    // Well below the middle when it is about a limit: a network that comes and goes can only be counted on for its low.
    (bad ? tally->stuck : tally->peak) = static_cast<int>(std::lround(placed(std::move(through), bad ? 0.25 : 0.75)));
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

    weigh();
    ++played;
    last = today;
}

void WayRecord::weigh()
{
    const Tally* proof = nullptr;
    for (const Tally& each : kept)
        if (!each.fails() && (!proof || each.kbps > proof->kbps))
            proof = &each;
    const bool clean = proof != nullptr;
    if (!clean)
        proof = &*std::ranges::min_element(kept, {}, &Tally::kbps);

    std::vector<double> trips, slowTrips, jumps, losses, received;
    int bad = 0;
    for (const Sample& each : samples) {
        if (each.kbps != proof->kbps || each.height != proof->height || each.fps != proof->fps)
            continue;
        trips.push_back(each.trip);
        slowTrips.push_back(each.slowTrip);
        jumps.push_back(std::max(0.0, each.slowTrip - each.trip));
        losses.push_back(each.loss);
        received.push_back(each.received);
        bad += each.bad ? 1 : 0;
    }
    const auto count = static_cast<int>(losses.size());
    if (count == 0)
        return;
    usual = Reading{.roundTrip = placed(trips, 0.5), .slowRoundTrip = placed(slowTrips, 0.5), .lossPercent = trimmed(losses),
        .receivedMbps = placed(received, 0.5)};
    // A stray fault besides the worst passage is what any network does now and then.
    chronic = count > spellWindows ? static_cast<double>(std::max(0, bad - proof->spell - 1)) / (count - spellWindows) : 0.0;
    if (!clean) {
        // Asked for more than it carries, any network looks bad: that says little about the network itself, and is no
        // reason to try far less than what did come through.
        quality = 0.95;
        return;
    }
    const double lost = 1.0 / (1.0 + std::pow(usual.lossPercent / 1.0, 1.5));
    const double steady = std::exp(-chronic / 0.10);
    const double even = 1.0 / (1.0 + std::pow(placed(jumps, 0.5) / 35.0, 2.0));
    const double near = 1.0 / (1.0 + std::pow(usual.roundTrip / 90.0, 2.0));
    quality = std::pow(lost, 0.35) * std::pow(steady, 0.30) * std::pow(even, 0.20) * std::pow(near, 0.15);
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
    samples.clear();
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
            each.peak, each.stuck, std::lround(each.decodeMs * 10.0), each.seen, each.spell});
    toml::table table{
        {"round_trip", usual.roundTrip},
        {"slow_round_trip", usual.slowRoundTrip},
        {"loss", usual.lossPercent},
        {"received", usual.receivedMbps},
        {"calm", calm},
        {"grade", quality},
        {"chronic", chronic},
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
    // Written by a version that did not grade: neither good nor bad.
    record.quality = table.contains("grade") ? std::clamp(number("grade"), 0.0, 1.0) : 0.8;
    record.chronic = std::clamp(number("chronic"), 0.0, 1.0);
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
            if (!cells || cells->size() < 11)
                continue;
            const auto cell = [cells](std::size_t at, std::int64_t most) {
                return static_cast<int>(std::clamp<std::int64_t>((*cells)[at].value_or(std::int64_t{0}), 0, most));
            };
            constexpr int mostKbps = 200000;
            Tally tally{.kbps = cell(0, mostKbps), .height = cell(1, 4320), .fps = cell(2, 120), .windows = cell(3, mostWindows),
                .loaded = std::min(cell(3, mostWindows), cell(4, mostWindows)), .troubled = std::min(cell(3, mostWindows), cell(5, mostWindows)),
                .overloaded = std::min(cell(3, mostWindows), cell(6, mostWindows)), .peak = cell(7, mostKbps), .stuck = cell(8, mostKbps),
                .decodeMs = cell(9, 10000) / 10.0, .seen = (*cells)[10].value_or(std::int64_t{0})};
            if (cells->size() > 11)
                tally.spell = std::min(cell(11, spellWindows), tally.troubled);
            if (tally.kbps > 0 && tally.height > 0 && tally.fps > 0)
                record.kept.push_back(tally);
        }
    return record;
}

}
