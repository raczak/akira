#include "network/ui/tunnel_control.hpp"

#include "app/ui_dispatcher.hpp"
#include "network/tunnel.hpp"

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
    triesLeft = retries;
    open(false);
}

void TunnelControl::tick(std::chrono::steady_clock::time_point now, std::chrono::system_clock::time_point wall, bool busy)
{
    if (checked == std::chrono::steady_clock::time_point{})
    {
        checked = now;
        checkedWall = wall;
        return;
    }
    if (now - checked < checkEvery && wall - checkedWall < sleptAfter)
        return;
    const bool slept = now - checked >= sleptAfter || wall - checkedWall >= sleptAfter;
    checked = now;
    checkedWall = wall;
    if (!wanted || state.get().connecting)
        return;
    if (slept)
        triesLeft = retries;
    stale = stale || slept || tunnel.lost();
    if (stale)
        refresh();
    if (!stale || busy || triesLeft == 0 || now < retryAt)
        return;
    --triesLeft;
    retryAt = now + retryAfter;
    open(true);
}

void TunnelControl::open(bool reopening)
{
    if (state.get().connecting)
        return;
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
            if (up)
            {
                wanted = true;
                stale = false;
                triesLeft = retries;
                link.restartSearch();
            }
            state.set(sampled(false));
        });
    });
}

void TunnelControl::disconnect()
{
    wanted = false;
    stale = false;
    tunnel.disconnect();
    tunnel.restartSearch();
    state.set(sampled(false));
}

}
