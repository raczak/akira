#pragma once

#include <chrono>
#include <string>
#include <string_view>
#include <vector>

#include "play/connect_flow.hpp"

namespace akira::play {

/// Where the time went between a press on Play and the picture, for the logs.
class ConnectTimeline {
public:
    using Clock = std::chrono::steady_clock;

    void start(std::string_view doing, Clock::time_point now = Clock::now());
    /// Counts the time from now on for what is said here.
    void enter(std::string_view doing, Clock::time_point now = Clock::now());
    void follow(const libchiaking::play::ConnectProgress& progress, Clock::time_point now = Clock::now());
    /// "18.4 s: the console is waking 16.0 s, requesting session 0.4 s, ..."
    [[nodiscard]] auto line(Clock::time_point now = Clock::now()) const -> std::string;

private:
    struct Part
    {
        std::string doing;
        Clock::duration spent{};
    };

    void close(Clock::time_point now);
    static auto seconds(Clock::duration spent) -> std::string;

    std::vector<Part> parts;
    Clock::time_point began{};
    Clock::time_point since{};
    std::string doing;
};

}
