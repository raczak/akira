#pragma once

#include <array>

#include <arisa/composition/observable.hpp>

#include "play/auto_picture.hpp"
#include "play/colour_adjustments.hpp"
#include "play/picture_profile.hpp"

namespace akira::play {
class StreamSettings;
}

namespace akira::settings {
class SettingsStore;
}

namespace akira::settings::ui {

class PictureOptions {
public:
    struct Values {
        /// In the order of play::StreamProfile.
        std::array<play::PictureProfile, play::streamProfiles.size()> profiles;
        /// Whether Akira chooses; what the player chose stays in the profiles.
        bool automatic = false;
        /// Grows when the measures were cleared, so that they are shown again.
        int cleared = 0;
        bool rcas = false;
        int rcasStrength = 0;
        play::ColourAdjustments colour;

        friend bool operator==(const Values&, const Values&) = default;
    };

    PictureOptions(play::StreamSettings& stream, play::AutoPicture& automatic, SettingsStore& store, bool fsr4k);

    auto view() const -> const ::arisa::composition::Observable<Values>& { return state; }
    auto profile(play::StreamProfile profile) const -> const play::PictureProfile&;

    auto choice(play::StreamProfile profile) const -> play::AutoPicture::Choice { return automatic.choose(profile); }
    void setAutomatic(bool enabled);
    void measureAgain(play::StreamProfile way);
    void chooseResolution(play::StreamProfile profile, play::VideoResolution resolution);
    void chooseUpscale(play::StreamProfile profile, int target);
    void chooseFps(play::StreamProfile profile, play::VideoFps fps);
    void chooseBitrate(play::StreamProfile profile, int bitrate);
    void useAdvised(play::StreamProfile chosen);
    void setRcas(bool enabled);
    void setRcasStrength(int percent);
    void setColour(play::ColourAdjustments colour);

private:
    template <class Change>
    void change(play::StreamProfile profile, Change&& edit);
    void save();

    play::StreamSettings& stream;
    play::AutoPicture& automatic;
    SettingsStore& store;
    ::arisa::composition::Observable<Values> state;
};

}
