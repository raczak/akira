#include "play/ui/game_notice.hpp"

#include <arisa/components/hstack.hpp>
#include <arisa/components/image.hpp>
#include <arisa/components/text.hpp>
#include <arisa/components/vstack.hpp>
#include <arisa/controls/progress_view.hpp>
#include <arisa/theme/colour_value.hpp>
#include <arisa/theme/shape.hpp>
#include <arisa/theme/space.hpp>
#include <arisa/theme/typography.hpp>

#include <utility>

#include "app/arisa/confirmation.hpp"

namespace akira::play::ui {

namespace components = ::arisa::components;
namespace composition = ::arisa::composition;
namespace controls = ::arisa::controls;
namespace theme = ::arisa::theme;

GameBanner::GameBanner(const GameNotice::Shown& notice)
    : notice(&notice)
{
}

auto GameBanner::body(composition::Context& context) const -> composition::Element
{
    const GameNotice& told = context.read(*notice);
    composition::Element mark = told.working
        ? composition::Element(controls::ProgressView()).frame({ .width = 26.0F, .height = 26.0F })
        : composition::Element(components::Image(components::Image::SystemName{ told.symbol }).font(theme::Font::system(26.0F)))
              .foreground_style(told.good ? theme::ColourRole::green : theme::ColourRole::orange);
    std::vector<composition::Element> lines;
    lines.push_back(components::Text(told.title).font(theme::Font::headline).line_limit(1));
    if (!told.detail.empty())
        lines.push_back(components::Text(told.detail)
                            .font(theme::Font::subheadline.monospaced_digit())
                            .foreground_style(theme::ColourRole::secondary_label)
                            .line_limit(2));
    if (told.progress)
        lines.push_back(composition::Element(controls::ProgressView(*told.progress / 100.0)).frame({ .width = progressWidth }));
    composition::Element strip = components::HStack(components::HStackOptions{ .spacing = theme::Space{ 16.0F } }, std::move(mark),
        components::VStack(components::VStackOptions{ .alignment = components::HorizontalAlignment::leading, .spacing = theme::Space{ 3.0F } },
            std::move(lines))
            .frame({ .max_width = textWidth, .alignment = composition::Alignment::leading }))
        .padding(theme::Insets::symmetric(theme::Space{ 22.0F }, theme::Space{ 13.0F }))
        .background(theme::ColourValue(theme::ColourRole::window_background).opacity(scrimOpacity), theme::Shape::rounded(20.0F));
    // A container of its own, or the gap to the edge would be part of the strip.
    return components::VStack(std::move(strip))
        .padding(theme::Edge::top, theme::Space{ top })
        .id(composition::ElementKey{ "game-banner" });
}

GameQuestion::GameQuestion(std::string key, const GameNotice::Shown& notice, std::vector<Answer> answers)
    : key(std::move(key))
    , notice(&notice)
    , answers(std::move(answers))
{
}

auto GameQuestion::body(composition::Context& context) const -> composition::Element
{
    using app::arisa::Confirmation;
    const GameNotice& told = context.read(*notice);
    std::vector<Confirmation::Choice> choices;
    for (const Answer& answer : answers)
        choices.push_back(Confirmation::Choice{ .label = answer.label,
            .chosen = answer.chosen,
            .emphasis = choices.empty() ? Confirmation::Emphasis::Prominent : Confirmation::Emphasis::Plain,
            .key = answer.key });
    return Confirmation(told.title, told.detail, std::move(choices), answers.empty() ? nullptr : answers.front().chosen)
        .withWidth(width)
        .focusing(context.namespace_id(composition::Namespace{ "game-question" }))
        .dimmed(key);
}

}
