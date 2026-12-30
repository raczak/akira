#pragma once

#include <atomic>
#include <chrono>
#include <memory>
#include <string>

#include <arisa/composition/observable.hpp>

namespace akira::app {
class UiDispatcher;
}

namespace akira::network {
class Tunnel;
}

namespace akira::network::ui {

class TunnelControl {
public:
    struct Status {
        bool configured = false;
        bool connecting = false;
        bool connected = false;
        bool atLaunch = false;
        std::string address;
        std::string error;

        friend bool operator==(const Status&, const Status&) = default;
    };

    TunnelControl(app::UiDispatcher& dispatcher, Tunnel& tunnel);
    ~TunnelControl();

    TunnelControl(const TunnelControl&) = delete;
    TunnelControl& operator=(const TunnelControl&) = delete;

    auto view() const -> const ::arisa::composition::Observable<Status>& { return state; }

    void refresh();
    void connect();
    void disconnect();

    void openAtLaunch(bool enabled);

    /// Whether to hold a connection back because the tunnel it needs is being reopened.
    auto recovering(std::chrono::system_clock::time_point wall) const -> bool;
    /// Stops holding connections back until the tunnel has worked again.
    void stopHolding() { holds = false; }

    /// Keeps a tunnel the player wants open: reopens it when the far end stops
    /// answering, and after the system slept, which leaves it deaf. Tries often
    /// at first, then now and then for as long as it takes.
    ///
    /// @param busy Whether something plays over it, so it is left alone for now.
    void tick(std::chrono::steady_clock::time_point now, std::chrono::system_clock::time_point wall, bool busy);

private:
    static constexpr std::chrono::seconds checkEvery{1};
    static constexpr std::chrono::seconds sleptAfter{20};
    static constexpr std::chrono::seconds retryAfter{10};
    static constexpr std::chrono::seconds retrySlowlyAfter{30};
    static constexpr int quickTries = 6;

    void open(bool reopening);
    auto sampled(bool connecting) const -> Status;

    app::UiDispatcher& dispatcher;
    Tunnel& tunnel;
    std::chrono::steady_clock::time_point checked{};
    std::chrono::system_clock::time_point checkedWall{};
    std::chrono::steady_clock::time_point retryAt{};
    bool wanted = false;
    bool slept = false;
    bool abandoned = false;
    bool holds = true;
    int quickTriesLeft = quickTries;
    std::shared_ptr<std::atomic<bool>> alive = std::make_shared<std::atomic<bool>>(true);
    ::arisa::composition::Observable<Status> state;
};

}
