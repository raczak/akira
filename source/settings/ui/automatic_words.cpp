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
    switch (choice.why)
    {
        case Why::Starting: return strings->text("akira/settings/auto_starting");
        case Why::Learning: return strings->format("akira/settings/auto_learning", choice.progress);
        case Why::Trying: return strings->format("akira/settings/auto_trying", choice.progress);
        case Why::Best: break;
        case Why::NetworkLimit: return strings->text("akira/settings/auto_network_limit");
        case Why::SwitchLimit: return strings->text("akira/settings/auto_switch_limit");
        case Why::Unsteady: return strings->text("akira/settings/auto_unsteady");
    }
    return strings->text("akira/settings/auto_best");
}

auto AutomaticWords::note() const -> composition::Element
{
    const bool busy = choice.why == Why::Starting || choice.why == Why::Learning || choice.why == Why::Trying;
    const bool bad = choice.why == Why::Unsteady;
    return components::HStack(components::HStackOptions{ .spacing = theme::space::sm },
        components::Image(components::Image::SystemName{ busy ? "info" : bad ? "warning" : "check_circle" })
            .font(theme::Font::body)
            .foreground_style(busy ? theme::ColourRole::secondary_label : bad ? theme::ColourRole::orange : theme::ColourRole::green),
        components::Text(why()).font(theme::Font::footnote).foreground_style(theme::ColourRole::secondary_label));
}

auto AutomaticWords::facts() const -> std::vector<Fact>
{
    const auto tenths = [this](double value) { return PictureWords::tenths(static_cast<int>(std::lround(value * 10.0)), *strings); };
    const auto rate = [&](double mbps) { return strings->format("akira/settings/mbps", tenths(mbps)); };
    const std::string shown = choice.rebuilt()
        ? strings->format("akira/settings/auto_rebuilt", play::toString(choice.picture.resolution), choice.screenLines)
        : play::toString(choice.picture.resolution);
    std::vector<Fact> facts{ { .key = "picture",
        .label = strings->text("akira/settings/auto_chosen"),
        .value = strings->format("akira/settings/auto_picture_value", shown, play::toInt(choice.picture.fps),
            rate(choice.picture.bitrate / 1000.0)) } };
    if (!measured())
        return facts;
    const play::WayRecord::Reading& seen = choice.reading;
    if (seen.roundTrip > 0.0)
        facts.push_back({ .key = "ping", .label = strings->text("akira/settings/auto_ping"),
            .value = strings->format("akira/settings/auto_ping_value", std::lround(seen.roundTrip), std::lround(seen.slowRoundTrip)) });
    facts.push_back({ .key = "loss", .label = strings->text("akira/settings/auto_loss"),
        .value = strings->format("akira/settings/percent_format", tenths(seen.lossPercent)) });
    facts.push_back({ .key = "received", .label = strings->text("akira/settings/auto_received"), .value = rate(seen.receivedMbps) });
    facts.push_back({ .key = "time", .label = strings->text("akira/settings/auto_time"),
        .value = strings->format("akira/settings/auto_minutes", choice.minutes) });
    return facts;
}

}
