#include "network/ui/tunnel_section.hpp"

#include <arisa/components/button.hpp>
#include <arisa/components/button_style.hpp>
#include <arisa/components/image.hpp>
#include <arisa/components/labeled_content.hpp>
#include <arisa/components/text.hpp>
#include <arisa/components/vstack.hpp>
#include <arisa/controls/progress_view.hpp>
#include <arisa/structure/section.hpp>
#include <arisa/theme/glass.hpp>
#include <arisa/theme/space.hpp>
#include <arisa/theme/typography.hpp>

#include <utility>
#include <vector>

#include "settings/ui/pad_choice.hpp"

namespace akira::network::ui {

namespace components = ::arisa::components;
namespace composition = ::arisa::composition;
namespace controls = ::arisa::controls;
namespace structure = ::arisa::structure;
namespace theme = ::arisa::theme;

TunnelSection::TunnelSection(TunnelControl& control, const app::Strings& strings)
    : control(&control)
    , strings(&strings)
{
}

auto TunnelSection::told(const TunnelControl::Status& status) -> std::pair<const char*, theme::ColourValue>
{
    switch (status.reach)
    {
        case Reach::Offline: return { "akira/network/wg_reach_offline", theme::ColourRole::red };
        case Reach::Looking: return { "akira/network/wg_reach_looking", theme::ColourRole::orange };
        case Reach::Home: return { "akira/network/wg_reach_home", theme::ColourRole::green };
        case Reach::Unreachable: return { "akira/network/wg_reach_unreachable", theme::ColourRole::red };
        case Reach::Unmanaged:
        case Reach::Opening:
        case Reach::Away: break;
    }
    if (status.connecting)
        return { "akira/network/wg_connecting", theme::ColourRole::orange };
    if (status.connected)
        return { "akira/network/wg_connected", theme::ColourRole::green };
    return { "akira/network/wg_disconnected", theme::ColourRole::red };
}

auto TunnelSection::button(const char* label, const char* symbol, const char* key, std::function<void()> pressed) const
    -> composition::Element
{
    return components::Button(strings->text(label), components::Image::SystemName{ symbol }, std::move(pressed))
        .button_style(components::ButtonStyle::glass(theme::Glass::clear()))
        .id(composition::ElementKey{ key });
}

auto TunnelSection::modeChoice(bool automatic) const -> composition::Element
{
    return composition::Element(settings::ui::PadChoice(strings->text("akira/network/wg_mode"),
        { strings->text("akira/network/wg_mode_automatic"), strings->text("akira/network/wg_mode_manual") },
        composition::Binding<int>([automatic] { return automatic ? 0 : 1; },
            [control = control](int index) { control->choose(index == 0 ? TunnelMode::Automatic : TunnelMode::Manual); }),
        *strings))
        .id(composition::ElementKey{ "tunnel.mode" });
}

auto TunnelSection::body(composition::Context& context) const -> composition::Element
{
    const TunnelControl::Status& status = context.read(control->view());
    std::vector<composition::Element> rows;
    if (!status.configured)
    {
        rows.push_back(components::Text(strings->text("akira/network/wg_no_config")).foreground_style(theme::ColourRole::orange));
        rows.push_back(components::Text(strings->text("akira/network/wg_config_path"))
                           .font(theme::Font::footnote)
                           .foreground_style(theme::ColourRole::secondary_label));
    }
    else
    {
        const bool automatic = status.mode == TunnelMode::Automatic;
        rows.push_back(components::VStack(components::VStackOptions{ .alignment = components::HorizontalAlignment::leading,
                                              .spacing = theme::Space{ 6.0F } },
            modeChoice(automatic),
            components::Text(strings->text(automatic ? "akira/network/wg_mode_automatic_desc" : "akira/network/wg_mode_manual_desc"))
                .font(theme::Font::footnote)
                .foreground_style(theme::ColourRole::secondary_label)));
        const auto [key, tone] = told(status);
        rows.push_back(components::LabeledContent(strings->text("akira/network/wg_status_label"),
            components::Text(strings->text(key)).foreground_style(tone))
                           .id(composition::ElementKey{ "tunnel.status" }));
        if (status.connected)
            rows.push_back(components::LabeledContent(strings->text("akira/network/wg_tunnel_ip_label"), status.address));
        if (!status.connected && !status.error.empty() && status.reach != Reach::Home && status.reach != Reach::Offline)
            rows.push_back(components::Text(strings->format("akira/network/wg_error", status.error))
                               .font(theme::Font::footnote)
                               .foreground_style(theme::ColourRole::red));
        if (automatic)
        {
            // Stays in place while it works, so the pad is never left without a button.
            const bool working = status.reach == Reach::Looking || status.reach == Reach::Opening;
            if (status.reach != Reach::Offline)
                rows.push_back(button("akira/network/wg_check_again", "refresh", "tunnel.check", [control = control] { control->retry(); })
                                   .opacity(working ? workingOpacity : 1.0F));
        }
        else if (status.connecting)
        {
            rows.push_back(controls::ProgressView());
            rows.push_back(button("akira/common/cancel", "close", "tunnel.cancel", [control = control] { control->disconnect(); }));
        }
        else if (status.connected)
            rows.push_back(button("akira/network/wg_disconnect", "logout", "tunnel.disconnect", [control = control] { control->disconnect(); }));
        else
            rows.push_back(button("akira/network/wg_connect", "lock", "tunnel.connect", [control = control] { control->connect(); }));
    }
    return structure::Section(
        structure::Section::Labels{ .header = components::Text(strings->text("akira/network/wireguard")) }, std::move(rows));
}

}
