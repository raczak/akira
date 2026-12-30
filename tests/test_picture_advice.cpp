#include <filesystem>

#include "play/picture_advice.hpp"
#include "play/picture_profile.hpp"
#include "play/stream_profile.hpp"
#include "play/stream_settings.hpp"
#include "play/video_mode.hpp"
#include "settings/settings_store.hpp"
#include "test_util.hpp"

using akira::play::PictureAdvice;
using akira::play::PictureProfile;
using akira::play::StreamProfile;
using akira::play::StreamSettings;
using akira::play::VideoFps;
using akira::play::VideoResolution;
using Outcome = PictureAdvice::Outcome;
using Rate = PictureAdvice::Rate;

namespace {

struct Fixture {
    Fixture() { store.finishLoading(); }

    akira::settings::SettingsStore store{ std::filesystem::temp_directory_path() / "akira-picture-advice" };
    StreamSettings settings{ store, false };

    auto outcome(StreamProfile profile, VideoResolution resolution, int upscale) -> Outcome
    {
        PictureProfile picture(settings, profile, false);
        picture.chooseResolution(resolution);
        if (upscale > 0)
            picture.chooseUpscale(upscale);
        return PictureAdvice(picture).outcome();
    }
};

}

TEST(picture_advice_tells_what_the_handheld_screen_makes_of_a_picture)
{
    Fixture f;
    CHECK(f.outcome(StreamProfile::Local, VideoResolution::P720, 0) == Outcome::Native);
    CHECK(f.outcome(StreamProfile::Local, VideoResolution::P1080, 0) == Outcome::Shrunk);
    CHECK(f.outcome(StreamProfile::Local, VideoResolution::P540, 0) == Outcome::Stretched);
    CHECK(f.outcome(StreamProfile::Local, VideoResolution::P540, 720) == Outcome::Upscaled);
    CHECK(f.outcome(StreamProfile::Local, VideoResolution::P720, 1080) == Outcome::Beyond);
}

TEST(picture_advice_tells_what_a_tv_makes_of_the_same_choices)
{
    Fixture f;
    CHECK(f.outcome(StreamProfile::LocalTv, VideoResolution::P1080, 0) == Outcome::Native);
    CHECK(f.outcome(StreamProfile::LocalTv, VideoResolution::P720, 0) == Outcome::Stretched);
    CHECK(f.outcome(StreamProfile::LocalTv, VideoResolution::P540, 720) == Outcome::Short);
    CHECK(f.outcome(StreamProfile::LocalTv, VideoResolution::P720, 1080) == Outcome::Upscaled);
}

TEST(picture_advice_weighs_the_bitrate_against_the_resolution)
{
    Fixture f;
    PictureProfile picture(f.settings, StreamProfile::Local, false);
    picture.chooseBitrate(10000);
    CHECK(PictureAdvice(picture).rate() == Rate::Balanced);
    CHECK(PictureAdvice(picture).tenthsOfGigabytePerHour() == 45);
    picture.chooseBitrate(4000);
    CHECK(PictureAdvice(picture).rate() == Rate::Low);
    picture.chooseBitrate(20000);
    CHECK(PictureAdvice(picture).rate() == Rate::High);
}

TEST(picture_advice_finds_nothing_to_say_against_the_advised_settings)
{
    Fixture f;
    for (const StreamProfile profile : akira::play::streamProfiles)
    {
        PictureProfile picture(f.settings, profile, false);
        picture.chooseUpscale(720);
        picture.chooseBitrate(2000);
        picture.chooseFps(VideoFps::Fps30);
        picture.chooseAdvised();
        const PictureAdvice advice(picture);
        CHECK(advice.outcome() == Outcome::Native);
        CHECK(advice.rate() == Rate::Balanced);
        CHECK(!advice.wasteful());
        CHECK(picture == PictureProfile(f.settings, profile, false));
    }
}
