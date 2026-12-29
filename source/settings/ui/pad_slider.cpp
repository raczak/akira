#include "settings/ui/pad_slider.hpp"

#include <utility>

#include <arisa/components/text.hpp>
#include <arisa/components/vstack.hpp>
#include <arisa/controls/slider.hpp>
#include <arisa/theme/shape.hpp>
#include <arisa/theme/space.hpp>

#include "settings/ui/pad_edit.hpp"

namespace akira::settings::ui {

namespace components = ::arisa::components;
namespace composition = ::arisa::composition;
namespace controls = ::arisa::controls;
namespace theme = ::arisa::theme;

PadSlider::PadSlider(composition::Binding<double> value, controls::ClosedRange<double> range, double step, std::string label,
    const app::Strings& strings)
    : value(std::move(value))
    , range(range)
    , step(step)
    , label(std::move(label))
    , strings(&strings)
{
}

auto PadSlider::body(composition::Context&) const -> composition::Element
{
    return PadEdit(
        [held = value, bounds = range, by = step, title = label] {
            return composition::Element(components::VStack(
                composition::Element(controls::Slider(held, bounds, by, components::Text(title))).labels_hidden().focusable(false)))
                .padding(theme::Edge::horizontal, theme::Space{ inset });
        },
        value,
        [bounds = range, by = step](double from, composition::MoveCommandDirection direction) {
            return controls::Slider::nudged(from, direction, bounds, by);
        },
        theme::Shape::capsule(), tint, *strings);
}

}
