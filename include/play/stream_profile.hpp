#pragma once

#include <array>

namespace akira::play {

/// Where the picture ends up, which decides how much detail is worth asking for.
enum class Screen { Handheld, Tv };

/// How the console is reached and on which screen it is shown; each has a picture of its own.
enum class StreamProfile {
    Local = 0,
    Remote = 1,
    Vpn = 2,
    LocalTv = 3,
    RemoteTv = 4,
    VpnTv = 5
};

inline constexpr std::array streamProfiles{StreamProfile::Local, StreamProfile::Remote, StreamProfile::Vpn,
                                           StreamProfile::LocalTv, StreamProfile::RemoteTv, StreamProfile::VpnTv};

/// @return The same way to the console, as shown on the handheld screen.
constexpr auto routeOf(StreamProfile profile) -> StreamProfile
{
    return static_cast<StreamProfile>(static_cast<int>(profile) % 3);
}

constexpr auto screenOf(StreamProfile profile) -> Screen
{
    return static_cast<int>(profile) < 3 ? Screen::Handheld : Screen::Tv;
}

constexpr auto shownOn(StreamProfile profile, Screen screen) -> StreamProfile
{
    return static_cast<StreamProfile>(static_cast<int>(routeOf(profile)) + (screen == Screen::Tv ? 3 : 0));
}

}
