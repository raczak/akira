#pragma once

#include <string>

namespace akira::network {

class Tunnel {
public:
    virtual ~Tunnel() = default;

    virtual auto configured() const -> bool = 0;
    /// Whether the tunnel can carry traffic now.
    virtual auto connected() const -> bool = 0;
    /// Whether an open tunnel ran out of keys and will not come back by itself.
    virtual auto lost() const -> bool = 0;
    virtual auto address() const -> std::string = 0;
    virtual auto lastError() const -> std::string = 0;
    virtual auto connect() -> bool = 0;
    virtual void disconnect() = 0;
    virtual void restartSearch() = 0;
};

}
