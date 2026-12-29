#include "settings/ui/settings_screen.hpp"

#include <arisa/components/control_size.hpp>
#include <arisa/components/button.hpp>
#include <arisa/components/button_border_shape.hpp>
#include <arisa/components/button_role.hpp>
#include <arisa/components/button_style.hpp>
#include <arisa/components/environment.hpp>
#include <arisa/components/divider.hpp>
#include <arisa/components/group.hpp>
#include <arisa/components/hstack.hpp>
#include <arisa/components/image.hpp>
#include <arisa/components/scroll_view.hpp>
#include <arisa/components/spacer.hpp>
#include <arisa/components/text.hpp>
#include <arisa/components/vstack.hpp>
#include <arisa/composition/geometry_proxy.hpp>
#include <arisa/composition/binding.hpp>
#include <arisa/composition/content_shape_kinds.hpp>
#include <arisa/composition/namespace.hpp>
#include <arisa/composition/visibility.hpp>
#include <arisa/controls/toggle_style.hpp>
#include <arisa/presentation/alert.hpp>
#include <arisa/presentation/presentations.hpp>
#include <arisa/provider/input/buttons.hpp>
#include <arisa/structure/form.hpp>
#include <arisa/structure/form_style.hpp>
#include <arisa/theme/colour_value.hpp>
#include <arisa/theme/glass.hpp>
#include <arisa/theme/shape.hpp>
#include <arisa/theme/space.hpp>
#include <arisa/theme/typography.hpp>

#include <algorithm>
#include <type_traits>
#include <cstddef>
#include <utility>

#include "accounts/ui/account_section.hpp"
#include "app/arisa/about_page.hpp"
#include "app/arisa/build_info_page.hpp"
#include "app/arisa/touch_row.hpp"
#include "app/version.hpp"
#include "log/ui/log_browser.hpp"
#include "network/ui/nat_section.hpp"
#include "network/ui/holepunch_section.hpp"
#include "network/ui/network_section.hpp"
#include "network/ui/tunnel_section.hpp"
#include "play/ui/button_board_view.hpp"
#include "settings/developer_settings.hpp"
#include "settings/ui/config_page.hpp"
#include "settings/ui/benchmark_page.hpp"
#include "settings/ui/controls_section.hpp"
#include "settings/ui/debug_section.hpp"
#include "settings/ui/developer_section.hpp"
#include "settings/ui/discovery_log_page.hpp"
#include "settings/ui/entry_sheet.hpp"
#include "settings/ui/update_sheet.hpp"
#include "settings/ui/general_section.hpp"
#include "settings/ui/pad_page.hpp"
#include "settings/ui/picture_section.hpp"
#include "settings/ui/power_user_section.hpp"
#include "settings/ui/updates_section.hpp"

namespace akira::settings::ui {

namespace components = ::arisa::components;
namespace composition = ::arisa::composition;
namespace controls = ::arisa::controls;
namespace provider = ::arisa::provider;
namespace structure = ::arisa::structure;
namespace theme = ::arisa::theme;

SettingsScreen::SettingsScreen(Parts parts, const app::Strings& strings)
    : parts(parts)
    , strings(&strings)
{
}

auto SettingsScreen::pages(const SettingsModel& model) -> std::vector<Page>
{
    std::vector<Page> shown;
    if (model.features().accounts)
        shown.push_back(Page::Account);
    shown.insert(shown.end(), { Page::General, Page::Picture, Page::Controls });
    if (model.features().selfUpdate)
        shown.push_back(Page::Updates);
    shown.push_back(Page::Network);
    shown.push_back(Page::Debug);
    shown.push_back(Page::Config);
    if (model.parts().developer.powerUserMenuUnlocked())
    {
        shown.push_back(Page::PowerUser);
        shown.push_back(Page::Developer);
    }
    shown.push_back(Page::BuildInfo);
    shown.push_back(Page::About);
    return shown;
}

auto SettingsScreen::next(const std::vector<Page>& shown, Page current, int step) -> Page
{
    const auto found = std::ranges::find(shown, current);
    const int count = static_cast<int>(shown.size());
    const int at = found == shown.end() ? 0 : static_cast<int>(found - shown.begin());
    return shown[static_cast<std::size_t>(((at + step) % count + count) % count)];
}

auto SettingsScreen::title(Page shown) const -> std::string
{
    switch (shown)
    {
        case Page::Account: return strings->text("akira/settings/menu_account");
        case Page::BuildInfo: return strings->text("akira/settings/menu_build_info");
        case Page::About: return strings->text("akira/settings/menu_about");
        case Page::General: return strings->text("akira/settings/menu_general");
        case Page::Picture: return strings->text("akira/settings/menu_picture");
        case Page::Controls: return strings->text("akira/settings/menu_controls");
        case Page::Updates: return strings->text("akira/settings/menu_updates");
        case Page::Network: return strings->text("akira/settings/menu_network");
        case Page::Debug: return strings->text("akira/settings/menu_debug");
        case Page::Config: return strings->text("akira/settings/menu_config");
        case Page::PowerUser: return strings->text("akira/settings/menu_power_user");
        case Page::Developer: return strings->text("akira/settings/menu_developer");
    }
    return {};
}

auto SettingsScreen::symbol(Page shown) -> std::string
{
    switch (shown)
    {
        case Page::Account: return "account_circle";
        case Page::BuildInfo: return "memory";
        case Page::About: return "info";
        case Page::General: return "settings";
        case Page::Picture: return "tv";
        case Page::Controls: return "sports_esports";
        case Page::Updates: return "update";
        case Page::Network: return "wifi";
        case Page::Debug: return "report";
        case Page::Config: return "description";
        case Page::PowerUser: return "bolt";
        case Page::Developer: return "science";
    }
    return "circle";
}

auto SettingsScreen::content(Page shown) const -> composition::Element
{
    SettingsModel& model = *parts.model;
    const HelpCatalog& help = *parts.help;
    switch (shown)
    {
        case Page::Account:
            if (parts.accounts)
                return accounts::ui::AccountSection(*parts.accounts, help, *strings);
            break;
        case Page::BuildInfo: return app::arisa::BuildInfoPage(model.features().buildInfoFile, *strings);
        case Page::About:
        {
            static const std::vector<std::string> none;
            return app::arisa::AboutPage(*strings, parts.contributors ? *parts.contributors : none);
        }
        case Page::General: return GeneralSection(model, help, *strings);
        case Page::Picture: break;
        case Page::Controls: return ControlsSection(model, help, *strings);
        case Page::Updates: return UpdatesSection(model, help, *strings);
        case Page::Network:
            return structure::Form(network::ui::NetworkSection(model, help, *strings),
                network::ui::HolepunchSection(model, help, *strings),
                network::ui::NatSection(*parts.nat, help, *strings),
                network::ui::TunnelSection(*parts.tunnel, *strings))
                .on_appear([tunnel = parts.tunnel] { tunnel->refresh(); });
        case Page::Debug: return DebugSection(model, help, *strings);
        case Page::Config: return ConfigPage(model, *strings);
        case Page::PowerUser: return PowerUserSection(model, help, *strings);
        case Page::Developer: return DeveloperSection(model, help, *strings);
    }
    return PictureSection(*parts.picture, model, help, *strings);
}

auto SettingsScreen::fitted(float wanted, float limit) -> float
{
    return limit > 0.0F ? std::min(wanted, limit - (sideMargin * 2.0F)) : wanted;
}

auto SettingsScreen::detail(const SettingsModel::Status& status, float limit, const std::function<void()>& leave) const -> composition::Element
{
    SettingsModel* model = parts.model;
    std::string heading;
    composition::Element shown = components::Group();
    float width = contentWidth;
    switch (status.detail)
    {
        case SettingsModel::Detail::Mapping:
            heading = strings->text("akira/remap/title");
            shown = components::ScrollView(play::ui::ButtonBoardView(*parts.mapping, *strings, true));
            width = boardWidth;
            break;
        case SettingsModel::Detail::Pad:
            heading = status.pad < status.pads.size() ? status.pads[status.pad].label : std::string();
            shown = PadPage(*model, *parts.help, *strings);
            break;
        case SettingsModel::Detail::Logs:
            heading = strings->text("akira/settings/dev_logs");
            if (parts.logs)
                shown = composition::Element(log::ui::LogBrowser(*parts.logs, *strings))
                            .on_appear([logs = parts.logs] { logs->open(); });
            break;
        case SettingsModel::Detail::DiscoveryLog:
            heading = strings->text("akira/settings/discovery_log_viewer");
            shown = DiscoveryLogPage(*model, *strings);
            break;
        case SettingsModel::Detail::Benchmark:
            heading = strings->text("akira/benchmark/title");
            shown = BenchmarkPage(*model, *strings);
            break;
        case SettingsModel::Detail::None: break;
    }
    return components::VStack(components::VStackOptions{ .alignment = components::HorizontalAlignment::leading,
                                  .spacing = theme::Space{ 12.0F } },
        components::HStack(components::HStackOptions{ .spacing = theme::Space{ 10.0F } },
            components::Button([leave] { leave(); },
                components::Image(components::Image::SystemName{ "arrow_back" }).frame({ .width = 20.0F, .height = 20.0F }))
                .button_style(components::ButtonStyle::glass(theme::Glass::clear()))
                .button_border_shape(components::ButtonBorderShape::circle())
                .id(composition::ElementKey{ "settings.detail.back" }),
            components::Text(heading).font(theme::Font::title3).font_weight(theme::Font::Weight::semibold)),
        std::move(shown)
            .frame({ .max_width = composition::infinity, .max_height = composition::infinity,
                .alignment = composition::Alignment::top_leading }))
        .frame({ .width = fitted(width, limit), .max_height = composition::infinity })
        .on_exit_command(strings->text("akira/common/back"), [leave] { leave(); })
        .id(composition::ElementKey{ "settings.detail" });
}

auto SettingsScreen::presented(composition::Element screen, const SettingsModel::Status& status) const
    -> composition::Element
{
    SettingsModel* model = parts.model;
    const SettingsModel::Entry asked = status.entry;
    composition::Binding<bool> entering([model] { return model->view().get().entry != SettingsModel::Entry::None; },
        [model](bool open) {
            if (!open)
                model->dismissEntry();
        });
    composition::Binding<bool> rejected([model] { return model->view().get().rejected != SettingsModel::Entry::None; },
        [model](bool open) {
            if (!open)
                model->dismissRejection();
        });
    composition::Binding<bool> updating([model] { return model->view().get().offered || model->view().get().install.has_value(); },
        [model](bool open) {
            if (open)
                return;
            if (model->view().get().install)
                model->dismissInstall();
            else
                model->dismissOffer();
        });
    const std::string rejection = strings->text(EntrySheet::rejectionKey(status.rejected));
    return std::move(screen)
        .sheet(std::move(entering),
            [model, asked, words = strings] {
                return composition::Element(EntrySheet(asked, *model, *words))
                    .presentation_sizing(composition::PresentationSizing::fitted);
            })
        .alert(rejection, std::move(rejected),
            [model, ok = strings->text("akira/common/ok")] {
                return components::Button(ok, components::ButtonRole::cancel, [model] { model->dismissRejection(); });
            })
        .sheet(std::move(updating),
            [model, update = status.update.value_or(Maintenance::UpdateCheck{}), install = status.install, words = strings] {
                return composition::Element(UpdateSheet(update, install, *model, *words))
                    .presentation_sizing(composition::PresentationSizing::fitted)
                    .interactive_dismiss_disabled();
            });
}

auto SettingsScreen::menu(const std::vector<Page>& shown, const composition::StateHandle<Page>& chosen,
    const composition::FocusBinding<Page>& focus) const -> composition::Element
{
    SettingsModel* model = parts.model;
    std::vector<composition::Element> rows;
    for (const Page entry : shown)
    {
        const bool selected = entry == chosen.get();
        rows.push_back(components::Button(
            [model, chosen, focus, entry] {
                model->close();
                chosen.set(entry);
                focus.set(entry);
            },
            components::HStack(components::HStackOptions{ .alignment = components::VerticalAlignment::center,
                                   .spacing = theme::Space{ 10.0F } },
                components::Image(components::Image::SystemName{ symbol(entry) })
                    .font(theme::Font::system(menuIconSize, theme::Font::Weight::medium))
                    .foreground_style(selected ? theme::ColourRole::accent : theme::ColourRole::secondary_label)
                    .frame({ .width = menuIconColumn, .height = menuIconColumn }),
                components::Text(title(entry))
                    .font(theme::Font::body)
                    .font_weight(selected ? theme::Font::Weight::semibold : theme::Font::Weight::regular)
                    .foreground_style(selected ? theme::ColourRole::label : theme::ColourRole::secondary_label)
                    .line_limit(1))
                .padding(theme::Insets::symmetric(theme::Space{ 10.0F }, theme::Space{ 0.0F }))
                .frame({ .max_width = composition::infinity, .min_height = menuRowHeight,
                    .alignment = composition::Alignment::leading })
                .background(theme::ColourValue(theme::ColourRole::accent).opacity(selected ? menuSelectedOpacity : 0.0F),
                    theme::Shape::rounded(menuRowRadius)))
                           .button_style(components::ButtonStyle::plain())
                           .content_shape(composition::ContentShapeKinds::interaction | composition::ContentShapeKinds::focus_effect,
                               theme::Shape::rounded(menuRowRadius))
                           .focused(focus, entry)
                           .id(composition::ElementKey{ menuKey(entry) }));
    }
    return components::ScrollView(components::VStack(components::VStackOptions{ .alignment = components::HorizontalAlignment::leading,
                                                         .spacing = theme::Space{ 2.0F } },
        std::move(rows))
                                      .padding(theme::Insets::symmetric(theme::Space{ 10.0F }, theme::Space{ 8.0F })))
        .frame({ .width = menuWidth, .max_height = composition::infinity })
        .focus_section()
        .default_focus(focus, chosen.get())
        .on_change(focus.get(),
            [model, chosen](const std::optional<Page>&, const std::optional<Page>& now) {
                if (!now || *now == chosen.get())
                    return;
                model->close();
                chosen.set(*now);
            })
        .id(composition::ElementKey{ "settings.pages" });
}

auto SettingsScreen::menuKey(Page shown) -> std::string
{
    return "settings.page." + symbol(shown);
}

auto SettingsScreen::body(composition::Context& context) const -> composition::Element
{
    const SettingsModel::Status& status = context.read(parts.model->view());
    const std::vector<Page> shown = pages(*parts.model);
    const auto chosen = context.state(page);
    const auto focus = context.state(menuFocus);
    const Page current = std::ranges::contains(shown, chosen.get()) ? chosen.get() : Page::About;
    const auto measured = context.state(available);
    composition::Element body = status.detail == SettingsModel::Detail::None
        ? content(current)
              .frame({ .width = fitted(contentWidth, measured.get()), .max_height = composition::infinity })
              .on_exit_command(strings->text("akira/common/back"), [focus, current] { focus.set(current); })
        : detail(status, measured.get(), [model = parts.model, focus, current] {
              model->close();
              focus.set(current);
          });
    SettingsModel* model = parts.model;
    const auto turn = [chosen, focus, shown, current, model](int step) {
        const Page target = next(shown, current, step);
        model->close();
        chosen.set(target);
        focus.set(target);
    };
    std::vector<composition::Element> columns;
    if (status.detail == SettingsModel::Detail::None)
    {
        columns.push_back(menu(shown, chosen, focus));
        columns.push_back(components::Divider());
    }
    columns.push_back(std::move(body)
                .form_style(structure::FormStyle::cards())
                .default_min_list_row_height(app::arisa::touchRow)
                .toggle_style(controls::ToggleStyle::automatic())
                .scroll_content_background(composition::Visibility::hidden)
                .padding(theme::Edge::top, theme::Space{ 6.0F })
                .frame({ .max_width = composition::infinity, .max_height = composition::infinity,
                    .alignment = composition::Alignment::top })
                .focus_section()
                .on_geometry_change(
                    std::type_identity<float>{}, [](const composition::GeometryProxy& proxy) { return proxy.size().width; },
                    [measured](const float& width) { measured.set(width); })
                .id(composition::ElementKey{ "settings.content" }));
    composition::Element screen =
        components::HStack(components::HStackOptions{ .alignment = components::VerticalAlignment::top,
                               .spacing = theme::space::none },
            std::move(columns))
            .frame({ .max_width = composition::infinity, .max_height = composition::infinity,
                .alignment = composition::Alignment::top })
            .on_command(provider::Button::l, strings->text("akira/settings/previous_page"), [turn] { turn(-1); })
            .on_command(provider::Button::r, strings->text("akira/settings/next_page"), [turn] { turn(1); });
    return presented(std::move(screen), status);
}

}
