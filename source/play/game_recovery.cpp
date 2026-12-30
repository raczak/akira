#include "play/game_recovery.hpp"

#include <algorithm>

namespace akira::play {

void GameRecovery::begin()
{
    *this = GameRecovery();
}

void GameRecovery::playing(Clock::time_point now)
{
    state = Trouble::None;
    again = false;
    playingSince = now;
}

void GameRecovery::silent(bool quiet, Clock::time_point now)
{
    if (!quiet)
    {
        if (state == Trouble::Silent)
            state = Trouble::None;
        return;
    }
    if (state != Trouble::None || !playingSince)
        return;
    state = Trouble::Silent;
    since = now - noticedAfter;
}

void GameRecovery::reconnecting(Clock::time_point now)
{
    if (state == Trouble::None)
        since = now;
    // The time the last game ran is over, not the time spent getting it back.
    if (state != Trouble::Reconnecting && playingSince && now - *playingSince >= settled)
        left = restarts;
    playingSince.reset();
    state = Trouble::Reconnecting;
}

void GameRecovery::restartAsked()
{
    begin();
    again = true;
}

void GameRecovery::ended()
{
    state = Trouble::None;
}

auto GameRecovery::troubledFor(Clock::time_point now) const -> std::chrono::seconds
{
    if (state == Trouble::None)
        return {};
    return std::max(std::chrono::seconds{}, std::chrono::duration_cast<std::chrono::seconds>(now - since));
}

bool GameRecovery::restart(Clock::time_point now)
{
    if (playingSince && now - *playingSince >= settled)
        left = restarts;
    if (left <= 0)
        return false;
    playingSince.reset();
    state = Trouble::None;
    --left;
    again = true;
    return true;
}

}
