#ifndef AKIRA_WIREGUARD_MANAGER_HPP
#define AKIRA_WIREGUARD_MANAGER_HPP

#include <string>
#include <condition_variable>
#include <mutex>
#include <atomic>
#include <memory>
#include <map>
#include <vector>
#include <optional>
#include <string_view>
#include <cstdint>

#include <libchiaking/consoles_types.hpp>
#include <libchiaking/users_types.hpp>

#include "network/routing_network_provider.hpp"
#include "network/wireguard_tunnel.hpp"

extern "C" {
#include <wg_thread.h>
}

namespace akira::play {
class ChiakiCore;
}

namespace akira::settings {
class DeveloperSettings;
}

namespace akira::network {

class WireGuardManager {
public:
    WireGuardManager(const settings::DeveloperSettings& developer, play::ChiakiCore& core);
    ~WireGuardManager();

    WireGuardManager(const WireGuardManager&) = delete;
    WireGuardManager& operator=(const WireGuardManager&) = delete;

    bool configExists() const;
    bool loadConfig();
    bool connect();
    void disconnect();
    /// Whether the tunnel is open and still has a session.
    bool isConnected() const;
    /// Whether the tunnel is open but its far end stopped answering, or its keys are gone.
    bool isLost() const;
    std::string getTunnelIP() const;
    std::string getLastError() const;
    auto homeNetwork(const std::string& consoleAddress) -> libchiaking::consoles::HomeNetwork;
    auto discoveryNetwork() -> libchiaking::consoles::HomeNetwork;
    auto tunnels(const std::string& consoleAddress) const -> bool;
    auto allowedHosts() const -> std::vector<libchiaking::platform::IpAddress>;

private:
    static void forwardLibraryLog(const char* message);
    static void placeLibraryThread(WgThreadName name, void* user);

    static inline std::atomic<const settings::DeveloperSettings*> libraryLogSettings{nullptr};

    static constexpr const char* CONFIG_PATH = "sdmc:/switch/pakira/wg0.conf";

    bool parseConfigFile(const std::string& path, WgConfig& config);
    static auto valueOf(std::string_view line) -> std::string_view;
    static auto readSecret(const std::string& path) -> std::optional<libchiaking::SecretString>;
    static auto terminated(std::string_view value) -> libchiaking::SecretString;
    static std::optional<uint16_t> uint16Of(std::string_view text);
    void close();
    auto routesFor(const std::string& consoleAddress) const -> std::vector<RoutingNetworkProvider::Prefix>;

    play::ChiakiCore& core;
    std::optional<WireGuardTunnel> tunnel;
    WgConfig config = {};
    bool configLoaded = false;
    bool connecting = false;
    bool abandoned = false;
    const WireGuardTunnel* opening = nullptr;
    std::atomic<bool> connected{false};
    mutable std::atomic<bool> lost{false};
    std::string lastError;
    std::string tunnelIP;
    std::vector<RoutingNetworkProvider::Prefix> allowedIps;
    std::shared_ptr<TunnelStack> stack;
    mutable std::mutex mutex;
    std::condition_variable settled;
};

}

#endif
