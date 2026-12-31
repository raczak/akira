#include "play/link_meter.hpp"

#include <algorithm>

namespace akira::play {

namespace {

auto ranked(std::vector<double> values, double share) -> double
{
    if (values.empty())
        return 0.0;
    const auto at = values.begin() + static_cast<std::ptrdiff_t>(share * static_cast<double>(values.size() - 1));
    std::ranges::nth_element(values, at);
    return *at;
}

auto grown(std::uint64_t now, std::uint64_t before) -> std::uint64_t
{
    return now > before ? now - before : 0;
}

}

void LinkMeter::begin(Clock::time_point now)
{
    restart();
    quietUntil = now + grace;
}

void LinkMeter::interrupt(Clock::time_point now)
{
    begin(now);
}

void LinkMeter::restart()
{
    since.reset();
    trips.clear();
    received = loss = decoding = 0.0;
    samples = 0;
}

auto LinkMeter::closed(const StreamStats& last) const -> LinkWindow
{
    const double count = static_cast<double>(samples);
    const double budget = 1000.0 / std::max(1, last.requested_fps);
    const std::uint64_t pictures = grown(last.frames_received, picturesBefore);
    const std::uint64_t drops = grown(last.decoder_drops, dropsBefore);
    return LinkWindow{
        .picture = StreamPicture{.resolution = resolutionFromHeight(last.requested_height),
            .fps = last.requested_fps > 30 ? VideoFps::Fps60 : VideoFps::Fps30, .bitrate = last.requested_bitrate},
        .receivedMbps = received / count,
        .roundTrip = ranked(trips, 0.5),
        .slowRoundTrip = ranked(trips, 0.9),
        .lossPercent = loss / count,
        .picturesLost = grown(last.network_frames_lost, lostBefore),
        .decodeMs = decoding / count,
        .overloaded = decoding / count > budget || drops * 50 > pictures,
    };
}

auto LinkMeter::sample(const StreamStats& stats, Clock::time_point now) -> std::optional<LinkWindow>
{
    if (now < quietUntil || stats.requested_bitrate <= 0)
        return std::nullopt;
    if (since && now - seen > longestGap)
        restart();
    seen = now;
    if (!since)
    {
        since = now;
        lostBefore = stats.network_frames_lost;
        dropsBefore = stats.decoder_drops;
        picturesBefore = stats.frames_received;
    }
    if (stats.rtt_valid)
        trips.push_back(stats.rtt_ms);
    received += stats.measured_bitrate_mbps;
    loss += stats.packet_loss_percent;
    decoding += stats.decode_ms;
    ++samples;
    if (now - *since < window)
        return std::nullopt;
    std::optional<LinkWindow> done;
    if (samples >= leastSamples)
        done = closed(stats);
    restart();
    return done;
}

}
