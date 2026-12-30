#include <algorithm>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include <libchiaking/play.hpp>

#include "play/battery_watch.hpp"
#include "play/game_recovery.hpp"
#include "play/session_ending.hpp"
#include "play/stream_picture.hpp"
#include "play/stream_profile.hpp"
#include "play/stream_route.hpp"
#include "play/stream_settings.hpp"
#include "play/weak_link.hpp"
#include "settings/settings_store.hpp"
#include "test_util.hpp"

using akira::play::BatteryWatch;
using akira::play::CouchTable;
using akira::play::GameRecovery;
using akira::play::Screen;
using akira::play::SessionEnding;
using akira::play::StreamPicture;
using akira::play::StreamProfile;
using akira::play::StreamRoute;
using akira::play::StreamSettings;
using akira::play::VideoFps;
using akira::play::VideoResolution;
using akira::play::WeakLink;
using libchiaking::play::ConsoleQuit;
using libchiaking::play::EndReason;
using libchiaking::play::Outcome;
using std::chrono::seconds;

namespace {

using Clock = std::chrono::steady_clock;

const Clock::time_point start = Clock::time_point{} + std::chrono::hours(1);

/// Settings as read from a file of its own, which outlives them for a second reading.
class Kept {
public:
    explicit Kept(std::string_view text)
        : root(std::filesystem::temp_directory_path() / ("akira-screens-" + std::to_string(++counter)))
    {
        std::filesystem::remove_all(root);
        std::filesystem::create_directories(root);
        std::ofstream(root / "akira.toml") << "version = 12\n" << text;
        read();
    }

    ~Kept()
    {
        std::error_code error;
        std::filesystem::remove_all(root, error);
    }

    Kept(const Kept&) = delete;
    Kept& operator=(const Kept&) = delete;

    void read()
    {
        settings.reset();
        store = std::make_unique<akira::settings::SettingsStore>(root);
        settings = std::make_unique<StreamSettings>(*store, false);
        store->finishLoading();
    }

    auto operator*() -> StreamSettings& { return *settings; }

    std::unique_ptr<akira::settings::SettingsStore> store;

private:
    static inline int counter = 0;
    std::filesystem::path root;
    std::unique_ptr<StreamSettings> settings;
};

auto samples(WeakLink& link, Clock::time_point from, seconds lasting, int badOutOfTen) -> std::optional<Clock::time_point>
{
    int turn = 0;
    for (Clock::time_point at = from; at < from + lasting; at += std::chrono::milliseconds(500))
        if (link.sample(turn++ % 10 < badOutOfTen, at))
            return at;
    return std::nullopt;
}

}

TEST(game_recovery_tells_a_silence_from_a_lost_session)
{
    GameRecovery game;
    game.begin();
    // Before the picture, a console that says nothing is the business of the connection screen.
    game.silent(true, start);
    CHECK(game.trouble() == GameRecovery::Trouble::None);

    game.playing(start);
    game.silent(true, start + seconds(10));
    CHECK(game.trouble() == GameRecovery::Trouble::Silent);
    // The engine speaks up after five seconds of silence: those count too.
    CHECK_EQ(game.troubledFor(start + seconds(12)).count(), 7);
    game.silent(false, start + seconds(13));
    CHECK(game.trouble() == GameRecovery::Trouble::None);
    CHECK_EQ(game.troubledFor(start + seconds(14)).count(), 0);
}

TEST(game_recovery_counts_from_the_silence_through_the_reconnection)
{
    GameRecovery game;
    game.begin();
    game.playing(start);
    game.silent(true, start + seconds(10));
    game.reconnecting(start + seconds(35));
    CHECK(game.trouble() == GameRecovery::Trouble::Reconnecting);
    CHECK_EQ(game.troubledFor(start + seconds(35)).count(), 30);
    // A late word about the old connection does not end the new attempt.
    game.silent(false, start + seconds(36));
    CHECK(game.trouble() == GameRecovery::Trouble::Reconnecting);
    game.playing(start + seconds(40));
    CHECK(game.trouble() == GameRecovery::Trouble::None);
}

TEST(game_recovery_starts_a_game_again_when_its_vpn_goes_away)
{
    GameRecovery game;
    game.begin();
    game.playing(start);
    // The tunnel drops in the middle of the game: started again without asking.
    CHECK(game.restart(start + seconds(120)));
    CHECK(game.regaining());
    CHECK_EQ(game.restartsLeft(), GameRecovery::restarts - 1);
    // The tunnel is up again and the game with it.
    game.playing(start + seconds(130));
    CHECK(!game.regaining());
    // An hour later it drops again: that is a new incident, not the same one going on.
    CHECK(game.restart(start + seconds(3700)));
    CHECK_EQ(game.restartsLeft(), GameRecovery::restarts - 1);
}

TEST(game_recovery_stops_starting_again_when_the_vpn_keeps_dropping)
{
    GameRecovery game;
    game.begin();
    game.playing(start);
    Clock::time_point now = start;
    int again = 0;
    while (game.restart(now += seconds(5)) && again < 20)
    {
        ++again;
        game.playing(now += seconds(5));
    }
    CHECK_EQ(again, GameRecovery::restarts);
    // The player presses play: everything starts over.
    game.begin();
    CHECK(game.restart(now));
}

TEST(game_recovery_stops_when_the_vpn_never_comes_back)
{
    GameRecovery game;
    game.begin();
    game.playing(start);
    int again = 0;
    // Each attempt fails before any picture, however long it takes.
    for (Clock::time_point now = start + seconds(90); game.restart(now) && again < 20; now += seconds(300))
        ++again;
    CHECK_EQ(again, GameRecovery::restarts);
}

TEST(game_recovery_keeps_telling_the_player_once_it_has_given_up)
{
    GameRecovery game;
    game.begin();
    Clock::time_point now = start;
    for (int spent = 0; spent < GameRecovery::restarts; ++spent)
        CHECK(game.restart(now += seconds(1)));
    game.playing(now);
    game.silent(true, now += seconds(10));
    // Asked at every frame while the tunnel is down: the trouble stays on the screen.
    CHECK(!game.restart(now += seconds(1)));
    CHECK(!game.restart(now += seconds(1)));
    CHECK(game.trouble() == GameRecovery::Trouble::Silent);
    game.restartAsked();
    CHECK(game.regaining());
    CHECK_EQ(game.restartsLeft(), GameRecovery::restarts);
}

TEST(session_ending_knows_a_dropped_game_from_one_that_was_ended)
{
    const auto cause = [](EndReason::Cause what) { return Outcome::not_started(what); };
    CHECK(SessionEnding(cause(EndReason::Cause::connection_lost), SessionEnding::Situation{}).dropped());
    CHECK(SessionEnding(cause(EndReason::Cause::route_failed), SessionEnding::Situation{}).dropped());
    CHECK(SessionEnding(cause(EndReason::Cause::session_request_timeout), SessionEnding::Situation{}).dropped());
    // The connection screen answers for a game that never started.
    CHECK(!SessionEnding(cause(EndReason::Cause::connection_lost), SessionEnding::Situation{.duringConnect = true}).dropped());
    // Another try would only be refused again.
    CHECK(!SessionEnding(cause(EndReason::Cause::pairing_rejected), SessionEnding::Situation{}).dropped());
}

TEST(weak_link_speaks_up_for_a_bad_spell_and_not_for_a_hiccup)
{
    WeakLink link;
    link.begin(start);
    // A rough start is normal.
    CHECK(!samples(link, start, WeakLink::grace - seconds(1), 10));
    WeakLink steady;
    steady.begin(start);
    CHECK(!samples(steady, start, seconds(300), 3));
    WeakLink weak;
    weak.begin(start);
    const auto told = samples(weak, start + WeakLink::grace, seconds(60), 8);
    CHECK(told.has_value());
    CHECK(*told - (start + WeakLink::grace) >= seconds(8));
}

TEST(weak_link_does_not_nag)
{
    WeakLink link;
    link.begin(start);
    int told = 0;
    std::optional<Clock::time_point> last;
    for (Clock::time_point at = start; at < start + std::chrono::hours(2); at += std::chrono::milliseconds(500))
        if (link.sample(true, at))
        {
            CHECK(!last || at - *last >= WeakLink::between);
            last = at;
            ++told;
        }
    CHECK_EQ(told, WeakLink::most);
}

TEST(lighter_pictures_go_down_a_step_at_a_time_and_stop)
{
    StreamPicture picture{.resolution = VideoResolution::P1080, .fps = VideoFps::Fps60, .bitrate = 15000};
    std::vector<int> heights;
    for (std::optional<StreamPicture> next = picture.lighter(); next && heights.size() < 10; next = next->lighter())
    {
        CHECK(next->bitrate < picture.bitrate);
        CHECK(next->fps == VideoFps::Fps60);
        picture = *next;
        heights.push_back(akira::play::toInt(picture.resolution));
    }
    CHECK(heights.size() >= 2);
    CHECK_EQ(heights[0], 720);
    CHECK_EQ(heights[1], 540);
    CHECK(picture.bitrate >= 2500);
}

TEST(battery_watch_tells_once_until_the_controller_was_charged)
{
    BatteryWatch watch;
    CouchTable::Pad pad;
    pad.label = "Pro Controller";
    pad.batteries = { 2 };
    CHECK(watch.follow({ pad }).empty());
    pad.batteries = { 1 };
    // Once may be a glitch; twice in a row is a battery running out.
    CHECK(watch.follow({ pad }).empty());
    CHECK_EQ(watch.follow({ pad }).size(), std::size_t{ 1 });
    CHECK(watch.follow({ pad }).empty());
    // Wavering around the mark says nothing new.
    pad.batteries = { 2 };
    CHECK(watch.follow({ pad }).empty());
    pad.batteries = { 1 };
    CHECK(watch.follow({ pad }).empty());
    CHECK(watch.follow({ pad }).empty());
    // Charging is the answer to the warning.
    pad.charging = true;
    CHECK(watch.follow({ pad }).empty());
    pad.charging = false;
    CHECK(watch.follow({ pad }).empty());
    CHECK_EQ(watch.follow({ pad }).size(), std::size_t{ 1 });
}

TEST(battery_watch_minds_the_emptier_joycon_and_not_the_attached_ones)
{
    BatteryWatch watch;
    CouchTable::Pad pair;
    pair.label = "Joy-Con";
    pair.batteries = { 4, 0 };
    CHECK(watch.follow({ pair }).empty());
    CHECK_EQ(watch.follow({ pair }).size(), std::size_t{ 1 });

    BatteryWatch attached;
    pair.handheld = true;
    CHECK(attached.follow({ pair }).empty());
    CHECK(attached.follow({ pair }).empty());
}

TEST(each_screen_has_a_picture_of_its_own)
{
    Kept none("");
    const StreamSettings& fresh = *none;
    CHECK(fresh.videoResolution(StreamProfile::Local) == VideoResolution::P720);
    CHECK(fresh.videoResolution(StreamProfile::LocalTv) == VideoResolution::P1080);
    CHECK(fresh.videoResolution(StreamProfile::Vpn) == VideoResolution::P720);
    CHECK(fresh.videoResolution(StreamProfile::VpnTv) == VideoResolution::P1080);
    CHECK(StreamRoute(false, true, true, Screen::Tv).profile() == StreamProfile::VpnTv);
    CHECK(StreamRoute(false, false, true, Screen::Tv).profile() == StreamProfile::LocalTv);
    CHECK(StreamRoute(true, false, true, Screen::Handheld).profile() == StreamProfile::Remote);
}

TEST(settings_from_before_the_split_keep_what_the_player_chose)
{
    Kept large("[video.local]\nresolution = \"1080p\"\nfps = 30\nbitrate = 18000\n");
    const StreamSettings& sharp = *large;
    CHECK(sharp.videoResolution(StreamProfile::LocalTv) == VideoResolution::P1080);
    CHECK_EQ(sharp.videoBitrate(StreamProfile::LocalTv), 18000);
    CHECK(sharp.videoFps(StreamProfile::LocalTv) == VideoFps::Fps30);
    CHECK(sharp.videoResolution(StreamProfile::Local) == VideoResolution::P720);
    CHECK(sharp.videoFps(StreamProfile::Local) == VideoFps::Fps30);
    CHECK(sharp.videoBitrate(StreamProfile::Local) <= 10000);

    Kept small("[video.vpn]\nresolution = \"540p\"\nfps = 30\nbitrate = 3000\n");
    const StreamSettings& weak = *small;
    CHECK(weak.videoResolution(StreamProfile::Vpn) == VideoResolution::P540);
    CHECK(weak.videoResolution(StreamProfile::VpnTv) == VideoResolution::P540);
    CHECK_EQ(weak.videoBitrate(StreamProfile::VpnTv), 3000);
}

TEST(a_picture_chosen_for_one_screen_leaves_the_other_alone_after_a_restart)
{
    Kept kept("[video.local]\nresolution = \"1080p\"\n");
    StreamSettings& settings = *kept;
    settings.setPicture(StreamProfile::Local, {.resolution = VideoResolution::P1080, .fps = VideoFps::Fps60, .bitrate = 12000});
    settings.setPicture(StreamProfile::LocalTv, {.resolution = VideoResolution::P720, .fps = VideoFps::Fps30, .bitrate = 6000});
    kept.store->save();
    kept.read();
    const StreamSettings& again = *kept;
    // Now that both are written down, nothing is guessed any more.
    CHECK(again.videoResolution(StreamProfile::Local) == VideoResolution::P1080);
    CHECK(again.videoResolution(StreamProfile::LocalTv) == VideoResolution::P720);
    CHECK_EQ(again.videoBitrate(StreamProfile::LocalTv), 6000);
}
