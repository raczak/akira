#include "play/stream_route.hpp"

#include <format>

#include "util/text_format.hpp"

namespace akira::play {

StreamRoute::StreamRoute(bool remote, bool vpn, bool ps5, Screen screen)
    : remote(remote)
    , vpn(vpn)
    , ps5(ps5)
    , screen(screen)
{
}

StreamProfile StreamRoute::profile() const
{
    if (remote)
        return shownOn(StreamProfile::Remote, screen);
    if (vpn)
        return shownOn(StreamProfile::Vpn, screen);
    return shownOn(StreamProfile::Local, screen);
}

std::string StreamRoute::context() const
{
    const char* platformLabel = ps5 ? "PS5" : "PS4";
    if (remote)
        return akira::text::format("{} \xc2\xb7 Remote", platformLabel);
    if (vpn)
        return akira::text::format("{} \xc2\xb7 VPN", platformLabel);
    return akira::text::format("{} \xc2\xb7 Direct", platformLabel);
}

}
