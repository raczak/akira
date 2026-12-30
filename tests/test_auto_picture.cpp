#include <chrono>
#include <filesystem>
#include <functional>
#include <random>
#include <set>

#include "play/auto_picture.hpp"
#include "play/link_meter.hpp"
#include "play/stream_settings.hpp"
#include "play/stream_state.hpp"
#include "play/way_record.hpp"
#include "settings/developer_settings.hpp"
#include "settings/settings_store.hpp"
#include "test_util.hpp"

using akira::play::AutoPicture;
using akira::play::LinkMeter;
using akira::play::LinkWindow;
using akira::play::StreamPicture;
using akira::play::StreamProfile;
using akira::play::StreamStats;
using akira::play::VideoResolution;
using akira::play::WayRecord;
using Why = AutoPicture::Choice::Why;

namespace {

/// A pretended network: what it carries, how it loses, and how far the console is.
struct Network {
    double carriesMbps = 100.0;
    double trip = 20.0;
    /// How often a window goes wrong by itself, whatever is asked.
    double hiccups = 0.0;
    /// The tallest picture the Switch decodes in time.
    int decodes = 1080;
    /// How much of the bitrate the game makes use of.
    double motion = 0.9;
};

struct Fixture {
    explicit Fixture(const char* name = "akira-auto-picture", bool fresh = true)
        : folder(std::filesystem::temp_directory_path() / name)
    {
        if (fresh)
            std::filesystem::remove_all(folder);
        store.emplace(folder);
        automatic.emplace(*store, false);
        store->finishLoading();
        automatic->setToday(20000);
        automatic->setEnabled(true);
    }

    auto window(const StreamPicture& picture, const Network& network) -> LinkWindow
    {
        const double asked = picture.bitrate / 1000.0 * network.motion;
        const bool full = asked > network.carriesMbps;
        const bool wrong = full || chance(random) < network.hiccups;
        return LinkWindow{ .picture = picture, .receivedMbps = std::min(asked, network.carriesMbps), .roundTrip = network.trip,
            .slowRoundTrip = network.trip + (full ? 90.0 : 8.0), .lossPercent = wrong ? 3.0 : 0.1,
            .picturesLost = wrong ? 9U : 0U, .overloaded = toInt(picture.resolution) > network.decodes };
    }

    /// Plays one game of so many minutes with what was chosen for it.
    auto play(StreamProfile profile, const Network& network, int minutes = 20, const char* wifi = "home") -> StreamPicture
    {
        automatic->enter(profile, wifi);
        const StreamPicture picture = automatic->choose(profile).picture;
        for (int each = 0; each < minutes * 6; ++each)
            automatic->learn(window(picture, network));
        return picture;
    }

    auto settled(StreamProfile profile, const Network& network, int games = 12) -> AutoPicture::Choice
    {
        for (int each = 0; each < games; ++each)
            play(profile, network);
        return automatic->choose(profile);
    }

    std::filesystem::path folder;
    std::optional<akira::settings::SettingsStore> store;
    std::optional<AutoPicture> automatic;
    std::mt19937 random{ 7 };
    std::uniform_real_distribution<double> chance{ 0.0, 1.0 };
};

auto running(int height, int kbps, double mbps) -> StreamStats
{
    StreamStats stats;
    stats.requested_height = height;
    stats.requested_fps = 60;
    stats.requested_bitrate = kbps;
    stats.measured_bitrate_mbps = static_cast<float>(mbps);
    stats.rtt_valid = true;
    stats.rtt_ms = 20.0F;
    return stats;
}

}

TEST(link_meter_leaves_out_the_start_and_closes_a_window_every_ten_seconds)
{
    LinkMeter meter;
    const auto start = LinkMeter::Clock::time_point{} + std::chrono::hours(1);
    meter.begin(start);
    StreamStats stats = running(720, 10000, 8.0);
    stats.network_frames_lost = 50;
    int windows = 0;
    std::optional<LinkWindow> last;
    for (int half = 0; half <= 120; ++half) {
        // Whatever was lost before the measure began is not the measure's.
        stats.network_frames_lost = half < 30 ? 50 : 50 + static_cast<std::size_t>(half > 60 ? 3 : 0);
        stats.rtt_ms = half % 10 == 0 ? 90.0F : 20.0F;
        if (const auto done = meter.sample(stats, start + std::chrono::milliseconds(500 * half))) {
            ++windows;
            last = done;
        }
        if (half == 50)
            CHECK_EQ(last->picturesLost, std::uint64_t{0});
    }
    CHECK_EQ(windows, 4);
    REQUIRE(last.has_value());
    CHECK(last->receivedMbps > 7.9 && last->receivedMbps < 8.1);
    CHECK(last->roundTrip > 19.0 && last->roundTrip < 21.0);
    CHECK_EQ(last->picture.bitrate, 10000);
    CHECK(!last->overloaded);
}

TEST(link_meter_drops_what_a_cut_spoiled)
{
    LinkMeter meter;
    auto now = LinkMeter::Clock::time_point{} + std::chrono::hours(1);
    meter.begin(now);
    now += LinkMeter::grace;
    for (int half = 0; half < 15; ++half)
        CHECK(!meter.sample(running(720, 10000, 8.0), now + std::chrono::milliseconds(500 * half)));
    meter.interrupt(now + std::chrono::seconds(8));
    CHECK(!meter.sample(running(720, 10000, 8.0), now + std::chrono::seconds(12)));
}

TEST(link_meter_does_not_join_what_a_pause_separates)
{
    LinkMeter meter;
    auto now = LinkMeter::Clock::time_point{} + std::chrono::hours(1);
    meter.begin(now);
    now += LinkMeter::grace;
    StreamStats stats = running(720, 10000, 8.0);
    for (int half = 0; half < 15; ++half)
        CHECK(!meter.sample(stats, now + std::chrono::milliseconds(500 * half)));
    now += std::chrono::minutes(10);
    stats.network_frames_lost = 400;
    std::optional<LinkWindow> done;
    int halves = 0;
    for (; halves <= 25 && !done; ++halves)
        done = meter.sample(stats, now + std::chrono::milliseconds(500 * halves));
    REQUIRE(done.has_value());
    CHECK_EQ(halves, 21);
    CHECK_EQ(done->picturesLost, std::uint64_t{0});
}

TEST(link_meter_sees_a_switch_that_cannot_keep_up)
{
    LinkMeter meter;
    auto now = LinkMeter::Clock::time_point{} + std::chrono::hours(1);
    meter.begin(now);
    now += LinkMeter::grace;
    StreamStats stats = running(1080, 15000, 13.0);
    stats.decode_ms = 21.0F;
    std::optional<LinkWindow> done;
    for (int half = 0; half <= 20 && !done; ++half)
        done = meter.sample(stats, now + std::chrono::milliseconds(500 * half));
    REQUIRE(done.has_value());
    CHECK(done->overloaded);
}

TEST(auto_picture_starts_carefully_and_says_so)
{
    Fixture fixture;
    CHECK_EQ(fixture.automatic->choose(StreamProfile::Local).picture.bitrate, 10000);
    CHECK_EQ(fixture.automatic->choose(StreamProfile::Vpn).picture.bitrate, 6000);
    CHECK_EQ(fixture.automatic->choose(StreamProfile::LocalTv).picture.bitrate, 15000);
    CHECK(fixture.automatic->choose(StreamProfile::Vpn).why == Why::Starting);
}

TEST(auto_picture_waits_for_a_sample_large_enough_before_asking_for_more)
{
    Fixture fixture;
    const Network good;
    fixture.play(StreamProfile::Vpn, good, 2);
    CHECK_EQ(fixture.automatic->choose(StreamProfile::Vpn).picture.bitrate, 6000);
    CHECK(fixture.automatic->choose(StreamProfile::Vpn).why == Why::Learning);
    CHECK_EQ(fixture.automatic->choose(StreamProfile::Vpn).progress, 40);
    fixture.play(StreamProfile::Vpn, good, 3);
    CHECK_EQ(fixture.automatic->choose(StreamProfile::Vpn).picture.bitrate, 8000);
    CHECK(fixture.automatic->choose(StreamProfile::Vpn).why == Why::Trying);
}

TEST(auto_picture_learns_nothing_about_the_bitrate_from_a_still_picture)
{
    Fixture fixture;
    fixture.settled(StreamProfile::Vpn, Network{ .motion = 0.2 });
    CHECK_EQ(fixture.automatic->choose(StreamProfile::Vpn).picture.bitrate, 6000);
}

TEST(auto_picture_reaches_the_best_picture_of_each_screen_on_a_good_network)
{
    Fixture fixture;
    const auto handheld = fixture.settled(StreamProfile::Local, Network{});
    CHECK_EQ(handheld.picture.bitrate, 12000);
    CHECK(handheld.picture.resolution == VideoResolution::P720);
    CHECK(!handheld.rebuilt());
    CHECK(handheld.why == Why::Best);
    const auto tv = fixture.settled(StreamProfile::LocalTv, Network{});
    CHECK_EQ(tv.picture.bitrate, 20000);
    CHECK(tv.picture.resolution == VideoResolution::P1080);
    const auto tunnel = fixture.settled(StreamProfile::VpnTv, Network{ .trip = 45.0 });
    CHECK_EQ(tunnel.picture.bitrate, 15000);
}

TEST(auto_picture_settles_under_what_the_network_carries_and_stays_there)
{
    for (const double carries : { 3.0, 5.0, 7.0, 8.5, 10.0, 12.5, 16.0 }) {
        for (const StreamProfile profile : akira::play::streamProfiles) {
            Fixture fixture;
            const Network network{ .carriesMbps = carries, .trip = 40.0, .hiccups = 0.01 };
            const auto choice = fixture.settled(profile, network, 14);
            const auto rungs = AutoPicture::ladder(profile, false);
            int best = rungs.front().bitrate;
            for (const StreamPicture& rung : rungs)
                if (rung.bitrate / 1000.0 * network.motion <= carries)
                    best = rung.bitrate;
            CHECK_EQ(choice.picture.bitrate, best);
            std::set<int> used;
            for (int game = 0; game < 8; ++game)
                used.insert(fixture.play(profile, network).bitrate);
            CHECK_EQ(used.size(), std::size_t{1});
        }
    }
}

TEST(auto_picture_hears_a_queue_before_anything_is_lost)
{
    Fixture fixture;
    fixture.automatic->enter(StreamProfile::Vpn, "phone");
    const StreamPicture picture = fixture.automatic->choose(StreamProfile::Vpn).picture;
    for (int each = 0; each < 40; ++each) {
        const bool late = each % 3 == 0;
        fixture.automatic->learn(LinkWindow{ .picture = picture, .receivedMbps = 5.5, .roundTrip = 40.0, .slowRoundTrip = late ? 160.0 : 48.0 });
    }
    CHECK_EQ(fixture.automatic->choose(StreamProfile::Vpn).picture.bitrate, 4000);
}

TEST(auto_picture_does_not_give_up_the_picture_when_less_does_not_help)
{
    Fixture fixture;
    const auto choice = fixture.settled(StreamProfile::Vpn, Network{ .trip = 60.0, .hiccups = 0.35 });
    CHECK(choice.why == Why::Unsteady);
    CHECK(choice.picture.bitrate >= 4000);
}

TEST(auto_picture_goes_down_on_a_network_that_comes_and_goes)
{
    Fixture fixture;
    std::uniform_real_distribution<double> carries(4.0, 14.0);
    for (int game = 0; game < 10; ++game) {
        fixture.automatic->enter(StreamProfile::Local, "cafe");
        const StreamPicture picture = fixture.automatic->choose(StreamProfile::Local).picture;
        for (int each = 0; each < 120; ++each)
            fixture.automatic->learn(fixture.window(picture, Network{ .carriesMbps = carries(fixture.random), .trip = 35.0 }));
    }
    const auto choice = fixture.automatic->choose(StreamProfile::Local);
    CHECK_EQ(choice.picture.bitrate, 4000);
    CHECK(choice.why == Why::NetworkLimit);
}

TEST(auto_picture_keeps_to_what_the_switch_can_decode)
{
    Fixture fixture;
    const auto choice = fixture.settled(StreamProfile::LocalTv, Network{ .decodes = 720 });
    CHECK(choice.picture.resolution == VideoResolution::P720);
    CHECK(choice.rebuilt());
    CHECK_EQ(choice.screenLines, 1080);
    CHECK(choice.why == Why::SwitchLimit);
}

TEST(auto_picture_tells_networks_and_the_vpn_apart)
{
    Fixture fixture;
    for (int game = 0; game < 10; ++game) {
        fixture.play(StreamProfile::Vpn, Network{ .carriesMbps = 5.0 }, 20, "phone");
        fixture.play(StreamProfile::Vpn, Network{}, 20, "friends");
        fixture.play(StreamProfile::Local, Network{}, 20, "home");
    }
    fixture.automatic->enter(StreamProfile::Vpn, "phone");
    CHECK_EQ(fixture.automatic->choose(StreamProfile::Vpn).picture.bitrate, 4000);
    fixture.automatic->enter(StreamProfile::Vpn, "friends");
    CHECK_EQ(fixture.automatic->choose(StreamProfile::Vpn).picture.bitrate, 12000);
    CHECK_EQ(fixture.automatic->choose(StreamProfile::Local).picture.bitrate, 12000);
}

TEST(auto_picture_follows_a_network_that_gets_worse_and_one_that_gets_better)
{
    Fixture fixture;
    CHECK_EQ(fixture.settled(StreamProfile::Vpn, Network{}).picture.bitrate, 12000);
    CHECK_EQ(fixture.settled(StreamProfile::Vpn, Network{ .carriesMbps = 5.6 }).picture.bitrate, 6000);
    // The network was mended: the next try comes a week later, not sooner.
    CHECK_EQ(fixture.settled(StreamProfile::Vpn, Network{}).picture.bitrate, 6000);
    fixture.automatic->setToday(20000 + WayRecord::secondChance);
    CHECK_EQ(fixture.settled(StreamProfile::Vpn, Network{}).picture.bitrate, 12000);
}

TEST(auto_picture_keeps_what_it_learned_and_survives_a_spoiled_file)
{
    AutoPicture::Choice before;
    {
        Fixture fixture("akira-auto-kept");
        before = fixture.settled(StreamProfile::Vpn, Network{ .carriesMbps = 7.5 });
        CHECK(fixture.store->trySave());
    }
    {
        Fixture fixture("akira-auto-kept", false);
        const auto after = fixture.automatic->choose(StreamProfile::Vpn);
        CHECK_EQ(after.picture.bitrate, before.picture.bitrate);
        CHECK(after.why == before.why);
        CHECK_EQ(after.minutes, before.minutes);
        fixture.automatic->forget(StreamProfile::Vpn);
        CHECK(fixture.automatic->choose(StreamProfile::Vpn).why == Why::Starting);
    }
    const auto spoiled = WayRecord::read(toml::table{ { "round_trip", "hello" }, { "windows", -4 },
        { "tallies", toml::array{ 3, toml::array{ 1, 2 }, toml::array{ -5, 720, 1, 1, 1, 1, 1 }, toml::array{ 6000, 720, 10, 900, 900, 900, 5 } } } });
    CHECK_EQ(spoiled.tallies().size(), std::size_t{1});
    CHECK_EQ(spoiled.tallies().front().loaded, 10);
    CHECK_EQ(spoiled.minutes(), 0);
}

TEST(auto_picture_leaves_the_games_of_the_player_as_they_were_once_off)
{
    using akira::play::StreamSettings;
    Fixture fixture;
    StreamSettings settings(*fixture.store, false);
    akira::settings::DeveloperSettings developer(*fixture.store);
    akira::play::StreamState state(settings, *fixture.automatic, developer);
    const StreamPicture mine{ .resolution = VideoResolution::P540, .fps = akira::play::VideoFps::Fps30, .bitrate = 3500 };
    settings.setPicture(StreamProfile::VpnTv, mine);
    settings.setFsrEnabled(StreamProfile::VpnTv, true);
    settings.setFsrTarget(StreamProfile::VpnTv, 720);
    settings.setRcasEnabled(false);

    fixture.settled(StreamProfile::VpnTv, Network{ .carriesMbps = 9.5 });
    state.setProfile(StreamProfile::VpnTv);
    CHECK_EQ(state.picture().bitrate, 10000);
    CHECK_EQ(state.easuTargetHeight(), 1080);
    CHECK(state.easuEnabled());
    CHECK(state.rcasEnabled());

    // Turned off in the middle of a game: the picture on the screen stays until the game is started again.
    fixture.automatic->setEnabled(false);
    CHECK_EQ(state.picture().bitrate, 10000);
    state.setProfile(StreamProfile::VpnTv);
    CHECK(state.picture() == mine);
    CHECK(state.easuEnabled());
    CHECK_EQ(state.easuTargetHeight(), 720);
    CHECK(!state.rcasEnabled());
    CHECK(!state.chosen().has_value());
}
