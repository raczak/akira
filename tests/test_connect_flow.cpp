#include "test_util.hpp"

#include "play/connect_failure.hpp"
#include "play/connect_flow.hpp"
#include "play/connect_timeline.hpp"
#include "play/connect_words.hpp"
#include "play/session_hold.hpp"

#include <string>

using akira::play::ConnectFailure;
using akira::play::ConnectFlow;
using akira::play::ConnectionStage;
using libchiaking::play::ConnectStep;

TEST(connect_flow_stages_only_move_forward)
{
    ConnectFlow flow;
    CHECK(flow.stage() == ConnectionStage::Idle);
    flow.advance(ConnectionStage::Linking);
    flow.advance(ConnectionStage::Finding);
    CHECK(flow.stage() == ConnectionStage::Linking);
    flow.advance(ConnectionStage::Tuning);
    CHECK(flow.stage() == ConnectionStage::Tuning);
}

TEST(connect_flow_says_the_console_is_waking_after_a_first_attempt)
{
    ConnectFlow flow;
    flow.follow(ConnectStep::opening_control, false);
    flow.follow(ConnectStep::waking_console, false);
    CHECK(flow.stage() == ConnectionStage::Waking);
    flow.follow(ConnectStep::reaching_console, false);
    CHECK(flow.stage() == ConnectionStage::Linking);
}

TEST(connect_flow_names_what_it_waits_for_until_a_try_gets_through)
{
    using libchiaking::play::AttemptFailure;
    using libchiaking::play::ConnectProgress;
    using libchiaking::play::EndReason;
    using libchiaking::progress::Wait;
    using libchiaking::progress::WaitReason;
    using std::chrono::seconds;
    using Notice = ConnectFlow::Notice;
    const auto began = ConnectFlow::Clock::time_point{} + seconds(100);
    const auto waiting = [](ConnectStep step, EndReason::Cause cause) {
        ConnectProgress progress{.step = step};
        progress.wait = Wait{step == ConnectStep::waking_console ? WaitReason::console_waking : WaitReason::connection_retry, seconds(2)};
        progress.previous_failure = AttemptFailure{.cause = cause};
        return progress;
    };
    ConnectFlow flow;
    flow.restart(seconds(60));
    flow.follow(ConnectProgress{.step = ConnectStep::requesting_session}, began);
    CHECK(flow.stage() == ConnectionStage::Authenticating);

    flow.follow(waiting(ConnectStep::waking_console, EndReason::Cause::session_request_timeout), began);
    ConnectFlow::Ring ring = flow.ring(began + seconds(12));
    CHECK_EQ(std::string(ring.labelKey), std::string("akira/connection/stage_waking"));
    CHECK_EQ(ring.waited, 12);
    CHECK_EQ(ring.patience, 60);

    flow.follow(ConnectProgress{.step = ConnectStep::requesting_session, .attempt = 2}, began + seconds(20));
    CHECK(flow.notice() == Notice::Waking);
    flow.follow(waiting(ConnectStep::waking_console, EndReason::Cause::session_request_refused), began + seconds(22));
    ring = flow.ring(began + seconds(25));
    CHECK_EQ(std::string(ring.labelKey), std::string("akira/connection/wait_not_accepting"));
    CHECK_EQ(ring.waited, 25);

    flow.follow(waiting(ConnectStep::finding_console, EndReason::Cause::session_request_in_use), began + seconds(26));
    CHECK(flow.notice() == Notice::Closing);
    flow.follow(waiting(ConnectStep::finding_console, EndReason::Cause::session_request_timeout), began + seconds(28));
    CHECK(flow.notice() == Notice::Unanswered);

    flow.follow(ConnectProgress{.step = ConnectStep::measuring_connection}, began + seconds(30));
    CHECK(flow.notice() == Notice::None);
    CHECK(flow.stage() == ConnectionStage::Tuning);
    CHECK(flow.ring(began + seconds(31)).detailKey == nullptr);
}

TEST(connect_flow_tells_our_own_open_session_from_another_player)
{
    using libchiaking::play::AttemptFailure;
    using libchiaking::play::ConnectProgress;
    using libchiaking::play::EndReason;
    using libchiaking::progress::Wait;
    using libchiaking::progress::WaitReason;
    using std::chrono::seconds;
    using Notice = ConnectFlow::Notice;
    const auto began = ConnectFlow::Clock::time_point{} + seconds(100);
    ConnectProgress inUse{.step = ConnectStep::finding_console};
    inUse.wait = Wait{WaitReason::connection_retry, seconds(5)};
    inUse.previous_failure = AttemptFailure{.cause = EndReason::Cause::session_request_in_use};

    ConnectFlow stranger;
    stranger.restart(seconds(60));
    stranger.follow(ConnectProgress{.step = ConnectStep::requesting_session}, began);
    stranger.follow(inUse, began + seconds(1));
    CHECK(stranger.notice() == Notice::Busy);

    ConnectFlow secondPress;
    secondPress.restart(seconds(60), true);
    secondPress.follow(inUse, began);
    CHECK(secondPress.notice() == Notice::Closing);

    // The console was woken, let a try in, then holds on to it: the time shown starts over.
    ConnectFlow halfOpen;
    halfOpen.restart(seconds(60));
    ConnectProgress waking{.step = ConnectStep::waking_console};
    waking.wait = Wait{WaitReason::console_waking, seconds(2)};
    waking.previous_failure = AttemptFailure{.cause = EndReason::Cause::session_request_timeout};
    halfOpen.follow(waking, began);
    halfOpen.follow(ConnectProgress{.step = ConnectStep::opening_control, .attempt = 9}, began + seconds(26));
    halfOpen.follow(inUse, began + seconds(40));
    const ConnectFlow::Ring ring = halfOpen.ring(began + seconds(52));
    CHECK_EQ(std::string(ring.labelKey), std::string("akira/connection/wait_closing"));
    CHECK_EQ(ring.waited, 12);
    CHECK_EQ(ring.patience, static_cast<int>(akira::play::SessionHold::patience.count()));
}

TEST(session_hold_remembers_the_last_console_for_a_while)
{
    using akira::play::SessionHold;
    using std::chrono::seconds;
    const auto now = SessionHold::Clock::time_point{} + seconds(1000);
    SessionHold hold;
    CHECK(!hold.holds("PS5", now));
    hold.left("PS5", now);
    CHECK(hold.holds("PS5", now + seconds(60)));
    CHECK(!hold.holds("PS4", now + seconds(60)));
    CHECK(!hold.holds("PS5", now + SessionHold::patience));
}

TEST(connect_timeline_says_where_the_time_went)
{
    using libchiaking::play::ConnectProgress;
    using std::chrono::milliseconds;
    using akira::play::ConnectTimeline;
    const auto press = ConnectTimeline::Clock::time_point{} + milliseconds(1000);
    ConnectTimeline timeline;
    timeline.start("getting ready", press);
    timeline.follow(ConnectProgress{.step = ConnectStep::requesting_session}, press + milliseconds(200));
    ConnectProgress waking{.step = ConnectStep::waking_console};
    waking.wait = libchiaking::progress::Wait{libchiaking::progress::WaitReason::console_waking, std::chrono::seconds(2)};
    timeline.follow(waking, press + milliseconds(300));
    timeline.follow(waking, press + milliseconds(9000));
    timeline.follow(ConnectProgress{.step = ConnectStep::requesting_session}, press + milliseconds(20300));
    timeline.follow(ConnectProgress{.step = ConnectStep::starting_stream}, press + milliseconds(20700));
    CHECK_EQ(timeline.line(press + milliseconds(21900)),
             std::string("21.9 s: getting ready 0.2 s, requesting session 0.5 s, the console is waking 20.0 s, starting stream 1.2 s"));
    timeline.start("getting ready", press);
    CHECK_EQ(timeline.line(press), std::string("0.0 s: getting ready 0.0 s"));
}

TEST(connect_words_say_what_happened)
{
    using akira::play::ConnectWords;
    libchiaking::play::ConnectProgress progress{.step = ConnectStep::requesting_session, .attempt = 4};
    CHECK_EQ(ConnectWords::of(progress), std::string("attempt 4: requesting session"));
    progress.wait = libchiaking::progress::Wait{libchiaking::progress::WaitReason::connection_retry, std::chrono::seconds(5)};
    progress.previous_failure = libchiaking::play::AttemptFailure{.cause = libchiaking::play::EndReason::Cause::session_request_in_use};
    CHECK_EQ(ConnectWords::of(progress), std::string("attempt 4: requesting session, waiting before the next try; "
                                                    "last try ended with \"session request in use\""));
}

TEST(connect_flow_follows_core_steps)
{
    ConnectFlow flow;
    flow.follow(ConnectStep::opening_control, false);
    CHECK(flow.stage() == ConnectionStage::Authenticating);
    flow.follow(ConnectStep::finding_console, false);
    CHECK(flow.stage() == ConnectionStage::Authenticating);
    flow.follow(ConnectStep::finding_console, true);
    CHECK(flow.stage() == ConnectionStage::Finding);
    flow.connected();
    CHECK(flow.stage() == ConnectionStage::Connected);
    flow.restart();
    CHECK(flow.stage() == ConnectionStage::Idle);
}

TEST(connect_flow_maps_every_step_to_a_stage)
{
    CHECK(ConnectFlow::stageOf(ConnectStep::waking_console) == ConnectionStage::Waking);
    CHECK(ConnectFlow::stageOf(ConnectStep::opening_account_session) == ConnectionStage::Finding);
    CHECK(ConnectFlow::stageOf(ConnectStep::reaching_console) == ConnectionStage::Linking);
    CHECK(ConnectFlow::stageOf(ConnectStep::opening_stream_route) == ConnectionStage::Linking);
    CHECK(ConnectFlow::stageOf(ConnectStep::pairing) == ConnectionStage::Authenticating);
    CHECK(ConnectFlow::stageOf(ConnectStep::requesting_session) == ConnectionStage::Authenticating);
    CHECK(ConnectFlow::stageOf(ConnectStep::measuring_connection) == ConnectionStage::Tuning);
    CHECK(ConnectFlow::stageOf(ConnectStep::starting_stream) == ConnectionStage::Starting);
}

TEST(connect_flow_ring_clamps_stage_into_six_steps)
{
    ConnectFlow flow;
    ConnectFlow::Ring idle = flow.ring();
    CHECK_EQ(idle.index, 1);
    CHECK_EQ(idle.total, 6);
    CHECK_EQ(std::string(idle.labelKey), std::string("akira/connection/stage_connecting"));
    CHECK(idle.label.empty());

    flow.connected();
    ConnectFlow::Ring done = flow.ring();
    CHECK_EQ(done.index, 6);
    CHECK_EQ(std::string(done.labelKey), std::string("akira/connection/stage_starting"));
}

TEST(connect_flow_ring_prefers_route_steps)
{
    ConnectFlow flow;
    flow.advance(ConnectionStage::Linking);
    flow.step(2, 5, "Allocating");
    ConnectFlow::Ring ring = flow.ring();
    CHECK_EQ(ring.index, 2);
    CHECK_EQ(ring.total, 5);
    CHECK_EQ(ring.label, std::string("Allocating"));

    flow.step(0, 0, "");
    ring = flow.ring();
    CHECK_EQ(ring.index, 2);
    CHECK_EQ(ring.total, 5);
    CHECK(ring.label.empty());
    CHECK_EQ(std::string(ring.labelKey), std::string("akira/connection/stage_connecting"));
}

TEST(connect_flow_settles_once)
{
    ConnectFlow flow;
    CHECK(!flow.settled());
    CHECK(flow.settle());
    CHECK(!flow.settle());
    CHECK(!flow.cancel());
    CHECK(!flow.cancelled());

    ConnectFlow cancelled;
    CHECK(cancelled.cancel());
    CHECK(cancelled.cancelled());
    CHECK(cancelled.settled());
    CHECK(!cancelled.settle());
}

TEST(connect_flow_names_a_failure_by_its_stage)
{
    ConnectFlow flow;
    flow.advance(ConnectionStage::Linking);
    const auto key = flow.failOnRing();
    REQUIRE(key.has_value());
    CHECK_EQ(std::string(*key), std::string("akira/connection/fail_link"));
    CHECK(flow.settled());
    CHECK(flow.showingFailure());
    CHECK(flow.dismiss());
    CHECK(!flow.dismiss());

    ConnectFlow dialog;
    CHECK(dialog.failOnDialog());
    CHECK(dialog.settled());
    CHECK(!dialog.showingFailure());
}

TEST(connect_flow_failure_after_settling_is_not_handled)
{
    ConnectFlow succeeded;
    CHECK(succeeded.settle());
    CHECK(!succeeded.failOnRing().has_value());
    CHECK(!succeeded.showingFailure());
    CHECK(!succeeded.failOnDialog());

    ConnectFlow cancelled;
    CHECK(cancelled.cancel());
    CHECK(!cancelled.failOnRing().has_value());
    CHECK(!cancelled.failOnDialog());

    ConnectFlow failedFirst;
    CHECK(failedFirst.failOnRing().has_value());
    CHECK(!failedFirst.settle());
    CHECK(!failedFirst.cancel());
    CHECK(!failedFirst.failOnDialog());
    CHECK(!failedFirst.cancelled());

    ConnectFlow dialogFirst;
    CHECK(dialogFirst.failOnDialog());
    CHECK(!dialogFirst.settle());
    CHECK(!dialogFirst.failOnRing().has_value());
}

TEST(connect_failure_keys_by_stage_and_refusal)
{
    using Kind = libchiaking::play::StartRefusal::Kind;
    CHECK_EQ(std::string(ConnectFailure::forStage(ConnectionStage::Waking)), std::string("akira/connection/fail_wake"));
    CHECK_EQ(std::string(ConnectFailure::forStage(ConnectionStage::Starting)), std::string("akira/connection/fail_stream"));
    CHECK_EQ(std::string(ConnectFailure::forStage(ConnectionStage::Idle)), std::string("akira/connection/fail_generic"));
    CHECK_EQ(std::string(ConnectFailure::forRefusal(Kind::sign_in_expired)), std::string("akira/stream/psn_token_expired"));
    CHECK_EQ(std::string(ConnectFailure::forRefusal(Kind::busy)), std::string("akira/connection/fail_in_use"));
    CHECK_EQ(std::string(ConnectFailure::forRefusal(Kind::cancelled)), std::string("akira/connection/fail_generic"));
}

TEST(connect_failure_keys_by_outcome)
{
    using libchiaking::play::ConsoleQuit;
    using libchiaking::play::EndReason;
    using libchiaking::play::Outcome;

    CHECK_EQ(std::string(ConnectFailure::forOutcome(Outcome::not_started(EndReason::Cause::route_failed))),
             std::string("akira/connection/fail_unreachable"));
    CHECK_EQ(std::string(ConnectFailure::forOutcome(Outcome::not_started(EndReason::Cause::invalid_state))),
             std::string("akira/connection/fail_generic"));

    Outcome::Evidence quit;
    quit.quit = ConsoleQuit(ConsoleQuit::Reason::console_in_use);
    CHECK_EQ(std::string(ConnectFailure::forOutcome(Outcome(quit))), std::string("akira/connection/fail_in_use"));
    CHECK_EQ(std::string(ConnectFailure::quitReason(ConsoleQuit::Reason::console_shut_down)),
             std::string("akira/stream/quit_remote_shutdown"));
}

TEST(connect_failure_reads_seat_refusals)
{
    using libchiaking::play::SeatRefusal;
    const auto seat = libchiaking::controllers::SeatNumber::masked(1);
    CHECK_EQ(static_cast<int>(ConnectFailure::seatStatus(SeatRefusal::by_console(seat, 0x23))), 0x23);
    CHECK_EQ(static_cast<int>(ConnectFailure::seatStatus(SeatRefusal::by_console(seat, SeatRefusal::timed_out_status))),
             static_cast<int>(SeatRefusal::timed_out_status));
    CHECK_EQ(static_cast<int>(ConnectFailure::seatStatus(SeatRefusal::account_not_on_console(seat))), 1);
    CHECK_EQ(static_cast<int>(ConnectFailure::seatStatus(SeatRefusal::no_free_seat())), 0);
}
