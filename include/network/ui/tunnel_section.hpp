#pragma once

#include <functional>
#include <utility>

#include <arisa/composition/component.hpp>
#include <arisa/composition/context.hpp>
#include <arisa/composition/element.hpp>
#include <arisa/theme/colour_value.hpp>

#include "app/strings.hpp"
#include "network/ui/tunnel_control.hpp"

namespace akira::network::ui {

class TunnelSection final : public ::arisa::composition::Component {
public:
    static constexpr bool is_section = true;

    TunnelSection(TunnelControl& control, const app::Strings& strings);

    bool operator==(const TunnelSection& other) const = default;

    auto body(::arisa::composition::Context& context) const -> ::arisa::composition::Element override;

private:
    static constexpr float workingOpacity = 0.45F;

    static auto told(const TunnelControl::Status& status) -> std::pair<const char*, ::arisa::theme::ColourValue>;
    auto button(const char* label, const char* symbol, const char* key, std::function<void()> pressed) const
        -> ::arisa::composition::Element;
    auto modeChoice(bool automatic) const -> ::arisa::composition::Element;

    TunnelControl* control;
    const app::Strings* strings;
};

}
