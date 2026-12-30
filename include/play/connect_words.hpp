#pragma once

#include <string>
#include <string_view>

#include <libchiaking/play_types.hpp>

#include "play/connect_flow.hpp"

namespace akira::play {

/// Says in plain words what a connection is doing and why it failed, for the logs.
class ConnectWords {
public:
    static auto of(libchiaking::play::ConnectStep value) -> std::string_view;
    static auto of(libchiaking::play::EndReason::Cause value) -> std::string_view;
    static auto of(libchiaking::play::ConsoleQuit::Reason value) -> std::string_view;
    static auto of(ConnectFlow::Notice value) -> std::string_view;
    static auto of(const libchiaking::play::ConnectProgress& progress) -> std::string;
    static auto of(const libchiaking::play::Outcome& outcome) -> std::string;
};

}
