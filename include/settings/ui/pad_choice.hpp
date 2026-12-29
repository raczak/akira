#pragma once

#include <string>
#include <vector>

#include <arisa/composition/binding.hpp>
#include <arisa/composition/component.hpp>
#include <arisa/composition/context.hpp>
#include <arisa/composition/element.hpp>

#include "app/strings.hpp"

namespace akira::settings::ui {

/// Options side by side, by position, that the pad only changes once A has been pressed, see PadEdit.
///
/// For a setting. A row of tabs, which only changes what is shown, stays a plain picker.
class PadChoice final : public ::arisa::composition::Component {
public:
    static constexpr float inset = 4.0F;
    static constexpr float tint = 0.85F;
    static constexpr float cornerRadius = 12.0F;

    PadChoice(std::string title, std::vector<std::string> labels, ::arisa::composition::Binding<int> chosen,
        const app::Strings& strings);

    /// Never the same: a binding cannot be compared, and keeping the old one would draw and edit a stale value.
    bool operator==(const PadChoice&) const { return false; }

    auto body(::arisa::composition::Context& context) const -> ::arisa::composition::Element override;

private:
    std::string title;
    std::vector<std::string> labels;
    ::arisa::composition::Binding<int> chosen;
    const app::Strings* strings;
};

}
