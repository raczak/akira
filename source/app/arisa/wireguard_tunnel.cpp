#include "app/arisa/wireguard_tunnel.hpp"

#include "consoles/discovery_manager.hpp"
#include "consoles/host_catalog.hpp"
#include "log/log.hpp"
#include "network/home_probe.hpp"
#include "network/network_settings.hpp"
#include "network/nifm_session.hpp"
#include "network/wireguard_manager.hpp"
#include "settings/settings_store.hpp"

#include <utility>
#include <vector>

namespace akira::app::arisa {

WireGuardTunnel::WireGuardTunnel(Services& services)
    : services(services)
{
}

auto WireGuardTunnel::configured() const -> bool
{
    return services.wireGuard.configExists();
}

auto WireGuardTunnel::connected() const -> bool
{
    return services.wireGuard.isConnected();
}

auto WireGuardTunnel::address() const -> std::string
{
    return services.wireGuard.getTunnelIP();
}

auto WireGuardTunnel::lastError() const -> std::string
{
    return services.wireGuard.getLastError();
}

auto WireGuardTunnel::connect() -> bool
{
    return services.wireGuard.connect();
}

void WireGuardTunnel::disconnect()
{
    services.wireGuard.disconnect();
}

void WireGuardTunnel::restartSearch()
{
    services.discovery.restartSearch();
}

auto WireGuardTunnel::mode() const -> network::TunnelMode
{
    return services.networkSettings.tunnelMode();
}

void WireGuardTunnel::setMode(network::TunnelMode mode)
{
    services.networkSettings.setTunnelMode(mode);
    services.store.save();
}

auto WireGuardTunnel::localAddress() const -> std::string
{
    const auto session = network::NifmSession::open();
    if (!session)
        return {};
    const auto config = session->ipConfig();
    if (!config || config->address.is_unspecified())
        return {};
    return to_string(config->address);
}

auto WireGuardTunnel::homeLook() const -> HomeLook
{
    std::vector<network::HomeProbe::Console> known;
    for (const consoles::ConsoleFacts& facts : services.hosts.facts())
    {
        if (!facts.paired || facts.type == consoles::HostType::Remote || (!facts.hardwareId && !facts.hasAddress))
            continue;
        known.push_back({ .address = facts.address,
            .hardwareId = facts.hardwareId ? facts.hardwareId->text() : std::string(),
            .ps5 = facts.ps5 });
    }
    std::vector<std::string> broadcasts{ "255.255.255.255" };
    if (const auto session = network::NifmSession::open())
        if (const auto config = session->ipConfig())
            broadcasts.push_back(to_string(libchiaking::platform::IpAddress::from_ipv4_number(
                config->address.ipv4_number() | ~config->mask.ipv4_number())));
    return [probe = network::HomeProbe(std::move(known), std::move(broadcasts))](const std::atomic<bool>& dropped) {
        const bool home = probe.look(dropped);
        log::info("[NET] {}", home ? "a known console answers on this network" : "no known console answers on this network");
        return home;
    };
}

}
