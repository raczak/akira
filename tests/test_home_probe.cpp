#include "test_util.hpp"

#include "network/home_probe.hpp"

#include <arpa/inet.h>
#include <atomic>
#include <chrono>
#include <netinet/in.h>
#include <string>
#include <sys/socket.h>
#include <thread>
#include <unistd.h>

using akira::network::HomeProbe;

namespace {

/// A console on the loopback address, which answers the way a PlayStation does.
class LoopbackConsole {
public:
    explicit LoopbackConsole(std::string id, int ignored = 0, bool standby = false)
        : handle(::socket(AF_INET, SOCK_DGRAM, 0))
    {
        sockaddr_in at{};
        at.sin_family = AF_INET;
        at.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
        static_cast<void>(::bind(handle, reinterpret_cast<sockaddr*>(&at), sizeof(at)));
        socklen_t length = sizeof(at);
        ::getsockname(handle, reinterpret_cast<sockaddr*>(&at), &length);
        bound = ntohs(at.sin_port);
        timeval wait{ .tv_sec = 0, .tv_usec = 50'000 };
        ::setsockopt(handle, SOL_SOCKET, SO_RCVTIMEO, &wait, sizeof(wait));
        answering = std::thread([this, id = std::move(id), ignored, standby]() mutable {
            char buffer[512];
            while (!stop.load())
            {
                sockaddr_in from{};
                socklen_t size = sizeof(from);
                const auto read = ::recvfrom(handle, buffer, sizeof(buffer), 0, reinterpret_cast<sockaddr*>(&from), &size);
                if (read <= 0 || std::string(buffer, 4) != "SRCH")
                    continue;
                ++asked;
                if (ignored-- > 0)
                    continue;
                const std::string text = (standby ? "HTTP/1.1 620 Server Standby\n" : "HTTP/1.1 200 Ok\n")
                    + ("host-id:" + id) + "\nhost-type:PS5\nhost-name:PS5\nsystem-version:08050001\n";
                ::sendto(handle, text.data(), text.size(), 0, reinterpret_cast<sockaddr*>(&from), size);
            }
        });
    }
    ~LoopbackConsole()
    {
        stop = true;
        answering.join();
        ::close(handle);
    }

    auto ports() const -> HomeProbe::Ports { return { .ps5 = bound, .ps4 = bound }; }

    std::atomic<int> asked{ 0 };

private:
    int handle;
    std::uint16_t bound = 0;
    std::atomic<bool> stop{ false };
    std::thread answering;
};

using std::chrono::milliseconds;
const HomeProbe::Timing quick{ .asks = { milliseconds{ 0 }, milliseconds{ 60 }, milliseconds{ 120 } }, .patience = milliseconds{ 400 } };
const std::atomic<bool> keep{ false };

}

TEST(home_probe_finds_the_registered_console_awake_or_asleep)
{
    for (const bool standby : { false, true })
    {
        LoopbackConsole console("AABBCCDDEEFF", 0, standby);
        const HomeProbe probe({ { .address = "127.0.0.1", .hardwareId = "aabbccddeeff" } }, {});
        CHECK(probe.look(keep, quick, console.ports()));
    }
}

TEST(home_probe_finds_a_console_whose_address_changed_by_broadcast)
{
    LoopbackConsole console("AABBCCDDEEFF");
    const HomeProbe probe({ { .address = "", .hardwareId = "AABBCCDDEEFF" } }, { "127.0.0.1" });
    CHECK(probe.look(keep, quick, console.ports()));
}

TEST(home_probe_is_not_fooled_by_somebody_elses_console)
{
    // The in-laws have a PS5 too, and at the very address ours has at home.
    LoopbackConsole console("112233445566");
    const HomeProbe probe({ { .address = "127.0.0.1", .hardwareId = "AABBCCDDEEFF" } }, { "127.0.0.1" });
    CHECK(!probe.look(keep, quick, console.ports()));
    CHECK(console.asked.load() > 0);
}

TEST(home_probe_asks_again_when_the_first_questions_are_lost)
{
    LoopbackConsole console("AABBCCDDEEFF", 2);
    const HomeProbe probe({ { .address = "127.0.0.1", .hardwareId = "AABBCCDDEEFF" } }, {});
    CHECK(probe.look(keep, quick, console.ports()));
    CHECK(console.asked.load() == 3);
}

TEST(home_probe_gives_up_in_time_and_at_once_when_dropped)
{
    LoopbackConsole console("AABBCCDDEEFF", 1000);
    const HomeProbe probe({ { .address = "127.0.0.1", .hardwareId = "AABBCCDDEEFF" } }, {});
    const auto begun = std::chrono::steady_clock::now();
    CHECK(!probe.look(keep, quick, console.ports()));
    const auto spent = std::chrono::steady_clock::now() - begun;
    CHECK(spent >= milliseconds{ 400 } && spent < milliseconds{ 900 });
    const std::atomic<bool> dropped{ true };
    CHECK(!probe.look(dropped, quick, console.ports()));
}

TEST(home_probe_reads_only_what_a_console_says)
{
    CHECK(!HomeProbe::parse("").has_value());
    CHECK(!HomeProbe::parse("SRCH * HTTP/1.1\nhost-id:AABBCCDDEEFF\nhost-type:PS5\n").has_value());
    CHECK(!HomeProbe::parse("HTTP/1.1 200 Ok\nhost-type:PS5\n").has_value());
    CHECK(!HomeProbe::parse("HTTP/1.1 200 Ok\nhost-id:AABBCCDDEEFF\nhost-type:PC\n").has_value());
    const auto reply = HomeProbe::parse(std::string_view("HTTP/1.1 620 Server Standby\r\nhost-id: AABBCCDDEEFF\r\nhost-type:PS4\r\n\0", 68));
    REQUIRE(reply.has_value());
    CHECK_EQ(reply->hardwareId, std::string("AABBCCDDEEFF"));
    CHECK(!reply->ps5);
}
