#include "play/ui/menu_hold_hint.hpp"

#include <arisa/components/hstack.hpp>
#include <arisa/components/image.hpp>
#include <arisa/components/text.hpp>
#include <arisa/components/vstack.hpp>
#include <arisa/controls/progress_view.hpp>
#include <arisa/theme/colour_value.hpp>
#include <arisa/theme/shape.hpp>
#include <arisa/theme/space.hpp>
#include <arisa/theme/typography.hpp>

namespace akira::play::ui {

namespace components = ::arisa::components;
namespace composition = ::arisa::composition;
namespace controls = ::arisa::controls;
namespace theme = ::arisa::theme;

MenuHoldHint::MenuHoldHint(const Progress& progress, const app::Strings& strings)
    : progress(&progress)
    , strings(&strings)
{
}

auto MenuHoldHint::body(composition::Context& context) const -> composition::Element
{
    const float shown = context.read(*progress);
    return components::VStack(components::VStackOptions{ .spacing = theme::Space{ 10.0F } },
        components::HStack(components::HStackOptions{ .spacing = theme::space::sm },
            components::Image(components::Image::SystemName{ "menu" }).frame({ .width = 20.0F, .height = 20.0F }),
            components::Text(strings->text("akira/stream_menu/keep_holding")).font(theme::Font::headline)),
        controls::ProgressView(static_cast<double>(shown)).id(composition::ElementKey{ "menu-hold.progress" }))
        .padding(theme::Insets::symmetric(theme::Space{ 22.0F }, theme::Space{ 14.0F }))
        .frame({ .width = width })
        .background(theme::ColourValue(theme::ColourRole::window_background).opacity(scrimOpacity), theme::Shape::rounded(20.0F))
        .padding(theme::Edge::top, theme::Space{ top })
        .id(composition::ElementKey{ "menu-hold" });
}

}
