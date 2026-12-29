#pragma once

#include <string>

#include <arisa/composition/binding.hpp>
#include <arisa/composition/component.hpp>
#include <arisa/composition/context.hpp>
#include <arisa/composition/element.hpp>
#include <arisa/controls/closed_range.hpp>

#include "app/strings.hpp"

namespace akira::settings::ui {

/// A slider the pad only moves once A has been pressed on it, see PadEdit.
class PadSlider final : public ::arisa::composition::Component {
public:
    static constexpr float inset = 4.0F;
    static constexpr float tint = 0.30F;

    PadSlider(::arisa::composition::Binding<double> value, ::arisa::controls::ClosedRange<double> range, double step,
        std::string label, const app::Strings& strings);

    /// Never the same: a binding cannot be compared, and keeping the old one would draw and edit a stale value.
    bool operator==(const PadSlider&) const { return false; }

    auto body(::arisa::composition::Context& context) const -> ::arisa::composition::Element override;

private:
    ::arisa::composition::Binding<double> value;
    ::arisa::controls::ClosedRange<double> range;
    double step;
    std::string label;
    const app::Strings* strings;
};

}
