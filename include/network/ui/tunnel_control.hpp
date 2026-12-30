#pragma once

#include <atomic>
#include <chrono>
#include <memory>
#include <string>

#include <arisa/composition/observable.hpp>

#include "network/reach.hpp"
#include "network/tunnel.hpp"

namespace akira::app {
class UiDispatcher;
}

namespace akira::network::ui {

/// Looks after the tunnel: by itself in automatic mode, which opens it only
/// away from home, or on the player's word in manual mode.
class TunnelControl {
public:
    struct Status {
        bool configured = false;
        bool connecting = false;
        bool connected = false;
        TunnelMode mode = TunnelMode::Manual;
        Reach reach = Reach::Unmanaged;
        std::string address;
        std::string error;

        friend bool operator==(const Status&, const Status&) = default;
    };

    /// What the network is busy with, so nothing is pulled from under it.
    enum class Use { Idle, Starting, Playing };

    TunnelControl(app::UiDispatcher& dispatcher, Tunnel& tunnel);
    ~TunnelControl();

    TunnelControl(const TunnelControl&) = delete;
    TunnelControl& operator=(const TunnelControl&) = delete;

    /// The state in a few words, for the logs. Never holds an address.
    static auto describe(const Status& status) -> std::string;

    auto view() const -> const ::arisa::composition::Observable<Status>& { return state; }

    /// This console's address on the network it is on; empty when on none.
    auto localAddress() const -> const std::string& { return network; }

    void refresh();
    void connect();
    void disconnect();
    void choose(TunnelMode mode);
    /// Looks at the network again now, for a player who does not want to wait for the next try.
    void retry();

    /// Whether to hold a connection back because the way to the console is still being found or reopened.
    auto recovering(std::chrono::system_clock::time_point wall) const -> bool;
    /// Stops holding connections back until the tunnel has worked again.
    void stopHolding() { holds = false; }

    /// In manual mode, keeps a tunnel the player wants open: reopens it when
    /// the far end stops answering, and after the system slept, which leaves
    /// it deaf. In automatic mode, also decides whether one is needed. Tries
    /// often at first, then now and then for as long as it takes.
    void tick(std::chrono::steady_clock::time_point now, std::chrono::system_clock::time_point wall, Use use);

private:
    static constexpr std::chrono::seconds checkEvery{1};
    static constexpr std::chrono::seconds sleptAfter{20};
    static constexpr std::chrono::seconds retryAfter{10};
    static constexpr std::chrono::seconds retrySlowlyAfter{30};
    static constexpr std::chrono::seconds homeAgainEvery{20};
    /// How long the consoles get to answer through a tunnel that just opened.
    static constexpr std::chrono::seconds settling{6};
    static constexpr int quickTries = 6;

    struct Job {
        bool reopening = false;
        bool look = false;
        /// Leaves what the player sees alone until there is news.
        bool quiet = false;
    };
    enum class Outcome { Home, Open, Failed };

    auto automatic() const -> bool { return state.get().mode == TunnelMode::Automatic && state.get().configured; }
    void tickManual(std::chrono::steady_clock::time_point now, bool woke, Use use);
    void tickAutomatic(std::chrono::steady_clock::time_point now, Use use);
    void lookForHome(std::chrono::steady_clock::time_point now);
    void run(Job job);
    void finished(Outcome outcome, bool dropped);
    void planRetry(std::chrono::steady_clock::time_point now);
    void drop();
    void close();
    void show(Reach reach);
    void publish(Status next);
    auto sampled(bool connecting, Reach reach) const -> Status;

    app::UiDispatcher& dispatcher;
    Tunnel& tunnel;
    std::chrono::steady_clock::time_point checked{};
    std::chrono::system_clock::time_point checkedWall{};
    std::chrono::steady_clock::time_point retryAt{};
    std::chrono::steady_clock::time_point lookAt{};
    std::chrono::steady_clock::time_point settledAt{};
    std::string network;
    Use inUse = Use::Idle;
    bool wanted = false;
    bool slept = false;
    bool decide = false;
    bool holds = true;
    bool quiet = false;
    bool peeking = false;
    int quickTriesLeft = quickTries;
    std::shared_ptr<std::atomic<bool>> dropped;
    std::shared_ptr<std::atomic<bool>> alive = std::make_shared<std::atomic<bool>>(true);
    ::arisa::composition::Observable<Status> state;
};

}
