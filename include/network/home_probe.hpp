#pragma once

#include <atomic>
#include <chrono>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace akira::network {

/// Asks the local network, and only that one, whether a known PlayStation is on it.
///
/// Uses the system's own sockets, so an open tunnel never carries the question:
/// an answer proves the console is really here.
class HomeProbe {
public:
    struct Console {
        /// IPv4 text; empty or a name when unknown, then only broadcast finds it.
        std::string address;
        /// Hexadecimal hardware id; empty when unknown.
        std::string hardwareId;
        bool ps5 = true;
    };

    struct Timing {
        std::vector<std::chrono::milliseconds> asks{ std::chrono::milliseconds{ 0 }, std::chrono::milliseconds{ 300 },
            std::chrono::milliseconds{ 800 }, std::chrono::milliseconds{ 1500 } };
        std::chrono::milliseconds patience{ 2300 };
    };

    struct Ports {
        std::uint16_t ps5 = 9302;
        std::uint16_t ps4 = 987;
    };

    struct Reply {
        std::string hardwareId;
        bool ps5 = true;
    };

    /// @param known The consoles to recognise. When empty, any PlayStation counts.
    /// @param broadcasts The addresses that reach everything on the local network.
    HomeProbe(std::vector<Console> known, std::vector<std::string> broadcasts)
        : known(std::move(known)), broadcasts(std::move(broadcasts))
    {
    }

    /// Blocks until a known console answers, the patience runs out, or `dropped` turns true.
    auto look(const std::atomic<bool>& dropped) const -> bool { return look(dropped, Timing{}, Ports{}); }
    auto look(const std::atomic<bool>& dropped, const Timing& timing, Ports ports) const -> bool;

    static auto question(bool ps5) -> std::string;
    static auto parse(std::string_view datagram) -> std::optional<Reply>;
    auto recognises(const Reply& reply, std::string_view from) const -> bool;

private:
    std::vector<Console> known;
    std::vector<std::string> broadcasts;
};

}
