#pragma once

#include <map>
#include <optional>
#include <string>
#include <vector>

#include "play/picture_score.hpp"
#include "play/stream_picture.hpp"
#include "play/stream_profile.hpp"
#include "play/way_record.hpp"
#include "settings/section.hpp"

namespace akira::settings {
class SettingsStore;
}

namespace akira::play {

/// Chooses the picture from what was measured of the network. The choices of
/// the player are kept elsewhere and never touched, so that turning this off
/// brings them back as they were, and turning it on again brings back what was
/// measured.
class AutoPicture final : public settings::Section {
public:
    using Day = WayRecord::Day;

    struct Choice {
        enum class Why {
            /// This way was never measured: nothing can be chosen yet.
            Unknown,
            /// Being tried while the analysis runs.
            Trying,
            /// Holds, and there is nothing better for this screen.
            Best,
            /// The best balance under what the network carries.
            NetworkLimit,
            /// The best balance under what the Switch keeps up with.
            SwitchLimit,
            /// Fails whatever is asked: the bitrate is not what is wrong.
            Unsteady,
        };

        StreamPicture picture;
        /// How many lines the screen has, for the picture to be rebuilt to when it has fewer.
        int screenLines = 0;
        /// How much edges are brought back, in percent.
        int sharpening = 0;
        /// From 0 to 100.
        int image = 0;
        int steadiness = 0;
        int reaction = 0;
        Why why = Why::Unknown;
        PictureScore::Level level = PictureScore::Level::Excellent;
        /// The picture stood too still to show all the network can do.
        bool partial = false;
        WayRecord::Reading reading;
        int minutes = 0;
        /// Measured for the small screen, which asks for less than this one: another analysis could find more.
        bool roomForMore = false;
        /// The games since the analysis go badly: the network may not be what it was.
        bool worse = false;
        /// How many days ago the analysis was made.
        std::optional<Day> age;

        auto known() const -> bool { return why != Why::Unknown && why != Why::Trying; }
        auto rebuilt() const -> bool { return toInt(picture.resolution) < screenLines; }

        friend bool operator==(const Choice&, const Choice&) = default;
    };

    AutoPicture(settings::SettingsStore& store, bool fsr4k);
    ~AutoPicture() override;

    AutoPicture(const AutoPicture&) = delete;
    AutoPicture& operator=(const AutoPicture&) = delete;

    void write(toml::table& config) const override;

    bool enabled() const { return on; }
    void setEnabled(bool value) { on = value; }

    /// A game is about to start over this network. The same VPN is another way from another Wi-Fi.
    void enter(StreamProfile way, std::string network);
    /// The route the console was last reached by.
    auto usualWay() const -> StreamProfile { return usual; }
    /// The network the settings talk about while no game runs; returns whether it is another one than before.
    [[nodiscard]] auto look(std::string network) -> bool;
    /// Hears how the games go once a way was analysed. What was chosen does not move: only another analysis does that.
    void learn(const LinkWindow& window);

    /// Whether the way about to be used was never measured, for any screen: once is enough.
    auto needsAnalysis(StreamProfile profile) const -> bool { return on && !choose(profile).known(); }
    auto choose(StreamProfile profile) const -> Choice;
    /// What to ask of the console: what is being tried, or what was chosen.
    auto asked(StreamProfile profile) const -> Choice;
    /// The same, or nothing while the settings of the player are the ones to follow.
    auto used(StreamProfile profile) const -> std::optional<Choice>;
    /// Every picture this way can be trusted with, the best first.
    auto ranking(StreamProfile profile) const -> std::vector<PictureScore::Rated>;

    /// The day, for tests that cannot wait a week.
    void setToday(std::optional<Day> day) { pretended = day; }

private:
    friend class PictureAnalysis;

    static constexpr std::size_t mostWays = 32;

    static auto routeName(StreamProfile way) -> std::string;
    /// The best picture for what was measured so far, whether or not the analysis came to its end.
    auto weigh(StreamProfile profile, const WayRecord& known) const -> Choice;
    auto today() const -> Day;
    /// Settles on one picture for each screen, so that it does not change from game to game.
    void keep(StreamProfile way, WayRecord& known) const;
    /// Forgets the way not used for the longest when there are too many.
    void tidy();
    /// The name of the way the settings and the next game talk about.
    auto place(StreamProfile way) const -> std::string;
    auto record(StreamProfile way) const -> const WayRecord*;
    void read(const toml::table& config);

    settings::SettingsStore& store;
    bool fsr4k;
    bool on = false;
    /// By route and network.
    std::map<std::string, WayRecord> ways;
    /// The way last used for each route: the one the settings talk about.
    std::map<std::string, std::string> latest;
    std::string current;
    std::string here;
    StreamProfile usual = StreamProfile::Local;
    std::optional<StreamPicture> trial;
    std::optional<Day> pretended;
};

}
