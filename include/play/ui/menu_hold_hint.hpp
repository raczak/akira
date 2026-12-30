#pragma once

#include <arisa/composition/component.hpp>
#include <arisa/composition/context.hpp>
#include <arisa/composition/element.hpp>
#include <arisa/composition/observable.hpp>

#include "app/strings.hpp"

namespace akira::play::ui {

/// Tells the player that holding on opens the menu, and how much longer.
class MenuHoldHint final : public ::arisa::composition::Component {
public:
    using Progress = ::arisa::composition::Observable<float>;

    static constexpr float width = 300.0F;
    static constexpr float top = 28.0F;
    static constexpr float scrimOpacity = 0.86F;

    MenuHoldHint(const Progress& progress, const app::Strings& strings);

    bool operator==(const MenuHoldHint& other) const = default;

    auto body(::arisa::composition::Context& context) const -> ::arisa::composition::Element override;

private:
    const Progress* progress;
    const app::Strings* strings;
};

}
