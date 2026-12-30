#include "play/menu_hold.hpp"

#include <algorithm>

namespace akira::play {

bool MenuHold::update(bool pressed, Clock::time_point now, std::chrono::milliseconds wanted)
{
    if (!pressed) {
        holding = false;
        spent = false;
        return false;
    }
    if (spent)
        return false;
    if (!holding) {
        start = now;
        holding = true;
    }
    needed = wanted;
    if (now - start < needed)
        return false;
    holding = false;
    spent = true;
    return true;
}

float MenuHold::progress(Clock::time_point now) const
{
    if (!holding || now - start < hintAfter)
        return 0.0F;
    using Seconds = std::chrono::duration<float>;
    return std::clamp(Seconds(now - start).count() / Seconds(needed).count(), 0.0F, 1.0F);
}

}
