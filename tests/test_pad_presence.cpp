#include "test_util.hpp"

#include "platform/pads/couch/pad_presence.hpp"

using akira::platform::couch::PadPresence;
using Step = PadPresence::Step;
using Seen = PadPresence::Seen;
using std::chrono::milliseconds;

TEST(pad_presence_sliding_the_joy_con_off_is_not_a_new_player)
{
    PadPresence pads;
    CHECK(!pads.stranger(0, Seen{ .mask = 1, .handheld = false }, std::nullopt));
    CHECK(!pads.stranger(0, Seen{ .mask = 1, .handheld = false }, PadPresence::handheld));
    // The handheld pad is still attached: this one is somebody else's.
    CHECK(pads.stranger(0, Seen{ .mask = 1, .handheld = true }, std::nullopt));
    CHECK(pads.stranger(1, Seen{ .mask = 3, .handheld = false }, PadPresence::Npad{ 0 }));
}

TEST(pad_presence_falls_back_when_the_controller_sleeps_and_returns_to_it)
{
    PadPresence pads;
    const auto start = PadPresence::Clock::time_point{} + std::chrono::hours(1);
    const Seen both{ .mask = 0b10, .handheld = true };
    const Seen gone{ .mask = 0, .handheld = true };
    CHECK(pads.follow(both, 1, start) == Step::Keep);
    CHECK(pads.follow(gone, 1, start + milliseconds(100)) == Step::Keep);
    // A short radio gap is not a goodbye.
    CHECK(pads.follow(both, 1, start + milliseconds(600)) == Step::Keep);
    CHECK(pads.follow(gone, 1, start + milliseconds(700)) == Step::Keep);
    CHECK(pads.follow(gone, 1, start + milliseconds(1699)) == Step::Keep);
    CHECK(pads.follow(gone, 1, start + milliseconds(1700)) == Step::FallBack);
    CHECK(pads.follow(gone, std::nullopt, start + milliseconds(2000)) == Step::Keep);
    CHECK(!pads.stranger(1, both, std::nullopt));
    CHECK(pads.follow(both, std::nullopt, start + milliseconds(9000)) == Step::Rebind);
    pads.forget();
    CHECK(pads.follow(both, 1, start + milliseconds(9500)) == Step::Keep);
}
