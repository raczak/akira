#include "app/arisa/stream_driver.hpp"

#include <arisa/composition/overlay_layer.hpp>
#include <arisa/motion/transition.hpp>
#include <arisa/provider/input/buttons.hpp>
#include <arisa/runtime/overlay_behaviour.hpp>

#include <algorithm>
#include <cstdint>
#include <format>
#include <ranges>
#include <utility>
#include <vector>

#include "accounts/account_settings.hpp"
#include "app/arisa/confirmation.hpp"
#include "app/arisa/couch_bridge.hpp"
#include "app/arisa/shell_model.hpp"
#include "app/arisa/window.hpp"
#include "app/app_settings.hpp"
#include "app/notifier.hpp"
#include "app/strings.hpp"
#include "consoles/console_actions.hpp"
#include "consoles/host.hpp"
#include "consoles/host_catalog.hpp"
#include "log/log.hpp"
#include "network/current_network.hpp"
#include "network/network_settings.hpp"
#include "network/ui/tunnel_control.hpp"
#include "network/wireguard_manager.hpp"
#include "platform/factory.hpp"
#include "play/auto_picture.hpp"
#include "play/picture_score.hpp"
#include "play/connect_failure.hpp"
#include "play/connect_words.hpp"
#include "play/stream_summary.hpp"
#include "play/input_manager.hpp"
#include "play/lazy_session.hpp"
#include "play/session.hpp"
#include "play/session_ending.hpp"
#include "play/stream_launcher.hpp"
#include "play/stream_recovery.hpp"
#include "play/stream_route.hpp"
#include "play/stream_state.hpp"
#include "play/pad_choice.hpp"
#include "play/ui/analysis_words.hpp"
#include "play/ui/connecting_screen.hpp"
#include "play/ui/couch_prompt.hpp"
#include "play/ui/login_pin_card.hpp"
#include "play/ui/pad_picker.hpp"
#include "play/ui/seat_passcode.hpp"
#include "play/ui/stream_dock.hpp"
#include "play/stream_settings.hpp"
#include "settings/developer_settings.hpp"
#include "settings/settings_store.hpp"
#include "util/text_format.hpp"

namespace akira::app::arisa {

namespace composition = ::arisa::composition;
namespace provider = ::arisa::provider;
namespace runtime = ::arisa::runtime;

StreamDriver::StreamDriver(Services& services, StreamStage& stage, Window& window, ShellModel& model, Notifier& notifier,
    settings::ui::ControlOptions& controlOptions, settings::ui::PictureOptions& picture, settings::ui::SoundOptions& sound,
    play::ui::Mapping& mapping, network::ui::TunnelControl& tunnel, const settings::HelpCatalog& help, Couch couch,
    std::function<void()> ended)
    : services(services)
    , stage(stage)
    , window(window)
    , model(model)
    , controlOptions(controlOptions)
    , picture(picture)
    , sound(sound)
    , mapping(mapping)
    , tunnel(tunnel)
    , help(help)
    , couch(couch)
    , notifier(notifier)
    , ended(std::move(ended))
    , hud(services, stage)
    , analysis(services.autoPicture)
{
}

StreamDriver::~StreamDriver()
{
    focusWatch.reset();
    fileLogQuestion.reset();
    loginPin.reset();
    connectLogFollow.reset();
    confirmLeave.reset();
    trouble.reset();
    screenQuestion.reset();
    banner.reset();
    analysisBanner.reset();
    hud.hide();
    if (video == Video::shown)
        services.session.get().claimTouches(nullptr);
    if (connection)
        connection->leave(sessionStarted && services.appSettings.sleepOnExit() && host);
    passcode.reset();
    prompt.reset();
    closePicker();
    dock.reset();
    dockInput.reset();
    padsOwned.reset();
    stage.close();
    if (couch.table)
        couch.table->detach();
    connection.reset();
}

auto StreamDriver::modal(composition::Element content) -> runtime::OverlayHandle
{
    return stage.overlays().show(composition::OverlayLayer::dialog, std::move(content),
        runtime::OverlayBehaviour{
            .input = composition::OverlayInput::modal,
            .alignment = composition::Alignment::center,
        });
}

auto StreamDriver::prepareController() -> bool
{
    if (controllerReady)
        return true;
    controllerReady = services.session.get().initController();
    return controllerReady;
}

void StreamDriver::watchFocus()
{
    focusWatch = window.watchFocus([weak = weak_from_this()](bool focused) {
        if (const auto self = weak.lock())
            self->focusChanged(focused);
    });
}

void StreamDriver::prepare(const consoles::Host& target, std::string activity)
{
    if (connection || picker || fileLogQuestion || tunnelWait)
        return;
    preparing = target.getHostName();
    notifier.clear();
    model.connecting(target.getHostName());
    model.stage(play::ui::ConnectingScreen::Progress{
        .console = target.getHostName(), .status = activity, .step = 1, .activity = std::move(activity) });
}

bool StreamDriver::prepared(const consoles::Host& target) const
{
    return preparing == target.getHostName();
}

void StreamDriver::abandon()
{
    if (preparing && !connection)
        endAttempt();
}

void StreamDriver::start(consoles::Host& target)
{
    preparing.reset();
    if (connection || picker || fileLogQuestion || tunnelWait)
        return;
    static_cast<void>(returned());
    // What was said about the last game is no news for this one.
    notifier.clear();
    recovery.begin();
    services.streamState.lighten(std::nullopt);
    timeline.start("getting ready");
    discoveryHold.emplace(services.discoveryGate);
    if (services.developer.slowsTheStream())
    {
        askAboutFileLogging(target);
        return;
    }
    begin(target);
}

void StreamDriver::askAboutFileLogging(consoles::Host& target)
{
    asking = &target;
    std::vector<Confirmation::Choice> choices;
    choices.push_back(Confirmation::Choice{ .label = services.strings.text("akira/connection/file_logging_keep_on"),
        .chosen = [weak = weak_from_this()] {
            if (const auto self = weak.lock())
                self->fileLoggingAnswered(false);
        },
        .key = "file-logging.keep" });
    choices.push_back(Confirmation::Choice{ .label = services.strings.text("akira/connection/file_logging_turn_off"),
        .chosen = [weak = weak_from_this()] {
            if (const auto self = weak.lock())
                self->fileLoggingAnswered(true);
        },
        .emphasis = Confirmation::Emphasis::Prominent,
        .key = "file-logging.turn-off" });
    fileLogQuestion.emplace(modal(Confirmation(services.strings.text("akira/connection/file_logging_title"),
        services.strings.text("akira/connection/file_logging_warning"), std::move(choices),
        [weak = weak_from_this()] {
            if (const auto self = weak.lock())
                self->fileLoggingAnswered(false);
        })
                                      .dimmed("file-logging")));
    log::info("[ARISA] file logging is on; asking before connecting to {}", target.getHostName());
}

void StreamDriver::fileLoggingAnswered(bool turnOff)
{
    fileLogQuestion.reset();
    consoles::Host* target = std::exchange(asking, nullptr);
    if (turnOff)
    {
        services.developer.quietDetails();
        services.store.save();
        log::info("[ARISA] detailed logging turned off before connecting");
    }
    if (target)
        begin(*target);
}

void StreamDriver::begin(consoles::Host& target)
{
    if (connection || picker)
        return;
    if (!couch.table || !couch.model)
    {
        open(target, libchiaking::play::ConsoleHandover::fresh);
        return;
    }
    if (!prepareController())
    {
        endAttempt();
        fail(services.strings.text("akira/stream/failed_init_controller"), false);
        return;
    }
    pending = &target;
    finishPadChoice();
}

void StreamDriver::showPicker(play::ui::Couch::Picked picked)
{
    couch.model->askPad(couch.table->pads(), Clock::now(), std::move(picked));
    couch.table->watch(stage.captureButtons());
    pickerInput.emplace(stage.passInput(play::ui::PadPicker::passedButtons, play::ui::PadPicker::passedInput));
    picker.emplace(modal(composition::Element(play::ui::PadPicker(*couch.model, services.strings))));
}

void StreamDriver::closePicker()
{
    picker.reset();
    pickerInput.reset();
    if (couch.table)
        couch.table->unwatch();
}

void StreamDriver::finishPadChoice()
{
    const std::vector<play::CouchTable::Pad> pads = couch.table->pads();
    if (!play::PadChoice::worthAsking(pads))
    {
        log::info("[COUCH] {} pad(s), nothing worth asking", pads.size());
        if (const std::optional<play::PadId> preferred = play::PadChoice::fallback(pads))
            couch.table->choosePrimary(*preferred);
        padChosen(play::ui::Couch::Pick::Default, std::nullopt);
        return;
    }
    log::info("[COUCH] asking between {} pads", pads.size());
    showPicker([weak = weak_from_this()](play::ui::Couch::Pick pick, std::optional<play::PadId> pad) {
        if (const auto self = weak.lock())
            self->padChosen(pick, pad);
    });
}

void StreamDriver::padChosen(play::ui::Couch::Pick pick, std::optional<play::PadId> pad)
{
    closePicker();
    consoles::Host* target = pending;
    pending = nullptr;
    if (pick == play::ui::Couch::Pick::Cancelled)
    {
        log::info("[COUCH] pad choice abandoned before the stream started");
        endAttempt();
        return;
    }
    if (pick == play::ui::Couch::Pick::Chosen && pad)
        couch.table->choosePrimary(*pad);
    if (target)
        open(*target, libchiaking::play::ConsoleHandover::fresh);
}

void StreamDriver::padArrived(play::PadId pad)
{
    if (!couch.table || !couch.model || !connection || video != Video::shown)
        return;
    if (!couch.table->slotFree())
    {
        log::info("[COUCH] pad {} arrived but no seat is free", static_cast<std::uint32_t>(pad));
        return;
    }
    if (busy())
    {
        log::info("[COUCH] pad {} arrived while the UI is busy, not prompting", static_cast<std::uint32_t>(pad));
        return;
    }
    pauseForUi();
    couch.model->arrived([weak = weak_from_this()](play::ui::Couch::Arrival answer) {
        if (const auto self = weak.lock())
            self->arrivalAnswered(answer);
    });
    prompt.emplace(modal(composition::Element(play::ui::CouchPrompt(*couch.model, services.strings))));
    log::info("[COUCH] showing the controller arrival prompt");
}

void StreamDriver::arrivalAnswered(play::ui::Couch::Arrival answer)
{
    prompt.reset();
    if (!connection)
        return;
    switch (answer)
    {
        case play::ui::Couch::Arrival::AddPlayer:
            arrivalDock = true;
            openDock(play::StreamControls::Control::Players);
            couch.model->invite();
            return;
        case play::ui::Couch::Arrival::NotNow:
        {
            couch.table->resolveArrival();
            const std::vector<play::CouchTable::Pad> pads = couch.table->pads();
            const bool seated = std::ranges::any_of(pads, [](const play::CouchTable::Pad& shown) {
                return shown.seat.has_value() && shown.seat->is_added();
            });
            if (!seated && play::PadChoice::worthAsking(pads))
            {
                log::info("[COUCH] opening the primary pad picker after Not now");
                showPicker([weak = weak_from_this()](play::ui::Couch::Pick pick, std::optional<play::PadId> pad) {
                    const auto self = weak.lock();
                    if (!self)
                        return;
                    self->closePicker();
                    if (pick == play::ui::Couch::Pick::Chosen && pad)
                        self->couch.table->choosePrimary(*pad);
                    self->resumeAfterUi();
                });
                return;
            }
            resumeAfterUi();
            return;
        }
        case play::ui::Couch::Arrival::Dismissed:
            couch.table->resolveArrival();
            resumeAfterUi();
            return;
    }
}

void StreamDriver::passcodeClosed()
{
    passcode.reset();
    if (pausedForPasscode)
        resumeAfterUi();
    pausedForPasscode = false;
}

void StreamDriver::pauseForUi()
{
    if (!connection)
        return;
    holdHint.reset();
    connection->setInputSuppressed(true);
    services.session.get().setVideoPaused(true);
    padsOwned.reset();
}

void StreamDriver::resumeAfterUi()
{
    if (!connection)
        return;
    services.session.get().setVideoPaused(false);
    connection->setInputSuppressed(false);
    if (video == Video::shown && !dock)
        padsOwned.emplace(stage.blockInput());
}

auto StreamDriver::couchVisible() const -> bool
{
    return couch.model && (picker || prompt || passcode || dock);
}

void StreamDriver::open(consoles::Host& target, libchiaking::play::ConsoleHandover handover)
{
    if (connection || tunnelWait || waitsForTunnel(target, handover))
        return;

    play::Session& session = services.session.get();
    throughTunnel = !target.isRemote() && services.wireGuard.isConnected();
    const bool ourSession = sessionHold.holds(target.getHostName(), Clock::now());
    if (ourSession)
        handover = libchiaking::play::ConsoleHandover::just_left;
    screen = services.platform.display().docked() ? play::Screen::Tv : play::Screen::Handheld;
    screenSince.reset();
    const play::StreamRoute route(target.isRemote(), services.wireGuard.isConnected(), target.isPS5(), screen);
    services.autoPicture.enter(route.profile(), network::CurrentNetwork::mark());
    analysis.starting(route.profile());
    if (analysis.running())
        services.streamState.lighten(std::nullopt);
    services.streamState.setProfile(route.profile());
    logChoice();
    session.setVolume(services.stream.volume());

    followConnectLog(target);
    log::info("[ARISA] the picture is for the {}{}", screen == play::Screen::Tv ? "TV" : "handheld screen",
        services.streamState.lightened() ? ", made lighter for this network" : "");
    log::info("[ARISA] starting stream to {}: {}, {}, vpn {}, waking wait {}s, our last session {}", target.getHostName(),
        target.isRemote() ? "over PSN" : throughTunnel ? "through the VPN" : "on the local network",
        target.isAwake() ? "seen awake" : target.isStandby() ? "seen in rest mode" : "not seen",
        network::ui::TunnelControl::describe(tunnel.view().get()), services.networkSettings.wakingWaitSeconds(),
        ourSession ? "may still be open" : "is closed");
    if (!prepareController())
    {
        endAttempt();
        fail(services.strings.text("akira/stream/failed_init_controller"), returning.has_value());
        return;
    }

    play::StreamLauncher launcher(session, services.platform, services.preferences, services.accounts,
        services.dispatcher, services.core);
    auto opened = launcher.open(target, weak_from_this(), handover, services.streamState.picture(), route.context());
    if (!opened)
    {
        log::error("[ARISA] the stream could not start: failure {}", static_cast<int>(opened.error()));
        session.freeVideo();
        endAttempt();
        fail(services.strings.format("akira/connection/connect_failed_title", services.strings.text(failureKey(opened.error()))),
            returning.has_value());
        return;
    }

    connection = std::move(*opened);
    backgroundPause.emplace();
    host = &target;
    lastConsole = target.getHostName();
    sessionStarted = false;
    loginPinEntered = false;
    controls = play::StreamControls();
    controls.offerSleep(true);
    session.setStatsOverlayMode(overlayMode(services.stream.diagnostics().level));
    controls.showStats(session.getStatsOverlayMode());
    hud.restart(services.stream.diagnostics());
    logPads();
    if (couch.table && couch.model)
    {
        controls.offerPlayers();
        controls.enablePlayers(true);
        couch.table->attach(connection, target.isPS5());
    }
    flow.restart(std::chrono::seconds(services.networkSettings.wakingWaitSeconds()), ourSession);
    loggedNotice = play::ConnectFlow::Notice::None;
    showConnecting(target.getHostName());
}

auto StreamDriver::waitsForTunnel(consoles::Host& target, libchiaking::play::ConsoleHandover handover) -> bool
{
    if (target.isRemote() || !tunnel.recovering(std::chrono::system_clock::now()))
        return false;
    log::info("[ARISA] waiting for the WireGuard tunnel before connecting to {}", target.getHostName());
    lastConsole = target.getHostName();
    tunnelWait = TunnelWait{ .target = &target, .handover = handover, .since = Clock::now() };
    timeline.enter("waiting for the VPN");
    showConnecting(target.getHostName());
    followTunnel();
    return true;
}

void StreamDriver::followTunnel()
{
    const auto waited = std::chrono::duration_cast<std::chrono::seconds>(Clock::now() - tunnelWait->since);
    const bool late = waited >= tunnelPatience;
    if (tunnel.recovering(std::chrono::system_clock::now()) && !late)
    {
        play::ui::ConnectingScreen::Progress shown = play::ui::ConnectingScreen::progressOf(
            play::ConnectFlow::Ring{ .labelKey = "akira/connection/wait_tunnel",
                .index = 1,
                .total = play::ConnectFlow::stageCount,
                .detailKey = "akira/connection/wait_tunnel_detail",
                .waited = static_cast<int>(waited.count()),
                .patience = static_cast<int>(tunnelPatience.count()) },
            lastConsole, services.strings);
        if (returning)
        {
            shown.title = services.strings.text(returning->titleKey());
            shown.promise = services.strings.text(returning->promiseKey());
            shown.stoppable = returning->stoppable(Clock::now());
        }
        model.stage(std::move(shown));
        return;
    }
    if (late)
    {
        log::warning("[ARISA] the WireGuard tunnel did not come back; connecting without waiting for it");
        tunnel.stopHolding();
    }
    const TunnelWait held = *std::exchange(tunnelWait, std::nullopt);
    open(*held.target, held.handover);
}

auto StreamDriver::restartedForTunnel() -> bool
{
    // A connection keeps using the tunnel it was given: once that is gone
    // neither a try nor a game can go on, and it is not reopened under them.
    if (!throughTunnel || video == Video::starting || services.wireGuard.isConnected() || !recovery.restart(Clock::now()))
        return false;
    log::warning("[ARISA] the VPN went away while {}; reopening it and starting again, {} left",
        video == Video::shown ? "playing" : "connecting", recovery.restartsLeft());
    comeBack(Why::Vpn, true);
    return true;
}

void StreamDriver::comeBack(Why why, bool keepsAnalysis)
{
    // A return that fails and is tried again is still the one the player was told about.
    if (!returning)
        returning.emplace(why, Clock::now());
    consoles::Host* const target = host ? host : services.hosts.find(lastConsole);
    comesBack = keepsAnalysis;
    connection->leave(false);
    stop();
    openAgain(why, target);
}

void StreamDriver::openAgain(Why why, consoles::Host* target)
{
    if (connection)
        return;
    if (!returning)
        returning.emplace(why, Clock::now());
    if (!target)
    {
        log::warning("[ARISA] {} is not in the list any more; the game cannot come back", lastConsole);
        typedPin.reset();
        fail(services.strings.format("akira/connection/return_failed", services.strings.text("akira/connection/fail_find")), false);
        return;
    }
    timeline.start("getting ready again");
    if (!discoveryHold)
        discoveryHold.emplace(services.discoveryGate);
    showConnecting(target->getHostName());
    open(*target, libchiaking::play::ConsoleHandover::just_left);
}

auto StreamDriver::returned() -> bool
{
    return std::exchange(returning, std::nullopt).has_value();
}

void StreamDriver::showConnecting(const std::string& console)
{
    play::ui::ConnectingScreen::Progress shown{ .console = console };
    if (returning)
        shown = play::ui::ConnectingScreen::progressOf(*returning, flow, console, services.strings);
    model.connecting(std::move(shown));
}

auto StreamDriver::withoutTunnel(const consoles::Host& target) const -> bool
{
    const network::ui::TunnelControl::Status& vpn = tunnel.view().get();
    return !target.isRemote() && vpn.configured && !vpn.connected && !target.isAwake() && !target.isStandby();
}

auto StreamDriver::unreachableText(const consoles::Host* target) const -> std::optional<std::string>
{
    if (!target || !withoutTunnel(*target))
        return std::nullopt;
    return services.strings.text(tunnel.view().get().mode == network::TunnelMode::Manual ? "akira/connection/fail_vpn_off"
                                                                                       : "akira/connection/fail_vpn_away");
}

auto StreamDriver::networkUse() const -> network::ui::TunnelControl::Use
{
    using Use = network::ui::TunnelControl::Use;
    if (connection)
        return Use::Playing;
    return tunnelWait || preparing || picker || fileLogQuestion ? Use::Starting : Use::Idle;
}

void StreamDriver::tick()
{
    if (couchVisible())
        couch.model->tick(Clock::now());
    if (services.developer.padLog())
        followPads();
    if (tunnelWait)
        followTunnel();
    if (!connection)
        return;

    followStage();
    if (!connection)
        return;

    if (video != Video::shown)
    {
        if (!restartedForTunnel())
            model.stage(connectingProgress());
        return;
    }

    if (restartedForTunnel())
        return;
    followTrouble();
    followScreen();
    if (!busy())
        followMenu();
    hud.sample();
    followLink();
    showBanner();
    followAnalysis();
    if (!connection)
        return;
    followBatteries();
    if (Clock::now() >= healthAt)
        logHealth();
    if (const std::optional<play::DiagnosticsAppearance> chosen = hud.follow())
        showDiagnostics(*chosen);

    if (!services.session.get().mainLoop())
    {
        log::warning("[ARISA] the session main loop stopped");
        connection->leave(false);
        stop();
        fail(services.strings.format("akira/stream/session_ended", services.strings.text("akira/stream/quit_stream_unknown")), true);
    }
}

auto StreamDriver::busy() const -> bool
{
    return dock || prompt || passcode || picker || confirmLeave || loginPin || trouble || screenQuestion;
}

void StreamDriver::followTrouble()
{
    if (recovery.trouble() == play::GameRecovery::Trouble::None)
    {
        troubleKnown = false;
        if (trouble)
        {
            trouble.reset();
            resumeAfterUi();
        }
        return;
    }
    weakLink.interrupt();
    offerUntil.reset();
    describeTrouble();
    if (!trouble && !troubleKnown && !busy())
        askAboutTrouble();
}

void StreamDriver::describeTrouble()
{
    const std::string console = host ? host->getHostName() : lastConsole;
    const auto seconds = recovery.troubledFor(Clock::now()).count();
    play::ui::GameNotice told{ .symbol = "wifi_off", .working = true };
    if (recovery.trouble() == play::GameRecovery::Trouble::Silent)
    {
        told.title = services.strings.text("akira/stream/link_lost");
        told.detail = services.networkSettings.autoReconnect()
            ? services.strings.format("akira/stream/link_lost_detail", console, seconds)
            : services.strings.format("akira/stream/link_again_detail", seconds);
    }
    else
    {
        // The connection flow knows what the console answers meanwhile.
        const play::ConnectFlow::Ring ring = flow.ring();
        told.title = services.strings.format("akira/stream/link_again", console);
        told.detail = flow.notice() == play::ConnectFlow::Notice::None || !ring.labelKey
            ? services.strings.format("akira/stream/link_again_detail", seconds)
            : services.strings.text(ring.labelKey) + "\n" + services.strings.format("akira/stream/link_again_detail", seconds);
    }
    if (told != notice.get())
        notice.set(std::move(told));
}

void StreamDriver::askAboutTrouble()
{
    const auto run = [weak = weak_from_this()](void (StreamDriver::*then)()) {
        return [weak, then] {
            if (const auto self = weak.lock())
                ((*self).*then)();
        };
    };
    std::vector<play::ui::GameQuestion::Answer> answers;
    answers.push_back({ .label = services.strings.text("akira/stream/link_wait"), .key = "trouble.wait", .chosen = run(&StreamDriver::troubleAnswered) });
    answers.push_back({ .label = services.strings.text("akira/stream/link_restart"), .key = "trouble.restart", .chosen = run(&StreamDriver::restartAsked) });
    answers.push_back({ .label = services.strings.text("akira/stream/link_quit"), .key = "trouble.quit", .chosen = [weak = weak_from_this()] {
                           // A console that cannot be heard cannot be told to rest.
                           if (const auto self = weak.lock())
                               self->finishLeave(false);
                       } });
    pauseForUi();
    banner.reset();
    trouble.emplace(modal(composition::Element(play::ui::GameQuestion("trouble", notice, std::move(answers)))));
    log::info("[ARISA] telling the player that the game lost its connection");
}

void StreamDriver::restartAsked()
{
    if (!connection)
        return;
    log::info("[ARISA] the player starts the game again");
    recovery.restartAsked();
    comeBack(Why::Connection, true);
}

void StreamDriver::troubleAnswered()
{
    trouble.reset();
    troubleKnown = true;
    resumeAfterUi();
}

void StreamDriver::followLink()
{
    const Clock::time_point now = Clock::now();
    if (now < linkAt)
        return;
    linkAt = now + linkEvery;
    const bool measuring = analysis.running();
    if (recovery.trouble() != play::GameRecovery::Trouble::None)
    {
        // A cut says nothing about how much the network carries, unless it comes back with the same picture. A VPN
        // that went away is another matter.
        linkMeter.interrupt(now);
        tellCut();
    }
    else
    {
        cutTold = false;
        // The picture stands still under a menu.
        if (busy())
            linkMeter.interrupt(now);
        else if (const auto window = linkMeter.sample(services.session.get().getStreamStats(), now))
        {
            if (measuring)
                log::info("[AUTO] window: {:.1f} Mbps, {:.0f} ms (up to {:.0f}), {:.1f}% lost, {} pictures lost, decoding {:.1f} ms{}",
                    window->receivedMbps, window->roundTrip, window->slowRoundTrip, window->lossPercent, window->picturesLost,
                    window->decodeMs, window->overloaded ? ", too slow" : "");
            analysis.learn(*window, now);
        }
    }
    if (measuring && !analysis.running())
        analysed();
    if (recovery.trouble() != play::GameRecovery::Trouble::None)
        return;
    if (measuring)
    {
        weakLink.interrupt();
        return;
    }
    if (offerUntil && now >= *offerUntil)
        offerUntil.reset();
    if (!weakLink.sample(hud.report().networkSuffers(), now) || busy())
        return;
    const std::optional<play::StreamPicture> lighter = services.streamState.picture().lighter();
    if (!lighter)
        return;
    log::info("[ARISA] the network has been weak for a while; offering {}: {}", play::toString(lighter->resolution),
        play::StreamSummary(services.session.get().getStreamStats()).line());
    offerUntil = now + offerLasts;
    notice.set(play::ui::GameNotice{ .title = services.strings.text("akira/stream/weak_title"),
        .detail = services.strings.format("akira/stream/weak_detail", play::toString(lighter->resolution)), .symbol = "warning" });
}

void StreamDriver::tellCut()
{
    if (!std::exchange(cutTold, true) && (!throughTunnel || services.wireGuard.isConnected()))
        analysis.cut(Clock::now());
}

void StreamDriver::showBanner()
{
    const bool wanted = !busy() && (offerUntil || (troubleKnown && recovery.trouble() != play::GameRecovery::Trouble::None));
    if (!wanted)
    {
        banner.reset();
        return;
    }
    if (!banner)
        banner.emplace(bannerOver(notice));
}

auto StreamDriver::bannerOver(const play::ui::GameNotice::Shown& told) -> runtime::OverlayHandle
{
    return stage.overlays().show(composition::OverlayLayer::hud, play::ui::GameBanner(told),
        runtime::OverlayBehaviour{
            .input = composition::OverlayInput::passthrough,
            .alignment = composition::Alignment::top,
            .transition = ::arisa::motion::Transition::opacity(),
        });
}

void StreamDriver::followAnalysis()
{
    const Clock::time_point now = Clock::now();
    // A menu is not taken away from under the player; a lost connection has nothing to lose.
    if ((!busy() || trouble) && analysis.due(now))
    {
        log::info("[AUTO] asking the console for another picture");
        comeBack(analysis.running() ? Why::OtherPicture : Why::BestPicture, true);
        return;
    }
    const std::optional<play::AnalysisRun::Told> told = busy() || banner ? std::nullopt : analysis.told(now);
    if (!told)
    {
        analysisBanner.reset();
        return;
    }
    if (play::ui::GameNotice words = play::ui::AnalysisWords(*told, services.strings).notice(); words != analysisNotice.get())
        analysisNotice.set(std::move(words));
    if (!analysisBanner)
        analysisBanner.emplace(bannerOver(analysisNotice));
}

void StreamDriver::analysed()
{
    services.store.save();
    picture.measured();
    const play::StreamProfile way = services.streamState.profile();
    const std::vector<play::PictureScore::Rated> ranked = services.autoPicture.ranking(way);
    for (const play::PictureScore::Rated& each : ranked | std::views::take(5))
        log::info("[AUTO] rated {:.3f}: {} at {} fps and {} kbps, image {:.2f}, steadiness {:.2f}, reaction {:.2f}", each.total,
            play::toString(each.picture.resolution), play::toInt(each.picture.fps), each.picture.bitrate, each.image, each.steadiness, each.reaction);
    logChoice(services.autoPicture.choose(way));
}

void StreamDriver::analyse()
{
    if (!connection || !host)
        return;
    log::info("[AUTO] the player asks for an analysis");
    picture.setAutomatic(true);
    analysis.ask();
    restart(Why::Analysis);
}

void StreamDriver::stopAnalysis()
{
    log::info("[AUTO] the player stops the analysis");
    analysis.giveUp();
    resume();
}

void StreamDriver::followScreen()
{
    const play::Screen now = services.platform.display().docked() ? play::Screen::Tv : play::Screen::Handheld;
    if (now != screen)
    {
        screen = now;
        screenSince = Clock::now();
        log::info("[ARISA] the game moved to the {}", now == play::Screen::Tv ? "TV" : "handheld screen");
        if (screenQuestion)
            screenAnswered(false);
        return;
    }
    if (!screenSince || Clock::now() - *screenSince < screenSettles || busy() || analysis.running() || recovery.trouble() != play::GameRecovery::Trouble::None)
        return;
    screenSince.reset();
    // Too much detail for the small screen is no loss; too little shows on a TV.
    const play::StreamPicture better = services.streamState.wanted(play::shownOn(services.streamState.profile(), now));
    if (now != play::Screen::Tv || services.streamState.lightened()
        || play::toInt(better.resolution) <= play::toInt(services.streamState.picture().resolution))
        return;
    const std::string wanted = play::toString(better.resolution);
    screenNotice.set(play::ui::GameNotice{ .title = services.strings.format("akira/stream/tv_title", wanted),
        .detail = services.strings.text("akira/stream/tv_message") });
    const auto answer = [weak = weak_from_this()](bool change) {
        return [weak, change] {
            if (const auto self = weak.lock())
                self->screenAnswered(change);
        };
    };
    std::vector<play::ui::GameQuestion::Answer> answers;
    answers.push_back({ .label = services.strings.text("akira/stream/tv_keep"), .key = "tv.keep", .chosen = answer(false) });
    answers.push_back({ .label = services.strings.format("akira/stream/tv_change", wanted), .key = "tv.change", .chosen = answer(true) });
    pauseForUi();
    screenQuestion.emplace(modal(composition::Element(play::ui::GameQuestion("tv", screenNotice, std::move(answers)))));
}

void StreamDriver::screenAnswered(bool change)
{
    screenQuestion.reset();
    if (change)
        restart(Why::Television);
    else
        resumeAfterUi();
}

void StreamDriver::followBatteries()
{
    if (!couch.table || Clock::now() < batteriesAt)
        return;
    batteriesAt = Clock::now() + batteriesEvery;
    for (const std::string& pad : batteries.follow(couch.table->pads()))
        notifier.notify(services.strings.format("akira/stream/pad_low", pad));
}

void StreamDriver::followStage()
{
    stage.follow();
    if (window.takeVideoStart() && video == Video::off)
        video = Video::starting;
    if (const std::optional<std::string> refused = stage.takeRefusal())
    {
        log::error("[ARISA] the stream could not take over the display: {}", *refused);
        connection->leave(false);
        stop();
        fail(services.strings.format("akira/stream/session_ended", *refused), returning.has_value());
        return;
    }
    if (video == Video::starting && stage.embedded())
        enterVideo();
}

void StreamDriver::enterVideo()
{
    if (video == Video::shown)
        return;
    video = Video::shown;
    if (sessionStarted)
        returning.reset();
    stopConnectLog();
    padsOwned.emplace(stage.blockInput());
    services.platform.display().streaming(true);
    screenKeptOn = stage.keepScreenOn();
    model.streaming();
    hud.claimTouches();
    if (play::InputManager* input = services.session.get().getInputManager())
        input->setScreenshotChord(services.appSettings.screenshotChord());
    if (!dock)
        hud.show();
    healthAt = Clock::now() + healthEvery;
    weakLink.begin(Clock::now());
    analysis.shown(Clock::now());
    log::info("[ARISA] from the press to the picture, {}", timeline.line());
    log::info("[ARISA] video owns the screen; akira presents and the overlay is embedded");
}

void StreamDriver::logPads() const
{
    if (!couch.table)
        return;
    for (const play::CouchTable::Pad& pad : couch.table->pads())
        log::info("[PADS] {} is \"{}\"{}{}, {:04X}:{:04X}, triggers {}, touchpad {}, motion {}", static_cast<std::uint32_t>(pad.id), pad.label,
            pad.handheld ? ", handheld" : "", pad.primary ? ", player 1" : "", pad.vendor, pad.product, pad.triggers, pad.touchpad, pad.motion);
}

void StreamDriver::followPads()
{
    using namespace std::chrono_literals;
    if (!couch.table || Clock::now() < padsAt)
        return;
    padsAt = Clock::now() + 1s;
    std::vector<play::CouchTable::Pad> now = couch.table->pads();
    if (now == loggedPads)
        return;
    loggedPads = std::move(now);
    log::info("[PADS] {} connected", loggedPads.size());
    logPads();
    for (const play::CouchTable::Pad& pad : loggedPads)
        for (const int level : pad.batteries)
            log::info("[PADS] battery of {}: {}", static_cast<std::uint32_t>(pad.id), level);
}

namespace {

auto inWords(play::AutoPicture::Choice::Why why) -> const char*
{
    using Why = play::AutoPicture::Choice::Why;
    switch (why)
    {
        case Why::Unknown: return "never measured";
        case Why::Trying: return "being measured";
        case Why::Best: return "best for this screen";
        case Why::NetworkLimit: return "the network fails with more";
        case Why::SwitchLimit: return "the Switch is too slow for more";
        case Why::Unsteady: return "the network fails whatever is asked";
    }
    return "unknown";
}

}

void StreamDriver::logChoice()
{
    if (const std::optional<play::AutoPicture::Choice>& chosen = services.streamState.chosen())
        logChoice(*chosen);
}

void StreamDriver::logChoice(const play::AutoPicture::Choice& chosen)
{
    log::info("[AUTO] {} at {} fps and {} kbps shown on {} lines, sharpening {}%: {}{}; image {}, steadiness {}, reaction {}; "
              "connection {} of 4, {} min known, {:.0f} ms (up to {:.0f}), {:.1f}% lost, {:.1f} Mbps received",
        play::toString(chosen.picture.resolution), play::toInt(chosen.picture.fps), chosen.picture.bitrate, chosen.screenLines,
        chosen.sharpening, inWords(chosen.why), chosen.partial ? ", from a picture that hardly moved" : "", chosen.image, chosen.steadiness,
        chosen.reaction, 4 - static_cast<int>(chosen.level), chosen.minutes, chosen.reading.roundTrip, chosen.reading.slowRoundTrip, chosen.reading.lossPercent,
        chosen.reading.receivedMbps);
}

void StreamDriver::keepLearned()
{
    // Half an analysis is not worth keeping in place of a whole one.
    if (analysis.running())
        return;
    services.store.save();
    picture.measured();
    if (services.autoPicture.enabled())
        logChoice(services.autoPicture.choose(services.streamState.profile()));
}

void StreamDriver::logHealth()
{
    healthAt = Clock::now() + healthEvery;
    log::info("[STREAM] {}", play::StreamSummary(services.session.get().getStreamStats()).line());
}

void StreamDriver::followMenu()
{
    play::InputManager* input = services.session.get().getInputManager();
    const bool touched = input != nullptr && input->menuTouched();
    const bool held = touched || (input != nullptr && input->menuHeld());
    const play::MenuHold::Clock::time_point now = play::MenuHold::Clock::now();
    const bool opens = menuHold.update(held, now, touched ? play::MenuHold::touchTime : play::MenuHold::buttonTime);
    showHold(touched ? 0.0F : menuHold.progress(now));
    if (std::exchange(loggedHold, held) != held && services.developer.padLog())
        log::info("[PADS] menu {} {}", touched ? "touch" : "buttons", held ? "held" : "released");
    if (opens)
    {
        log::info("[ARISA] the menu was asked for by {}", touched ? "touch" : "the controller");
        openDock();
    }
}

void StreamDriver::showHold(float progress)
{
    if (progress <= 0.0F)
    {
        holdHint.reset();
        return;
    }
    holdProgress.set(progress);
    if (!holdHint)
        holdHint.emplace(stage.overlays().show(composition::OverlayLayer::hud,
            play::ui::MenuHoldHint(holdProgress, services.strings),
            runtime::OverlayBehaviour{
                .input = composition::OverlayInput::passthrough,
                .alignment = composition::Alignment::top,
                .transition = ::arisa::motion::Transition::opacity(),
            }));
}

void StreamDriver::openDock(std::optional<play::StreamControls::Control> opening)
{
    play::Session& session = services.session.get();
    holdHint.reset();
    connection->setInputSuppressed(true);
    session.setVideoPaused(true);
    session.muteHaptics(true);
    if (!padsOwned)
        padsOwned.emplace(stage.blockInput());
    dockInput.emplace(stage.passInput(play::ui::StreamDock::passedButtons, play::ui::StreamDock::passedInput));
    hud.hide();
    hud.keepPosition();
    if (couch.model)
        couch.model->refresh();
    const bool players = couch.model && host;
    std::optional<play::StreamPicture> lighter;
    if (analysis.running())
        offerUntil.reset();
    else if (offerUntil || diagnostics().networkSuffers())
        lighter = services.streamState.picture().lighter();
    dock.emplace(stage.overlays().show(composition::OverlayLayer::dialog,
        play::ui::StreamDock(
            play::ui::StreamDock::Session{
                .console = host ? host->getHostName() : lastConsole,
                .controls = controls.controls(),
                .sleepOffered = controls.offersSleep(),
                .homeOffered = host != nullptr,
                .diagnostics = services.stream.diagnostics(),
                .players = players,
                .opening = opening,
                .profile = play::shownOn(services.streamState.profile(), screen),
                .lighter = lighter,
                .lighterFirst = offerUntil.has_value(),
                .analysing = analysis.running(),
                .automatic = services.streamState.chosen()
                    && services.streamState.picture() == services.autoPicture.choose(services.streamState.profile()).picture,
                .help = &help,
            },
            *this, controlOptions, &picture, &sound, mapping, couch.model, services.strings),
        runtime::OverlayBehaviour{
            .input = composition::OverlayInput::modal,
            .alignment = composition::Alignment::bottom,
        }));
    offerUntil.reset();
    log::info("[ARISA] stream dock opened");
}

void StreamDriver::closeDock()
{
    mapping.cancel();
    if (couch.model)
        couch.model->close();
    if (arrivalDock && couch.table)
        couch.table->resolveArrival();
    arrivalDock = false;
    const bool wasOpen = dock.has_value();
    dock.reset();
    dockInput.reset();
    if (wasOpen)
        services.session.get().muteHaptics(false);
    if (wasOpen && video == Video::shown && connection)
        hud.show();
}

void StreamDriver::resume()
{
    if (!connection)
        return;
    closeDock();
    services.session.get().setVideoPaused(false);
    connection->setInputSuppressed(false);
    log::info("[ARISA] stream resumed");
}

auto StreamDriver::offersRest() const -> bool
{
    return sessionStarted && services.appSettings.sleepOnExit() && host && controls.offersSleep();
}

void StreamDriver::leave(bool rest)
{
    if (!connection || confirmLeave)
        return;
    if (!rest && offersRest())
    {
        askRest();
        return;
    }
    finishLeave(rest);
}

void StreamDriver::askRest()
{
    const std::string console = host ? host->getHostName() : lastConsole;
    std::vector<Confirmation::Choice> choices;
    choices.push_back(Confirmation::Choice{ .label = services.strings.text("akira/stream/keep_on"),
        .chosen = [weak = weak_from_this()] {
            if (const auto self = weak.lock())
                self->finishLeave(false);
        },
        .key = "leave-confirm.keep" });
    choices.push_back(Confirmation::Choice{ .label = services.strings.text("akira/stream/turn_off"),
        .chosen = [weak = weak_from_this()] {
            if (const auto self = weak.lock())
                self->finishLeave(true);
        },
        .emphasis = Confirmation::Emphasis::Prominent,
        .key = "leave-confirm.turn-off" });
    confirmLeave.emplace(modal(Confirmation(services.strings.format("akira/stream/turn_off_title", console),
        services.strings.text("akira/stream/turn_off_message"), std::move(choices),
        [weak = weak_from_this()] {
            if (const auto self = weak.lock())
                self->confirmLeave.reset();
        })
                                   .dimmed("leave-confirm")));
    log::info("[ARISA] asking whether {} should rest", console);
}

void StreamDriver::finishLeave(bool rest)
{
    confirmLeave.reset();
    if (!connection)
        return;
    log::info("[ARISA] leaving the stream, rest={}", rest);
    if (rest && host)
        host->setPresence(libchiaking::consoles::Presence::rest_mode);
    const std::string console = host ? host->getHostName() : lastConsole;
    connection->leave(rest);
    stop();
    notifier.notify(services.strings.format(rest ? "akira/stream/going_to_rest" : "akira/stream/disconnected_from", console));
}

void StreamDriver::cancel()
{
    analysis.forgetAsking();
    analysis.giveUp();
    const bool wasPlaying = returned();
    const auto tell = [this, wasPlaying] {
        notifier.notify(wasPlaying ? services.strings.format("akira/stream/disconnected_from", lastConsole)
                                   : services.strings.text("akira/connection/cancelled"));
    };
    if (!connection && (preparing || discoveryHold || tunnelWait))
    {
        log::info("[ARISA] connection cancelled before the stream started");
        endAttempt();
        tell();
        return;
    }
    if (!connection)
        return;
    log::info("[ARISA] connection cancelled");
    connection->leave(false);
    stop();
    tell();
}

void StreamDriver::reconnect()
{
    openAgain(Why::Connection, services.hosts.find(lastConsole));
}

void StreamDriver::restart(Why why)
{
    if (!connection || !host)
        return;
    log::info("[ARISA] restarting the stream with new settings");
    services.streamState.lighten(std::nullopt);
    comeBack(why, false);
}

void StreamDriver::lighten()
{
    if (!connection || !host)
        return;
    const play::StreamPicture before = services.streamState.picture();
    const std::optional<play::StreamPicture> next = before.lighter();
    if (!next)
        return;
    log::info("[ARISA] asking for a lighter picture, {} at {} kbps instead of {} at {} kbps", play::toString(next->resolution),
        next->bitrate, play::toString(before.resolution), before.bitrate);
    services.streamState.lighten(next);
    comeBack(Why::Lighter, false);
}

void StreamDriver::goHome()
{
    if (!connection)
        return;
    if (!services.session.get().goHome())
    {
        notifier.notify(services.strings.text("akira/stream_menu/go_home_refused"));
        return;
    }
    log::info("[ARISA] asked the console to go to its Home screen");
}

void StreamDriver::tuneColour(play::ColourAdjustments colour)
{
    services.session.get().setColour(colour);
}

void StreamDriver::tuneVolume(play::Volume volume)
{
    services.session.get().setVolume(volume);
}

void StreamDriver::resetMotion()
{
    if (play::InputManager* input = services.session.get().getInputManager())
        input->resetMotionControls();
}

void StreamDriver::showDiagnostics(play::DiagnosticsAppearance appearance)
{
    const play::StatsOverlayMode mode = overlayMode(appearance.level);
    services.session.get().setStatsOverlayMode(mode);
    controls.showStats(mode);
    hud.appear(appearance);
    if (services.stream.diagnostics() == appearance)
        return;
    services.stream.setDiagnostics(appearance);
    services.store.save();
}

auto StreamDriver::overlayMode(play::DiagnosticsAppearance::Level level) -> play::StatsOverlayMode
{
    switch (level)
    {
        case play::DiagnosticsAppearance::Level::Off: return play::StatsOverlayMode::Off;
        case play::DiagnosticsAppearance::Level::Compact: return play::StatsOverlayMode::Compact;
        case play::DiagnosticsAppearance::Level::Standard:
        case play::DiagnosticsAppearance::Level::Full: break;
    }
    return play::StatsOverlayMode::Full;
}

auto StreamDriver::diagnostics() -> play::DiagnosticsReport
{
    return hud.report();
}

void StreamDriver::focusChanged(bool focused)
{
    if (!focused || !connection)
        return;
    if (!play::StreamRecovery::watchesFocus(services.networkSettings.autoReconnect(), sessionStarted))
        return;
    const bool alive = play::StreamRecovery::sessionAlive(connection->state());
    if (!play::StreamRecovery::lost(video == Video::shown, alive))
        return;
    if (recovery.restart(Clock::now()))
    {
        log::info("[ARISA] the stream died while the app was in the background; starting it again, {} left", recovery.restartsLeft());
        comeBack(Why::Connection, true);
        return;
    }
    log::info("[ARISA] the stream died while the app was in the background");
    static_cast<void>(returned());
    connection->leave(false);
    stop();
    model.ended(ShellModel::Ending{ .title = services.strings.text("akira/stream/disconnected_reconnect"),
        .reconnect = true });
}

void StreamDriver::stop()
{
    recovery.ended();
    if (!std::exchange(comesBack, false))
        analysis.giveUp();
    trouble.reset();
    screenQuestion.reset();
    banner.reset();
    analysisBanner.reset();
    offerUntil.reset();
    troubleKnown = false;
    if (video == Video::shown)
    {
        logHealth();
        keepLearned();
    }
    if (connection && host)
        sessionHold.left(host->getHostName(), Clock::now());
    confirmLeave.reset();
    loginPin.reset();
    stopConnectLog();
    closeDock();
    passcode.reset();
    prompt.reset();
    closePicker();
    pausedForPasscode = false;
    if (couch.model)
        couch.model->reset();
    if (couch.table)
        couch.table->detach();
    hud.hide();
    hud.keepPosition();
    if (video == Video::shown)
        services.session.get().claimTouches(nullptr);
    padsOwned.reset();
    holdHint.reset();
    screenKeptOn.reset();
    stage.close();
    if (video == Video::shown)
        services.platform.display().streaming(false);
    video = Video::off;
    sessionStarted = false;
    services.streamState.setActive(false);
    connection.reset();
    backgroundPause.reset();
    services.session.get().freeVideo();
    host = nullptr;
    menuHold = play::MenuHold();
    endAttempt();
    log::info("[ARISA] stream stopped; {}", returning ? "it comes back" : "back on the console list");
}

void StreamDriver::endAttempt()
{
    closePicker();
    fileLogQuestion.reset();
    pending = nullptr;
    asking = nullptr;
    tunnelWait.reset();
    preparing.reset();
    typedPin.reset();
    stopConnectLog();
    if (controllerReady)
        services.session.get().freeController();
    controllerReady = false;
    discoveryHold.reset();
    // The home screen is no part of a game that comes back.
    if (returning)
        return;
    model.home();
    if (ended)
        ended();
}

void StreamDriver::fail(const std::string& text, bool offerReconnect)
{
    analysis.forgetAsking();
    analysis.giveUp();
    if (returned())
    {
        discoveryHold.reset();
        if (ended)
            ended();
    }
    const std::size_t split = text.find("\n\n");
    model.ended(ShellModel::Ending{
        .title = split == std::string::npos ? text : text.substr(0, split),
        .message = split == std::string::npos ? std::string() : text.substr(split + 2),
        .reconnect = offerReconnect,
    });
}

void StreamDriver::onConnectProgress(const libchiaking::play::ConnectProgress& progress)
{
    log::info("[ARISA] connecting, {}", play::ConnectWords::of(progress));
    if (progress.reconnecting && video == Video::shown)
    {
        if (recovery.trouble() != play::GameRecovery::Trouble::Reconnecting)
            log::warning("[ARISA] the game lost its connection after {} s without it; the engine is opening another",
                recovery.troubledFor(Clock::now()).count());
        recovery.reconnecting(Clock::now());
    }
    flow.follow(progress);
    timeline.follow(progress);
    if (const play::ConnectFlow::Notice notice = flow.notice(); std::exchange(loggedNotice, notice) != notice)
        log::info("[ARISA] the screen says: {}", play::ConnectWords::of(notice));
}

auto StreamDriver::failureKey(play::StreamLauncher::Failure failure) -> const char*
{
    switch (failure)
    {
        case play::StreamLauncher::Failure::NotRegistered: return "akira/connection/fail_regist";
        case play::StreamLauncher::Failure::Worker: return "akira/connection/failed_create_thread";
        case play::StreamLauncher::Failure::NoPreferences:
        case play::StreamLauncher::Failure::Codec:
        case play::StreamLauncher::Failure::Video: break;
    }
    return "akira/connection/fail_generic";
}

void StreamDriver::onPlaying()
{
    flow.connected();
    sessionStarted = true;
    const bool back = recovery.trouble() != play::GameRecovery::Trouble::None || recovery.regaining() || returning;
    // It is on and plays, whatever was seen of it before: the card must not offer to wake it afterwards.
    if (host)
        host->setPresence(libchiaking::consoles::Presence::ready);
    if (back)
        log::info("[ARISA] the game is back");
    recovery.playing(Clock::now());
    linkMeter.begin(Clock::now());
    if (typedPin && host)
        consoles::ConsoleActions(services.hosts, services.store, services.accounts, services.developer, services.wireGuard,
            services.core)
            .setConsolePin(*host, *std::exchange(typedPin, std::nullopt));
    log::info("[ARISA] session playing");
    const bool best = returning && returning->why() == Why::BestPicture;
    if (video == Video::shown)
        returning.reset();
    // The analysis has its own words at the same place.
    if (best || analysis.told(Clock::now()))
        return;
    notifier.notify(back ? services.strings.text("akira/stream/link_back")
                         : services.strings.format("akira/stream/connected_to", host ? host->getHostName() : lastConsole));
}

void StreamDriver::onSilence(bool silent)
{
    if (!connection)
        return;
    const play::GameRecovery::Trouble before = recovery.trouble();
    const auto lasted = recovery.troubledFor(Clock::now());
    recovery.silent(silent, Clock::now());
    if (recovery.trouble() == before)
        return;
    if (silent)
        log::warning("[ARISA] nothing has arrived from the console for {} s", play::GameRecovery::noticedAfter.count());
    else
        log::info("[ARISA] the console is heard again after {} s", lasted.count());
}

void StreamDriver::onEnded(const libchiaking::play::Outcome& outcome)
{
    if (!connection)
        return;
    const play::SessionEnding ending(outcome, play::SessionEnding::Situation{
        .loginPinEntered = loginPinEntered,
        .duringConnect = video != Video::shown,
        .consoleAwake = host && host->isAwake(),
        .primaryPs4 = host && host->facts().primaryPs4,
        .waking = flow.notice() == play::ConnectFlow::Notice::Waking,
    });
    const std::string reason = services.strings.text(ending.reasonKey());
    // Losing a game that was running is worth one press to get back, not a walk through the list.
    const bool wasPlaying = sessionStarted && !ending.duringConnect();
    const std::string_view failureKey = ending.connectFailureKey();
    const std::optional<std::string> noWay =
        failureKey == "akira/connection/fail_unreachable" || failureKey == "akira/connection/fail_still_waking"
        ? unreachableText(host)
        : std::nullopt;
    const std::string failure = noWay ? *noWay : ending.explained(services.strings.text(failureKey));
    log::info("[ARISA] the session is over {}: {}; vpn {}", ending.duringConnect() ? "before it played" : "after it played",
        play::ConnectWords::of(outcome), network::ui::TunnelControl::describe(tunnel.view().get()));
    if (ending.duringConnect())
        log::info("[ARISA] no picture after {}", timeline.line());
    if (ending.verdict() == play::SessionEnding::Verdict::Reconnect)
    {
        log::info("[ARISA] the first login PIN was entered; reconnecting once");
        loginPinEntered = false;
        std::optional<libchiaking::AccessCode> typed = std::exchange(typedPin, std::nullopt);
        comesBack = true;
        stop();
        typedPin = std::move(typed);
        openAgain(Why::Pin, services.hosts.find(lastConsole));
        return;
    }
    const bool lost = wasPlaying && ending.dropped();
    if (lost && services.networkSettings.autoReconnect() && recovery.restart(Clock::now()))
    {
        log::info("[ARISA] starting the game again, {} left", recovery.restartsLeft());
        tellCut();
        comeBack(Why::Connection, true);
        return;
    }
    const bool regaining = recovery.regaining() || returning;
    // Nothing answered: whatever was seen of it before says nothing any more, until it is found again.
    if (host && ending.duringConnect() && failureKey == "akira/connection/fail_unreachable")
        host->setPresence(libchiaking::consoles::Presence::not_nearby);
    stop();
    switch (ending.verdict())
    {
        case play::SessionEnding::Verdict::Stopped:
            if (returned())
                endAttempt();
            notifier.notify(services.strings.text("akira/stream/quit_stopped"));
            return;
        case play::SessionEnding::Verdict::Unpaired:
            fail(services.strings.text("akira/stream/ps4_console_unregistered"), false);
            return;
        case play::SessionEnding::Verdict::Reconnect:
        case play::SessionEnding::Verdict::Failed:
            break;
    }
    fail(ending.duringConnect()
            ? services.strings.format(regaining ? "akira/connection/return_failed" : "akira/connection/connect_failed_title", failure)
            : services.strings.format("akira/stream/session_ended", reason),
        wasPlaying || regaining);
}

void StreamDriver::onRefused(const libchiaking::play::StartRefusal& refusal)
{
    if (!connection)
        return;
    const char* key = play::ConnectFailure::forRefusal(refusal.kind());
    log::warning("[ARISA] the start was refused: {}", key);
    if (host && host->facts().primaryPs4)
        key = play::ConnectFailure::forPrimaryPs4(key);
    const bool regaining = returning.has_value();
    stop();
    fail(services.strings.format(regaining ? "akira/connection/return_failed" : "akira/connection/connect_failed_title", services.strings.text(key)),
        regaining);
}

void StreamDriver::onLoginPinNeeded(bool previousWasWrong)
{
    if (!connection)
        return;
    if (previousWasWrong)
        typedPin.reset();
    std::optional<libchiaking::AccessCode> saved =
        typedPin ? std::optional(typedPin->clone()) : host ? host->consolePin() : std::nullopt;
    switch (play::StreamRecovery::loginPin(previousWasWrong, saved.has_value(), true))
    {
        case play::StreamRecovery::LoginPinStep::SubmitSaved:
            if (connection->submitLoginPin(std::move(*saved)))
            {
                notifier.notify(services.strings.text("akira/stream/auto_login_pin"));
                return;
            }
            log::warning("[ARISA] the saved login PIN could not be sent; asking instead");
            break;
        case play::StreamRecovery::LoginPinStep::Ask:
            break;
    }
    askLoginPin(previousWasWrong);
}

void StreamDriver::askLoginPin(bool retry)
{
    loginPin.reset();
    loginPin.emplace(modal(composition::Element(play::ui::LoginPinCard(retry, *this, services.strings))));
    log::info("[ARISA] asking for the login PIN, retry={}", retry);
}

void StreamDriver::submitLoginPin(libchiaking::AccessCode pin)
{
    loginPin.reset();
    if (!connection)
        return;
    if (!connection->submitLoginPin(pin.clone()))
        log::warning("[ARISA] the login PIN could not be sent");
    loginPinEntered = true;
    typedPin = std::move(pin);
}

void StreamDriver::cancelLoginPin()
{
    loginPin.reset();
    log::info("[ARISA] login PIN cancelled");
    cancel();
}

void StreamDriver::followConnectLog(const consoles::Host& target)
{
    stopConnectLog();
    if (services.appSettings.connectionShowStages())
        return;
    connectLog.emplace(connectLogLines, log::LogTail::Stamp::Clock);
    if (services.appSettings.hideAccountName())
    {
        for (const accounts::Profile& profile : services.accounts.profiles())
        {
            connectLog->mask(profile.onlineId, services.appSettings.maskAccountName(profile.onlineId));
            connectLog->mask(profile.accountText(), services.appSettings.maskAccountName(profile.accountText()));
        }
    }
    connectLogFollow.emplace(log::Log::process().subscribe([tail = &*connectLog](const log::Entry& entry) {
        tail->push(entry.message);
    }));
    connectLog->push(services.strings.text("akira/connection/starting"));
}

void StreamDriver::stopConnectLog()
{
    connectLogFollow.reset();
    connectLog.reset();
}

auto StreamDriver::connectingProgress() const -> play::ui::ConnectingScreen::Progress
{
    const std::string console = host ? host->getHostName() : lastConsole;
    play::ui::ConnectingScreen::Progress shown = returning
        ? play::ui::ConnectingScreen::progressOf(*returning, flow, console, services.strings)
        : play::ui::ConnectingScreen::progressOf(flow.ring(), console, services.strings);
    const play::ConnectFlow::Notice notice = flow.notice();
    if ((notice == play::ConnectFlow::Notice::Waking || notice == play::ConnectFlow::Notice::Unanswered) && host && withoutTunnel(*host)
        && tunnel.view().get().mode == network::TunnelMode::Manual)
        shown.details = services.strings.text("akira/connection/wait_vpn_off_detail");
    if (connectLog)
    {
        shown.stages = false;
        shown.log = connectLog->lines();
    }
    return shown;
}

void StreamDriver::onSeatPasscodeNeeded(libchiaking::controllers::SeatNumber seat, bool retry)
{
    log::info("[COUCH] passcode request for player {} (retry: {})", seat.index() + 1, retry);
    if (!connection)
        return;
    if (!couch.model)
    {
        connection->removePlayer(seat);
        return;
    }
    if (passcode)
    {
        log::info("[COUCH] passcode prompt already open, ignoring the repeat");
        return;
    }
    pausedForPasscode = !dock && !prompt;
    if (pausedForPasscode)
        pauseForUi();
    couch.model->askPasscode(seat, retry, [weak = weak_from_this()] {
        if (const auto self = weak.lock())
            self->passcodeClosed();
    });
    passcode.emplace(modal(composition::Element(play::ui::SeatPasscode(*couch.model, services.strings))));
}

void StreamDriver::onSeatRefused(libchiaking::controllers::SeatNumber seat, const libchiaking::play::SeatRefusal& refusal)
{
    const std::uint8_t status = play::ConnectFailure::seatStatus(refusal);
    log::error("[COUCH] player {} could not join, status {}", seat.index() + 1, status);
    notifier.notify(status == 1 ? services.strings.format("akira/couch/join_failed_not_signed_in", seat.index() + 1)
                                : services.strings.format("akira/couch/join_failed_status", seat.index() + 1, static_cast<int>(status)));
}

void StreamDriver::onSeatDropped(libchiaking::controllers::SeatNumber seat)
{
    log::info("[COUCH] the console dropped player {}", seat.index() + 1);
    notifier.notify(services.strings.format("akira/couch/join_failed_status", seat.index() + 1,
        static_cast<int>(libchiaking::play::SeatRefusal::passcode_attempts_status)));
}

}
