#pragma once

#include <map>
#include <string>
#include <vector>

#include "play/couch_table.hpp"

namespace akira::play {

/// Says once when a controller is about to run out, and again only after it was charged.
class BatteryWatch {
public:
    /// Of the four bars the Switch counts.
    static constexpr int low = 1;
    static constexpr int charged = 3;

    /// @return The controllers that have just run low, by name.
    [[nodiscard]] auto follow(const std::vector<CouchTable::Pad>& pads) -> std::vector<std::string>;

private:
    enum class State { Fine, Doubtful, Told };

    std::map<PadId, State> known;
};

}
