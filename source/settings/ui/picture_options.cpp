#include "settings/ui/picture_options.hpp"

#include <tuple>
#include <utility>

#include "play/stream_settings.hpp"
#include "settings/settings_store.hpp"

namespace akira::settings::ui {

PictureOptions::PictureOptions(play::StreamSettings& stream, play::AutoPicture& automatic, SettingsStore& store, bool fsr4k)
    : stream(stream)
    , automatic(automatic)
    , store(store)
    , state(Values{
          .profiles = std::apply([&](auto... each) { return std::array{ play::PictureProfile(stream, each, fsr4k)... }; },
              play::streamProfiles),
          .automatic = automatic.enabled(),
          .rcas = stream.rcasEnabled(),
          .rcasStrength = stream.rcasStrength(),
          .colour = stream.colour(),
      })
{
}

auto PictureOptions::profile(play::StreamProfile chosen) const -> const play::PictureProfile&
{
    return state.get().profiles[static_cast<std::size_t>(chosen)];
}

template <class Change>
void PictureOptions::change(play::StreamProfile chosen, Change&& edit)
{
    play::PictureProfile edited = profile(chosen);
    edit(edited);
    if (edited == profile(chosen))
        return;
    edited.applyTo(stream);
    state.update([&](Values& values) { values.profiles[static_cast<std::size_t>(chosen)] = edited; });
    save();
}

void PictureOptions::setAutomatic(bool enabled)
{
    if (enabled == state.get().automatic)
        return;
    automatic.setEnabled(enabled);
    state.write(&Values::automatic, enabled);
    save();
}

void PictureOptions::analyse()
{
    setAutomatic(true);
    if (analysis)
        analysis();
}

void PictureOptions::follow(std::string network)
{
    if (automatic.look(std::move(network)))
        measured();
}

void PictureOptions::measured()
{
    state.update([](Values& values) { ++values.measures; });
}

void PictureOptions::chooseResolution(play::StreamProfile chosen, play::VideoResolution resolution)
{
    change(chosen, [resolution](play::PictureProfile& edited) { edited.chooseResolution(resolution); });
}

void PictureOptions::chooseUpscale(play::StreamProfile chosen, int target)
{
    change(chosen, [target](play::PictureProfile& edited) { edited.chooseUpscale(target); });
}

void PictureOptions::chooseFps(play::StreamProfile chosen, play::VideoFps fps)
{
    change(chosen, [fps](play::PictureProfile& edited) { edited.chooseFps(fps); });
}

void PictureOptions::chooseBitrate(play::StreamProfile chosen, int bitrate)
{
    change(chosen, [bitrate](play::PictureProfile& edited) { edited.chooseBitrate(bitrate); });
}

void PictureOptions::useAdvised(play::StreamProfile chosen)
{
    change(chosen, [](play::PictureProfile& edited) { edited.chooseAdvised(); });
}

void PictureOptions::setRcas(bool enabled)
{
    if (enabled == state.get().rcas)
        return;
    stream.setRcasEnabled(enabled);
    state.write(&Values::rcas, enabled);
    save();
}

void PictureOptions::setRcasStrength(int percent)
{
    stream.setRcasStrength(percent);
    const int stored = stream.rcasStrength();
    if (stored == state.get().rcasStrength)
        return;
    state.write(&Values::rcasStrength, stored);
    save();
}

void PictureOptions::setColour(play::ColourAdjustments colour)
{
    if (colour == state.get().colour)
        return;
    stream.setColour(colour);
    state.write(&Values::colour, colour);
    save();
}

void PictureOptions::save()
{
    store.save();
}

}
