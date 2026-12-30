#include "play/stream_picture.hpp"

#include <algorithm>

namespace akira::play {

auto StreamPicture::lighter() const -> std::optional<StreamPicture>
{
    constexpr int step = 500;
    constexpr int least = 2500;
    // Each step has to be felt by the network, whatever was asked before.
    const int less = std::max(least, bitrate * 6 / 10 / step * step);
    const auto with = [&](VideoResolution smaller, int most) {
        return StreamPicture{.resolution = smaller, .fps = fps, .bitrate = std::min(less, most)};
    };
    if (toInt(resolution) > toInt(VideoResolution::P1080))
        return with(VideoResolution::P1080, 15000);
    if (resolution == VideoResolution::P1080)
        return with(VideoResolution::P720, 10000);
    if (resolution == VideoResolution::P720)
        return with(VideoResolution::P540, 5000);
    if (resolution == VideoResolution::P540 && bitrate > least)
        return with(VideoResolution::P540, least);
    return std::nullopt;
}

}
