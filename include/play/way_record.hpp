#pragma once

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

    /// Before a bitrate is trusted: five minutes of play, three of them with the bitrate really used.
    static constexpr int enoughWindows = 30;
    static constexpr int enoughLoaded = 18;
    /// Trouble shows sooner: two minutes.
    static constexpr int enoughForTrouble = 12;
    static constexpr int leastTroubled = 3;
    static constexpr double cleanShare = 0.05;
    static constexpr double troubledShare = 0.12;
    /// Older play fades, so that the record follows the network as it is now.
    static constexpr int mostWindows = 180;
    /// A network that once failed gets another chance after this long.
    static constexpr Day secondChance = 7;

    /// What one bitrate and one resolution went through.
    struct Tally {
        int kbps = 0;
        int height = 0;
        int windows = 0;
        /// Those in which the bitrate was really used: a still picture proves nothing.
        int loaded = 0;
        int troubled = 0;
        int overloaded = 0;
        Day seen = 0;

        auto share() const -> double { return windows > 0 ? static_cast<double>(troubled) / windows : 0.0; }
        auto holds() const -> bool;
        auto fails() const -> bool;
        auto tooHeavy() const -> bool;

        friend bool operator==(const Tally&, const Tally&) = default;
    };

    /// The usual numbers of this way, for the player to read.
    struct Reading {
        double roundTrip = 0.0;
        double slowRoundTrip = 0.0;
        double lossPercent = 0.0;
        double receivedMbps = 0.0;

        friend bool operator==(const Reading&, const Reading&) = default;
    };

    void add(const LinkWindow& window, Day today);
    /// Forgets the failures old enough to be tried again.
    void refresh(Day today);

    auto tallies() const -> const std::vector<Tally>& { return kept; }
    auto of(int kbps, int height) const -> std::optional<Tally>;
    auto reading() const -> const Reading& { return usual; }
    auto minutes() const -> int { return static_cast<int>(played * LinkMeter::window.count() / 60); }
    auto seen() const -> Day { return last; }

    auto written() const -> toml::table;
    static auto read(const toml::table& table) -> WayRecord;

    friend bool operator==(const WayRecord&, const WayRecord&) = default;

private:
    /// Pictures lost, packets lost, or a queue building up on the way: the last is felt as lag before anything is lost.
    auto troubled(const LinkWindow& window) const -> bool;

    std::vector<Tally> kept;
    Reading usual;
    /// The round trip when nothing queues.
    double calm = 0.0;
    std::int64_t played = 0;
    Day last = 0;
};

}
