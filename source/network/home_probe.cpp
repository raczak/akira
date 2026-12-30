#include "network/home_probe.hpp"

#include <algorithm>
#include <array>
#include <cctype>

#include <arpa/inet.h>
#include <netinet/in.h>
#include <poll.h>
#include <sys/socket.h>
#include <unistd.h>

namespace akira::network {

namespace {

class Socket {
public:
    Socket()
        : handle(::socket(AF_INET, SOCK_DGRAM, 0))
    {
    }
    ~Socket()
    {
        if (handle >= 0)
            ::close(handle);
    }
    Socket(const Socket&) = delete;
    Socket& operator=(const Socket&) = delete;

    auto get() const -> int { return handle; }

private:
    int handle;
};

auto endpoint(const std::string& address, std::uint16_t port) -> std::optional<sockaddr_in>
{
    sockaddr_in at{};
    at.sin_family = AF_INET;
    at.sin_port = htons(port);
    if (::inet_pton(AF_INET, address.c_str(), &at.sin_addr) != 1)
        return std::nullopt;
    return at;
}

auto sameId(std::string_view left, std::string_view right) -> bool
{
    return std::ranges::equal(left, right, [](unsigned char one, unsigned char other) {
        return std::tolower(one) == std::tolower(other);
    });
}

}

auto HomeProbe::question(bool ps5) -> std::string
{
    std::string text = "SRCH * HTTP/1.1\ndevice-discovery-protocol-version:";
    text += ps5 ? "00030010" : "00020020";
    text += '\n';
    text.push_back('\0');
    return text;
}

auto HomeProbe::parse(std::string_view datagram) -> std::optional<Reply>
{
    if (!datagram.starts_with("HTTP/1.1 "))
        return std::nullopt;
    Reply reply;
    bool typed = false;
    while (!datagram.empty())
    {
        const std::size_t end = datagram.find('\n');
        std::string_view line = datagram.substr(0, end);
        datagram = end == std::string_view::npos ? std::string_view() : datagram.substr(end + 1);
        while (!line.empty() && (line.back() == '\r' || line.back() == '\0' || line.back() == ' '))
            line.remove_suffix(1);
        if (line.starts_with("host-id:"))
            reply.hardwareId = line.substr(std::min(line.find_first_not_of(' ', 8), line.size()));
        else if (line == "host-type:PS5" || line == "host-type:PS4")
        {
            reply.ps5 = line.back() == '5';
            typed = true;
        }
    }
    if (!typed || reply.hardwareId.empty())
        return std::nullopt;
    return reply;
}

auto HomeProbe::recognises(const Reply& reply, std::string_view from) const -> bool
{
    if (known.empty())
        return true;
    return std::ranges::any_of(known, [&](const Console& console) {
        return console.hardwareId.empty() ? console.address == from : sameId(console.hardwareId, reply.hardwareId);
    });
}

auto HomeProbe::look(const std::atomic<bool>& dropped, const Timing& timing, Ports ports) const -> bool
{
    const Socket socket;
    if (socket.get() < 0)
        return false;
    const int enabled = 1;
    static_cast<void>(::setsockopt(socket.get(), SOL_SOCKET, SO_BROADCAST, &enabled, sizeof(enabled)));

    struct Target {
        sockaddr_in at;
        bool ps5;
    };
    std::vector<Target> targets;
    const auto aim = [&](const std::string& address, bool ps5) {
        if (const auto at = endpoint(address, ps5 ? ports.ps5 : ports.ps4))
            targets.push_back(Target{ .at = *at, .ps5 = ps5 });
    };
    const auto wanted = [&](bool ps5) { return known.empty() || std::ranges::contains(known, ps5, &Console::ps5); };
    for (const Console& console : known)
        aim(console.address, console.ps5);
    for (const std::string& address : broadcasts)
        for (const bool ps5 : { true, false })
            if (wanted(ps5))
                aim(address, ps5);

    using Clock = std::chrono::steady_clock;
    const Clock::time_point begun = Clock::now();
    auto next = timing.asks.begin();
    while (!dropped.load())
    {
        const auto spent = std::chrono::duration_cast<std::chrono::milliseconds>(Clock::now() - begun);
        if (spent >= timing.patience)
            return false;
        if (next != timing.asks.end() && spent >= *next)
        {
            ++next;
            for (const Target& target : targets)
            {
                const std::string text = question(target.ps5);
                static_cast<void>(::sendto(socket.get(), text.data(), text.size(), 0,
                    reinterpret_cast<const sockaddr*>(&target.at), sizeof(target.at)));
            }
        }
        constexpr int slice = 50;
        pollfd waiting{ .fd = socket.get(), .events = POLLIN, .revents = 0 };
        if (::poll(&waiting, 1, slice) <= 0 || !(waiting.revents & POLLIN))
            continue;
        std::array<char, 1024> buffer{};
        sockaddr_in from{};
        socklen_t length = sizeof(from);
        const auto read = ::recvfrom(socket.get(), buffer.data(), buffer.size(), 0, reinterpret_cast<sockaddr*>(&from), &length);
        if (read <= 0)
            continue;
        std::array<char, INET_ADDRSTRLEN> text{};
        if (!::inet_ntop(AF_INET, &from.sin_addr, text.data(), text.size()))
            continue;
        const std::optional<Reply> reply = parse(std::string_view(buffer.data(), static_cast<std::size_t>(read)));
        if (reply && recognises(*reply, text.data()))
            return true;
    }
    return false;
}

}
