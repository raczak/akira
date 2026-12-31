#pragma once

#include <array>
#include <cstddef>
#include <functional>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include <arisa/async/task.hpp>
#include <arisa/composition/component.hpp>
#include <arisa/composition/context.hpp>
#include <arisa/composition/element.hpp>
#include <arisa/composition/focus_binding.hpp>
#include <arisa/composition/focus_state.hpp>
#include <arisa/theme/colour_value.hpp>
#include <arisa/composition/state_handle.hpp>
#include <arisa/composition/state_key.hpp>
#include <arisa/provider/input/buttons.hpp>
#include <arisa/runtime/passed_input.hpp>

#include "app/strings.hpp"
#include "play/colour_adjustments.hpp"
#include "play/stream_controls.hpp"
#include "play/volume.hpp"
#include "play/diagnostics_appearance.hpp"
#include "play/diagnostics_report.hpp"
#include "play/ui/couch.hpp"
#include "play/ui/mapping.hpp"
#include "play/ui/stream_commands.hpp"
#include "play/picture_profile.hpp"
#include "play/stream_picture.hpp"
#include "play/stream_profile.hpp"
#include "settings/help_catalog.hpp"
#include "settings/ui/control_options.hpp"
#include "settings/ui/picture_options.hpp"
#include "settings/ui/sound_options.hpp"

namespace akira::play::ui {

class StreamDock final : public ::arisa::composition::Component {
public:
    enum class Panel { Session, Stream, Colour, Sound, Statistics, Controls, Players };

    static constexpr float panelWidth = 700.0F;


    static constexpr float scrimOpacity = 0.82F;
    static constexpr float panelPadding = 24.0F;
    static constexpr float panelSpacing = 18.0F;
    static constexpr float colourSpacing = 14.0F;
    /// Its rows fill the panel to the last point: any more and it scrolls.
    static constexpr float pictureSpacing = 11.0F;
    static constexpr float sliderSpacing = 6.0F;
    static constexpr float dockGap = 14.0F;
    static constexpr float dockBottom = 12.0F;
    static constexpr float dimming = 0.38F;
    static constexpr float choiceHeight = 104.0F;
    static constexpr float continueHeight = 68.0F;
    static constexpr float choiceIcon = 28.0F;
    static constexpr float choiceInset = 28.0F;
    static constexpr ::arisa::composition::FocusState<bool> continuing{ "stream-dock-continue" };
    static constexpr float tileRadius = 12.0F;
    static constexpr float mappingHeight = 430.0F;
    static constexpr ::arisa::provider::Buttons passedButtons{ ::arisa::provider::Button::a, ::arisa::provider::Button::b,
        ::arisa::provider::Button::x, ::arisa::provider::Button::y, ::arisa::provider::Button::dpad_up,
        ::arisa::provider::Button::dpad_down, ::arisa::provider::Button::dpad_left, ::arisa::provider::Button::dpad_right,
        ::arisa::provider::Button::l, ::arisa::provider::Button::r };
    static constexpr ::arisa::runtime::PassedInput passedInput{ .left_stick = true, .right_stick = true, .touch = true };

    /// What is left for the panel once the bar and the hints have their place.
    struct Room {
        float width = 0.0F;
        float height = 0.0F;

        friend bool operator==(const Room&, const Room&) = default;
    };

    static constexpr float chrome = 156.0F;
    static constexpr float margin = 16.0F;
    static constexpr float ringMargin = 7.0F;
    static constexpr float hintsFrom = 420.0F;
    static constexpr float hintsHeight = 38.0F;
    static const ::arisa::composition::StateKey<Room> measured;

    struct Session {
        std::string console;
        std::vector<StreamControls::Control> controls;
        bool sleepOffered = false;
        bool homeOffered = false;
        DiagnosticsAppearance diagnostics;
        bool players = false;
        std::optional<StreamControls::Control> opening;
        std::optional<StreamProfile> profile;
        /// The lighter picture to offer while the network is weak.
        std::optional<StreamPicture> lighter;
        /// Whether that offer brought the player here.
        bool lighterFirst = false;
        /// Whether the network is being measured right now.
        bool analysing = false;
        /// Whether the game already runs with the picture chosen automatically.
        bool automatic = false;
        /// What each picture setting does, shown when the player stops on it.
        const settings::HelpCatalog* help = nullptr;

        friend bool operator==(const Session&, const Session&) = default;
    };

    static constexpr ::arisa::composition::StateKey<int> selected{ "stream-dock-selected", 0 };
    static constexpr ::arisa::composition::StateKey<bool> mappingShown{ "stream-dock-mapping", false };
    static const ::arisa::composition::StateKey<DiagnosticsReport> sampled;
    static const ::arisa::composition::StateKey<DiagnosticsAppearance> overlay;
    static constexpr ::arisa::composition::StateKey<int> topic{ "stream-dock-topic", 0 };
    static constexpr float tileMinimum = 138.0F;
    static constexpr std::size_t gameFacts = 2;
    static constexpr float tileSpacing = 12.0F;
    static constexpr float diagnosticsHeight = 400.0F;
    static constexpr std::array<const char*, 3> topics{ "akira/diagnostics/topic_wifi", "akira/diagnostics/topic_speed",
        "akira/diagnostics/topic_resolution" };

    StreamDock(Session session, StreamCommands& commands, settings::ui::ControlOptions& controlOptions, Mapping& mapping,
        Couch* couch, const app::Strings& strings);
    StreamDock(Session session, StreamCommands& commands, settings::ui::ControlOptions& controlOptions,
        settings::ui::PictureOptions* picture, settings::ui::SoundOptions* sound, Mapping& mapping, Couch* couch,
        const app::Strings& strings);

    bool operator==(const StreamDock& other) const = default;

    auto body(::arisa::composition::Context& context) const -> ::arisa::composition::Element override;

private:
    auto panels() const -> std::vector<Panel>;
    auto opening(const std::vector<Panel>& shown) const -> int;
    auto dock(::arisa::composition::StateHandle<int> chosen, const std::vector<Panel>& shown) const
        -> ::arisa::composition::Element;
    auto automaticPanel(StreamProfile which) const -> ::arisa::composition::Element;
    auto automaticSwitch() const -> ::arisa::composition::Element;
    auto applyButton() const -> ::arisa::composition::Element;
    auto wideButton(const char* label, const char* symbol, const char* key, bool prominent, std::function<void()> pressed) const
        -> ::arisa::composition::Element;
    auto streamPanel(const settings::ui::PictureOptions::Values& values) const -> ::arisa::composition::Element;
    auto explained(::arisa::composition::Element row, std::string_view id) const -> ::arisa::composition::Element;
    auto bitrateRow(StreamProfile profile, const PictureProfile& shown) const -> ::arisa::composition::Element;
    static auto panelFor(StreamControls::Control control) -> Panel;
    auto controlsPanel(const settings::ui::ControlOptions::Values& values,
        ::arisa::composition::StateHandle<bool> board) const -> ::arisa::composition::Element;
    auto mappingPanel(::arisa::composition::StateHandle<bool> board, Room room) const -> ::arisa::composition::Element;
    auto swipe(settings::ui::ControlOptions::Swipe direction, const char* key, bool enabled) const
        -> ::arisa::composition::Element;
    auto counter(const DiagnosticsReport::Counter& shown) const -> ::arisa::composition::Element;
    auto panel(Panel shown, const DiagnosticsReport& report,
        ::arisa::composition::StateHandle<DiagnosticsAppearance> look, ::arisa::composition::StateHandle<int> chosenTopic,
        const settings::ui::ControlOptions::Values& pad, ::arisa::composition::StateHandle<bool> board,
        const std::optional<settings::ui::PictureOptions::Values>& values,
        const std::optional<settings::ui::SoundOptions::Values>& heard, ::arisa::composition::FocusBinding<bool> resting, Room room) const
        -> ::arisa::composition::Element;
    auto powerPanel(const DiagnosticsReport& report, ::arisa::composition::FocusBinding<bool> resting, float width) const
        -> ::arisa::composition::Element;
    auto sessionHeader(const DiagnosticsReport& report) const -> ::arisa::composition::Element;
    auto sessionChoice(const char* key, const char* image, std::string id, float width, std::function<void()> chosen) const
        -> ::arisa::composition::Element;
    auto colourPanel(const play::ColourAdjustments& colour) const -> ::arisa::composition::Element;
    auto colourRow(const play::ColourAdjustments& colour, play::ColourAdjustments::Channel channel) const
        -> ::arisa::composition::Element;
    auto soundPanel(play::Volume volume) const -> ::arisa::composition::Element;
    static auto channelKey(play::ColourAdjustments::Channel channel) -> const char*;
    static auto describe(play::ColourAdjustments::Channel channel, double value) -> std::string;
    auto statsPanel(const DiagnosticsReport& report, ::arisa::composition::StateHandle<DiagnosticsAppearance> look,
        ::arisa::composition::StateHandle<int> chosenTopic, float height) const -> ::arisa::composition::Element;
    template <typename Value, std::size_t Count>
    auto choice(const std::array<Value, Count>& options, auto&& title, ::arisa::composition::StateHandle<DiagnosticsAppearance> look,
        Value DiagnosticsAppearance::* field, const char* key) const -> ::arisa::composition::Element;
    auto labelled(const char* key, ::arisa::composition::Element control) const -> ::arisa::composition::Element;
    auto troubleshoot(::arisa::composition::StateHandle<int> chosenTopic) const -> ::arisa::composition::Element;
    static auto levelKey(DiagnosticsAppearance::Level level) -> const char*;
    static auto glassKey(DiagnosticsAppearance::Glass glass) -> const char*;
    static auto layoutKey(DiagnosticsAppearance::Layout layout) -> const char*;
    static auto tipCount(int chosen) -> int;
    auto title(StreamControls::Control control) const -> std::string;
    auto title(Panel shown) const -> std::string;
    static auto symbol(StreamControls::Control control) -> std::string;
    static auto symbol(Panel shown) -> std::string;
    static auto refresh(::arisa::composition::StateHandle<DiagnosticsReport> report, StreamCommands* commands)
        -> ::arisa::async::Task<void>;

    Session session;
    StreamCommands* commands;
    settings::ui::ControlOptions* controlOptions;
    settings::ui::PictureOptions* picture = nullptr;
    settings::ui::SoundOptions* sound = nullptr;
    Mapping* mapping;
    Couch* couch;
    const app::Strings* strings;
};

}
