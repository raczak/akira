#include "play/connect_flow.hpp"

#include <algorithm>

#include "play/connect_failure.hpp"
#include "play/session_hold.hpp"

namespace akira::play {

ConnectionStage ConnectFlow::stageOf(libchiaking::play::ConnectStep step)
{
    using libchiaking::play::ConnectStep;
    switch (step) {
        case ConnectStep::waking_console: return ConnectionStage::Waking;
        case ConnectStep::finding_console:
        case ConnectStep::opening_account_session: return ConnectionStage::Finding;
        case ConnectStep::reaching_console:
        case ConnectStep::opening_stream_route: return ConnectionStage::Linking;
        case ConnectStep::pairing:
        case ConnectStep::requesting_session:
        case ConnectStep::opening_control: return ConnectionStage::Authenticating;
        case ConnectStep::measuring_connection: return ConnectionStage::Tuning;
        case ConnectStep::starting_stream: return ConnectionStage::Starting;
    }
    return ConnectionStage::Idle;
}

const char* ConnectFlow::labelKey(ConnectionStage stage)
{
    switch (stage) {
        case ConnectionStage::Waking: return "akira/connection/stage_waking";
        case ConnectionStage::Finding: return "akira/connection/stage_finding";
        case ConnectionStage::Linking: return "akira/connection/stage_linking";
        case ConnectionStage::Authenticating: return "akira/connection/stage_authenticating";
        case ConnectionStage::Tuning: return "akira/connection/stage_tuning";
        case ConnectionStage::Starting: return "akira/connection/stage_starting";
        case ConnectionStage::Connected: return "akira/connection/stage_starting";
        default: return "akira/connection/stage_connecting";
    }
}

void ConnectFlow::advance(ConnectionStage stage)
{
    int reported = static_cast<int>(stage);
    int known = current.load();
    while (reported > known && !current.compare_exchange_weak(known, reported))
        ;
}

void ConnectFlow::follow(libchiaking::play::ConnectStep step, bool reconnecting)
{
    const int reported = static_cast<int>(stageOf(step));
    // Waking follows a first attempt that got further: say so, it is the long wait.
    const bool waking = step == libchiaking::play::ConnectStep::waking_console;
    if (reconnecting || waking || reported > current.load())
        current = reported;
}

ConnectFlow::Notice ConnectFlow::noticeOf(const libchiaking::play::ConnectProgress& progress)
{
    using libchiaking::play::ConsoleQuit;
    using libchiaking::play::EndReason;
    if (!progress.wait)
        return Notice::None;
    if (const auto& before = progress.previous_failure) {
        if (before->offline)
            return Notice::Offline;
        if (before->cause == EndReason::Cause::session_request_in_use || before->console_quit == ConsoleQuit::Reason::console_in_use)
            return Notice::Busy;
        // An answer that says no comes from a console that is on.
        if (before->cause == EndReason::Cause::session_request_refused)
            return Notice::NotAccepting;
    }
    return progress.step == libchiaking::play::ConnectStep::waking_console ? Notice::Waking : Notice::Unanswered;
}

void ConnectFlow::follow(const libchiaking::play::ConnectProgress& progress, Clock::time_point now)
{
    {
        std::lock_guard<std::mutex> lock(stepMutex);
        // A console that had to be woken, or that let a try past the session
        // request, can only be holding a session of ours.
        ours = ours || progress.step == libchiaking::play::ConnectStep::waking_console ||
               stageOf(progress.step) >= ConnectionStage::Tuning || progress.step == libchiaking::play::ConnectStep::opening_control;
        if (Notice heard = noticeOf(progress); heard != Notice::None) {
            if (heard == Notice::Busy && ours)
                heard = Notice::Closing;
            if (waitingFor == Notice::None || held(heard) != held(waitingFor))
                waitingSince = now;
            waitingFor = heard;
            current = static_cast<int>(ConnectionStage::Waking);
            return;
        }
        // The tries made while waiting stay behind the notice until one gets through.
        if (waitingFor != Notice::None && stageOf(progress.step) < ConnectionStage::Tuning)
            return;
        waitingFor = Notice::None;
    }
    follow(progress.step, progress.reconnecting);
}

bool ConnectFlow::held(Notice notice)
{
    return notice == Notice::Busy || notice == Notice::Closing;
}

ConnectFlow::Notice ConnectFlow::notice() const
{
    std::lock_guard<std::mutex> lock(stepMutex);
    return waitingFor;
}

const char* ConnectFlow::noticeKey(Notice notice)
{
    switch (notice) {
        case Notice::Waking: return "akira/connection/stage_waking";
        case Notice::NotAccepting: return "akira/connection/wait_not_accepting";
        case Notice::Busy: return "akira/connection/wait_busy";
        case Notice::Closing: return "akira/connection/wait_closing";
        case Notice::Offline: return "akira/connection/wait_offline";
        case Notice::Unanswered:
        case Notice::None: break;
    }
    return "akira/connection/wait_unanswered";
}

const char* ConnectFlow::detailKey(Notice notice)
{
    switch (notice) {
        case Notice::Waking: return "akira/connection/wait_waking_detail";
        case Notice::NotAccepting: return "akira/connection/wait_not_accepting_detail";
        case Notice::Busy: return "akira/connection/wait_busy_detail";
        case Notice::Closing: return "akira/connection/wait_closing_detail";
        case Notice::Offline: return "akira/connection/wait_offline_detail";
        case Notice::Unanswered:
        case Notice::None: break;
    }
    return "akira/connection/wait_unanswered_detail";
}

void ConnectFlow::restart(std::chrono::seconds chosen, bool ourSession)
{
    {
        std::lock_guard<std::mutex> lock(stepMutex);
        waitingFor = Notice::None;
        patience = chosen;
        ours = ourSession;
    }
    current = static_cast<int>(ConnectionStage::Idle);
}

void ConnectFlow::connected()
{
    {
        std::lock_guard<std::mutex> lock(stepMutex);
        waitingFor = Notice::None;
    }
    current = static_cast<int>(ConnectionStage::Connected);
}

ConnectionStage ConnectFlow::stage() const
{
    return static_cast<ConnectionStage>(current.load());
}

void ConnectFlow::step(int index, int total, const std::string& label)
{
    stepped.store(true);

    if (index > 0 && total > 0) {
        stepIndex.store(index);
        stepTotal.store(total);
    }

    std::lock_guard<std::mutex> lock(stepMutex);
    stepLabel = label;
}

ConnectFlow::Ring ConnectFlow::ring(Clock::time_point now) const
{
    if (stepped.load()) {
        Ring shown{.labelKey = "akira/connection/stage_connecting", .index = stepIndex.load(), .total = stepTotal.load()};
        std::lock_guard<std::mutex> lock(stepMutex);
        shown.label = stepLabel;
        return shown;
    }

    const ConnectionStage known = stage();
    std::lock_guard<std::mutex> lock(stepMutex);
    if (waitingFor != Notice::None)
        return Ring{.labelKey = noticeKey(waitingFor),
                    .index = 1,
                    .total = stageCount,
                    .detailKey = detailKey(waitingFor),
                    .waited = static_cast<int>(std::chrono::duration_cast<std::chrono::seconds>(now - waitingSince).count()),
                    .patience = static_cast<int>((held(waitingFor) ? SessionHold::patience : patience).count())};
    return Ring{.labelKey = labelKey(known),
                .index = std::clamp(static_cast<int>(known), 1, stageCount),
                .total = stageCount};
}

bool ConnectFlow::settle()
{
    return !done.exchange(true);
}

bool ConnectFlow::cancel()
{
    if (done.exchange(true))
        return false;
    wasCancelled.store(true);
    return true;
}

std::optional<const char*> ConnectFlow::failOnRing()
{
    if (done.exchange(true))
        return std::nullopt;
    failureShown.store(true);
    return ConnectFailure::forStage(stage());
}

bool ConnectFlow::failOnDialog()
{
    return !done.exchange(true);
}

bool ConnectFlow::dismiss()
{
    return !dismissed.exchange(true);
}

}
