#include "settings/ui/picture_words.hpp"

#include <arisa/components/hstack.hpp>
#include <arisa/components/image.hpp>
#include <arisa/components/text.hpp>
#include <arisa/theme/colour_value.hpp>
#include <arisa/theme/shape.hpp>
#include <arisa/theme/space.hpp>
#include <arisa/theme/typography.hpp>

#include "util/text_format.hpp"

namespace akira::settings::ui {

namespace components = ::arisa::components;
namespace composition = ::arisa::composition;
namespace theme = ::arisa::theme;

PictureWords::PictureWords(const play::PictureProfile& picture, const app::Strings& strings)
    : advice(picture)
    , kbps(picture.bitrate())
    , strings(&strings)
{
}

auto PictureWords::tenths(int value, const app::Strings& strings) -> std::string
{
    if (value % 10 == 0)
        return akira::text::format("{}", value / 10);
    return akira::text::format("{}{}{}", value / 10, strings.text("akira/settings/decimal_mark"), value % 10);
}

auto PictureWords::outcome() const -> std::string
{
    using Outcome = play::PictureAdvice::Outcome;
    const char* key = "akira/settings/outcome_native";
    switch (advice.outcome())
    {
        case Outcome::Native: break;
        case Outcome::Shrunk: key = "akira/settings/outcome_shrunk"; break;
        case Outcome::Stretched: key = "akira/settings/outcome_stretched"; break;
        case Outcome::Upscaled: key = "akira/settings/outcome_upscaled"; break;
        case Outcome::Short: key = "akira/settings/outcome_short"; break;
        case Outcome::Beyond: key = "akira/settings/outcome_beyond"; break;
    }
    return strings->format(key, advice.received(), advice.rebuilt(), advice.screen());
}

auto PictureWords::rate() const -> std::string
{
    using Rate = play::PictureAdvice::Rate;
    const char* key = "akira/settings/rate_balanced";
    if (advice.rate() == Rate::Low)
        key = "akira/settings/rate_low";
    else if (advice.rate() == Rate::High)
        key = "akira/settings/rate_high";
    return strings->format(key, tenths(advice.advisedBitrate() / 100), tenths(advice.tenthsOfGigabytePerHour()));
}

auto PictureWords::bitrate() const -> std::string
{
    return strings->format("akira/settings/mbps", tenths(kbps / 100));
}

auto PictureWords::outcomeNote() const -> composition::Element
{
    const bool good = advice.outcome() == play::PictureAdvice::Outcome::Native
        || advice.outcome() == play::PictureAdvice::Outcome::Upscaled;
    const char* symbol = good ? "check_circle" : advice.wasteful() ? "warning" : "info";
    const theme::ColourRole colour = good ? theme::ColourRole::green
        : advice.wasteful()               ? theme::ColourRole::orange
                                          : theme::ColourRole::secondary_label;
    return components::HStack(components::HStackOptions{ .spacing = theme::space::sm },
        components::Image(components::Image::SystemName{ symbol }).font(theme::Font::body).foreground_style(colour),
        components::Text(outcome()).font(theme::Font::footnote).foreground_style(theme::ColourRole::secondary_label));
}

auto PictureWords::rateNote() const -> composition::Element
{
    return components::Text(rate())
        .font(theme::Font::footnote)
        .foreground_style(balanced() ? theme::ColourRole::secondary_label : theme::ColourRole::orange);
}

}
