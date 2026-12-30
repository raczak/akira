#include "play/battery_watch.hpp"

#include <algorithm>
#include <utility>

namespace akira::play {

auto BatteryWatch::follow(const std::vector<CouchTable::Pad>& pads) -> std::vector<std::string>
{
    std::vector<std::string> now;
    std::erase_if(known, [&pads](const auto& entry) { return !std::ranges::contains(pads, entry.first, &CouchTable::Pad::id); });
    for (const CouchTable::Pad& pad : pads)
    {
        // Attached Joy-Con charge from the console, whose own battery is in the menu.
        if (pad.handheld || pad.batteries.empty())
            continue;
        const int least = std::ranges::min(pad.batteries);
        State& state = known[pad.id];
        if (pad.charging || least >= charged)
        {
            state = State::Fine;
            continue;
        }
        if (least > low || state == State::Told)
            continue;
        // A controller that has just connected reports an empty battery for a moment.
        if (std::exchange(state, state == State::Fine ? State::Doubtful : State::Told) == State::Doubtful)
            now.push_back(pad.label);
    }
    return now;
}

}
