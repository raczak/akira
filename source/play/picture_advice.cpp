#include "play/picture_advice.hpp"

namespace akira::play {

PictureAdvice::PictureAdvice(const PictureProfile& picture)
    : sent(toInt(picture.resolution()))
    , target(picture.upscaleTarget())
    , lines(picture.screenHeight())
    , bitrate(picture.bitrate())
    , advised(picture.advisedBitrate())
{
}

auto PictureAdvice::outcome() const -> Outcome
{
    if (target > sent)
    {
        if (target > lines)
            return Outcome::Beyond;
        return target < lines ? Outcome::Short : Outcome::Upscaled;
    }
    if (sent > lines)
        return Outcome::Shrunk;
    return sent < lines ? Outcome::Stretched : Outcome::Native;
}

auto PictureAdvice::wasteful() const -> bool
{
    return outcome() == Outcome::Beyond || outcome() == Outcome::Shrunk;
}

auto PictureAdvice::rate() const -> Rate
{
    if (bitrate * 10 < advised * 6)
        return Rate::Low;
    return bitrate * 10 > advised * 15 ? Rate::High : Rate::Balanced;
}

auto PictureAdvice::tenthsOfGigabytePerHour() const -> int
{
    // 1 kbps is 0.45 MB an hour.
    return (bitrate * 45 + 5000) / 10000;
}

}
