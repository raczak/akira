#pragma once

#include <array>
#include <cstdint>
#include <optional>
#include <vector>

#include <toml++/toml.hpp>

#include "play/link_meter.hpp"

namespace akira::play {

/// Everything games have shown so far about one way to the console: this
/// network, at home, through the VPN or over the internet.
class WayRecord {
public:
    /// Days since 1970: enough to tell what has grown old.
    using Day = std::int64_t;

    /// Before a bitrate is trusted: two minutes with one fault at most, most of it with the bitrate really used. Less
    /// could be a lucky moment.
    static constexpr int enoughWindows = 24;
    static constexpr int enoughLoaded = 14;
    /// Trouble that hardly stops shows within seconds; the rarer it is, the longer it takes to be told from chance.
    static constexpr int enoughForTrouble = 8;
    /// Faults that come and go: watched for three minutes before anything is made of them.
    static constexpr int enoughForDoubt = 36;
    /// A Switch that is too slow for a picture is so from the start.
    static constexpr int enoughForWeight = 4;
    /// One bad passage of up to half a minute happens on any network, and is not held against it.
    static constexpr int spellWindows = 6;
    static constexpr int leastTroubled = 3;
    static constexpr double hardlyClean = 0.7;
    static constexpr double oftenTroubled = 0.25;
    static constexpr double troubledShare = 0.12;
    /// Older play fades, so that the record follows the network as it is now.
    static constexpr int mostWindows = 360;
    /// How much of the games since the analysis counts: the last ten minutes or so.
    static constexpr int mostSince = 120;

    /// What one picture went through.
    struct Tally {
        int kbps = 0;
        int height = 0;
        int fps = 60;
        int windows = 0;
        /// Those in which the bitrate was really used: a still picture proves nothing.
        int loaded = 0;
        int troubled = 0;
        int overloaded = 0;
        /// The faults of the worst passage.
        int spell = 0;
        /// What usually came through while all was well, and what could be counted on while it was not, in kilobits per
        /// second: neither one lucky moment nor one bad one moves them.
        int peak = 0;
        int stuck = 0;
        double decodeMs = 0.0;
        Day seen = 0;

        auto share() const -> double { return windows > 0 ? static_cast<double>(troubled) / windows : 0.0; }
        /// How often it goes wrong outside of its worst passage: what comes back again and again.
        auto lasting() const -> double;
        auto holds() const -> bool;
        auto fails() const -> bool;
        auto tooHeavy() const -> bool;

        friend bool operator==(const Tally&, const Tally&) = default;
    };

    /// The usual numbers of this way: the middle of all windows, so that a single peak does not show.
    struct Reading {
        double roundTrip = 0.0;
        double slowRoundTrip = 0.0;
        double lossPercent = 0.0;
        double receivedMbps = 0.0;

        friend bool operator==(const Reading&, const Reading&) = default;
    };

    /// Part of an analysis: what was chosen will rest on it.
    void add(const LinkWindow& window, Day today);
    /// A game played since: changes nothing of what was chosen, and only tells whether the network has become worse.
    void follow(const LinkWindow& window, Day today);
    /// The analysis came to its end on this day, with a picture that moved enough for the screen it was for.
    void conclude(Day today, bool tv, bool moved);
    /// What was chosen for that screen stays until the next analysis.
    void choose(bool tv, const StreamPicture& picture) { chosen[tv ? 1 : 0] = picture; }
    auto choice(bool tv) const -> const std::optional<StreamPicture>& { return chosen[tv ? 1 : 0]; }

    auto tallies() const -> const std::vector<Tally>& { return kept; }
    auto of(const StreamPicture& picture) const -> std::optional<Tally>;
    auto reading() const -> const Reading& { return usual; }
    /// How good the network is by itself, from 0 to 1, whatever it carries: data lost, trouble that comes back, delays
    /// that jump about, and how far the console is, in the order they are felt.
    auto grade() const -> double { return quality; }
    /// How much of the time goes wrong, once the worst passage and a stray fault are forgiven.
    auto lasting() const -> double { return chronic; }
    auto minutes() const -> int { return static_cast<int>(played * LinkMeter::window.count() / 60); }
    auto seen() const -> Day { return last; }
    auto analysed() const -> std::optional<Day> { return done; }
    /// Whether a TV could be given more than was looked for: the small screen asks for less, and got it.
    auto roomForTv() const -> bool;
    /// Whether the games since the analysis go badly.
    auto worse() const -> bool { return since.fails(); }
    /// Whether the picture stood too still for the analysis to say all it could.
    auto partial() const -> bool { return still; }

    auto written() const -> toml::table;
    static auto read(const toml::table& table) -> WayRecord;

    friend bool operator==(const WayRecord&, const WayRecord&) = default;

private:
    /// Pictures lost, packets lost, or a queue building up on the way: the last is felt as lag before anything is lost.
    auto troubled(const LinkWindow& window) const -> bool;

    /// What one window showed; only kept while the analysis runs.
    struct Sample {
        int kbps = 0;
        int height = 0;
        int fps = 0;
        double received = 0.0;
        double trip = 0.0;
        double slowTrip = 0.0;
        double loss = 0.0;
        bool bad = false;

        friend bool operator==(const Sample&, const Sample&) = default;
    };

    /// Sums up what the pictures that came through showed, or the lightest one when none did.
    void weigh();

    std::vector<Tally> kept;
    std::vector<Sample> samples;
    double quality = 1.0;
    double chronic = 0.0;
    Reading usual;
    /// The round trip when nothing queues.
    double calm = 0.0;
    std::int64_t played = 0;
    Day last = 0;
    std::optional<Day> done;
    bool onTv = false;
    bool still = false;
    std::array<std::optional<StreamPicture>, 2> chosen;
    Tally since;
};

}
