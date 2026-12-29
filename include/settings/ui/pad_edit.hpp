#pragma once

#include <functional>

#include <arisa/composition/binding.hpp>
#include <arisa/composition/component.hpp>
#include <arisa/composition/context.hpp>
#include <arisa/composition/element.hpp>
#include <arisa/composition/focus_state.hpp>
#include <arisa/composition/move_command_direction.hpp>
#include <arisa/composition/state_key.hpp>
#include <arisa/theme/shape.hpp>

#include "app/strings.hpp"

namespace akira::settings::ui {

/// A control that left and right only change once A has been pressed on it.
///
/// Until then the directions move the focus past it, so crossing a page or
/// going back never changes a value. A keeps the new value, B puts the old one
/// back, and moving the focus away keeps it. A finger works it as before.
class PadEdit final : public ::arisa::composition::Component {
public:
    using Control = std::function<::arisa::composition::Element()>;
    using Nudge = std::function<double(double, ::arisa::composition::MoveCommandDirection)>;

    static constexpr ::arisa::composition::StateKey<bool> editing{ "pad-edit.editing", false };
    static constexpr ::arisa::composition::StateKey<double> before{ "pad-edit.before", 0.0 };
    static constexpr ::arisa::composition::FocusState<bool> focus{ "pad-edit.focus" };

    PadEdit(Control control, ::arisa::composition::Binding<double> value, Nudge nudge, ::arisa::theme::Shape shape,
        float tint, const app::Strings& strings);

    /// Never the same: a binding cannot be compared, and keeping the old one would draw and edit a stale value.
    bool operator==(const PadEdit&) const { return false; }

    auto body(::arisa::composition::Context& context) const -> ::arisa::composition::Element override;

private:
    Control control;
    ::arisa::composition::Binding<double> value;
    Nudge nudge;
    ::arisa::theme::Shape shape;
    float tint;
    const app::Strings* strings;
};

}
