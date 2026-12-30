#pragma once

#include <optional>

#include "play/video_mode.hpp"

namespace akira::play {

/// What is asked of the console: how detailed, how smooth, how much data.
struct StreamPicture {
    VideoResolution resolution = VideoResolution::P720;
    VideoFps fps = VideoFps::Fps60;
    int bitrate = 10000;

    /// The next picture that asks less of the network, or none once there is little left to give up.
    [[nodiscard]] auto lighter() const -> std::optional<StreamPicture>;

    friend bool operator==(const StreamPicture&, const StreamPicture&) = default;
};

}
