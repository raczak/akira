#pragma once

#include <atomic>
#include <functional>
#include <string>

namespace akira::network {

/// Who decides when the tunnel is open.
enum class TunnelMode { Automatic, Manual };

class Tunnel {
public:
    /// Blocks while it asks the local network for a known console; gives up when told to.
    using HomeLook = std::function<bool(const std::atomic<bool>& dropped)>;

    virtual ~Tunnel() = default;

    virtual auto configured() const -> bool = 0;
    /// Whether the tunnel can carry traffic now.
    virtual auto connected() const -> bool = 0;
    virtual auto address() const -> std::string = 0;
    virtual auto lastError() const -> std::string = 0;
    virtual auto connect() -> bool = 0;
    virtual void disconnect() = 0;
    virtual void restartSearch() = 0;
    virtual auto mode() const -> TunnelMode = 0;
    virtual void setMode(TunnelMode mode) = 0;
    /// This console's own address on the network it is on; empty when on none.
    virtual auto localAddress() const -> std::string = 0;
    /// Prepares a look for the known consoles, to be run on a worker.
    virtual auto homeLook() const -> HomeLook = 0;
};

}
