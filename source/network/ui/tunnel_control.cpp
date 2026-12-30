#include "network/ui/tunnel_control.hpp"

#include "app/ui_dispatcher.hpp"
#include "log/log.hpp"

#include <algorithm>
#include <utility>

namespace akira::network::ui {

TunnelControl::TunnelControl(app::UiDispatcher& dispatcher, Tunnel& tunnel)
    : dispatcher(dispatcher)
    , tunnel(tunnel)
    , wanted(tunnel.connected())
    , state(sampled(false, Reach::Unmanaged))
{
    decide = automatic();
    if (decide)
        show(Reach::Looking);
}

TunnelControl::~TunnelControl()
{
    alive->store(false);
    if (dropped)
        dropped->store(true);
}

auto TunnelControl::sampled(bool connecting, Reach reach) const -> Status
{
    const bool up = tunnel.connected();
    return Status{
        .configured = tunnel.configured(),
        .connecting = connecting,
        .connected = up,
        .mode = tunnel.mode(),
        .reach = reach,
        .address = up ? tunnel.address() : std::string(),
        .error = up ? std::string() : tunnel.lastError(),
    };
}

auto TunnelControl::describe(const Status& status) -> std::string
{
    if (!status.configured)
        return "not set up";
    std::string text = status.mode == TunnelMode::Automatic ? "automatic" : "manual";
    text += status.connected ? ", open" : status.connecting ? ", opening" : ", closed";
    switch (status.reach)
    {
        case Reach::Unmanaged: break;
        case Reach::Offline: text += ", no network"; break;
        case Reach::Looking: text += ", looking for a console nearby"; break;
        case Reach::Home: text += ", at home"; break;
        case Reach::Opening: text += ", going through the tunnel"; break;
        case Reach::Away: text += ", away from home"; break;
        case Reach::Unreachable: text += ", home out of reach"; break;
    }
    return text;
}

void TunnelControl::publish(Status next)
{
    if (std::string now = describe(next), before = describe(state.get()); now != before)
        log::info("[VPN] {}{}{}", now, next.error.empty() ? "" : "; ", next.error);
    state.set(std::move(next));
}

void TunnelControl::refresh()
{
    publish(sampled(state.get().connecting, state.get().reach));
}

void TunnelControl::show(Reach reach)
{
    publish(sampled(state.get().connecting, reach));
}

void TunnelControl::connect()
{
    quickTriesLeft = quickTries;
    if (!state.get().connecting)
        run(Job{});
}

void TunnelControl::choose(TunnelMode mode)
{
    if (tunnel.mode() == mode)
        return;
    log::info("[VPN] the player chose {} mode", mode == TunnelMode::Automatic ? "automatic" : "manual");
    tunnel.setMode(mode);
    drop();
    wanted = tunnel.connected();
    slept = false;
    holds = true;
    quickTriesLeft = quickTries;
    refresh();
    decide = automatic();
    show(decide ? Reach::Looking : Reach::Unmanaged);
}

void TunnelControl::retry()
{
    if (!automatic())
        return;
    quickTriesLeft = quickTries;
    holds = true;
    if (network.empty())
        return;
    if (state.get().connecting)
    {
        // A quiet try is under way: let the player see it instead.
        if (std::exchange(quiet, false))
            show(Reach::Opening);
        return;
    }
    run(Job{ .reopening = true, .look = true });
}

auto TunnelControl::recovering(std::chrono::system_clock::time_point wall) const -> bool
{
    if (!holds)
        return false;
    const bool overslept = checkedWall != std::chrono::system_clock::time_point{} && wall - checkedWall >= sleptAfter;
    if (automatic())
    {
        const Reach reach = state.get().reach;
        if (overslept || decide)
            return true;
        return reach == Reach::Looking || ((reach == Reach::Opening || reach == Reach::Away) && !tunnel.connected());
    }
    return wanted && (state.get().connecting || slept || !tunnel.connected() || overslept);
}

void TunnelControl::tick(std::chrono::steady_clock::time_point now, std::chrono::system_clock::time_point wall, Use use)
{
    inUse = use;
    const bool first = checked == std::chrono::steady_clock::time_point{};
    const bool woke = !first && (now - checked >= sleptAfter || wall - checkedWall >= sleptAfter);
    if (!first && !woke && now - checked < checkEvery)
        return;
    checked = now;
    checkedWall = wall;
    if (woke)
    {
        log::info("[VPN] back from sleep, checking the network again");
        holds = true;
        quickTriesLeft = quickTries;
        retryAt = now;
        decide = automatic();
    }
    if (use == Use::Playing)
    {
        slept = slept || woke;
        if (tunnel.connected() != state.get().connected)
            refresh();
        return;
    }
    if (std::string address = tunnel.localAddress(); address != network)
    {
        network = std::move(address);
        log::info("[VPN] {}", network.empty() ? "the network is gone" : first ? "on a network" : "the network changed");
        decide = automatic();
        quickTriesLeft = quickTries;
        if (!first && !decide && !network.empty())
            tunnel.restartSearch();
    }
    if (automatic())
        tickAutomatic(now, use);
    else
        tickManual(now, woke, use);
}

void TunnelControl::tickManual(std::chrono::steady_clock::time_point now, bool woke, Use)
{
    if (state.get().connecting)
        return;
    const Reach reach = network.empty() ? Reach::Offline : Reach::Unmanaged;
    if (reach != state.get().reach || tunnel.connected() != state.get().connected)
        show(reach);
    if (!wanted)
        return;
    slept = slept || woke;
    if ((tunnel.connected() && !slept) || now < retryAt || network.empty())
        return;
    planRetry(now);
    run(Job{ .reopening = true });
}

void TunnelControl::tickAutomatic(std::chrono::steady_clock::time_point now, Use use)
{
    if (network.empty())
    {
        drop();
        if (tunnel.connected())
            close();
        if (state.get().reach != Reach::Offline)
            show(Reach::Offline);
        return;
    }
    if (decide && state.get().connecting)
        drop();
    if (state.get().connecting)
        return;
    if (std::exchange(decide, false))
    {
        planRetry(now);
        run(Job{ .reopening = true, .look = true });
        return;
    }
    const bool up = tunnel.connected();
    if (up != state.get().connected)
        refresh();
    switch (state.get().reach)
    {
        case Reach::Opening:
        case Reach::Away:
            if (!up)
            {
                planRetry(now);
                run(Job{ .reopening = true, .look = true });
            }
            else if (state.get().reach == Reach::Opening)
            {
                if (settledAt == std::chrono::steady_clock::time_point{})
                    settledAt = now + settling;
                else if (now >= settledAt)
                    show(Reach::Away);
                lookAt = now + homeAgainEvery;
            }
            else if (use == Use::Idle && now >= lookAt)
                lookForHome(now);
            return;
        case Reach::Unreachable:
            if (now < retryAt)
                return;
            planRetry(now);
            run(Job{ .reopening = true, .look = true, .quiet = true });
            return;
        case Reach::Unmanaged:
        case Reach::Offline:
        case Reach::Looking: decide = true; return;
        case Reach::Home: return;
    }
}

void TunnelControl::planRetry(std::chrono::steady_clock::time_point now)
{
    retryAt = now + (quickTriesLeft > 0 ? retryAfter : retrySlowlyAfter);
    quickTriesLeft = std::max(quickTriesLeft - 1, 0);
}

void TunnelControl::lookForHome(std::chrono::steady_clock::time_point now)
{
    if (peeking)
        return;
    peeking = true;
    lookAt = now + homeAgainEvery;
    dispatcher.runOnWorker([this, &ui = dispatcher, look = tunnel.homeLook(), guard = alive, asked = network] {
        const std::atomic<bool> stay{ false };
        const bool found = look(stay);
        if (!guard->load())
            return;
        ui.post([this, guard, found, asked] {
            if (!guard->load())
                return;
            peeking = false;
            // Someone may have started playing through it meanwhile.
            if (!found || inUse != Use::Idle || asked != network || state.get().reach != Reach::Away || decide)
                return;
            close();
            show(Reach::Home);
        });
    });
}

void TunnelControl::run(Job job)
{
    quiet = job.quiet;
    dropped = std::make_shared<std::atomic<bool>>(false);
    settledAt = {};
    const Reach before = state.get().reach;
    publish(sampled(true, job.quiet ? before : job.look ? Reach::Looking : Reach::Opening));
    dispatcher.runOnWorker([this, &ui = dispatcher, &link = tunnel, guard = alive, given = dropped, job,
                               look = job.look ? tunnel.homeLook() : Tunnel::HomeLook()] {
        if (job.reopening)
            link.disconnect();
        Outcome outcome = Outcome::Failed;
        if (look && look(*given))
            outcome = Outcome::Home;
        else if (!given->load())
        {
            if (look && guard->load())
                ui.post([this, guard, given] {
                    if (guard->load() && !given->load() && !quiet)
                        show(Reach::Opening);
                });
            if (link.connect())
                outcome = Outcome::Open;
        }
        if (!guard->load())
            return;
        ui.post([this, guard, given, outcome] {
            if (guard->load())
                finished(outcome, given->load());
        });
    });
}

void TunnelControl::finished(Outcome outcome, bool wasDropped)
{
    const Status before = state.get();
    if (wasDropped)
    {
        if (outcome == Outcome::Open)
            close();
        publish(sampled(false, before.reach));
        return;
    }
    quiet = false;
    if (outcome != Outcome::Failed)
    {
        wanted = outcome == Outcome::Open;
        slept = false;
        holds = true;
        quickTriesLeft = quickTries;
        tunnel.restartSearch();
    }
    Reach reach = Reach::Unmanaged;
    if (automatic())
        reach = outcome == Outcome::Home ? Reach::Home : outcome == Outcome::Open ? Reach::Opening : Reach::Unreachable;
    publish(sampled(false, reach));
}

void TunnelControl::drop()
{
    if (!state.get().connecting || !dropped || dropped->exchange(true))
        return;
    // Makes a connect in progress give up; it reports by itself once it has.
    tunnel.disconnect();
}

void TunnelControl::close()
{
    wanted = false;
    tunnel.disconnect();
    tunnel.restartSearch();
}

void TunnelControl::disconnect()
{
    slept = false;
    wanted = false;
    if (state.get().connecting)
    {
        drop();
        return;
    }
    close();
    show(automatic() ? state.get().reach : Reach::Unmanaged);
}

}
