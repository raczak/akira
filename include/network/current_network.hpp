#pragma once

#include <string>

namespace akira::network {

/// Tells one Wi-Fi from another without keeping its name.
class CurrentNetwork {
public:
    /// @return A mark that stays the same for a network saved on the console, or nothing when it cannot be told.
    static auto mark() -> std::string;
};

}
