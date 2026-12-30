#include "play/session_ending.hpp"

#include <string_view>
#include <utility>

#include "play/connect_failure.hpp"
#include "util/text_format.hpp"

namespace akira::play {

using libchiaking::play::ConsoleQuit;
using libchiaking::play::EndReason;

SessionEnding::SessionEnding(libchiaking::play::Outcome outcome, Situation situation)
    : outcome(std::move(outcome))
    , situation(situation)
{
}

SessionEnding::Verdict SessionEnding::verdict() const
{
    if (situation.loginPinEntered && !stopped() && !unpaired())
        return Verdict::Reconnect;
    if (unpaired())
        return Verdict::Unpaired;
    if (stopped())
        return Verdict::Stopped;
    return Verdict::Failed;
}

bool SessionEnding::endsPlayTime() const
{
    const auto& quit = outcome.quit();
    return quit && (quit->reason() == ConsoleQuit::Reason::time_limit_reached ||
                    quit->reason() == ConsoleQuit::Reason::trial_ended);
}

bool SessionEnding::dropped() const
{
    if (situation.duringConnect || stopped() || unpaired() || endsPlayTime())
        return false;
    if (const auto& quit = outcome.quit(); quit && (quit->reason() == ConsoleQuit::Reason::console_in_use ||
                                                    quit->reason() == ConsoleQuit::Reason::console_disconnected ||
                                                    quit->reason() == ConsoleQuit::Reason::console_shut_down))
        return false;
    switch (outcome.cause().value_or(EndReason::Cause::invalid_state))
    {
        case EndReason::Cause::connection_lost:
        case EndReason::Cause::control_network_failure:
        case EndReason::Cause::control_timeout:
        case EndReason::Cause::route_failed:
        case EndReason::Cause::session_request_network_failure:
        case EndReason::Cause::session_request_timeout:
        case EndReason::Cause::session_request_connection_refused:
            return true;
        default:
            return false;
    }
}

const char* SessionEnding::reasonKey() const
{
    const auto& quit = outcome.quit();
    return routed(quit ? ConnectFailure::quitReason(quit->reason()) : ConnectFailure::forOutcome(outcome));
}

const char* SessionEnding::failureKey() const
{
    return routed(ConnectFailure::forOutcome(outcome));
}

const char* SessionEnding::connectFailureKey() const
{
    if (rejectedWhileAwake())
        return "akira/connection/fail_not_accepting";
    const char* key = ConnectFailure::forOutcome(outcome);
    if (situation.waking && std::string_view(key) == "akira/connection/fail_unreachable")
        return "akira/connection/fail_still_waking";
    return routed(key);
}

std::string SessionEnding::explained(std::string text) const
{
    const EndReason* why = outcome.reason();
    if (!why || why->console_reason() == 0)
        return text;
    return text + akira::text::format(" (0x{:08X})", why->console_reason());
}

bool SessionEnding::stopped() const
{
    const auto& quit = outcome.quit();
    return outcome.was_left() || (quit && quit->reason() == ConsoleQuit::Reason::stopped);
}

bool SessionEnding::unpaired() const
{
    return outcome.cause() == EndReason::Cause::unpaired_console;
}

bool SessionEnding::rejectedWhileAwake() const
{
    const auto& quit = outcome.quit();
    return situation.consoleAwake && quit && quit->reason() == ConsoleQuit::Reason::session_request_unknown;
}

const char* SessionEnding::routed(const char* key) const
{
    return situation.primaryPs4 ? ConnectFailure::forPrimaryPs4(key) : key;
}

}
