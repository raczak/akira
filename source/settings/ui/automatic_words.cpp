#include "settings/ui/automatic_words.hpp"

#include <cmath>
#include <utility>

#include <arisa/components/hstack.hpp>
#include <arisa/components/image.hpp>
#include <arisa/components/text.hpp>
#include <arisa/theme/colour_value.hpp>
#include <arisa/theme/space.hpp>
#include <arisa/theme/typography.hpp>

#include "settings/ui/picture_words.hpp"
#include "util/text_format.hpp"

namespace akira::settings::ui {

namespace components = ::arisa::components;
namespace composition = ::arisa::composition;
namespace theme = ::arisa::theme;

using Why = play::AutoPicture::Choice::Why;

AutomaticWords::AutomaticWords(play::AutoPicture::Choice choice, const app::Strings& strings)
    : choice(std::move(choice))
    , strings(&strings)
{
}

auto AutomaticWords::why() const -> std::string
{
    if (choice.worse)
        return strings->text("akira/settings/auto_worse");
    if (choice.known() && choice.roomForMore)
        return strings->text("akira/settings/auto_room");
    if (choice.known() && choice.partial)
        return strings->text("akira/settings/auto_partial");
    switch (choice.why)
    {
        case Why::Unknown: return strings->text("akira/settings/auto_unknown");
        case Why::Trying: return strings->text("akira/settings/auto_running");
        case Why::Best: break;
        case Why::NetworkLimit: return strings->text("akira/settings/auto_network_limit");
        case Why::SwitchLimit: return strings->text("akira/settings/auto_switch_limit");
        case Why::Unsteady: return strings->text("akira/settings/auto_unsteady");
    }
    return strings->text("akira/settings/auto_best");
}

auto AutomaticWords::note() const -> composition::Element
{
    const bool busy = !choice.known();
    const bool bad = choice.why == Why::Unsteady || choice.partial || choice.worse;
    return components::HStack(components::HStackOptions{ .spacing = theme::space::sm },
        components::Image(components::Image::SystemName{ busy ? "info" : bad ? "warning" : "check_circle" })
            .font(theme::Font::body)
            .foreground_style(busy ? theme::ColourRole::secondary_label : bad ? theme::ColourRole::orange : theme::ColourRole::green),
        components::Text(why()).font(theme::Font::footnote).foreground_style(theme::ColourRole::secondary_label));
}

auto AutomaticWords::described(const play::StreamPicture& picture, int lines) const -> std::string
{
    const std::string shown = play::toInt(picture.resolution) < lines
        ? strings->format("akira/settings/auto_rebuilt", play::toString(picture.resolution), lines)
        : play::toString(picture.resolution);
    return strings->format("akira/settings/auto_picture_value", shown, play::toInt(picture.fps),
        strings->format("akira/settings/mbps", PictureWords::tenths(picture.bitrate / 100, *strings)));
}

auto AutomaticWords::picture() const -> std::string
{
    return described(choice.picture, choice.screenLines);
}

auto AutomaticWords::balance() const -> std::string
{
    return strings->format("akira/settings/auto_balance_value", choice.image, choice.steadiness, choice.reaction);
}

auto AutomaticWords::when() const -> std::string
{
    const play::AutoPicture::Day age = choice.age.value_or(0);
    if (age <= 0)
        return strings->format("akira/settings/auto_today", choice.minutes);
    if (age == 1)
        return strings->format("akira/settings/auto_yesterday", choice.minutes);
    return strings->format("akira/settings/auto_days", age, choice.minutes);
}

auto AutomaticWords::facts() const -> std::vector<Fact>
{
    if (!known())
        return {};
    const auto tenths = [this](double value) { return PictureWords::tenths(static_cast<int>(std::lround(value * 10.0)), *strings); };
    std::vector<Fact> facts{
        { .key = "picture", .label = strings->text("akira/settings/auto_chosen"), .value = picture() },
        { .key = "balance", .label = strings->text("akira/settings/auto_balance"), .value = balance() },
    };
    using Level = play::PictureScore::Level;
    const char* const level = choice.level == Level::Excellent ? "akira/settings/auto_level_excellent"
        : choice.level == Level::VeryGood ? "akira/settings/auto_level_very_good"
        : choice.level == Level::Good     ? "akira/settings/auto_level_good"
        : choice.level == Level::Fair     ? "akira/settings/auto_level_fair"
                                          : "akira/settings/auto_level_weak";
    facts.push_back({ .key = "level", .label = strings->text("akira/settings/auto_level"), .value = strings->text(level) });
    if (choice.sharpening > 0)
        facts.push_back({ .key = "sharpening", .label = strings->text("akira/settings/auto_sharpening"),
            .value = strings->format("akira/settings/percent_format", choice.sharpening) });
    const play::WayRecord::Reading& seen = choice.reading;
    if (seen.roundTrip > 0.0)
        facts.push_back({ .key = "ping", .label = strings->text("akira/settings/auto_ping"),
            .value = strings->format("akira/settings/auto_ping_value", std::lround(seen.roundTrip), std::lround(seen.slowRoundTrip)) });
    facts.push_back({ .key = "loss", .label = strings->text("akira/settings/auto_loss"),
        .value = strings->format("akira/settings/percent_format", tenths(seen.lossPercent)) });
    facts.push_back({ .key = "time", .label = strings->text("akira/settings/auto_when"), .value = when() });
    return facts;
}

auto AutomaticWords::beside(const play::PictureProfile& own) const -> std::vector<Fact>
{
    std::vector<Fact> shown = facts();
    shown.push_back({ .key = "yours", .label = strings->text("akira/settings/auto_yours"),
        .value = described(play::StreamPicture{ .resolution = own.resolution(), .fps = own.fps(), .bitrate = own.bitrate() },
            own.upscaling() ? own.upscaleTarget() : 0) });
    return shown;
}

}
