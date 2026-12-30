#include "play/weak_link.hpp"

#include <algorithm>

namespace akira::play {

void WeakLink::begin(Clock::time_point now)
{
    seen.clear();
    quietUntil = std::max(quietUntil, now + grace);
}

bool WeakLink::sample(bool bad, Clock::time_point now)
{
    seen.push_back(Moment{.at = now, .bad = bad});
    while (now - seen.front().at > window)
        seen.pop_front();
    if (told >= most || now < quietUntil || now - seen.front().at < window * 3 / 4)
        return false;
    const auto worse = std::ranges::count(seen, true, &Moment::bad);
    if (static_cast<double>(worse) < share * static_cast<double>(seen.size()))
        return false;
    ++told;
    quietUntil = now + between;
    seen.clear();
    return true;
}

}
