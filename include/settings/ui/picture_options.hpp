#pragma once

#include <array>
#include <functional>
#include <string>
#include <utility>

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
        /// Grows with what is known of the network, so that it is shown again.
        int measures = 0;
        bool rcas = false;
        int rcasStrength = 0;
        play::ColourAdjustments colour;

        friend bool operator==(const Values&, const Values&) = default;
    };

    PictureOptions(play::StreamSettings& stream, play::AutoPicture& automatic, SettingsStore& store, bool fsr4k);

    auto view() const -> const ::arisa::composition::Observable<Values>& { return state; }
    auto profile(play::StreamProfile profile) const -> const play::PictureProfile&;

    auto choice(play::StreamProfile profile) const -> play::AutoPicture::Choice { return automatic.choose(profile); }
    /// The way the console was last reached, which the page opens on.
    auto usualWay() const -> play::StreamProfile { return automatic.usualWay(); }
    void setAutomatic(bool enabled);
    /// Plays on the usual console and measures the network meanwhile; does nothing where no game can be started.
    void analyse();
    void analyseWith(std::function<void()> start) { analysis = std::move(start); }
    /// The Switch may be on another network now.
    void follow(std::string network);
    void measured();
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
    std::function<void()> analysis;
    ::arisa::composition::Observable<Values> state;
};

}
