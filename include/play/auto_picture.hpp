#pragma once

#include <map>
#include <optional>
#include <string>
#include <vector>

#include "play/stream_picture.hpp"
#include "play/stream_profile.hpp"
#include "play/way_record.hpp"
#include "settings/section.hpp"

namespace akira::settings {
class SettingsStore;
}

namespace akira::play {

/// Chooses the picture from what the games themselves have shown of the
/// network. The choices of the player are kept elsewhere and never touched,
/// so that turning this off brings them back as they were.
class AutoPicture final : public settings::Section {
public:
    using Day = WayRecord::Day;

    struct Choice {
        enum class Why {
            /// Nothing is known yet: a careful start.
            Starting,
            /// Being measured.
            Learning,
            /// One step more than what is known to hold.
            Trying,
            /// Holds, and there is nothing better for this screen.
            Best,
            /// Holds, and the network failed with more.
            NetworkLimit,
            /// Holds, and the Switch could not keep up with more.
            SwitchLimit,
            /// Fails whatever is asked: the bitrate is not what is wrong.
            Unsteady,
        };

        StreamPicture picture;
        /// How many lines the screen has, for the picture to be rebuilt to when it has fewer.
        int screenLines = 0;
        Why why = Why::Starting;
        /// How far the measure of this picture has come, in percent.
        int progress = 0;
        WayRecord::Reading reading;
        int minutes = 0;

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
    /// Learns from a game, whether or not the choices are used.
    void learn(const LinkWindow& window);
    /// Starts measuring this way afresh.
    void forget(StreamProfile way);

    auto choose(StreamProfile profile) const -> Choice;
    static auto ladder(StreamProfile profile, bool fsr4k) -> std::vector<StreamPicture>;

    /// The day, for tests that cannot wait a week.
    void setToday(std::optional<Day> day) { pretended = day; }

private:
    static constexpr std::size_t mostWays = 16;

    static auto routeName(StreamProfile way) -> std::string;
    static auto careful(StreamProfile profile, bool fsr4k) -> int;
    auto today() const -> Day;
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
    std::optional<Day> pretended;
};

}
