#pragma once

#include <atomic>
#include <optional>

#include "play/stream_picture.hpp"
#include "play/stream_profile.hpp"

namespace akira::settings {
class DeveloperSettings;
}

namespace akira::play {

class StreamSettings;

class StreamState {
public:
    StreamState(const StreamSettings& stream, settings::DeveloperSettings& developer);

    StreamState(const StreamState&) = delete;
    StreamState& operator=(const StreamState&) = delete;

    bool isActive() const { return active.load(std::memory_order_acquire); }
    void setActive(bool value);

    StreamProfile profile() const { return activeProfile; }
    /// A picture made lighter for the way to the console does not outlive that way.
    void setProfile(StreamProfile value);

    /// What to ask of the console: the settings, or less while the network is weak.
    auto picture() const -> StreamPicture;
    /// Asks for less until the player starts afresh; the settings stay as they are.
    void lighten(std::optional<StreamPicture> chosen) { lighter = chosen; }
    bool lightened() const { return lighter.has_value(); }

    bool easuEnabled() const;
    int easuTargetHeight() const;

private:
    const StreamSettings& stream;
    settings::DeveloperSettings& developer;

    std::atomic<bool> active{ false };
    StreamProfile activeProfile = StreamProfile::Local;
    std::optional<StreamPicture> lighter;
};

}
