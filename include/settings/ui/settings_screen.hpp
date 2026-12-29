#pragma once

#include <functional>
#include <string>
#include <vector>

#include <arisa/composition/component.hpp>
#include <arisa/composition/context.hpp>
#include <arisa/composition/element.hpp>
#include <arisa/composition/focus_binding.hpp>
#include <arisa/composition/focus_state.hpp>
#include <arisa/composition/state_key.hpp>

#include "accounts/ui/account_model.hpp"
#include "app/strings.hpp"
#include "log/ui/log_shelf.hpp"
#include "network/ui/nat_check.hpp"
#include "network/ui/tunnel_control.hpp"
#include "play/ui/mapping.hpp"
#include "settings/help_catalog.hpp"
#include "settings/ui/picture_options.hpp"
#include "settings/ui/settings_model.hpp"

namespace akira::settings::ui {

class SettingsScreen final : public ::arisa::composition::Component {
public:
    enum class Page { Account, General, Picture, Controls, Updates, Network, Debug, Config, PowerUser, Developer, BuildInfo, About };

    struct Parts {
        PictureOptions* picture = nullptr;
        SettingsModel* model = nullptr;
        play::ui::Mapping* mapping = nullptr;
        network::ui::NatCheck* nat = nullptr;
        network::ui::TunnelControl* tunnel = nullptr;
        const HelpCatalog* help = nullptr;
        accounts::ui::AccountModel* accounts = nullptr;
        log::ui::LogShelf* logs = nullptr;
        const std::vector<std::string>* contributors = nullptr;

        friend bool operator==(const Parts&, const Parts&) = default;
    };

    static constexpr float contentWidth = 760.0F;
    static constexpr float boardWidth = 800.0F;
    static constexpr float sideMargin = 16.0F;
    static constexpr float menuWidth = 196.0F;
    static constexpr float menuRowHeight = 42.0F;
    static constexpr float menuRowRadius = 11.0F;
    static constexpr float menuIconSize = 20.0F;
    static constexpr float menuIconColumn = 26.0F;
    static constexpr float menuSelectedOpacity = 0.22F;
    static constexpr ::arisa::composition::StateKey<float> available{ "settings-width", 0.0F };

    static constexpr ::arisa::composition::StateKey<Page> page{ "settings-page", Page::General };
    static constexpr ::arisa::composition::FocusState<Page> menuFocus{ "settings.menu.focus" };

    SettingsScreen(Parts parts, const app::Strings& strings);

    bool operator==(const SettingsScreen& other) const = default;

    auto body(::arisa::composition::Context& context) const -> ::arisa::composition::Element override;

    static auto pages(const SettingsModel& model) -> std::vector<Page>;
    static auto next(const std::vector<Page>& shown, Page current, int step) -> Page;
    static auto menuKey(Page shown) -> std::string;

private:
    auto content(Page shown) const -> ::arisa::composition::Element;
    auto detail(const SettingsModel::Status& status, float limit, const std::function<void()>& leave) const
        -> ::arisa::composition::Element;
    static auto fitted(float wanted, float limit) -> float;
    auto presented(::arisa::composition::Element screen, const SettingsModel::Status& status) const
        -> ::arisa::composition::Element;
    auto menu(const std::vector<Page>& shown, const ::arisa::composition::StateHandle<Page>& chosen,
        const ::arisa::composition::FocusBinding<Page>& focus) const -> ::arisa::composition::Element;
    auto title(Page shown) const -> std::string;
    static auto symbol(Page shown) -> std::string;

    Parts parts;
    const app::Strings* strings;
};

}
