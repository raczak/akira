#include "play/ui/stream_dock.hpp"
#include "settings/ui/pad_choice.hpp"
#include "settings/ui/pad_slider.hpp"
#include "settings/ui/automatic_words.hpp"
#include "settings/ui/picture_words.hpp"

#include <arisa/async/awaitables.hpp>
#include <arisa/components/button.hpp>
#include <arisa/components/button_border_shape.hpp>
#include <arisa/components/button_role.hpp>
#include <arisa/components/button_sizing.hpp>
#include <arisa/components/button_style.hpp>
#include <arisa/components/control_size.hpp>
#include <arisa/components/environment.hpp>
#include <arisa/components/glass_panel.hpp>
#include <arisa/components/group.hpp>
#include <arisa/components/hint_bar.hpp>
#include <arisa/components/hstack.hpp>
#include <arisa/components/image.hpp>
#include <arisa/components/grid_item.hpp>
#include <arisa/components/lazy_vgrid.hpp>
#include <arisa/components/labeled_content.hpp>
#include <arisa/components/panel_radius.hpp>
#include <arisa/components/scroll_view.hpp>
#include <arisa/components/shape_view.hpp>
#include <arisa/components/spacer.hpp>
#include <arisa/components/status/battery.hpp>
#include <arisa/components/status/clock.hpp>
#include <arisa/components/status/wireless.hpp>
#include <arisa/components/text.hpp>
#include <arisa/components/view_that_fits.hpp>
#include <arisa/components/vstack.hpp>
#include <arisa/components/zstack.hpp>
#include <arisa/composition/binding.hpp>
#include <arisa/composition/geometry_proxy.hpp>
#include <arisa/controls/picker.hpp>
#include <arisa/controls/picker_style.hpp>
#include <arisa/controls/slider.hpp>
#include <arisa/graphics/shape_style.hpp>
#include <arisa/controls/toggle.hpp>
#include <arisa/controls/toggle_style.hpp>
#include <arisa/structure/dock_bar.hpp>
#include <arisa/theme/colour_value.hpp>
#include <arisa/theme/glass.hpp>
#include <arisa/theme/shape.hpp>
#include <arisa/theme/space.hpp>
#include <arisa/theme/typography.hpp>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <format>
#include <type_traits>
#include <utility>
#include <ranges>
#include <vector>

#include "play/ui/button_board_view.hpp"
#include "play/ui/players_panel.hpp"
#include "util/text_format.hpp"

namespace akira::play::ui {

namespace async = ::arisa::async;
namespace components = ::arisa::components;
namespace composition = ::arisa::composition;
namespace controls = ::arisa::controls;
namespace graphics = ::arisa::graphics;
namespace provider = ::arisa::provider;
namespace structure = ::arisa::structure;
namespace theme = ::arisa::theme;

const composition::StateKey<DiagnosticsReport> StreamDock::sampled{ "stream-dock-stats", DiagnosticsReport{} };
const composition::StateKey<DiagnosticsAppearance> StreamDock::overlay{ "stream-dock-overlay", DiagnosticsAppearance{} };

const composition::StateKey<StreamDock::Room> StreamDock::measured{ "stream-dock-room", Room{} };

StreamDock::StreamDock(Session session, StreamCommands& commands, settings::ui::ControlOptions& controlOptions,
    Mapping& mapping, Couch* couch, const app::Strings& strings)
    : StreamDock(std::move(session), commands, controlOptions, nullptr, nullptr, mapping, couch, strings)
{
}

StreamDock::StreamDock(Session session, StreamCommands& commands, settings::ui::ControlOptions& controlOptions,
    settings::ui::PictureOptions* picture, settings::ui::SoundOptions* sound, Mapping& mapping, Couch* couch,
    const app::Strings& strings)
    : session(std::move(session))
    , commands(&commands)
    , controlOptions(&controlOptions)
    , picture(picture)
    , sound(sound)
    , mapping(&mapping)
    , couch(couch)
    , strings(&strings)
{
}

auto StreamDock::panels() const -> std::vector<Panel>
{
    std::vector<Panel> shown;
    if (std::ranges::contains(session.controls, StreamControls::Control::Power))
        shown.push_back(Panel::Session);
    if (picture && session.profile)
        shown.push_back(Panel::Stream);
    if (picture && AKIRA_PLATFORM_OUNCE)
        shown.push_back(Panel::Colour);
    if (sound)
        shown.push_back(Panel::Sound);
    if (std::ranges::contains(session.controls, StreamControls::Control::Stats))
        shown.push_back(Panel::Statistics);
    if (std::ranges::contains(session.controls, StreamControls::Control::Pad)
        || std::ranges::contains(session.controls, StreamControls::Control::Motion))
        shown.push_back(Panel::Controls);
    if (couch && session.players && std::ranges::contains(session.controls, StreamControls::Control::Players))
        shown.push_back(Panel::Players);
    return shown;
}

auto StreamDock::panelFor(StreamControls::Control control) -> Panel
{
    switch (control)
    {
        case StreamControls::Control::Stats: return Panel::Statistics;
        case StreamControls::Control::Pad:
        case StreamControls::Control::Motion: return Panel::Controls;
        case StreamControls::Control::Players: return Panel::Players;
        case StreamControls::Control::Power: break;
    }
    return Panel::Session;
}

auto StreamDock::opening(const std::vector<Panel>& shown) const -> int
{
    const Panel wanted = session.opening ? panelFor(*session.opening) : Panel::Session;
    const auto found = std::ranges::find(shown, wanted);
    return found == shown.end() ? 0 : static_cast<int>(found - shown.begin());
}

auto StreamDock::body(composition::Context& context) const -> composition::Element
{
    const std::vector<Panel> shown = panels();
    const auto chosen = context.state(selected, opening(shown));
    const auto stats = context.state(sampled, commands->diagnostics());
    const auto mode = context.state(overlay, session.diagnostics);
    const auto chosenTopic = context.state(topic);
    const auto board = context.state(mappingShown);
    const settings::ui::ControlOptions::Values& pad = context.read(controlOptions->view());
    std::optional<settings::ui::PictureOptions::Values> look;
    if (picture)
        look = context.read(picture->view());
    std::optional<settings::ui::SoundOptions::Values> heard;
    if (sound)
        heard = context.read(sound->view());
    const Panel current = shown.empty()
        ? Panel::Session
        : shown[static_cast<std::size_t>(std::clamp(chosen.get(), 0, static_cast<int>(shown.size()) - 1))];
    auto resume = [commands = commands, board] {
        if (board.get())
            board.set(false);
        else
            commands->resume();
    };
    const auto screen = context.state(measured);
    const auto measuring = [screen](composition::Element whole) {
        return std::move(whole)
            .frame({ .max_width = composition::infinity, .max_height = composition::infinity, .alignment = composition::Alignment::bottom })
            .on_geometry_change(
                std::type_identity<Room>{},
                [](const composition::GeometryProxy& proxy) { return Room{ .width = proxy.size().width, .height = proxy.size().height }; },
                [screen](const Room& room) { screen.set(room); });
    };
    const bool known = screen.get().height > 0.0F;
    const bool hints = !known || screen.get().height >= hintsFrom;
    const Room room{ .width = known ? std::min(panelWidth, screen.get().width - margin) : panelWidth,
        .height = known ? screen.get().height - chrome + (hints ? 0.0F : hintsHeight) : diagnosticsHeight + 2.0F * panelPadding };
    if (board.get())
        return measuring(components::VStack(components::VStackOptions{ .spacing = theme::Space{ dockGap } }, mappingPanel(board, room))
                .padding(theme::Edge::bottom, theme::Space{ dockBottom })
                .on_exit_command(strings->text("akira/common/back"), resume)
                .id(composition::ElementKey{ "stream-dock" }));
    std::vector<composition::Element> rows;
    const auto turn = [chosen, count = static_cast<int>(shown.size())](int step) {
        if (count > 0)
            chosen.set((std::clamp(chosen.get(), 0, count - 1) + step + count) % count);
    };
    const composition::FocusBinding<bool> resting = context.state(continuing);
    rows.push_back(panel(current, stats.get(), mode, chosenTopic, pad, board, look, heard, resting, room));
    rows.push_back(dock(chosen, shown));
    if (hints)
        rows.push_back(composition::Element(components::HintBar())
                           .foreground_style(theme::ColourRole::secondary_label)
                           .id(composition::ElementKey{ "stream-dock.hints" }));
    composition::Element menu =
        components::VStack(components::VStackOptions{ .spacing = theme::Space{ dockGap } }, std::move(rows))
            .padding(theme::Edge::bottom, theme::Space{ dockBottom })
            .default_focus(resting, true)
            .on_command(provider::Button::l, strings->text("akira/stream_menu/previous_tab"), [turn] { turn(-1); })
            .on_command(provider::Button::r, strings->text("akira/stream_menu/next_tab"), [turn] { turn(1); })
            .on_exit_command(strings->text("akira/stream_menu/hint_resume"), resume)
            .task([stats, commands = commands] { return refresh(stats, commands); })
            .id(composition::ElementKey{ "stream-dock" });
    return measuring(components::ZStack(components::ZStackOptions{ .alignment = composition::Alignment::bottom },
        composition::Element(components::ShapeView(theme::Shape::rectangle())
                .fill(theme::ColourValue(theme::Colour::hex(0x000000)).opacity(dimming)))
            .frame({ .max_width = composition::infinity, .max_height = composition::infinity })
            .on_tap_gesture(resume)
            .accessibility_hidden(true)
            .id(composition::ElementKey{ "stream-dock.outside" }),
        std::move(menu)));
}

auto StreamDock::refresh(composition::StateHandle<DiagnosticsReport> stats, StreamCommands* commands) -> async::Task<void>
{
    while (true)
    {
        stats.set(commands->diagnostics());
        co_await async::sleep(std::chrono::seconds{ 1 });
    }
}

auto StreamDock::dock(composition::StateHandle<int> chosen, const std::vector<Panel>& shown) const -> composition::Element
{
    std::vector<structure::DockBar::Item> items;
    for (const Panel each : shown)
        items.push_back(structure::DockBar::Item{ .title = title(each), .system_image = symbol(each) });
    std::vector<structure::DockBar::Action> trailing;
    trailing.push_back(structure::DockBar::Action{ .title = strings->text("akira/stream_menu/hint_resume"),
        .system_image = "play_arrow",
        .perform = [commands = commands] { commands->resume(); } });
    composition::Binding<std::size_t> selection([chosen] { return static_cast<std::size_t>(std::max(chosen.get(), 0)); },
        [chosen](std::size_t index) { chosen.set(static_cast<int>(index)); });
    return composition::Element(structure::DockBar(std::move(selection), std::move(items), std::move(trailing)))
        .background(theme::ColourValue(theme::ColourRole::window_background).opacity(scrimOpacity), theme::Shape::capsule())
        .id(composition::ElementKey{ "stream-dock.tabs" });
}

auto StreamDock::mappingPanel(composition::StateHandle<bool> board, Room room) const -> composition::Element
{
    return components::VStack(components::VStackOptions{ .alignment = components::HorizontalAlignment::leading,
                                  .spacing = theme::Space{ panelSpacing } },
        components::HStack(components::HStackOptions{ .spacing = theme::space::sm },
            components::Button([board] { board.set(false); },
                components::Image(components::Image::SystemName{ "arrow_back" }).frame({ .width = 20.0F, .height = 20.0F }))
                .button_style(components::ButtonStyle::glass(theme::Glass::clear()))
                .id(composition::ElementKey{ "stream-dock.mapping-back" }),
            components::Text(strings->text("akira/remap/title")).font(theme::Font::title2).font_weight(theme::Font::Weight::semibold)),
        components::ScrollView(ButtonBoardView(*mapping, *strings, false)).frame({ .max_height = std::min(mappingHeight, room.height) }))
        .padding(theme::Space{ panelPadding })
        .frame({ .width = room.width, .alignment = composition::Alignment::leading })
        .background(theme::ColourValue(theme::ColourRole::window_background).opacity(scrimOpacity),
            components::GlassPanel::shape(components::PanelRadius::large))
        .glass_panel(components::PanelRadius::large)
        .id(composition::ElementKey{ "stream-dock.mapping" });
}

auto StreamDock::panel(Panel shown, const DiagnosticsReport& report, composition::StateHandle<DiagnosticsAppearance> look,
    composition::StateHandle<int> chosenTopic, const settings::ui::ControlOptions::Values& pad,
    composition::StateHandle<bool> board, const std::optional<settings::ui::PictureOptions::Values>& values,
    const std::optional<settings::ui::SoundOptions::Values>& heard, composition::FocusBinding<bool> resting, Room room) const
    -> composition::Element
{
    const float tallest = room.height - 2.0F * panelPadding;
    const auto build = [&](bool scrolls) -> composition::Element {
        if (shown == Panel::Controls)
            return controlsPanel(pad, board);
        if (shown == Panel::Players && couch)
            return PlayersPanel(*couch, *strings);
        if (shown == Panel::Stream && values)
            return streamPanel(*values);
        if (shown == Panel::Colour && values)
            return colourPanel(values->colour);
        if (shown == Panel::Sound && heard)
            return soundPanel(heard->volume);
        return powerPanel(report, resting, room.width - (scrolls ? 2.0F * ringMargin : 0.0F));
    };
    // A scrolling panel clips at its edge, so the focus ring needs its own margin there.
    const auto fitted = [&](float inset) {
        return build(inset > 0.0F)
            .frame({ .width = room.width - 2.0F * (panelPadding + inset), .alignment = composition::Alignment::leading })
            .padding(theme::Space{ inset });
    };
    composition::Element content = shown == Panel::Statistics
        ? statsPanel(report, look, chosenTopic, std::min(diagnosticsHeight, tallest))
        : composition::Element(components::ViewThatFits(composition::Axes::vertical, fitted(0.0F), components::ScrollView(fitted(ringMargin))))
              .frame({ .max_height = tallest });
    return std::move(content)
        .padding(theme::Space{ panelPadding })
        .frame({ .width = room.width, .alignment = composition::Alignment::leading })
        .background(theme::ColourValue(theme::ColourRole::window_background).opacity(scrimOpacity),
            components::GlassPanel::shape(components::PanelRadius::large))
        .glass_panel(components::PanelRadius::large)
        .id(composition::ElementKey{ "stream-dock.panel" });
}

auto StreamDock::sessionHeader(const DiagnosticsReport& report) const -> composition::Element
{
    const auto quality = [this, tone = report.overallTone()]() -> std::optional<std::pair<std::string, theme::ColourRole>> {
        switch (tone)
        {
            case DiagnosticsReport::Tone::Good:
                return std::pair(strings->text("akira/stream_menu/link_good"), theme::ColourRole::green);
            case DiagnosticsReport::Tone::Warning:
                return std::pair(strings->text("akira/stream_menu/link_uneven"), theme::ColourRole::orange);
            case DiagnosticsReport::Tone::Bad:
                return std::pair(strings->text("akira/stream_menu/link_poor"), theme::ColourRole::red);
            case DiagnosticsReport::Tone::Neutral: break;
        }
        return std::nullopt;
    }();
    std::vector<composition::Element> facts;
    if (quality)
    {
        facts.push_back(components::ShapeView(theme::Shape::circle()).fill(quality->second).frame({ .width = 9.0F, .height = 9.0F }));
        facts.push_back(components::Text(quality->first).line_limit(1));
        facts.push_back(components::Text("\xc2\xb7"));
    }
    facts.push_back(components::Text(strings->format("akira/stream_menu/playing_for", report.uptime()))
                        .font(theme::Font::callout.monospaced_digit())
                        .line_limit(1));
    return components::HStack(components::HStackOptions{ .spacing = theme::space::md },
        components::VStack(components::VStackOptions{ .alignment = components::HorizontalAlignment::leading,
                               .spacing = theme::Space{ 4.0F } },
            components::Text(session.console).font(theme::Font::title2).font_weight(theme::Font::Weight::semibold).line_limit(1),
            components::HStack(components::HStackOptions{ .spacing = theme::space::sm }, std::move(facts))
                .font(theme::Font::callout)
                .foreground_style(theme::ColourRole::secondary_label)),
        components::Spacer(),
        components::HStack(components::HStackOptions{ .spacing = theme::space::md },
            components::status::Wireless(theme::Font::callout),
            components::status::Battery(theme::Font::callout.monospaced_digit(), theme::Font::callout),
            components::status::Clock(theme::Font::callout.monospaced_digit()))
            .foreground_style(theme::ColourRole::secondary_label)
            .layout_priority(1.0))
        .id(composition::ElementKey{ "stream-dock.session" });
}

auto StreamDock::sessionChoice(const char* key, const char* image, std::string id, float width, std::function<void()> chosen) const
    -> composition::Element
{
    return components::Button(std::move(chosen),
        components::VStack(components::VStackOptions{ .spacing = theme::Space{ 10.0F } },
            components::Image(components::Image::SystemName{ image }).font(theme::Font::system(choiceIcon)),
            components::Text(strings->text(key))
                .font(theme::Font::subheadline)
                .font_weight(theme::Font::Weight::semibold)
                .multiline_text_alignment(composition::TextAlignment::center)
                .line_limit(2))
            .frame({ .width = width, .min_height = choiceHeight }))
        .button_style(components::ButtonStyle::glass(theme::Glass::clear()))
        .button_border_shape(components::ButtonBorderShape::rounded_rectangle(tileRadius * 1.5F))
        .button_sizing(components::ButtonSizing::flexible)
        .id(composition::ElementKey{ std::move(id) });
}

auto StreamDock::powerPanel(const DiagnosticsReport& report, composition::FocusBinding<bool> resting, float width) const -> composition::Element
{
    StreamCommands* sink = commands;
    const int count = 1 + (session.homeOffered ? 1 : 0) + (session.sleepOffered ? 1 : 0);
    const float each = (width - 2.0F * panelPadding - tileSpacing * static_cast<float>(count - 1)) / static_cast<float>(count)
        - choiceInset;
    std::vector<composition::Element> choices;
    if (session.homeOffered)
        choices.push_back(sessionChoice("akira/stream_menu/go_home", "home", "stream-dock.home", each, [sink] {
            sink->goHome();
            sink->resume();
        }));
    if (session.sleepOffered)
        choices.push_back(sessionChoice("akira/stream_menu/opt_disconnect_sleep", "dark_mode", "stream-dock.sleep", each,
            [sink] { sink->leave(true); }));
    choices.push_back(sessionChoice("akira/stream_menu/opt_disconnect", "logout", "stream-dock.disconnect", each,
        [sink] { sink->leave(false); }));
    const auto wide = [](const char* image, std::string label, std::string id, components::ButtonStyle style, std::function<void()> chosen) {
        return composition::Element(components::Button(std::move(chosen),
            components::HStack(components::HStackOptions{ .spacing = theme::space::sm },
                components::Image(components::Image::SystemName{ image }).font(theme::Font::system(choiceIcon)),
                components::Text(std::move(label)).font(theme::Font::title3).font_weight(theme::Font::Weight::semibold).line_limit(1))
                .frame({ .max_width = composition::infinity, .min_height = continueHeight })))
            .button_style(std::move(style))
            .button_border_shape(components::ButtonBorderShape::rounded_rectangle(tileRadius * 1.5F))
            .button_sizing(components::ButtonSizing::flexible)
            .id(composition::ElementKey{ std::move(id) });
    };
    composition::Element resume = wide("play_arrow", strings->text("akira/stream_menu/continue"), "stream-dock.continue",
        components::ButtonStyle::glass_prominent(), [sink] { sink->resume(); });
    std::vector<composition::Element> rows;
    rows.push_back(sessionHeader(report));
    if (session.lighter)
    {
        // Side by side: the panel has no height to spare for another row.
        composition::Element offer = wide("signal_cellular_alt",
            strings->format("akira/stream_menu/lighter", toString(session.lighter->resolution)), "stream-dock.lighter",
            components::ButtonStyle::glass(theme::Glass::clear()), [sink] { sink->lighten(); });
        (session.lighterFirst ? offer : resume) = std::move(session.lighterFirst ? offer : resume).focused(resting);
        rows.push_back(components::HStack(components::HStackOptions{ .spacing = theme::Space{ tileSpacing } }, std::move(resume), std::move(offer)));
    }
    else
        rows.push_back(std::move(resume).focused(resting));
    rows.push_back(components::HStack(components::HStackOptions{ .spacing = theme::Space{ tileSpacing } }, std::move(choices)));
    rows.push_back(components::Text(strings->text(session.lighter ? "akira/stream_menu/lighter_detail" : "akira/stream_menu/how_to_open"))
                       .font(theme::Font::footnote)
                       .foreground_style(theme::ColourRole::secondary_label)
                       .id(composition::ElementKey{ "stream-dock.how-to" }));
    return components::VStack(components::VStackOptions{ .alignment = components::HorizontalAlignment::leading,
                                  .spacing = theme::Space{ panelSpacing } },
        std::move(rows));
}

auto StreamDock::channelKey(ColourAdjustments::Channel channel) -> const char*
{
    switch (channel)
    {
        case ColourAdjustments::Channel::Brightness: return "akira/stream_menu/colour_brightness";
        case ColourAdjustments::Channel::Contrast: return "akira/stream_menu/colour_contrast";
        case ColourAdjustments::Channel::Saturation: return "akira/stream_menu/colour_saturation";
        case ColourAdjustments::Channel::Gamma: break;
    }
    return "akira/stream_menu/colour_gamma";
}

auto StreamDock::describe(ColourAdjustments::Channel channel, double value) -> std::string
{
    const auto points = static_cast<int>(std::lround(value * 100.0));
    switch (channel)
    {
        case ColourAdjustments::Channel::Brightness: return points > 0 ? akira::text::format("+{}", points) : akira::text::format("{}", points);
        case ColourAdjustments::Channel::Contrast:
        case ColourAdjustments::Channel::Saturation: return akira::text::format("{}%", points);
        case ColourAdjustments::Channel::Gamma: break;
    }
    return akira::text::format("{:.2f}", value);
}

auto StreamDock::colourRow(const ColourAdjustments& colour, ColourAdjustments::Channel channel) const -> composition::Element
{
    settings::ui::PictureOptions* edit = picture;
    StreamCommands* sink = commands;
    const ColourAdjustments::Range limits = ColourAdjustments::range(channel);
    const std::string title = strings->text(channelKey(channel));
    return components::VStack(
        components::VStackOptions{ .alignment = components::HorizontalAlignment::leading, .spacing = theme::Space{ sliderSpacing } },
        components::HStack(components::Text(title), components::Spacer(),
            components::Text(describe(channel, colour.value(channel))).font(theme::Font::body.monospaced_digit())),
        settings::ui::PadSlider(composition::Binding<double>([edit, channel] { return edit->view().get().colour.value(channel); },
                             [edit, sink, channel](double value) {
                                 const ColourAdjustments changed = edit->view().get().colour.with(channel, value);
                                 edit->setColour(changed);
                                 sink->tuneColour(changed);
                             }),
            controls::ClosedRange<double>{ .lower_bound = limits.lower, .upper_bound = limits.upper }, ColourAdjustments::step,
            title, *strings))
        .id(composition::ElementKey{ std::string("stream-dock.") + channelKey(channel) });
}

auto StreamDock::colourPanel(const ColourAdjustments& colour) const -> composition::Element
{
    settings::ui::PictureOptions* edit = picture;
    StreamCommands* sink = commands;
    std::vector<composition::Element> rows;
    rows.push_back(components::Text(strings->text("akira/stream_menu/panel_colour"))
                       .font(theme::Font::title2)
                       .font_weight(theme::Font::Weight::semibold));
    for (const ColourAdjustments::Channel channel : ColourAdjustments::channels)
        rows.push_back(colourRow(colour, channel));
    rows.push_back(components::Button(strings->text("akira/stream_menu/colour_reset"),
        components::Image::SystemName{ "restart_alt" },
        [edit, sink] {
            edit->setColour(ColourAdjustments());
            sink->tuneColour(ColourAdjustments());
        })
                       .font(theme::Font::headline)
                       .button_style(components::ButtonStyle::glass(theme::Glass::clear()))
                       .control_size(components::ControlSize::large)
                       .button_sizing(components::ButtonSizing::flexible)
                       .disabled(colour.isNeutral())
                       .id(composition::ElementKey{ "stream-dock.colour-reset" }));
    return components::VStack(components::VStackOptions{ .alignment = components::HorizontalAlignment::leading,
                                  .spacing = theme::Space{ colourSpacing } },
        std::move(rows));
}

auto StreamDock::soundPanel(Volume volume) const -> composition::Element
{
    settings::ui::SoundOptions* edit = sound;
    StreamCommands* sink = commands;
    const std::string title = strings->text("akira/stream_menu/sound_volume");
    return components::VStack(components::VStackOptions{ .alignment = components::HorizontalAlignment::leading,
                                  .spacing = theme::Space{ panelSpacing } },
        components::Text(strings->text("akira/stream_menu/panel_sound"))
            .font(theme::Font::title2)
            .font_weight(theme::Font::Weight::semibold),
        components::HStack(components::Text(title), components::Spacer(),
            components::Text(akira::text::format("{}%", std::lround(volume.level() * 100.0))).font(theme::Font::body.monospaced_digit())),
        composition::Element(settings::ui::PadSlider(composition::Binding<double>([edit] { return edit->view().get().volume.level(); },
                             [edit, sink](double value) {
                                 const Volume chosen(value);
                                 edit->setVolume(chosen);
                                 sink->tuneVolume(chosen);
                             }),
            controls::ClosedRange<double>{ .lower_bound = Volume::lowest, .upper_bound = Volume::highest }, Volume::step,
            title, *strings))
            .id(composition::ElementKey{ "stream-dock.volume" }));
}

auto StreamDock::explained(composition::Element row, std::string_view id) const -> composition::Element
{
    if (!session.help)
        return row;
    return std::move(row).help(session.help->title(id), session.help->body(id));
}

auto StreamDock::bitrateRow(StreamProfile profile, const PictureProfile& shown) const -> composition::Element
{
    settings::ui::PictureOptions* edit = picture;
    const settings::ui::PictureWords words(shown, *strings);
    composition::Element row = components::VStack(
        components::VStackOptions{ .alignment = components::HorizontalAlignment::leading, .spacing = theme::space::xs },
        components::HStack(components::Text(strings->text("akira/settings/bitrate_short")), components::Spacer(),
            components::Text(words.bitrate())
                .font(theme::Font::body.monospaced_digit())
                .foreground_style(theme::ColourRole::secondary_label)),
        settings::ui::PadSlider(composition::Binding<double>([edit, profile] { return static_cast<double>(edit->profile(profile).bitrate()); },
                             [edit, profile](double value) { edit->chooseBitrate(profile, static_cast<int>(std::lround(value))); }),
            controls::ClosedRange<double>{ .lower_bound = static_cast<double>(shown.minBitrate()),
                .upper_bound = static_cast<double>(shown.maxBitrate()) },
            static_cast<double>(PictureProfile::bitrateStep), strings->text("akira/settings/bitrate_short"), *strings));
    // No height to spare for the verdict here: it comes with the explanation.
    if (session.help)
        row = std::move(row).help(session.help->title("settings/pictureBitrate"),
            words.balanced() ? session.help->body("settings/pictureBitrate") : words.rate());
    return std::move(row).id(composition::ElementKey{ "stream-dock.bitrate" });
}

auto StreamDock::automaticSwitch() const -> composition::Element
{
    settings::ui::PictureOptions* edit = picture;
    // Told in the words below it: an explanation of its own would cover the very numbers it is about.
    return controls::Toggle(strings->text("akira/settings/auto_short"),
        composition::Binding<bool>([edit] { return edit->view().get().automatic; }, [edit](bool value) { edit->setAutomatic(value); }))
        .fixed_size()
        .padding(theme::Edge::horizontal, theme::space::sm)
        .id(composition::ElementKey{ "stream-dock.auto" });
}

auto StreamDock::wideButton(const char* label, const char* symbol, const char* key, bool prominent, std::function<void()> pressed) const
    -> composition::Element
{
    return components::Button(strings->text(label), components::Image::SystemName{ symbol }, std::move(pressed))
                       .font(theme::Font::headline)
                       .button_style(prominent ? components::ButtonStyle::glass_prominent() : components::ButtonStyle::glass(theme::Glass::clear()))
                       .control_size(components::ControlSize::large)
                       .button_sizing(components::ButtonSizing::flexible)
                       .id(composition::ElementKey{ key });
}

auto StreamDock::applyButton() const -> composition::Element
{
    return wideButton("akira/stream_menu/apply_reconnect", "restart_alt", "stream-dock.restart", true, [commands = commands] { commands->restart(); });
}

auto StreamDock::automaticPanel(StreamProfile which) const -> composition::Element
{
    const settings::ui::AutomaticWords words(picture->choice(which), *strings);
    std::vector<composition::Element> rows;
    // Laid out as the panel it takes the place of, so that the switch just pressed stays the one selected.
    // Nothing of it is in this game until it is asked of the console.
    const bool ready = words.known() && !session.automatic;
    composition::Element note = session.analysing || ready
        ? composition::Element(components::Text(strings->text(session.analysing ? "akira/settings/auto_running" : "akira/settings/auto_ready"))
                                   .foreground_style(theme::ColourRole::secondary_label))
        : composition::Element(words.note());
    rows.push_back(components::VStack(
        components::VStackOptions{ .alignment = components::HorizontalAlignment::leading, .spacing = theme::space::xs },
        components::HStack(components::Text(strings->text("akira/settings/auto_picture"))
                               .font(theme::Font::title2)
                               .font_weight(theme::Font::Weight::semibold),
            components::Spacer(), automaticSwitch()),
        std::move(note).id(composition::ElementKey{ "stream-dock.auto-why" })));
    if (session.analysing)
    {
        rows.push_back(wideButton("akira/settings/auto_stop", "close", "stream-dock.auto-stop", false, [commands = commands] { commands->stopAnalysis(); }));
    }
    else
    {
        // Only what counts during a game, so that the buttons are in sight; the settings have the rest.
        for (const settings::ui::AutomaticWords::Fact& fact : words.facts() | std::views::take(gameFacts))
            rows.push_back(components::HStack(components::Text(fact.label), components::Spacer(),
                components::Text(fact.value).font(theme::Font::body.monospaced_digit()).foreground_style(theme::ColourRole::secondary_label))
                               .id(composition::ElementKey{ "stream-dock.auto." + fact.key }));
        const bool known = words.known();
        if (ready)
            rows.push_back(applyButton());
        rows.push_back(wideButton(known ? "akira/settings/auto_again" : "akira/settings/auto_analyse", known ? "restart_alt" : "wifi_find",
            "stream-dock.auto-analyse", !known, [commands = commands] { commands->analyse(); }));
    }
    return components::VStack(components::VStackOptions{ .alignment = components::HorizontalAlignment::leading,
                                  .spacing = theme::Space{ panelSpacing } },
        std::move(rows));
}

auto StreamDock::streamPanel(const settings::ui::PictureOptions::Values& values) const -> composition::Element
{
    const StreamProfile which = session.profile.value_or(StreamProfile::Local);
    if (values.automatic)
        return automaticPanel(which);
    settings::ui::PictureOptions* edit = picture;
    const PictureProfile& shown = picture->profile(which);
    std::vector<composition::Element> rows;
    rows.push_back(components::VStack(
        components::VStackOptions{ .alignment = components::HorizontalAlignment::leading, .spacing = theme::space::xs },
        components::HStack(components::Text(strings->text(
                               screenOf(which) == Screen::Tv ? "akira/stream_menu/picture_tv" : "akira/stream_menu/picture_handheld"))
                               .font(theme::Font::title2)
                               .font_weight(theme::Font::Weight::semibold),
            components::Spacer(), automaticSwitch()),
        settings::ui::PictureWords(shown, *strings).outcomeNote().id(composition::ElementKey{ "stream-dock.outcome" })));
    if (!shown.upscaling())
    {
        std::vector<std::pair<VideoResolution, std::string>> choices;
        for (const VideoResolution resolution : PictureProfile::resolutions())
            choices.emplace_back(resolution, strings->text("akira/settings/res_" + toString(resolution)));
        rows.push_back(explained(controls::Picker(strings->text("akira/settings/resolution"),
            composition::Binding<VideoResolution>([edit, which] { return edit->profile(which).resolution(); },
                [edit, which](VideoResolution value) { edit->chooseResolution(which, value); }),
            [choices] {
                std::vector<composition::Element> items;
                for (const auto& [resolution, label] : choices)
                    items.push_back(components::Text(label).tag(resolution));
                return composition::Element(components::Group(std::move(items)));
            }), "settings/pictureResolution")
                       .id(composition::ElementKey{ "stream-dock.resolution" }));
    }
    rows.push_back(explained(composition::Element(settings::ui::PadChoice(strings->text("akira/settings/frame_rate"),
        { strings->text("akira/settings/fps_30"), strings->text("akira/settings/fps_60") },
        composition::Binding<int>([edit, which] { return edit->profile(which).fps() == VideoFps::Fps60 ? 1 : 0; },
            [edit, which](int index) { edit->chooseFps(which, index == 1 ? VideoFps::Fps60 : VideoFps::Fps30); }),
        *strings)), "settings/pictureFps")
                       .id(composition::ElementKey{ "stream-dock.fps" }));
    rows.push_back(bitrateRow(which, shown));
    std::vector<std::pair<int, std::string>> targets{ { 0, strings->text("akira/settings/upscale_off") } };
    for (const int target : shown.upscaleTargets())
        targets.emplace_back(target, akira::text::format("{}p", target));
    rows.push_back(explained(controls::Picker(strings->text("akira/settings/upscale_to"),
        composition::Binding<int>([edit, which] { return edit->profile(which).upscaleTarget(); },
            [edit, which](int value) { edit->chooseUpscale(which, value); }),
        [targets] {
            std::vector<composition::Element> items;
            for (const auto& [target, label] : targets)
                items.push_back(components::Text(label).tag(target));
            return composition::Element(components::Group(std::move(items)));
        }), "settings/upscaleTarget")
                       .id(composition::ElementKey{ "stream-dock.upscale" }));
    rows.push_back(explained(controls::Toggle(strings->text("akira/settings/rcas"),
        composition::Binding<bool>([rcas = values.rcas] { return rcas; }, [edit](bool value) { edit->setRcas(value); })), "settings/rcasEnabled")
                       .id(composition::ElementKey{ "stream-dock.rcas" }));
    rows.push_back(applyButton());
    return components::VStack(components::VStackOptions{ .alignment = components::HorizontalAlignment::leading,
                                  .spacing = theme::Space{ pictureSpacing } },
        std::move(rows));
}

auto StreamDock::swipe(settings::ui::ControlOptions::Swipe direction, const char* key, bool enabled) const
    -> composition::Element
{
    settings::ui::ControlOptions* edit = controlOptions;
    return controls::Toggle(strings->text(key),
        composition::Binding<bool>([enabled] { return enabled; },
            [edit, direction](bool value) { edit->setSwipe(direction, value); }));
}

auto StreamDock::controlsPanel(const settings::ui::ControlOptions::Values& values, composition::StateHandle<bool> board) const
    -> composition::Element
{
    using Swipe = settings::ui::ControlOptions::Swipe;
    settings::ui::ControlOptions* edit = controlOptions;
    std::vector<composition::Element> rows;
    rows.push_back(components::Text(strings->text("akira/stream_menu/card_pad"))
                       .font(theme::Font::title2)
                       .font_weight(theme::Font::Weight::semibold));
    rows.push_back(controls::Toggle(strings->text("akira/settings/touchpad"),
        composition::Binding<bool>([touchpad = values.touchpad] { return touchpad; },
            [edit](bool value) { edit->setTouchpad(value); }))
                       .id(composition::ElementKey{ "stream-dock.touchpad" }));
    if (values.touchpad)
        rows.push_back(components::HStack(components::HStackOptions{ .spacing = theme::space::lg },
            swipe(Swipe::Up, "akira/settings/swipe_up", values.swipeUp),
            swipe(Swipe::Down, "akira/settings/swipe_down", values.swipeDown),
            swipe(Swipe::Left, "akira/settings/swipe_left", values.swipeLeft),
            swipe(Swipe::Right, "akira/settings/swipe_right", values.swipeRight))
                           .toggle_style(controls::ToggleStyle::checkbox()));
    rows.push_back(components::Button(strings->text("akira/stream_menu/button_mapping"),
        components::Image::SystemName{ "gamepad" }, [board] { board.set(true); })
                       .font(theme::Font::headline)
                       .button_style(components::ButtonStyle::glass(theme::Glass::clear()))
                       .control_size(components::ControlSize::large)
                       .button_sizing(components::ButtonSizing::flexible)
                       .id(composition::ElementKey{ "stream-dock.mapping-open" }));
    if (std::ranges::contains(session.controls, StreamControls::Control::Motion))
        rows.push_back(components::Button(title(StreamControls::Control::Motion),
            components::Image::SystemName{ symbol(StreamControls::Control::Motion) },
            [commands = commands] {
                commands->resetMotion();
                commands->resume();
            })
                           .font(theme::Font::headline)
                           .button_style(components::ButtonStyle::glass(theme::Glass::clear()))
                           .control_size(components::ControlSize::large)
                           .button_sizing(components::ButtonSizing::flexible)
                           .id(composition::ElementKey{ "stream-dock.motion" }));
    return components::VStack(components::VStackOptions{ .alignment = components::HorizontalAlignment::leading,
                                  .spacing = theme::Space{ panelSpacing } },
        std::move(rows));
}

auto StreamDock::counter(const DiagnosticsReport::Counter& shown) const -> composition::Element
{
    return components::VStack(components::VStackOptions{ .alignment = components::HorizontalAlignment::leading,
                                  .spacing = theme::Space{ 5.0F } },
        components::Text(strings->text(shown.label)).font(theme::Font::caption).foreground_style(theme::ColourRole::secondary_label),
        components::Text(akira::text::format("{}", shown.value))
            .font(theme::Font::title3.monospaced_digit())
            .font_weight(theme::Font::Weight::medium))
        .frame({ .max_width = composition::infinity, .alignment = composition::Alignment::leading })
        .padding(theme::Space{ 12.0F })
        .background(theme::ColourValue(theme::Colour::hex(0xFFFFFF)).opacity(0.06F), theme::Shape::rounded(tileRadius));
}

template <typename Value, std::size_t Count>
auto StreamDock::choice(const std::array<Value, Count>& options, auto&& title,
    composition::StateHandle<DiagnosticsAppearance> look, Value DiagnosticsAppearance::* field, const char* key) const
    -> composition::Element
{
    StreamCommands* sink = commands;
    composition::Binding<int> picked(
        [look, field, options] {
            const auto found = std::ranges::find(options, look.get().*field);
            return found == options.end() ? 0 : static_cast<int>(found - options.begin());
        },
        [look, field, sink, options](int index) {
            DiagnosticsAppearance next = look.get();
            next.*field = options[static_cast<std::size_t>(index)];
            look.set(next);
            sink->showDiagnostics(next);
        });
    std::vector<std::string> labels;
    for (const Value option : options)
        labels.push_back(strings->text(title(option)));
    return composition::Element(settings::ui::PadChoice(strings->text(key), std::move(labels), std::move(picked), *strings))
        .id(composition::ElementKey{ std::string("stream-dock.") + key });
}

auto StreamDock::troubleshoot(composition::StateHandle<int> chosenTopic) const -> composition::Element
{
    const int chosen = std::clamp(chosenTopic.get(), 0, static_cast<int>(topics.size()) - 1);
    composition::Binding<int> picked([chosenTopic] { return chosenTopic.get(); }, [chosenTopic](int value) { chosenTopic.set(value); });
    std::vector<std::string> labels;
    for (const char* key : topics)
        labels.push_back(strings->text(key));
    std::vector<composition::Element> tips;
    tips.push_back(components::Text(strings->text(akira::text::format("akira/diagnostics/tips_{}_heading", chosen)))
                       .font(theme::Font::subheadline)
                       .font_weight(theme::Font::Weight::semibold));
    for (int index = 0; index < tipCount(chosen); ++index)
        tips.push_back(components::Text(strings->text(akira::text::format("akira/diagnostics/tips_{}_{}", chosen, index)))
                           .font(theme::Font::callout)
                           .foreground_style(theme::ColourRole::secondary_label));
    return components::VStack(components::VStackOptions{ .alignment = components::HorizontalAlignment::leading,
                                  .spacing = theme::Space{ panelSpacing } },
        components::Text(strings->text("akira/diagnostics/connection_tips")).font(theme::Font::headline),
        controls::Picker(strings->text("akira/diagnostics/connection_tips"), std::move(picked),
            [labels] {
                std::vector<composition::Element> items;
                for (std::size_t index = 0; index < labels.size(); ++index)
                    items.push_back(components::Text(labels[index]).tag(static_cast<int>(index)));
                return composition::Element(components::Group(std::move(items)));
            })
            .picker_style(controls::PickerStyle::segmented())
            .labels_hidden()
            .id(composition::ElementKey{ "stream-dock.topics" }),
        components::VStack(components::VStackOptions{ .alignment = components::HorizontalAlignment::leading,
                               .spacing = theme::Space{ 10.0F } },
            std::move(tips))
            .frame({ .max_width = composition::infinity, .alignment = composition::Alignment::leading })
            .focusable()
            .id(composition::ElementKey{ "stream-dock.tips" }));
}

auto StreamDock::tipCount(int chosen) -> int
{
    constexpr std::array counts{ 4, 2, 2 };
    return counts[static_cast<std::size_t>(chosen)];
}

auto StreamDock::levelKey(DiagnosticsAppearance::Level level) -> const char*
{
    switch (level)
    {
        case DiagnosticsAppearance::Level::Off: return "akira/diagnostics/level_off";
        case DiagnosticsAppearance::Level::Compact: return "akira/diagnostics/level_compact";
        case DiagnosticsAppearance::Level::Standard: return "akira/diagnostics/level_standard";
        case DiagnosticsAppearance::Level::Full: return "akira/diagnostics/level_full";
    }
    return "akira/diagnostics/level_off";
}

auto StreamDock::glassKey(DiagnosticsAppearance::Glass glass) -> const char*
{
    switch (glass)
    {
        case DiagnosticsAppearance::Glass::Regular: return "akira/diagnostics/glass_regular";
        case DiagnosticsAppearance::Glass::Clear: return "akira/diagnostics/glass_clear";
        case DiagnosticsAppearance::Glass::ClearDimmed: return "akira/diagnostics/glass_dimmed";
        case DiagnosticsAppearance::Glass::HealthTint: return "akira/diagnostics/glass_health";
        case DiagnosticsAppearance::Glass::Solid: return "akira/diagnostics/glass_solid";
    }
    return "akira/diagnostics/glass_regular";
}

auto StreamDock::layoutKey(DiagnosticsAppearance::Layout layout) -> const char*
{
    return layout == DiagnosticsAppearance::Layout::Floating ? "akira/diagnostics/layout_floating"
                                                             : "akira/diagnostics/layout_sheet";
}

auto StreamDock::statsPanel(const DiagnosticsReport& report, composition::StateHandle<DiagnosticsAppearance> look,
    composition::StateHandle<int> chosenTopic, float height) const -> composition::Element
{
    std::vector<composition::Element> rows;
    rows.push_back(components::Text(strings->text("akira/diagnostics/title"))
                       .font(theme::Font::title2)
                       .font_weight(theme::Font::Weight::semibold));
    rows.push_back(labelled("akira/diagnostics/level",
        choice(DiagnosticsAppearance::levels, &StreamDock::levelKey, look, &DiagnosticsAppearance::level,
            "akira/diagnostics/level")));
    rows.push_back(labelled("akira/diagnostics/glass",
        choice(DiagnosticsAppearance::glasses, &StreamDock::glassKey, look, &DiagnosticsAppearance::glass,
            "akira/diagnostics/glass")));
    rows.push_back(labelled("akira/diagnostics/layout",
        choice(DiagnosticsAppearance::layouts, &StreamDock::layoutKey, look, &DiagnosticsAppearance::layout,
            "akira/diagnostics/layout")));
    std::vector<composition::Element> tiles;
    for (const DiagnosticsReport::Counter& shown : report.counters())
        tiles.push_back(counter(shown));
    rows.push_back(components::LazyVGrid(
        components::LazyVGridOptions{
            .columns = { components::GridItem{ components::GridItem::Size::adaptive(tileMinimum), theme::Space{ tileSpacing } } },
            .spacing = theme::Space{ tileSpacing } },
        std::move(tiles))
                       .id(composition::ElementKey{ "stream-dock.counters" }));
    rows.push_back(troubleshoot(chosenTopic));
    return components::ScrollView(components::VStack(components::VStackOptions{ .alignment = components::HorizontalAlignment::leading,
                                                         .spacing = theme::Space{ panelSpacing } },
                                      std::move(rows))
                                      .frame({ .max_width = composition::infinity, .alignment = composition::Alignment::top_leading }))
        .frame({ .height = height, .alignment = composition::Alignment::top_leading });
}

auto StreamDock::labelled(const char* key, composition::Element control) const -> composition::Element
{
    return components::VStack(components::VStackOptions{ .alignment = components::HorizontalAlignment::leading,
                                  .spacing = theme::Space{ 6.0F } },
        components::Text(strings->text(key))
            .font(theme::Font::subheadline)
            .font_weight(theme::Font::Weight::semibold)
            .foreground_style(theme::ColourRole::secondary_label),
        std::move(control));
}

auto StreamDock::title(StreamControls::Control control) const -> std::string
{
    switch (control)
    {
        case StreamControls::Control::Power: return strings->text("akira/stream_menu/card_power");
        case StreamControls::Control::Stats: return strings->text("akira/stream_menu/card_stats");
        case StreamControls::Control::Pad: return strings->text("akira/stream_menu/card_pad");
        case StreamControls::Control::Players: return strings->text("akira/stream_menu/card_players");
        case StreamControls::Control::Motion: return strings->text("akira/stream_menu/card_motion");
    }
    return {};
}

auto StreamDock::title(Panel shown) const -> std::string
{
    switch (shown)
    {
        case Panel::Stream: return strings->text("akira/stream_menu/panel_stream");
        case Panel::Colour: return strings->text("akira/stream_menu/panel_colour");
        case Panel::Sound: return strings->text("akira/stream_menu/panel_sound");
        case Panel::Statistics: return strings->text("akira/stream_menu/panel_statistics");
        case Panel::Controls: return title(StreamControls::Control::Pad);
        case Panel::Players: return title(StreamControls::Control::Players);
        case Panel::Session: break;
    }
    return strings->text("akira/stream_menu/panel_session");
}

auto StreamDock::symbol(Panel shown) -> std::string
{
    switch (shown)
    {
        case Panel::Stream: return "tune";
        case Panel::Colour: return "palette";
        case Panel::Sound: return "volume_up";
        case Panel::Statistics: return symbol(StreamControls::Control::Stats);
        case Panel::Controls: return symbol(StreamControls::Control::Pad);
        case Panel::Players: return symbol(StreamControls::Control::Players);
        case Panel::Session: break;
    }
    return symbol(StreamControls::Control::Power);
}

auto StreamDock::symbol(StreamControls::Control control) -> std::string
{
    switch (control)
    {
        case StreamControls::Control::Power: return "power_settings_new";
        case StreamControls::Control::Stats: return "signal_cellular_alt";
        case StreamControls::Control::Pad: return "sports_esports";
        case StreamControls::Control::Players: return "group";
        case StreamControls::Control::Motion: return "restart_alt";
    }
    return "circle";
}

}
