#pragma once

#include <string>

#include <arisa/composition/binding.hpp>
#include <arisa/composition/component.hpp>
#include <arisa/composition/context.hpp>
#include <arisa/composition/element.hpp>
#include <arisa/composition/focus_state.hpp>
#include <arisa/composition/state_key.hpp>
#include <arisa/controls/closed_range.hpp>

#include "app/strings.hpp"

namespace akira::settings::ui {

/// A slider the pad only moves once A has been pressed on it.
///
/// Until then the directions move the focus past it, so crossing a page or
/// going back never changes a value. A keeps the new value, B puts the old one
/// back, and moving the focus away keeps it. A finger drags it as before.
class PadSlider final : public ::arisa::composition::Component {
public:
    static constexpr ::arisa::composition::StateKey<bool> editing{ "pad-slider.editing", false };
    static constexpr ::arisa::composition::StateKey<double> before{ "pad-slider.before", 0.0 };
    static constexpr ::arisa::composition::FocusState<bool> focus{ "pad-slider.focus" };
    static constexpr float ringWidth = 3.0F;
    static constexpr float tint = 0.30F;
    static constexpr float inset = 4.0F;

    PadSlider(::arisa::composition::Binding<double> value, ::arisa::controls::ClosedRange<double> range, double step,
        std::string label, const app::Strings& strings);

    auto body(::arisa::composition::Context& context) const -> ::arisa::composition::Element override;

private:
    ::arisa::composition::Binding<double> value;
    ::arisa::controls::ClosedRange<double> range;
    double step;
    std::string label;
    const app::Strings* strings;
};

}
