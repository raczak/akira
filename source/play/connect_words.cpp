#include "play/connect_words.hpp"

#include "util/text_format.hpp"

namespace akira::play {

auto ConnectWords::of(libchiaking::play::ConnectStep value) -> std::string_view
{
    using enum libchiaking::play::ConnectStep;
    switch (value)
    {
        case waking_console: return "waking console";
        case finding_console: return "finding console";
        case opening_account_session: return "opening account session";
        case reaching_console: return "reaching console";
        case opening_stream_route: return "opening stream route";
        case pairing: return "pairing";
        case requesting_session: return "requesting session";
        case opening_control: return "opening control";
        case measuring_connection: return "measuring connection";
        case starting_stream: return "starting stream";
    }
    return "unknown";
}

auto ConnectWords::of(libchiaking::play::EndReason::Cause value) -> std::string_view
{
    using enum libchiaking::play::EndReason::Cause;
    switch (value)
    {
        case invalid_state: return "invalid state";
        case invalid_preferences: return "invalid preferences";
        case provider_unavailable: return "provider unavailable";
        case control_failed: return "control failed";
        case route_failed: return "route failed";
        case pipeline_failed: return "pipeline failed";
        case controller_rejected: return "controller rejected";
        case login_pin_rejected: return "login pin rejected";
        case shutdown_failed: return "shutdown failed";
        case control_network_failure: return "control network failure";
        case control_timeout: return "control timeout";
        case control_truncated: return "control truncated";
        case control_invalid_response: return "control invalid response";
        case control_too_large: return "control too large";
        case control_refused: return "control refused";
        case control_handoff_failure: return "control handoff failure";
        case session_request_truncated: return "session request truncated";
        case session_request_network_failure: return "session request network failure";
        case session_request_timeout: return "session request timeout";
        case session_request_invalid_response: return "session request invalid response";
        case session_request_too_large: return "session request too large";
        case session_request_refused: return "session request refused";
        case session_request_version_mismatch: return "session request version mismatch";
        case session_request_in_use: return "session request in use";
        case invalid_argument: return "invalid argument";
        case session_request_connection_refused: return "session request connection refused";
        case control_connection_refused: return "control connection refused";
        case resource_exhausted: return "resource exhausted";
        case pairing_rejected: return "pairing rejected";
        case unpaired_console: return "unpaired console";
        case connection_lost: return "connection lost";
    }
    return "unknown";
}

auto ConnectWords::of(libchiaking::play::ConsoleQuit::Reason value) -> std::string_view
{
    using enum libchiaking::play::ConsoleQuit::Reason;
    switch (value)
    {
        case stopped: return "stopped";
        case session_request_unknown: return "session request unknown";
        case session_request_connection_refused: return "session request connection refused";
        case console_in_use: return "console in use";
        case remote_play_crashed: return "remote play crashed";
        case remote_play_version_mismatch: return "remote play version mismatch";
        case control_unknown: return "control unknown";
        case control_connect_failed: return "control connect failed";
        case control_connection_refused: return "control connection refused";
        case stream_unknown: return "stream unknown";
        case console_disconnected: return "console disconnected";
        case console_shut_down: return "console shut down";
        case time_limit_reached: return "time limit reached";
        case trial_ended: return "trial ended";
        case internet_pairing_failed: return "internet pairing failed";
    }
    return "unknown";
}

auto ConnectWords::of(ConnectFlow::Notice value) -> std::string_view
{
    using enum ConnectFlow::Notice;
    switch (value)
    {
        case None: return "connecting";
        case Waking: return "the console is waking";
        case NotAccepting: return "on, but Remote Play is not ready";
        case Busy: return "another session is open";
        case Closing: return "our last session is still closing";
        case Unanswered: return "no answer yet";
        case Offline: return "no network";
    }
    return "unknown";
}

auto ConnectWords::of(const libchiaking::play::ConnectProgress& progress) -> std::string
{
    std::string text = akira::text::format("attempt {}: {}", progress.attempt, of(progress.step));
    if (progress.reconnecting)
        text += ", reconnecting";
    if (!progress.wait)
        return text;
    text += ", waiting before the next try";
    if (const auto& before = progress.previous_failure)
    {
        if (before->cause)
            text += akira::text::format("; last try ended with \"{}\"", of(*before->cause));
        if (before->console_quit)
            text += akira::text::format("; the console said \"{}\"", of(*before->console_quit));
        if (before->offline)
            text += "; no network";
    }
    return text;
}

auto ConnectWords::of(const libchiaking::play::Outcome& outcome) -> std::string
{
    std::string text = outcome.was_left() ? "left by the player" : "ended";
    if (const auto cause = outcome.cause())
        text += akira::text::format("; cause \"{}\"", of(*cause));
    if (const auto& quit = outcome.quit())
    {
        text += akira::text::format("; the console said \"{}\"", of(quit->reason()));
        if (!quit->text().empty())
            text += akira::text::format(" ({})", quit->text());
    }
    if (const auto* why = outcome.reason(); why && why->console_reason() != 0)
        text += akira::text::format("; console code 0x{:08X}", why->console_reason());
    return text;
}

}
