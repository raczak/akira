#ifndef AKIRA_NETWORK_WIREGUARD_TUNNEL_HPP
#define AKIRA_NETWORK_WIREGUARD_TUNNEL_HPP

#include <expected>
#include <optional>
#include <utility>

extern "C" {
#include <wireguard.h>
}

namespace akira::network {

class WireGuardTunnel {
public:
    static auto open(const WgConfig& config) -> std::optional<WireGuardTunnel>
    {
        WgTunnel* const opened = wg_init(&config);
        if (!opened)
            return std::nullopt;
        return WireGuardTunnel(opened);
    }

    WireGuardTunnel(WireGuardTunnel&& other) noexcept
        : held(std::exchange(other.held, nullptr))
        , running(std::exchange(other.running, false))
    {
    }

    WireGuardTunnel& operator=(WireGuardTunnel&& other) noexcept
    {
        if (this != &other) {
            release();
            held = std::exchange(other.held, nullptr);
            running = std::exchange(other.running, false);
        }
        return *this;
    }

    WireGuardTunnel(const WireGuardTunnel&) = delete;
    WireGuardTunnel& operator=(const WireGuardTunnel&) = delete;

    ~WireGuardTunnel() { release(); }

    [[nodiscard]] auto connect() -> std::expected<void, int>
    {
        const int result = wg_connect(held);
        if (result != WG_OK)
            return std::unexpected(result);
        return {};
    }

    [[nodiscard]] auto start() -> std::expected<void, int>
    {
        const int result = wg_start(held);
        if (result != WG_OK)
            return std::unexpected(result);
        running = true;
        return {};
    }

    auto handle() noexcept -> WgTunnel& { return *held; }

    /// Makes a connect in progress on another thread give up at once.
    void cancel() const noexcept { wg_cancel(held); }

    /// Whether the far end still answers. Keys alone prove nothing: the library
    /// keeps them for nine minutes after the last answer.
    auto alive() const noexcept -> bool
    {
        return wg_get_session_index(held) != 0 && wg_get_unanswered(held) < unansweredLimit;
    }

private:
    static constexpr int unansweredLimit = 3;

    explicit WireGuardTunnel(WgTunnel* opened) : held(opened) {}

    void release() noexcept
    {
        if (!held)
            return;
        if (running)
            wg_stop(held);
        wg_close(held);
        held = nullptr;
        running = false;
    }

    WgTunnel* held;
    bool running = false;
};

}

#endif
