#pragma once

#include <atomic>
#include <optional>

#include "play/auto_picture.hpp"
#include "play/stream_picture.hpp"
#include "play/stream_profile.hpp"

namespace akira::settings {
class DeveloperSettings;
}

namespace akira::play {

class StreamSettings;

class StreamState {
public:
    StreamState(const StreamSettings& stream, const AutoPicture& automatic, settings::DeveloperSettings& developer);

    StreamState(const StreamState&) = delete;
    StreamState& operator=(const StreamState&) = delete;

    bool isActive() const { return active.load(std::memory_order_acquire); }
    void setActive(bool value);

    StreamProfile profile() const { return activeProfile; }
    /// A picture made lighter for the way to the console does not outlive that way.
    void setProfile(StreamProfile value);

    /// What to ask of the console: the settings or what was chosen automatically, or less while the network is weak.
    auto picture() const -> StreamPicture;
    /// What a game started that way would ask for.
    auto wanted(StreamProfile value) const -> StreamPicture;
    /// What was chosen for the game that runs, when the player leaves it to Akira.
    auto chosen() const -> const std::optional<AutoPicture::Choice>& { return tuned; }
    /// Asks for less until the player starts afresh; the settings stay as they are.
    void lighten(std::optional<StreamPicture> chosen) { lighter = chosen; }
    bool lightened() const { return lighter.has_value(); }

    bool easuEnabled() const;
    int easuTargetHeight() const;
    bool rcasEnabled() const;
    float rcasSharpness() const;

private:
    /// Enough to bring back edges after rebuilding a picture, without a halo around them.
    static constexpr float tunedSharpness = 1.0f;

    const StreamSettings& stream;
    const AutoPicture& automatic;
    settings::DeveloperSettings& developer;

    std::atomic<bool> active{ false };
    StreamProfile activeProfile = StreamProfile::Local;
    std::optional<StreamPicture> lighter;
    /// Kept for the whole game: the settings may change meanwhile.
    std::optional<AutoPicture::Choice> tuned;
};

}
