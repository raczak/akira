#pragma once

namespace akira::network {

/// How the consoles at home can be reached from where this one is.
enum class Reach {
    /// Nobody looks after it: there is no tunnel, or the player drives it.
    Unmanaged,
    /// This console is on no network at all.
    Offline,
    /// Finding out whether a console answers on this network.
    Looking,
    /// A console answered on this network: no tunnel needed.
    Home,
    /// Away from home, with the tunnel on its way up.
    Opening,
    /// Away from home, through the tunnel.
    Away,
    /// Nothing answers here and the tunnel does not open either.
    Unreachable,
};

}
