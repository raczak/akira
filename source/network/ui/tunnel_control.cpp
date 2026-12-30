#include "network/ui/tunnel_control.hpp"

#include "app/ui_dispatcher.hpp"
#include "network/tunnel.hpp"

#include <algorithm>

namespace akira::network::ui {

TunnelControl::TunnelControl(app::UiDispatcher& dispatcher, Tunnel& tunnel)
    : dispatcher(dispatcher)
    , tunnel(tunnel)
    , wanted(tunnel.connected())
    , state(sampled(false))
{
}

TunnelControl::~TunnelControl()
{
    alive->store(false);
}

auto TunnelControl::sampled(bool connecting) const -> Status
{
    const bool up = tunnel.connected();
    return Status{
        .configured = tunnel.configured(),
        .connecting = connecting,
        .connected = up,
        .atLaunch = tunnel.opensAtLaunch(),
        .address = up ? tunnel.address() : std::string(),
        .error = up ? std::string() : tunnel.lastError(),
    };
}

void TunnelControl::refresh()
{
    state.set(sampled(state.get().connecting));
}

void TunnelControl::connect()
{
    quickTriesLeft = quickTries;
    open(false);
}

void TunnelControl::openAtLaunch(bool enabled)
{
    tunnel.setOpensAtLaunch(enabled);
    refresh();
}

auto TunnelControl::recovering(std::chrono::system_clock::time_point wall) const -> bool
{
    if (!wanted || !holds)
        return false;
    return state.get().connecting || slept || !tunnel.connected() || wall - checkedWall >= sleptAfter;
}

void TunnelControl::tick(std::chrono::steady_clock::time_point now, std::chrono::system_clock::time_point wall, bool busy)
{
    if (checked == std::chrono::steady_clock::time_point{})
    {
        checked = now;
        checkedWall = wall;
        if (tunnel.opensAtLaunch() && tunnel.configured() && !wanted)
        {
            wanted = true;
            open(false);
        }
        return;
    }
    if (now - checked < checkEvery && wall - checkedWall < sleptAfter)
        return;
    const bool woke = now - checked >= sleptAfter || wall - checkedWall >= sleptAfter;
    checked = now;
    checkedWall = wall;
    if (!wanted || state.get().connecting)
        return;
    if (woke)
    {
        slept = true;
        holds = true;
        quickTriesLeft = quickTries;
        retryAt = now;
    }
    const bool up = tunnel.connected();
    if (up != state.get().connected)
        refresh();
    if ((up && !slept) || busy || now < retryAt)
        return;
    retryAt = now + (quickTriesLeft > 0 ? retryAfter : retrySlowlyAfter);
    quickTriesLeft = std::max(quickTriesLeft - 1, 0);
    open(true);
}

void TunnelControl::open(bool reopening)
{
    if (state.get().connecting)
        return;
    abandoned = false;
    state.set(sampled(true));
    dispatcher.runOnWorker([this, &ui = dispatcher, &link = tunnel, guard = alive, reopening] {
        if (reopening)
            link.disconnect();
        const bool up = link.connect();
        if (!guard->load())
            return;
        ui.post([this, guard, up, &link] {
            if (!guard->load())
                return;
            if (abandoned)
            {
                link.disconnect();
                link.restartSearch();
            }
            else if (up)
            {
                wanted = true;
                slept = false;
                holds = true;
                quickTriesLeft = quickTries;
                link.restartSearch();
            }
            state.set(sampled(false));
        });
    });
}

void TunnelControl::disconnect()
{
    wanted = false;
    slept = false;
    abandoned = true;
    tunnel.disconnect();
    // A connect in progress reports by itself once it has given up.
    if (state.get().connecting)
        return;
    tunnel.restartSearch();
    state.set(sampled(false));
}

}
