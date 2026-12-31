#include <chrono>
#include <filesystem>
#include <functional>
#include <random>
#include <set>

#include "play/analysis_run.hpp"
#include "play/auto_picture.hpp"
#include "play/link_meter.hpp"
#include "play/picture_analysis.hpp"
#include "play/picture_score.hpp"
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
            .picturesLost = wrong ? 9U : 0U, .decodeMs = toInt(picture.resolution) > network.decodes ? 19.0 : 5.0, .overloaded = toInt(picture.resolution) > network.decodes };
    }

    struct Run {
        AutoPicture::Choice choice;
        int tries = 1;
        int seconds = 0;
    };

    /// Runs an analysis to its end over that network.
    auto analyse(StreamProfile profile, const Network& network, const char* wifi = "home") -> Run
    {
        automatic->enter(profile, wifi);
        akira::play::PictureAnalysis analysis(*automatic, profile);
        Run run{ .seconds = 10 };
        for (int each = 0; each < 500; ++each) {
            const auto step = analysis.learn(window(analysis.picture(), network));
            run.seconds += static_cast<int>(LinkMeter::window.count());
            if (step == akira::play::PictureAnalysis::Step::Done)
                break;
            if (step == akira::play::PictureAnalysis::Step::Changing) {
                ++run.tries;
                run.seconds += 18;
            }
        }
        CHECK(analysis.done());
        run.choice = automatic->choose(profile);
        return run;
    }

    /// Plays so many minutes with what was chosen.
    auto play(StreamProfile profile, const Network& network, int minutes = 20, const char* wifi = "home") -> StreamPicture
    {
        automatic->enter(profile, wifi);
        const StreamPicture picture = automatic->choose(profile).picture;
        for (int each = 0; each < minutes * 12; ++each)
            automatic->learn(window(picture, network));
        return picture;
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

TEST(link_meter_leaves_out_the_start_and_closes_a_window_every_five_seconds)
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
        stats.network_frames_lost = half < 20 ? 50 : 50 + static_cast<std::size_t>(half > 60 ? 3 : 0);
        stats.rtt_ms = half % 10 == 0 ? 90.0F : 20.0F;
        if (const auto done = meter.sample(stats, start + std::chrono::milliseconds(500 * half))) {
            ++windows;
            last = done;
        }
        if (half == 50)
            CHECK_EQ(last->picturesLost, std::uint64_t{0});
    }
    CHECK_EQ(windows, 9);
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
    for (int half = 0; half < 9; ++half)
        CHECK(!meter.sample(running(720, 10000, 8.0), now + std::chrono::milliseconds(500 * half)));
    meter.interrupt(now + std::chrono::seconds(4));
    CHECK(!meter.sample(running(720, 10000, 8.0), now + std::chrono::seconds(7)));
}

TEST(link_meter_does_not_join_what_a_pause_separates)
{
    LinkMeter meter;
    auto now = LinkMeter::Clock::time_point{} + std::chrono::hours(1);
    meter.begin(now);
    now += LinkMeter::grace;
    StreamStats stats = running(720, 10000, 8.0);
    for (int half = 0; half < 9; ++half)
        CHECK(!meter.sample(stats, now + std::chrono::milliseconds(500 * half)));
    now += std::chrono::minutes(10);
    stats.network_frames_lost = 400;
    std::optional<LinkWindow> done;
    int halves = 0;
    for (; halves <= 25 && !done; ++halves)
        done = meter.sample(stats, now + std::chrono::milliseconds(500 * halves));
    REQUIRE(done.has_value());
    CHECK_EQ(halves, 11);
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

TEST(picture_score_finds_the_balance_for_each_screen_and_what_it_carries)
{
    // What an experienced player would choose by hand for each network.
    struct Case { StreamProfile profile; double carries; int height; int least; int most; };
    for (const Case& each : { Case{ StreamProfile::Local, 100.0, 720, 13000, 15000 }, Case{ StreamProfile::LocalTv, 100.0, 1080, 22500, 25000 },
             Case{ StreamProfile::VpnTv, 100.0, 1080, 17000, 20000 }, Case{ StreamProfile::Vpn, 100.0, 720, 12000, 15000 },
             Case{ StreamProfile::Local, 9.0, 720, 6500, 7500 }, Case{ StreamProfile::LocalTv, 9.0, 720, 6500, 7500 },
             Case{ StreamProfile::LocalTv, 17.0, 1080, 12000, 14000 }, Case{ StreamProfile::Vpn, 5.2, 540, 4000, 4500 },
             Case{ StreamProfile::Vpn, 3.2, 540, 2200, 2700 }, Case{ StreamProfile::Remote, 7.0, 540, 5000, 6000 } }) {
        Fixture fixture;
        const auto run = fixture.analyse(each.profile, Network{ .carriesMbps = each.carries, .trip = 30.0 });
        const StreamPicture& picture = run.choice.picture;
        std::printf("      %d carries %5.1f: %4dp%d %5d kbps, sharpening %2d, image %3d steady %3d reaction %3d, why %d, %d tries, %d s\n",
            static_cast<int>(each.profile), each.carries, toInt(picture.resolution), toInt(picture.fps), picture.bitrate, run.choice.sharpening,
            run.choice.image, run.choice.steadiness, run.choice.reaction, static_cast<int>(run.choice.why), run.tries, run.seconds);
        CHECK_EQ(toInt(picture.resolution), each.height);
        CHECK(picture.bitrate >= each.least && picture.bitrate <= each.most);
        CHECK(picture.bitrate / 1000.0 <= each.carries * 0.9 || each.carries < 2.5);
    }
}

TEST(picture_score_ranks_without_a_weak_spot)
{
    const WayRecord nothing;
    for (const StreamProfile profile : akira::play::streamProfiles) {
        const auto ranked = akira::play::PictureScore(profile, false, nothing).ranked();
        CHECK(ranked.size() > 20);
        for (const auto& each : ranked) {
            CHECK(each.image > 0.0 && each.image <= 1.0);
            CHECK(each.steadiness > 0.0 && each.steadiness <= 1.0);
            CHECK(each.reaction > 0.0 && each.reaction <= 1.0);
            CHECK(each.sharpening >= 0 && each.sharpening <= 65);
        }
        CHECK(ranked.front().picture.fps == akira::play::VideoFps::Fps60);
        CHECK(ranked.front().image > 0.8);
    }
}

TEST(analysis_of_a_good_network_takes_one_picture_and_two_minutes)
{
    Fixture fixture;
    const auto run = fixture.analyse(StreamProfile::Local, Network{});
    CHECK_EQ(run.tries, 1);
    CHECK(run.seconds <= 135);
    CHECK(run.choice.why == Why::Best);
    CHECK(run.choice.known());
    CHECK(!run.choice.partial);
}

TEST(analysis_ends_under_what_any_network_carries_within_six_minutes)
{
    int longest = 0;
    for (const double carries : { 2.5, 3.0, 4.0, 5.0, 6.0, 7.0, 8.5, 10.0, 12.5, 16.0, 40.0 })
        for (const StreamProfile profile : akira::play::streamProfiles)
            for (const double hiccups : { 0.0, 0.02 }) {
                Fixture fixture;
                fixture.random.seed(static_cast<unsigned>(carries * 10.0) + static_cast<unsigned>(profile));
                const Network network{ .carriesMbps = carries, .trip = 40.0, .hiccups = hiccups };
                const auto run = fixture.analyse(profile, network);
                longest = std::max(longest, run.seconds);
                CHECK(run.choice.picture.bitrate / 1000.0 * network.motion <= carries);
                // Nor far less than it could be: that would be a worse picture for nothing.
                const double carried = std::min(carries, 14.0);
                if (run.choice.picture.bitrate / 1000.0 < carried * 0.5 && !(run.choice.why == Why::Best))
                    std::printf("      low: way %d carries %.1f chose %d\n", static_cast<int>(profile), carries, run.choice.picture.bitrate);
                CHECK(run.choice.why == Why::Best || run.choice.picture.bitrate / 1000.0 >= carried * 0.5);
                // Playing with it changes nothing.
                for (int game = 0; game < 4; ++game)
                    fixture.play(profile, network);
                CHECK(fixture.automatic->choose(profile).picture == run.choice.picture);
            }
    std::printf("      longest %d s\n", longest);
    CHECK(longest <= 360);
}

TEST(analysis_does_not_give_up_the_picture_when_less_does_not_help)
{
    Fixture fixture;
    const auto run = fixture.analyse(StreamProfile::Vpn, Network{ .trip = 60.0, .hiccups = 0.4 });
    CHECK(run.choice.why == Why::Unsteady);
    CHECK(run.choice.picture.bitrate >= 8000);
}

TEST(analysis_keeps_to_what_the_switch_can_decode)
{
    Fixture fixture;
    const auto run = fixture.analyse(StreamProfile::LocalTv, Network{ .decodes = 720 });
    CHECK(run.choice.picture.resolution == VideoResolution::P720);
    CHECK(run.choice.rebuilt());
    CHECK_EQ(run.choice.screenLines, 1080);
    CHECK(run.choice.sharpening >= 40);
    CHECK(run.choice.why == Why::SwitchLimit);
}

TEST(analysis_of_a_still_picture_stays_careful_and_says_so)
{
    Fixture fixture;
    fixture.automatic->enter(StreamProfile::Vpn, "home");
    const Network still{ .motion = 0.15 };
    {
        akira::play::PictureAnalysis analysis(*fixture.automatic, StreamProfile::Vpn);
        for (int each = 0; each < 5; ++each)
            CHECK(analysis.learn(fixture.window(analysis.picture(), still)) == akira::play::PictureAnalysis::Step::Measuring);
        CHECK(analysis.progress().still);
    }
    const auto run = fixture.analyse(StreamProfile::Vpn, still);
    CHECK(run.choice.partial);
    CHECK(run.choice.known());
    CHECK(run.choice.picture.bitrate <= 6000);
    CHECK(run.seconds <= 230);
}

TEST(analysis_shows_how_far_it_is)
{
    Fixture fixture;
    fixture.automatic->enter(StreamProfile::Local, "home");
    akira::play::PictureAnalysis analysis(*fixture.automatic, StreamProfile::Local);
    int before = analysis.progress().percent;
    CHECK_EQ(before, 0);
    CHECK(analysis.progress().left == std::chrono::seconds(120));
    for (int each = 0; each < 23; ++each) {
        CHECK(analysis.learn(fixture.window(analysis.picture(), Network{})) == akira::play::PictureAnalysis::Step::Measuring);
        CHECK(analysis.progress().percent > before);
        before = analysis.progress().percent;
    }
    CHECK(analysis.progress().left == std::chrono::seconds(5));
    CHECK(analysis.learn(fixture.window(analysis.picture(), Network{})) == akira::play::PictureAnalysis::Step::Done);
    // Measured with room to spare, played with a little less.
    CHECK(analysis.changes());
    CHECK(analysis.picture().bitrate > fixture.automatic->choose(StreamProfile::Local).picture.bitrate);
}

TEST(analysis_forgives_one_cut_and_goes_lower_after_two)
{
    Fixture fixture;
    fixture.automatic->enter(StreamProfile::Vpn, "home");
    akira::play::PictureAnalysis analysis(*fixture.automatic, StreamProfile::Vpn);
    const StreamPicture first = analysis.picture();
    CHECK(analysis.cut() == akira::play::PictureAnalysis::Step::Measuring);
    CHECK(analysis.picture() == first);
    CHECK(analysis.cut() == akira::play::PictureAnalysis::Step::Changing);
    CHECK(analysis.picture().bitrate < first.bitrate);
}

TEST(analysis_given_up_brings_back_what_was_known)
{
    Fixture fixture;
    const auto known = fixture.analyse(StreamProfile::Vpn, Network{ .carriesMbps = 9.0 }).choice;
    {
        akira::play::PictureAnalysis analysis(*fixture.automatic, StreamProfile::Vpn);
        CHECK(fixture.automatic->asked(StreamProfile::Vpn).why == Why::Trying);
        CHECK(fixture.automatic->asked(StreamProfile::Vpn).picture == analysis.picture());
        for (int each = 0; each < 6; ++each)
            static_cast<void>(analysis.learn(fixture.window(analysis.picture(), Network{ .carriesMbps = 1.0 })));
    }
    CHECK(fixture.automatic->choose(StreamProfile::Vpn) == known);
    CHECK(fixture.automatic->asked(StreamProfile::Vpn) == known);

    // Nothing was known: nothing is afterwards.
    fixture.automatic->enter(StreamProfile::Local, "elsewhere");
    {
        akira::play::PictureAnalysis analysis(*fixture.automatic, StreamProfile::Local);
        static_cast<void>(analysis.learn(fixture.window(analysis.picture(), Network{})));
    }
    CHECK(fixture.automatic->needsAnalysis(StreamProfile::Local));
}

namespace {

/// What a network does from one window to the next.
struct Weather {
    const char* name;
    double trip;
    double jitter;
    double loss;
    /// Megabits per second at that window, and whether it goes wrong by itself.
    double (*carries)(int window);
    bool (*fault)(int window, double dice);
    int least;
    int most;
};

double plenty(int) { return 200.0; }
bool never(int, double) { return false; }

}

TEST(analysis_judges_the_usual_state_of_a_network_and_not_its_moments)
{
    using Level = akira::play::PictureScore::Level;
    const Weather weathers[] = {
        { "perfect", 4.0, 2.0, 0.0, plenty, never, 13000, 15000 },
        { "perfect, one drop", 4.0, 2.0, 0.0, plenty, [](int at, double) { return at == 9; }, 13000, 15000 },
        { "perfect, stray drops", 4.0, 2.0, 0.0, plenty, [](int at, double) { return at % 17 == 5; }, 12000, 15000 },
        { "perfect, 20 s bad at the start", 4.0, 2.0, 0.0, plenty, [](int at, double) { return at < 4; }, 12000, 15000 },
        { "perfect, 30 s bad in the middle", 4.0, 2.0, 0.0, plenty, [](int at, double) { return at >= 10 && at < 16; }, 12000, 15000 },
        { "great for 40 s, then 5 Mbps", 15.0, 6.0, 0.1, [](int at) { return at < 8 ? 200.0 : 5.0; }, never, 3000, 4500 },
        { "great for 1 min 40, then 5 Mbps", 15.0, 6.0, 0.1, [](int at) { return at < 20 ? 200.0 : 5.0; }, never, 3000, 4500 },
        { "great and poor by turns", 15.0, 6.0, 0.1, [](int at) { return at / 4 % 2 == 0 ? 200.0 : 6.0; }, never, 3500, 5500 },
        { "average, 12 Mbps", 35.0, 12.0, 0.2, [](int) { return 12.0; }, never, 9000, 11000 },
        { "average, 12 Mbps with drops", 35.0, 12.0, 0.2, [](int) { return 12.0; }, [](int, double dice) { return dice < 0.04; }, 8000, 11000 },
        { "slow, 5 Mbps", 50.0, 20.0, 0.3, [](int) { return 5.0; }, never, 3500, 4500 },
        { "far but clean", 90.0, 10.0, 0.0, plenty, never, 10000, 15000 },
    };
    int before = 0;
    for (const Weather& each : weathers) {
        int lowest = 100000;
        int highest = 0;
        int longest = 0;
        Level level = Level::Weak;
        for (unsigned seed = 1; seed <= 25; ++seed) {
            Fixture fixture;
            fixture.random.seed(seed);
            fixture.automatic->enter(StreamProfile::Local, "home");
            akira::play::PictureAnalysis analysis(*fixture.automatic, StreamProfile::Local);
            int at = 0;
            int seconds = 10;
            for (; at < 400; ++at) {
                const StreamPicture picture = analysis.picture();
                const double asked = picture.bitrate / 1000.0 * (0.8 + 0.15 * fixture.chance(fixture.random));
                const double carries = each.carries(at);
                const bool full = asked > carries;
                const bool wrong = full || each.fault(at, fixture.chance(fixture.random));
                seconds += 5;
                const auto step = analysis.learn(LinkWindow{ .picture = picture, .receivedMbps = std::min(asked, carries), .roundTrip = each.trip,
                    .slowRoundTrip = each.trip + (full ? 90.0 : each.jitter), .lossPercent = wrong ? 4.0 : each.loss,
                    .picturesLost = wrong ? 9U : 0U, .decodeMs = 5.0 });
                if (step == akira::play::PictureAnalysis::Step::Done)
                    break;
                if (step == akira::play::PictureAnalysis::Step::Changing)
                    seconds += 18;
            }
            const auto choice = fixture.automatic->choose(StreamProfile::Local);
            lowest = std::min(lowest, choice.picture.bitrate);
            highest = std::max(highest, choice.picture.bitrate);
            longest = std::max(longest, seconds);
            level = choice.level;
        }
        std::printf("      %-34s %5d to %5d kbps, level %d, at most %d s\n", each.name, lowest, highest, 4 - static_cast<int>(level), longest);
        CHECK(lowest >= each.least);
        CHECK(highest <= each.most);
        CHECK(longest <= 360);
        if (&each < &weathers[5])
            CHECK(level == Level::Excellent);
        ++before;
    }
    CHECK_EQ(before, 12);
}

TEST(analysis_follows_the_network_step_by_step)
{
    // The more a network carries, the better the picture, without a wide gap between two steps, on either screen.
    struct Case { StreamProfile profile; double full; int steps; };
    for (const Case& each : { Case{ StreamProfile::Local, 13.0, 35 }, Case{ StreamProfile::Remote, 13.0, 35 }, Case{ StreamProfile::Vpn, 13.0, 35 },
             Case{ StreamProfile::LocalTv, 20.0, 42 }, Case{ StreamProfile::RemoteTv, 20.0, 42 }, Case{ StreamProfile::VpnTv, 17.0, 42 } }) {
        std::string shown;
        StreamPicture before{ .bitrate = 0 };
        int steps = 0;
        for (double carries = 2.6; carries <= 26.0; carries += 0.2) {
            Fixture fixture;
            const StreamPicture picture = fixture.analyse(each.profile, Network{ .carriesMbps = carries }).choice.picture;
            CHECK(picture.bitrate >= before.bitrate);
            CHECK(picture.bitrate / 1000.0 >= std::min(carries * 0.72, each.full * 0.9));
            CHECK(before.bitrate == 0 || picture.bitrate - before.bitrate <= std::max(1100, before.bitrate / 8));
            if (picture != before) {
                ++steps;
                shown += " " + std::to_string(toInt(picture.resolution)) + "/" + std::to_string(picture.bitrate / 100);
            }
            before = picture;
        }
        std::printf("      way %d: %d steps%s\n", static_cast<int>(each.profile), steps, shown.c_str());
        CHECK(steps >= each.steps);
    }
}

TEST(auto_picture_asks_for_an_analysis_once_for_each_network_and_way)
{
    Fixture fixture;
    fixture.automatic->enter(StreamProfile::Local, "home");
    CHECK(fixture.automatic->choose(StreamProfile::Local).why == Why::Unknown);
    CHECK(fixture.automatic->needsAnalysis(StreamProfile::Local));
    fixture.analyse(StreamProfile::Local, Network{});
    CHECK(!fixture.automatic->needsAnalysis(StreamProfile::Local));
    // Docking on the same network is no reason to be measured again: the TV gets the best of what was shown to come
    // through, and is told that there may be more.
    CHECK(!fixture.automatic->needsAnalysis(StreamProfile::LocalTv));
    const auto docked = fixture.automatic->choose(StreamProfile::LocalTv);
    CHECK(docked.picture.resolution == VideoResolution::P1080);
    CHECK(docked.picture.bitrate <= 18750);
    CHECK(docked.roomForMore);
    // The network is the same one, however little of it was asked.
    CHECK(docked.level == akira::play::PictureScore::Level::Excellent);
    fixture.analyse(StreamProfile::LocalTv, Network{});
    CHECK(!fixture.automatic->needsAnalysis(StreamProfile::LocalTv));
    CHECK(!fixture.automatic->choose(StreamProfile::LocalTv).roomForMore);
    CHECK(fixture.automatic->choose(StreamProfile::LocalTv).picture.bitrate > docked.picture.bitrate);
    CHECK(!fixture.automatic->needsAnalysis(StreamProfile::Local));
    CHECK(fixture.automatic->needsAnalysis(StreamProfile::Vpn));

    // Another Wi-Fi, then back.
    CHECK(fixture.automatic->look("hotel"));
    CHECK(!fixture.automatic->look("hotel"));
    CHECK(fixture.automatic->needsAnalysis(StreamProfile::Local));
    CHECK(fixture.automatic->look("home"));
    CHECK(!fixture.automatic->needsAnalysis(StreamProfile::Local));
    // Offline: the last one used.
    CHECK(fixture.automatic->look(""));
    CHECK(!fixture.automatic->needsAnalysis(StreamProfile::Local));

    // Turned off and on again: what was measured is used at once.
    const auto known = fixture.automatic->choose(StreamProfile::Local);
    fixture.automatic->setEnabled(false);
    CHECK(!fixture.automatic->needsAnalysis(StreamProfile::Vpn));
    fixture.automatic->setEnabled(true);
    CHECK(fixture.automatic->choose(StreamProfile::Local) == known);
}

TEST(auto_picture_keeps_what_was_measured_game_after_game)
{
    for (const StreamProfile profile : { StreamProfile::Local, StreamProfile::Vpn, StreamProfile::LocalTv, StreamProfile::Remote })
        for (const double carries : { 5.0, 9.0, 100.0 }) {
            Fixture fixture;
            const auto measured = fixture.analyse(profile, Network{ .carriesMbps = carries }).choice;
            // Good games, bad games, for weeks.
            for (int game = 0; game < 30; ++game) {
                fixture.automatic->setToday(20000 + game * 3);
                const StreamPicture played = fixture.play(profile, Network{ .carriesMbps = game % 3 == 2 ? 2.0 : carries }, 10);
                CHECK(played == measured.picture);
                CHECK(!fixture.automatic->needsAnalysis(profile));
            }
            const auto after = fixture.automatic->choose(profile);
            CHECK(after.picture == measured.picture);
            CHECK(after.why == measured.why);
            CHECK_EQ(after.sharpening, measured.sharpening);
        }
}

TEST(auto_picture_says_when_the_network_became_worse_and_leaves_it_to_the_player)
{
    Fixture fixture;
    const auto high = fixture.analyse(StreamProfile::Vpn, Network{}).choice;
    CHECK(!high.worse);
    fixture.play(StreamProfile::Vpn, Network{ .carriesMbps = 6.5 });
    CHECK(fixture.automatic->choose(StreamProfile::Vpn).worse);
    CHECK(fixture.automatic->choose(StreamProfile::Vpn).picture == high.picture);
    CHECK(fixture.store->trySave());
    {
        Fixture again("akira-auto-picture", false);
        again.automatic->look("home");
        CHECK(again.automatic->choose(StreamProfile::Vpn).worse);
    }
    // One bad evening is forgotten.
    fixture.play(StreamProfile::Vpn, Network{}, 60);
    CHECK(!fixture.automatic->choose(StreamProfile::Vpn).worse);
    fixture.play(StreamProfile::Vpn, Network{ .carriesMbps = 6.5 });
    const auto low = fixture.analyse(StreamProfile::Vpn, Network{ .carriesMbps = 6.5 }).choice;
    CHECK(!low.worse);
    CHECK(low.picture.bitrate < high.picture.bitrate);
}

TEST(auto_picture_takes_a_network_it_cannot_tell_for_the_last_one)
{
    Fixture fixture;
    fixture.analyse(StreamProfile::Local, Network{ .carriesMbps = 9.0 });
    const StreamPicture picture = fixture.automatic->choose(StreamProfile::Local).picture;
    fixture.automatic->enter(StreamProfile::Local, "");
    CHECK(!fixture.automatic->needsAnalysis(StreamProfile::Local));
    CHECK(fixture.automatic->choose(StreamProfile::Local).picture == picture);
    fixture.automatic->enter(StreamProfile::Local, "home");
    CHECK(!fixture.automatic->needsAnalysis(StreamProfile::Local));
}

TEST(auto_picture_hears_a_queue_before_anything_is_lost)
{
    Fixture fixture;
    fixture.analyse(StreamProfile::Vpn, Network{ .trip = 40.0 });
    const StreamPicture picture = fixture.automatic->choose(StreamProfile::Vpn).picture;
    for (int each = 0; each < 120; ++each) {
        const bool late = each % 3 == 0;
        fixture.automatic->learn(LinkWindow{ .picture = picture, .receivedMbps = 9.0, .roundTrip = 40.0, .slowRoundTrip = late ? 160.0 : 48.0 });
    }
    CHECK(fixture.automatic->choose(StreamProfile::Vpn).worse);
}

TEST(auto_picture_tells_networks_and_the_vpn_apart)
{
    Fixture fixture;
    const int phone = fixture.analyse(StreamProfile::Vpn, Network{ .carriesMbps = 5.5 }, "phone").choice.picture.bitrate;
    const int friends = fixture.analyse(StreamProfile::Vpn, Network{}, "friends").choice.picture.bitrate;
    fixture.analyse(StreamProfile::Local, Network{}, "home");
    CHECK(phone < friends);
    CHECK(fixture.automatic->look("phone"));
    CHECK_EQ(fixture.automatic->choose(StreamProfile::Vpn).picture.bitrate, phone);
    CHECK(fixture.automatic->needsAnalysis(StreamProfile::Local));
    CHECK(fixture.automatic->look("friends"));
    CHECK_EQ(fixture.automatic->choose(StreamProfile::Vpn).picture.bitrate, friends);
}

TEST(auto_picture_keeps_what_it_learned_and_survives_a_spoiled_file)
{
    AutoPicture::Choice before;
    {
        Fixture fixture("akira-auto-kept");
        before = fixture.analyse(StreamProfile::Vpn, Network{ .carriesMbps = 7.5 }).choice;
        CHECK(fixture.store->trySave());
    }
    {
        Fixture fixture("akira-auto-kept", false);
        const auto after = fixture.automatic->choose(StreamProfile::Vpn);
        CHECK(after.picture == before.picture);
        CHECK(after.why == before.why);
        CHECK_EQ(after.minutes, before.minutes);
        CHECK_EQ(after.age.value_or(-1), AutoPicture::Day{ 0 });
        fixture.automatic->setToday(20012);
        CHECK_EQ(fixture.automatic->choose(StreamProfile::Vpn).age.value_or(-1), AutoPicture::Day{ 12 });
    }
    const auto spoiled = WayRecord::read(toml::table{ { "round_trip", "hello" }, { "windows", -4 }, { "analysed", "yesterday" },
        { "tallies", toml::array{ 3, toml::array{ 1, 2 }, toml::array{ -5, 720, 60, 1, 1, 1, 1, 1, 1, 1, 1 },
                         toml::array{ 6000, 720, 60, 10, 900, 900, 900, -3, 5, 40, 5 } } } });
    CHECK_EQ(spoiled.tallies().size(), std::size_t{ 1 });
    CHECK_EQ(spoiled.tallies().front().loaded, 10);
    CHECK_EQ(spoiled.tallies().front().peak, 0);
    CHECK_EQ(spoiled.minutes(), 0);
    CHECK(!spoiled.analysed());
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

    const auto chosen = fixture.analyse(StreamProfile::VpnTv, Network{ .carriesMbps = 9.5 }).choice;
    state.setProfile(StreamProfile::VpnTv);
    CHECK(state.picture() == chosen.picture);
    CHECK_EQ(state.easuTargetHeight(), 1080);
    CHECK(state.easuEnabled());
    CHECK(state.rcasEnabled());
    CHECK(std::abs(state.rcasSharpness() - (2.0F - 0.02F * static_cast<float>(chosen.sharpening))) < 0.001F);

    // Turned off in the middle of a game: the picture on the screen stays until the game is started again.
    fixture.automatic->setEnabled(false);
    CHECK(state.picture() == chosen.picture);
    state.setProfile(StreamProfile::VpnTv);
    CHECK(state.picture() == mine);
    CHECK(state.easuEnabled());
    CHECK_EQ(state.easuTargetHeight(), 720);
    CHECK(!state.rcasEnabled());
    CHECK(!state.chosen().has_value());

    // And on again: back to what was measured, without measuring.
    fixture.automatic->setEnabled(true);
    state.setProfile(StreamProfile::VpnTv);
    CHECK(state.picture() == chosen.picture);
}

namespace {

/// A game with an analysis over it, second by second, with the cuts it asks for.
struct Session {
    using Phase = akira::play::AnalysisRun::Told::Phase;

    explicit Session(Fixture& fixture)
        : fixture(fixture)
        , run(*fixture.automatic)
    {
    }

    void open(StreamProfile way, const char* wifi = "home")
    {
        profile = way;
        fixture.automatic->enter(way, wifi);
        run.starting(way);
        now += std::chrono::seconds(12);
        run.shown(now);
        picture = fixture.automatic->asked(way).picture;
    }

    /// Plays on; returns how often the console was asked for another picture.
    auto play(const Network& network, int seconds, bool busy = false) -> int
    {
        int asked = 0;
        for (int each = 0; each < seconds; ++each) {
            now += std::chrono::seconds(1);
            if (each % 5 == 4)
                run.learn(fixture.window(picture, network), now);
            if (const auto told = run.told(now))
                phases.insert(told->phase);
            if (!busy && run.due(now)) {
                ++asked;
                open(profile);
            }
        }
        return asked;
    }

    Fixture& fixture;
    akira::play::AnalysisRun run;
    akira::play::AnalysisRun::Clock::time_point now = akira::play::AnalysisRun::Clock::time_point{} + std::chrono::hours(1);
    StreamProfile profile = StreamProfile::Local;
    StreamPicture picture;
    std::set<Phase> phases;
};

}

TEST(analysis_run_measures_applies_and_says_so_by_itself)
{
    Fixture fixture;
    Session session(fixture);
    session.open(StreamProfile::Local);
    CHECK(session.run.running());
    const int cuts = session.play({ .carriesMbps = 6.0 }, 260);
    CHECK(cuts >= 1);
    CHECK(cuts <= 3);
    CHECK(!session.run.running());
    CHECK(fixture.automatic->choose(StreamProfile::Local).known());
    // What is played with at the end is what was chosen.
    CHECK(session.picture == fixture.automatic->choose(StreamProfile::Local).picture);
    using Phase = Session::Phase;
    // The picture tried last was the right one: nothing more to change.
    CHECK(session.phases == std::set({ Phase::Measuring, Phase::Changing, Phase::Outcome }));
    Fixture easy("akira-auto-picture-easy");
    Session smooth(easy);
    smooth.open(StreamProfile::Local);
    CHECK_EQ(smooth.play({}, 180), 1);
    CHECK(smooth.phases == std::set({ Phase::Measuring, Phase::Applying, Phase::Outcome }));
    // And it is quiet from then on, in this game and in the next.
    session.phases.clear();
    CHECK_EQ(session.play({ .carriesMbps = 6.0 }, 120), 0);
    CHECK(session.phases.empty());
    session.run.giveUp();
    session.open(StreamProfile::Local);
    CHECK(!session.run.running());
}

TEST(analysis_run_waits_for_the_menu_to_close)
{
    Fixture fixture;
    Session session(fixture);
    session.open(StreamProfile::Local);
    CHECK_EQ(session.play({ .carriesMbps = 3.0 }, 90, true), 0);
    CHECK_EQ(session.play({ .carriesMbps = 3.0 }, 1), 1);
}

TEST(analysis_run_starts_when_asked_even_if_the_way_is_known)
{
    Fixture fixture;
    fixture.analyse(StreamProfile::Local, { .carriesMbps = 6.0 });
    const StreamPicture before = fixture.automatic->choose(StreamProfile::Local).picture;
    Session session(fixture);
    session.open(StreamProfile::Local);
    CHECK(!session.run.running());
    session.run.ask();
    session.open(StreamProfile::Local);
    CHECK(session.run.running());
    // Leaving half way keeps what was known.
    session.play({}, 20);
    session.run.giveUp();
    CHECK(fixture.automatic->choose(StreamProfile::Local).picture == before);
    CHECK(fixture.automatic->asked(StreamProfile::Local).picture == before);
    session.run.ask();
    session.open(StreamProfile::Local);
    session.play({}, 180);
    CHECK(fixture.automatic->choose(StreamProfile::Local).picture.bitrate > before.bitrate);
}

TEST(analysis_run_does_nothing_while_the_automatic_picture_is_off)
{
    Fixture fixture;
    fixture.automatic->setEnabled(false);
    Session session(fixture);
    session.open(StreamProfile::Local);
    CHECK(!session.run.running());
    CHECK_EQ(session.play({ .carriesMbps = 6.0 }, 120), 0);
    CHECK(session.phases.empty());
}

TEST(analysis_run_survives_cuts_and_another_way)
{
    Fixture fixture;
    Session session(fixture);
    session.open(StreamProfile::Local);
    session.run.cut(session.now);
    CHECK(session.run.running());
    session.open(StreamProfile::Local);
    session.run.cut(session.now);
    // The second cut is the picture's fault; the game comes back with the next one already.
    session.open(StreamProfile::Local);
    CHECK_EQ(session.play({ .carriesMbps = 6.0 }, 4), 0);
    session.play({ .carriesMbps = 6.0 }, 240);
    CHECK(fixture.automatic->choose(StreamProfile::Local).known());
    // From home to the VPN while it runs: the VPN is measured for itself.
    session.run.ask();
    session.open(StreamProfile::Local);
    session.play({}, 20);
    session.open(StreamProfile::Vpn);
    CHECK(session.run.running());
    session.play({ .carriesMbps = 5.0 }, 240);
    CHECK(fixture.automatic->choose(StreamProfile::Vpn).known());
    CHECK(fixture.automatic->choose(StreamProfile::Local).known());
}

TEST(analysis_run_stops_when_the_automatic_picture_is_turned_off)
{
    Fixture fixture;
    Session session(fixture);
    session.open(StreamProfile::Local);
    session.play({ .carriesMbps = 3.0 }, 90, true);
    fixture.automatic->setEnabled(false);
    CHECK_EQ(session.play({ .carriesMbps = 3.0 }, 60), 0);
    CHECK(!session.run.running());
    CHECK(!session.run.told(session.now).has_value());
}

TEST(analysis_run_happens_once_for_a_network_however_many_games_follow)
{
    Fixture fixture;
    const Network network{ .carriesMbps = 6.0 };
    int cuts = 0;
    for (int game = 0; game < 12; ++game) {
        // Akira is started again each time, docked or not.
        CHECK(fixture.store->trySave());
        Fixture later("akira-auto-picture", false);
        Session session(later);
        session.open(game % 2 == 0 ? StreamProfile::Local : StreamProfile::LocalTv);
        CHECK(session.run.running() == (game == 0));
        const int asked = session.play(network, 240);
        CHECK(game == 0 ? asked >= 1 : asked == 0);
        cuts += asked;
        if (game > 0)
            CHECK(session.phases.empty());
        CHECK(later.store->trySave());
        fixture.automatic.reset();
        fixture.store.emplace(fixture.folder);
        fixture.automatic.emplace(*fixture.store, false);
        fixture.store->finishLoading();
    }
    CHECK(cuts <= 3);
}

TEST(analysis_run_stopped_leaves_the_own_settings_and_comes_back_with_the_next_game)
{
    Fixture fixture;
    Session session(fixture);
    session.open(StreamProfile::Vpn);
    session.play({}, 20);
    session.run.giveUp();
    CHECK_EQ(session.play({}, 120), 0);
    CHECK(!fixture.automatic->used(StreamProfile::Vpn).has_value());
    session.open(StreamProfile::Vpn);
    CHECK(session.run.running());
    session.play({}, 180);
    const StreamPicture known = fixture.automatic->choose(StreamProfile::Vpn).picture;
    // Stopping another analysis leaves the last one in use, and it is not needed again.
    session.run.ask();
    session.open(StreamProfile::Vpn);
    session.play({ .carriesMbps = 3.0 }, 12);
    session.run.giveUp();
    CHECK(fixture.automatic->choose(StreamProfile::Vpn).picture == known);
    session.open(StreamProfile::Vpn);
    CHECK(!session.run.running());
}
