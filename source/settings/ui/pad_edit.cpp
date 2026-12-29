#include "settings/ui/pad_edit.hpp"

#include <utility>

#include <arisa/components/vstack.hpp>
#include <arisa/composition/content_shape_kinds.hpp>
#include <arisa/provider/input/buttons.hpp>
#include <arisa/theme/colour_value.hpp>

namespace akira::settings::ui {

namespace components = ::arisa::components;
namespace composition = ::arisa::composition;
namespace provider = ::arisa::provider;
namespace theme = ::arisa::theme;

PadEdit::PadEdit(Control control, composition::Binding<double> value, Nudge nudge, theme::Shape shape, float tint,
    const app::Strings& strings)
    : control(std::move(control))
    , value(std::move(value))
    , nudge(std::move(nudge))
    , shape(shape)
    , tint(tint)
    , strings(&strings)
{
}

auto PadEdit::body(composition::Context& context) const -> composition::Element
{
    const auto edits = context.state(editing);
    const auto kept = context.state(before);
    const auto focused = context.state(focus);
    composition::Element shown = composition::Element(components::VStack(control().focusable(false)))
                                     .content_shape(composition::ContentShapeKinds::focus_effect, shape)
                                     .focusable()
                                     .focused(focused)
                                     .on_change(focused.get(), [edits](const bool&, const bool& now) {
                                         if (!now)
                                             edits.set(false);
                                     });
    if (!edits.get())
        return std::move(shown).on_command(provider::Button::a, strings->text("akira/common/edit"), [edits, kept, held = value] {
            kept.set(held.get());
            edits.set(true);
        });
    return std::move(shown)
        .background(theme::ColourValue(theme::ColourRole::accent).opacity(tint), shape)
        .on_move_command(
            [held = value, step = nudge](composition::MoveCommandDirection direction) { held.set(step(held.get(), direction)); },
            composition::Axis::horizontal)
        .on_command(provider::Button::a, strings->text("akira/common/ok"), [edits] { edits.set(false); })
        .on_exit_command(strings->text("akira/common/cancel"), [edits, kept, held = value] {
            held.set(kept.get());
            edits.set(false);
        });
}

}
