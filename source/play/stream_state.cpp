#include "play/stream_state.hpp"
#include "play/stream_settings.hpp"
#include "settings/developer_settings.hpp"

namespace akira::play {

StreamState::StreamState(const StreamSettings& stream, settings::DeveloperSettings& developer)
    : stream(stream), developer(developer)
{
}

void StreamState::setActive(bool value)
{
    active.store(value, std::memory_order_release);
    developer.followStream(value);
}

void StreamState::setProfile(StreamProfile value)
{
    if (routeOf(value) != routeOf(activeProfile))
        lighter.reset();
    activeProfile = value;
}

auto StreamState::picture() const -> StreamPicture
{
    return lighter.value_or(stream.picture(activeProfile));
}

bool StreamState::easuEnabled() const
{
    return stream.fsrEnabled(activeProfile);
}

int StreamState::easuTargetHeight() const
{
    return stream.upscaleTargetHeight(activeProfile, picture().resolution);
}

}
