#include "settings/ui/pad_slider.hpp"

#include <utility>

#include <arisa/components/text.hpp>
#include <arisa/components/vstack.hpp>
#include <arisa/composition/content_shape_kinds.hpp>
#include <arisa/composition/move_command_direction.hpp>
#include <arisa/controls/slider.hpp>
#include <arisa/provider/input/buttons.hpp>
#include <arisa/theme/colour_value.hpp>
#include <arisa/theme/shape.hpp>
#include <arisa/theme/space.hpp>

namespace akira::settings::ui {

namespace components = ::arisa::components;
namespace composition = ::arisa::composition;
namespace controls = ::arisa::controls;
namespace provider = ::arisa::provider;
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

auto PadSlider::body(composition::Context& context) const -> composition::Element
{
    const auto edits = context.state(editing);
    const auto kept = context.state(before);
    const auto focused = context.state(focus);
    const bool active = edits.get();
    composition::Element shown
        = composition::Element(components::VStack(composition::Element(controls::Slider(value, range, step, components::Text(label)))
                                                      .labels_hidden()
                                                      .focusable(false)))
              .padding(theme::Edge::horizontal, theme::Space{ inset })
              .content_shape(composition::ContentShapeKinds::focus_effect, theme::Shape::capsule())
              .focusable()
              .focused(focused)
              .on_change(focused.get(), [edits](const bool&, const bool& now) {
                  if (!now)
                      edits.set(false);
              });
    if (!active)
        return std::move(shown).on_command(provider::Button::a, strings->text("akira/common/edit"),
            [edits, kept, held = value] {
                kept.set(held.get());
                edits.set(true);
            });
    return std::move(shown)
        .background(theme::ColourValue(theme::ColourRole::accent).opacity(tint), theme::Shape::capsule())
        .on_move_command(
            [held = value, bounds = range, by = step](composition::MoveCommandDirection direction) {
                held.set(controls::Slider::nudged(held.get(), direction, bounds, by));
            },
            composition::Axis::horizontal)
        .on_command(provider::Button::a, strings->text("akira/common/ok"), [edits] { edits.set(false); })
        .on_exit_command(strings->text("akira/common/cancel"), [edits, kept, held = value] {
            held.set(kept.get());
            edits.set(false);
        });
}

}
