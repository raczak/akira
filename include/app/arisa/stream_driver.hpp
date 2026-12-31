#pragma once

#include <chrono>
#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <string>

#include <arisa/composition/element.hpp>
#include <arisa/runtime/application.hpp>
#include <arisa/runtime/input_block.hpp>
#include <arisa/runtime/input_passthrough.hpp>
#include <arisa/runtime/overlay_handle.hpp>

#include "app/arisa/stream_hud.hpp"
#include "app/arisa/stream_stage.hpp"
#include "app/background_work.hpp"
#include "app/services.hpp"
#include "app/ui_window.hpp"
#include "consoles/discovery_gate.hpp"
#include "consoles/ui/console_starter.hpp"
#include "log/log.hpp"
#include "log/log_tail.hpp"
#include "network/ui/tunnel_control.hpp"
#include "play/come_back.hpp"
#include "play/connect_flow.hpp"
#include "play/connect_timeline.hpp"
#include "play/session_hold.hpp"
#include "play/connection.hpp"
#include "play/battery_watch.hpp"
#include "play/game_recovery.hpp"
#include "play/weak_link.hpp"
#include "play/ui/game_notice.hpp"
#include "play/session_ending.hpp"
#include "play/stream_launcher.hpp"
#include "play/ui/connecting_screen.hpp"
#include "play/couch_table.hpp"
#include "play/analysis_run.hpp"
#include "play/link_meter.hpp"
#include "play/menu_hold.hpp"
#include "play/ui/menu_hold_hint.hpp"
#include "play/diagnostics_report.hpp"
#include "play/stream_controls.hpp"
#include "play/ui/couch.hpp"
#include "play/ui/mapping.hpp"
#include "play/ui/stream_commands.hpp"
#include "settings/help_catalog.hpp"
#include "settings/ui/control_options.hpp"
#include "settings/ui/picture_options.hpp"
#include "settings/ui/sound_options.hpp"

namespace akira::consoles {
class Host;
}

namespace akira::app {
class Notifier;
}

namespace akira::app::arisa {

class CouchBridge;
class ShellModel;
class Window;

class StreamDriver final : public play::ConnectionListener,
                           public play::ui::StreamCommands,
                           public consoles::ui::ConsoleStarter,
                           public std::enable_shared_from_this<StreamDriver> {
public:
    using Why = play::ComeBack::Why;

    struct Couch {
        CouchBridge* table = nullptr;
        play::ui::Couch* model = nullptr;
    };


    StreamDriver(Services& services, StreamStage& stage, Window& window, ShellModel& model, Notifier& notifier, settings::ui::ControlOptions& controlOptions, settings::ui::PictureOptions& picture,
        settings::ui::SoundOptions& sound, play::ui::Mapping& mapping, network::ui::TunnelControl& tunnel, const settings::HelpCatalog& help, Couch couch,
        std::function<void()> ended);
    ~StreamDriver() override;

    StreamDriver(const StreamDriver&) = delete;
    StreamDriver& operator=(const StreamDriver&) = delete;

    void watchFocus();
    void start(consoles::Host& host) override;
    void prepare(const consoles::Host& target, std::string activity) override;
    bool prepared(const consoles::Host& target) const override;
    void abandon() override;
    void tick();
    void padArrived(play::PadId pad);
    /// What the network is needed for right now.
    auto networkUse() const -> network::ui::TunnelControl::Use;

    void cancel() override;
    void reconnect() override;
    void restart() override { restart(Why::Settings); }
    void lighten() override;
    void analyse() override;
    void stopAnalysis() override;
    /// The next game measures the network.
    void askAnalysis() { analysis.ask(); }
    void forgetAnalysis() { analysis.forgetAsking(); }
    void resume() override;
    void leave(bool rest) override;
    void goHome() override;
    void resetMotion() override;
    void tuneColour(play::ColourAdjustments colour) override;
    void tuneVolume(play::Volume volume) override;
    void showDiagnostics(play::DiagnosticsAppearance appearance) override;
    auto diagnostics() -> play::DiagnosticsReport override;
    void submitLoginPin(libchiaking::AccessCode pin) override;
    void cancelLoginPin() override;

    void onConnectProgress(const libchiaking::play::ConnectProgress& progress) override;
    void onPlaying() override;
    void onSilence(bool silent) override;
    void onEnded(const libchiaking::play::Outcome& outcome) override;
    void onRefused(const libchiaking::play::StartRefusal& refusal) override;
    void onLoginPinNeeded(bool previousWasWrong) override;
    void onSeatPasscodeNeeded(libchiaking::controllers::SeatNumber seat, bool retry) override;
    void onSeatRefused(libchiaking::controllers::SeatNumber seat, const libchiaking::play::SeatRefusal& refusal) override;
    void onSeatDropped(libchiaking::controllers::SeatNumber seat) override;

private:
    using Clock = std::chrono::steady_clock;

    static constexpr std::size_t connectLogLines = 100;
    static constexpr std::chrono::seconds tunnelPatience{20};
    static constexpr std::chrono::seconds healthEvery{30};
    static constexpr std::chrono::seconds batteriesEvery{10};
    static constexpr std::chrono::milliseconds linkEvery{500};
    /// How long the player is offered a lighter picture before the strip leaves.
    static constexpr std::chrono::seconds offerLasts{10};
    /// A dock that was just plugged in switches back and forth for a moment.
    static constexpr std::chrono::seconds screenSettles{2};

    struct TunnelWait {
        consoles::Host* target;
        libchiaking::play::ConsoleHandover handover;
        Clock::time_point since;
    };

    [[nodiscard]] auto waitsForTunnel(consoles::Host& host, libchiaking::play::ConsoleHandover handover) -> bool;
    void followTunnel();
    [[nodiscard]] auto restartedForTunnel() -> bool;
    auto withoutTunnel(const consoles::Host& target) const -> bool;
    auto unreachableText(const consoles::Host* target) const -> std::optional<std::string>;

    /// Puts the game aside and starts it again, with the player told all the way.
    /// @param keepsAnalysis Whether the analysis under way goes on in the next game.
    void comeBack(Why why, bool keepsAnalysis);
    /// Opens the last console again, for a game that is already put aside.
    void openAgain(Why why, consoles::Host* target);
    /// The return is over, one way or the other.
    /// @return Whether there was one.
    bool returned();
    void showConnecting(const std::string& console);
    void followTrouble();
    void describeTrouble();
    void askAboutTrouble();
    void troubleAnswered();
    void restartAsked();
    void followLink();
    void followScreen();
    void screenAnswered(bool change);
    void followBatteries();
    void showBanner();
    auto bannerOver(const play::ui::GameNotice::Shown& told) -> ::arisa::runtime::OverlayHandle;
    /// Tells how the analysis goes, and asks the console for another picture when it is time.
    void followAnalysis();
    /// The game was cut off while the way to it still stood.
    void tellCut();
    /// The analysis came to its end: keeps it and says in the log what was weighed.
    void analysed();
    /// Whether something already has the player's attention over the game.
    auto busy() const -> bool;
    void begin(consoles::Host& host);
    void askAboutFileLogging(consoles::Host& host);
    void fileLoggingAnswered(bool turnOff);
    void askLoginPin(bool retry);
    void followConnectLog(const consoles::Host& host);
    void stopConnectLog();
    auto connectingProgress() const -> play::ui::ConnectingScreen::Progress;
    void open(consoles::Host& host, libchiaking::play::ConsoleHandover handover);
    [[nodiscard]] auto prepareController() -> bool;
    void finishPadChoice();
    void padChosen(play::ui::Couch::Pick pick, std::optional<play::PadId> pad);
    void showPicker(play::ui::Couch::Picked picked);
    void closePicker();
    void arrivalAnswered(play::ui::Couch::Arrival answer);
    void passcodeClosed();
    void pauseForUi();
    void resumeAfterUi();
    auto couchVisible() const -> bool;
    auto modal(::arisa::composition::Element content) -> ::arisa::runtime::OverlayHandle;
    void enterVideo();
    void followStage();
    void followMenu();
    void logPads() const;
    void followPads();
    void logHealth();
    void logChoice();
    void logChoice(const play::AutoPicture::Choice& chosen);
    void keepLearned();
    void restart(Why why);
    void showHold(float progress);
    void openDock(std::optional<play::StreamControls::Control> opening = std::nullopt);
    void closeDock();
    void focusChanged(bool focused);
    static auto overlayMode(play::DiagnosticsAppearance::Level level) -> play::StatsOverlayMode;
    void stop();
    void endAttempt();
    auto offersRest() const -> bool;
    void askRest();
    void finishLeave(bool rest);
    static auto failureKey(play::StreamLauncher::Failure failure) -> const char*;
    void fail(const std::string& text, bool reconnect);

    Services& services;
    StreamStage& stage;
    Window& window;
    ShellModel& model;
    settings::ui::ControlOptions& controlOptions;
    settings::ui::PictureOptions& picture;
    settings::ui::SoundOptions& sound;
    play::ui::Mapping& mapping;
    network::ui::TunnelControl& tunnel;
    const settings::HelpCatalog& help;
    std::optional<TunnelWait> tunnelWait;
    Couch couch;
    Notifier& notifier;
    std::function<void()> ended;
    StreamHud hud;
    play::StreamControls controls;
    play::MenuHold menuHold;
    play::ui::MenuHoldHint::Progress holdProgress;
    std::optional<::arisa::runtime::OverlayHandle> holdHint;
    std::optional<::arisa::provider::DimmingInhibit> screenKeptOn;
    play::ConnectFlow flow;
    play::SessionHold sessionHold;
    Clock::time_point healthAt{};
    bool loggedHold = false;
    play::ConnectTimeline timeline;
    std::vector<play::CouchTable::Pad> loggedPads;
    Clock::time_point padsAt{};
    bool throughTunnel = false;
    play::GameRecovery recovery;
    play::WeakLink weakLink;
    play::LinkMeter linkMeter;
    play::AnalysisRun analysis;
    /// Set from the moment a game is put aside until its picture is back.
    std::optional<play::ComeBack> returning;
    /// The game is only put aside to be started again, so that the analysis goes on.
    bool comesBack = false;
    bool cutTold = false;
    Clock::time_point linkAt{};
    std::optional<Clock::time_point> offerUntil;
    play::BatteryWatch batteries;
    Clock::time_point batteriesAt{};
    play::Screen screen = play::Screen::Handheld;
    std::optional<Clock::time_point> screenSince;
    /// The player chose to wait: the strip at the top says the rest.
    bool troubleKnown = false;
    play::ui::GameNotice::Shown notice;
    play::ui::GameNotice::Shown screenNotice;
    play::ui::GameNotice::Shown analysisNotice;
    play::ConnectFlow::Notice loggedNotice = play::ConnectFlow::Notice::None;
    std::shared_ptr<play::Connection> connection;
    std::optional<BackgroundWork::Pause> backgroundPause;
    std::optional<consoles::DiscoveryGate::Hold> discoveryHold;
    std::optional<libchiaking::AccessCode> typedPin;
    consoles::Host* host = nullptr;
    std::string lastConsole;
    std::optional<std::string> preparing;
    enum class Video { off, starting, shown };

    Video video = Video::off;
    bool sessionStarted = false;
    bool controllerReady = false;
    consoles::Host* pending = nullptr;
    consoles::Host* asking = nullptr;
    bool loginPinEntered = false;
    std::optional<log::LogTail> connectLog;
    std::optional<log::Log::Subscription> connectLogFollow;
    bool arrivalDock = false;
    bool pausedForPasscode = false;
    std::unique_ptr<UiWindow::FocusWatch> focusWatch;
    std::optional<::arisa::runtime::InputBlock> padsOwned;
    std::optional<::arisa::runtime::OverlayHandle> dock;
    std::optional<::arisa::runtime::InputPassthrough> dockInput;
    std::optional<::arisa::runtime::InputPassthrough> pickerInput;
    std::optional<::arisa::runtime::OverlayHandle> confirmLeave;
    std::optional<::arisa::runtime::OverlayHandle> picker;
    std::optional<::arisa::runtime::OverlayHandle> prompt;
    std::optional<::arisa::runtime::OverlayHandle> passcode;
    std::optional<::arisa::runtime::OverlayHandle> fileLogQuestion;
    std::optional<::arisa::runtime::OverlayHandle> loginPin;
    std::optional<::arisa::runtime::OverlayHandle> trouble;
    std::optional<::arisa::runtime::OverlayHandle> screenQuestion;
    std::optional<::arisa::runtime::OverlayHandle> banner;
    std::optional<::arisa::runtime::OverlayHandle> analysisBanner;
};

}
