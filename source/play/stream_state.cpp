#include "play/stream_state.hpp"
#include "play/stream_settings.hpp"
#include "settings/developer_settings.hpp"

namespace akira::play {

StreamState::StreamState(const StreamSettings& stream, const AutoPicture& automatic, settings::DeveloperSettings& developer)
    : stream(stream), automatic(automatic), developer(developer)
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
    tuned = automatic.enabled() ? std::optional(automatic.asked(value)) : std::nullopt;
}

auto StreamState::picture() const -> StreamPicture
{
    if (lighter)
        return *lighter;
    return tuned ? tuned->picture : stream.picture(activeProfile);
}

auto StreamState::wanted(StreamProfile value) const -> StreamPicture
{
    return automatic.enabled() ? automatic.asked(value).picture : stream.picture(value);
}

bool StreamState::easuEnabled() const
{
    if (tuned)
        return easuTargetHeight() > toInt(picture().resolution);
    return stream.fsrEnabled(activeProfile);
}

int StreamState::easuTargetHeight() const
{
    if (tuned)
        return tuned->screenLines;
    return stream.upscaleTargetHeight(activeProfile, picture().resolution);
}

bool StreamState::rcasEnabled() const
{
    return tuned ? tuned->sharpening > 0 : stream.rcasEnabled();
}

float StreamState::rcasSharpness() const
{
    return tuned ? StreamSettings::sharpnessOf(tuned->sharpening) : stream.rcasSharpness();
}

}
