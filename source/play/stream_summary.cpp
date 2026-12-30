#include "play/stream_summary.hpp"

#include <format>

#include "util/text_format.hpp"

namespace akira::play {

StreamSummary::StreamSummary(const StreamStats& stats)
    : stats(stats)
{
}

StreamSummary::Health StreamSummary::health() const
{
    if (stats.packet_loss_percent >= 2.0f)
        return Health::Poor;
    if (stats.packet_loss_percent >= 0.5f)
        return Health::Fair;
    return Health::Good;
}

std::string StreamSummary::meta() const
{
    const std::string uptime = akira::text::format("{}m{:02}s", stats.stream_duration_seconds / 60, stats.stream_duration_seconds % 60);
    const int shownHeight = stats.video_height > 0 ? stats.video_height : stats.requested_height;
    if (shownHeight > 0 && stats.requested_fps > 0)
        return akira::text::format("{}p{} \xc2\xb7 {}", shownHeight, stats.requested_fps, uptime);
    if (shownHeight > 0)
        return akira::text::format("{}p \xc2\xb7 {}", shownHeight, uptime);
    if (stats.requested_fps > 0)
        return akira::text::format("{} fps \xc2\xb7 {}", stats.requested_fps, uptime);
    return uptime;
}

std::string StreamSummary::line() const
{
    std::string text = akira::text::format("{}: {:.0f} fps shown, {:.0f} received, {:.1f} of {} Mbps, loss {:.2f}% ({} packets, {} frames), "
                                           "decode {:.1f} ms, jitter {:.1f} ms, {} dropped by the decoder",
        meta(), stats.fps, stats.source_fps, stats.measured_bitrate_mbps, stats.requested_bitrate / 1000, stats.packet_loss_percent,
        stats.packets_lost, stats.network_frames_lost, stats.decode_ms, stats.jitter_ms, stats.decoder_drops);
    if (stats.rtt_valid)
        text += akira::text::format(", round trip {:.0f} ms", stats.rtt_ms);
    return text;
}

}
