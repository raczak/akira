#pragma once

#include "play/picture_profile.hpp"

namespace akira::play {

/// What a picture becomes once on the screen it is meant for.
class PictureAdvice {
public:
    enum class Outcome {
        Native,    ///< sent at the size of the screen
        Shrunk,    ///< sent larger than the screen
        Stretched, ///< sent smaller, and stretched
        Upscaled,  ///< sent smaller, and rebuilt at the size of the screen
        Short,     ///< rebuilt, but still smaller than the screen
        Beyond,    ///< rebuilt larger than the screen, which shrinks it again
    };
    enum class Rate { Low, Balanced, High };

    explicit PictureAdvice(const PictureProfile& picture);

    auto received() const -> int { return sent; }
    auto rebuilt() const -> int { return target; }
    auto screen() const -> int { return lines; }
    auto outcome() const -> Outcome;
    /// Worth a warning: more work or more network for next to nothing.
    auto wasteful() const -> bool;

    auto rate() const -> Rate;
    auto advisedBitrate() const -> int { return advised; }
    /// Tenths of a gigabyte for an hour of play.
    auto tenthsOfGigabytePerHour() const -> int;

private:
    int sent;
    int target;
    int lines;
    int bitrate;
    int advised;
};

}
