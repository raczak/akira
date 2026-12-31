#include "play/come_back.hpp"

namespace akira::play {

ComeBack::ComeBack(Why why, Clock::time_point since)
    : reason(why)
    , since(since)
{
}

auto ComeBack::deliberate() const -> bool
{
    return reason != Why::Vpn && reason != Why::Pin && reason != Why::Connection;
}

auto ComeBack::titleKey() const -> const char*
{
    switch (reason) {
        case Why::BestPicture: return "akira/connection/return_best";
        case Why::OtherPicture: return "akira/connection/return_other";
        case Why::Analysis: return "akira/connection/return_analysis";
        case Why::Settings: return "akira/connection/return_settings";
        case Why::Lighter: return "akira/connection/return_lighter";
        case Why::Television: return "akira/connection/return_tv";
        case Why::Vpn: return "akira/connection/return_vpn";
        case Why::Pin: return "akira/connection/return_pin";
        case Why::Connection: break;
    }
    return "akira/connection/return_lost";
}

auto ComeBack::promiseKey() const -> const char*
{
    return deliberate() ? "akira/connection/return_promise" : "akira/connection/return_promise_lost";
}

auto ComeBack::told(ConnectFlow::Ring ring, ConnectFlow::Notice notice, Clock::time_point now) const -> ConnectFlow::Ring
{
    using Notice = ConnectFlow::Notice;
    const bool guess = notice == Notice::Waking || notice == Notice::NotAccepting || notice == Notice::Unanswered;
    if (!guess || !deliberate() || now - since >= quiet)
        return ring;
    ring.label.clear();
    ring.labelKey = "akira/connection/return_waiting";
    ring.detailKey = nullptr;
    return ring;
}

}
