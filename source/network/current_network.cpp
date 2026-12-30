#include "network/current_network.hpp"

#include <algorithm>
#include <cstdint>
#include <iterator>

#include "log/log.hpp"
#include "network/nifm_session.hpp"
#include "util/text_format.hpp"

namespace akira::network {

auto CurrentNetwork::mark() -> std::string
{
    const auto session = NifmSession::open();
    if (!session)
        return {};
    NifmNetworkProfileData profile{};
    if (const Result read = nifmGetCurrentNetworkProfile(&profile); R_FAILED(read)) {
        log::info("[NET] the current network cannot be told from another: 0x{:x}", static_cast<unsigned>(read));
        return {};
    }
    if (std::ranges::all_of(profile.uuid.uuid, [](u8 each) { return each == 0; }))
        return {};
    // FNV-1a: only told apart, never read back.
    std::uint64_t hash = 0xcbf29ce484222325ULL;
    for (const u8 each : profile.uuid.uuid)
        hash = (hash ^ each) * 0x100000001b3ULL;
    return akira::text::format("{:016x}", hash);
}

}
