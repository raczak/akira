#include <chrono>
#include <string>

#include <libchiaking/play_types.hpp>

#include "play/come_back.hpp"
#include "play/connect_flow.hpp"
#include "test_util.hpp"

using akira::play::ComeBack;
using akira::play::ConnectFlow;
using libchiaking::play::ConnectProgress;
using libchiaking::play::ConnectStep;
using libchiaking::play::EndReason;
using std::chrono::seconds;
using Why = ComeBack::Why;

namespace {

auto waiting(EndReason::Cause cause) -> ConnectProgress
{
    ConnectProgress progress{ .step = ConnectStep::waking_console };
    progress.wait = libchiaking::progress::Wait{ libchiaking::progress::WaitReason::console_waking, seconds(2) };
    progress.previous_failure = libchiaking::play::AttemptFailure{ .cause = cause };
    return progress;
}

}

TEST(come_back_cannot_be_stopped_by_the_thumb_that_was_playing)
{
    const auto now = ComeBack::Clock::now();
    const ComeBack back(Why::BestPicture, now);
    CHECK(!back.stoppable(now));
    CHECK(!back.stoppable(now + seconds(9)));
    CHECK(back.stoppable(now + seconds(10)));
}

TEST(come_back_does_not_say_that_a_console_that_was_playing_wakes_up)
{
    const auto now = ComeBack::Clock::now();
    for (const auto cause : { EndReason::Cause::session_request_timeout, EndReason::Cause::session_request_refused })
    {
        ConnectFlow flow;
        flow.restart(seconds(60), true);
        flow.follow(waiting(cause), now);
        const ComeBack back(Why::Settings, now);
        const ConnectFlow::Ring early = back.told(flow.ring(now), flow.notice(), now + seconds(2));
        CHECK(std::string(early.labelKey) == "akira/connection/return_waiting");
        CHECK(early.detailKey == nullptr);
        // After so long something is wrong, and the player learns what.
        const ConnectFlow::Ring late = back.told(flow.ring(now), flow.notice(), now + seconds(20));
        CHECK(std::string(late.labelKey) != "akira/connection/return_waiting");
        CHECK(late.detailKey != nullptr);
    }
}

TEST(come_back_after_a_lost_connection_tells_what_the_console_answers)
{
    const auto now = ComeBack::Clock::now();
    ConnectFlow flow;
    flow.restart(seconds(60), true);
    flow.follow(waiting(EndReason::Cause::session_request_timeout), now);
    const ComeBack back(Why::Connection, now);
    CHECK(!back.deliberate());
    CHECK(back.told(flow.ring(now), flow.notice(), now).detailKey != nullptr);
}

TEST(come_back_leaves_the_session_that_is_still_closing_as_it_is)
{
    const auto now = ComeBack::Clock::now();
    ConnectFlow flow;
    flow.restart(seconds(60), true);
    flow.follow(waiting(EndReason::Cause::session_request_in_use), now);
    const ComeBack back(Why::BestPicture, now);
    CHECK(std::string(back.told(flow.ring(now), flow.notice(), now).labelKey) == "akira/connection/wait_closing");
}
