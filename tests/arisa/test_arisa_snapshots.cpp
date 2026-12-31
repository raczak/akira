#include "test_util.hpp"

#define STB_IMAGE_WRITE_IMPLEMENTATION
#include <stb_image_write.h>

#include <arisa/components/zstack.hpp>
#include <arisa/composition/element.hpp>
#include <arisa/graphics/gradient.hpp>
#include <arisa/graphics/shape_style.hpp>
#include <arisa/provider/headless/headless_factory.hpp>
#include <arisa/runtime/application.hpp>
#include <arisa/runtime/application_options.hpp>
#include <arisa/runtime/input_block.hpp>
#include <arisa/runtime/input_passthrough.hpp>
#include <arisa/runtime/introspection.hpp>
#include <arisa/runtime/overlay_behaviour.hpp>
#include <arisa/runtime/overlay_handle.hpp>
#include <arisa/composition/exclusive_frame.hpp>
#include <arisa/composition/overlay_layer.hpp>
#include <arisa/provider/input/buttons.hpp>
#include <arisa/structure/digit_keypad.hpp>
#include <arisa/structure/dock_bar.hpp>
#include <arisa/theme/colour.hpp>
#include <arisa/theme/dynamic_type_size.hpp>

#include <algorithm>
#include <array>
#include <tuple>
#include <atomic>
#include <functional>
#include <cstdio>
#include <chrono>
#include <cmath>
#include <filesystem>
#include <format>
#include <fstream>
#include <iterator>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "accounts/ui/account_model.hpp"
#include "app/arisa/touch_row.hpp"
#include "app/arisa/confirmation.hpp"
#include "app/arisa/notices.hpp"
#include "app/arisa/stage_screen.hpp"
#include "app/arisa/overlay_palette.hpp"
#include "app/arisa/rail.hpp"
#include "app/arisa/shell_model.hpp"
#include "app/arisa/shell_screen.hpp"
#include "app/arisa/string_catalog.hpp"
#include "app/arisa/theme_packs.hpp"
#include "app/app_settings.hpp"
#include "app/notifier.hpp"
#include "network/network_settings.hpp"
#include "network/tunnel.hpp"
#include "network/ui/tunnel_control.hpp"
#include "play/button_capture.hpp"
#include "play/switch_button.hpp"
#include "play/ui/mapping.hpp"
#include "settings/developer_settings.hpp"
#include "settings/maintenance.hpp"
#include "settings/pad_bench.hpp"
#include "settings/ui/settings_model.hpp"
#include "settings/ui/settings_screen.hpp"
#include "consoles/console_list.hpp"
#include "consoles/ui/console_card.hpp"
#include "consoles/ui/console_commands.hpp"
#include "consoles/ui/recent_shelf.hpp"
#include "consoles/ui/console_shelf.hpp"
#include "fake_account_desk.hpp"
#include "fake_couch_table.hpp"
#include "fake_ui_dispatcher.hpp"
#include "log/ui/log_shelf.hpp"
#include "play/ui/couch.hpp"
#include "play/ui/couch_prompt.hpp"
#include "play/ui/pad_picker.hpp"
#include "play/ui/seat_passcode.hpp"
#include "play/ui/login_pin_card.hpp"
#include "consoles/debug_consoles.hpp"
#include "network/nat_report.hpp"
#include "network/ui/nat_check.hpp"
#include "play/controller_settings.hpp"
#include "play/remap_target.hpp"
#include "play/stream_settings.hpp"
#include "play/ui/stream_commands.hpp"
#include "play/ui/stats_board.hpp"
#include "play/ui/diagnostics_overlay.hpp"
#include "play/ui/menu_hold_hint.hpp"
#include "play/ui/analysis_words.hpp"
#include "play/ui/game_notice.hpp"
#include "play/ui/stream_dock.hpp"
#include "play/stats_hud_placement.hpp"
#include "play/stats_readout.hpp"
#include "settings/help_catalog.hpp"
#include "settings/settings_store.hpp"
#include "settings/ui/control_options.hpp"
#include "settings/ui/picture_options.hpp"
#include "settings/ui/sound_options.hpp"

namespace {

namespace appearance = arisa::appearance;
namespace components = arisa::components;
namespace composition = arisa::composition;
namespace graphics = arisa::graphics;
namespace provider = arisa::provider;
namespace runtime = arisa::runtime;
namespace structure = arisa::structure;
namespace theme = arisa::theme;

using akira::app::arisa::Notices;
using akira::app::arisa::ShellModel;
using akira::app::arisa::ShellScreen;
using akira::app::arisa::StringCatalog;
using akira::app::arisa::ThemePacks;
using akira::consoles::ConsoleEntry;
using akira::consoles::ConsoleFacts;
using akira::consoles::ConsoleList;
using akira::consoles::HostType;
using akira::consoles::ui::ConsoleShelf;

class QuietConsoles final : public akira::consoles::ui::ConsoleCommands {
public:
    void primary(const std::string& name) override { primaries.push_back(name); }
    void chooseRoute(const std::string&, akira::consoles::ConsoleEntry::Route) override {}
    void registerOverInternet(const std::string&) override {}
    void askPin(const std::string&) override {}
    void registerWithPin(const std::string&, const std::string&) override {}
    void cancelRegistration(const std::string&) override {}
    void link(const std::string&, const std::string&) override {}
    void remove(const std::string&) override {}
    void edit(const std::string&) override {}
    void saveEdit(const std::string&, const akira::consoles::ui::ConsoleShelf::Edit&) override {}
    void askDelete(const std::string&) override {}
    void ignore(const std::string&) override {}
    void openAdd() override {}
    void chooseAddMode(akira::consoles::ui::ConsoleShelf::AddMode) override {}
    void addByAddress(const std::string&, bool) override {}
    void findRemote() override {}
    void setUpAccount() override {}
    void launchTitle(const std::string&, const std::string&) override {}

    std::vector<std::string> primaries;
};

class QuietStream final : public akira::play::ui::StreamCommands {
public:
    int cancels = 0;
    void cancel() override { ++cancels; }
    void reconnect() override {}
    void restart() override {}
    void lighten() override { ++lightened; }
    void analyse() override { ++analyses; }
    void stopAnalysis() override { ++analysesStopped; }
    int analyses = 0;
    int analysesStopped = 0;
    int lightened = 0;
    void resume() override { ++resumes; }
    void leave(bool rest) override { rests.push_back(rest); }
    void goHome() override { ++homes; }
    int resumes = 0;
    std::vector<bool> rests;
    void resetMotion() override {}
    void tuneColour(akira::play::ColourAdjustments chosen) override { colour = chosen; }
    void tuneVolume(akira::play::Volume chosen) override { volume = chosen; }
    void showDiagnostics(akira::play::DiagnosticsAppearance chosen) override { appearance = chosen; }
    auto diagnostics() -> akira::play::DiagnosticsReport override { return report(false); }
    void submitLoginPin(libchiaking::AccessCode pin) override { pins.push_back(std::string(pin.text())); }
    void cancelLoginPin() override { ++pinCancels; }

    static auto sample() -> akira::play::StreamStats
    {
        akira::play::StreamStats sampled{};
        sampled.fps = 59.9F;
        sampled.measured_bitrate_mbps = 24.6F;
        sampled.rtt_valid = true;
        sampled.rtt_ms = 12.0F;
        sampled.rtt_variation_ms = 1.8F;
        sampled.rtt_samples = 420;
        sampled.rtt_p99_ms = 19.0F;
        sampled.rtt_recent_max_ms = 22.0F;
        sampled.packet_loss_percent = 0.2F;
        sampled.packets_received = 182340;
        sampled.packets_lost = 41;
        sampled.network_frames_lost = 3;
        sampled.frames_recovered = 4;
        sampled.frames_received = 45210;
        sampled.keyframe_requests = 2;
        sampled.fec_repaired = 17;
        sampled.requested_width = 1920;
        sampled.requested_height = 1080;
        sampled.requested_fps = 60;
        sampled.requested_bitrate = 30000;
        sampled.requested_hevc = true;
        sampled.is_hevc = true;
        sampled.is_hardware_decoder = true;
        sampled.video_width = 1920;
        sampled.video_height = 1080;
        sampled.stream_duration_seconds = 754;
        sampled.latency_valid = true;
        sampled.total_ms = 34.0F;
        sampled.net_ms = 12.0F;
        sampled.visual_ms = 8.4F;
        sampled.decode_ms = 4.2F;
        sampled.present_ms = 4.2F;
        sampled.jitter_ms = 1.2F;
        sampled.source_fps = 60.0F;
        return sampled;
    }

    static auto report(bool upscaled) -> akira::play::DiagnosticsReport
    {
        akira::play::DiagnosticsHistory history;
        akira::play::StreamStats stats = sample();
        for (int step = 0; step < 90; ++step)
        {
            stats.measured_bitrate_mbps = 22.0F + static_cast<float>((step * 7) % 9) * 0.6F;
            stats.source_fps = step % 23 == 0 ? 52.0F : 60.0F;
            stats.visual_ms = 7.0F + static_cast<float>((step * 5) % 7) * 0.5F;
            if (step == 40 || step == 71)
                stats.network_frames_lost += 1;
            history.record(stats, 0.5);
        }
        akira::play::DiagnosticsReport::Sample shown{ .stats = sample(), .decoder = "NVTEGRA",
            .context = "PS5 \xc2\xb7 Home network" };
        if (upscaled)
            shown.upscaling = akira::play::UpscalingSummary{ .active = true, .easu = true, .rcas = true, .sharpness = 0.2F,
                .inputHeight = 720, .targetHeight = 1080, .displayHeight = 1080 };
        return akira::play::DiagnosticsReport(std::move(shown), std::move(history));
    }

    akira::play::DiagnosticsAppearance appearance;
    akira::play::ColourAdjustments colour;
    akira::play::Volume volume;
    int homes = 0;
    std::vector<std::string> pins;
    int pinCancels = 0;
};

class QuietMaintenance final : public akira::settings::Maintenance {
public:
    auto legacyProfile() const -> bool override { return false; }
    auto localSubnet() const -> std::string override { return "192.168.20.0/24"; }
    auto systemDns() const -> std::string override { return "192.168.20.1"; }
    auto docked() const -> bool override { return onTv; }
    bool onTv = false;
    void restartDiscovery() override {}
    void flushTrophyCache() override {}
    void accountNameDisplayChanged() override {}
    void consolesChanged() override {}
    void probeTls(std::function<void(std::string)> report) override { report("PASS - service verifies CA, hostname and expiry"); }
    void checkForUpdate(std::string, std::function<void(UpdateCheck)> done) override
    {
        done(UpdateCheck{ .outcome = UpdateCheck::Outcome::UpToDate });
    }
    void simulateUpdate(std::string, std::function<void(UpdateCheck)> done) override
    {
        done(UpdateCheck{ .outcome = UpdateCheck::Outcome::Available, .version = "9.9.9" });
    }
    void installUpdate(std::function<void(UpdateProgress)>) override {}
    void cancelUpdate() override {}
    void quit() override {}
    auto discoveryLog() const -> DiscoveryLog override
    {
        return DiscoveryLog{ .version = 3,
            .lines = { "21:40:12 [DISCOVERY] probe 192.168.20.255:9302", "21:40:12 [DISCOVERY] reply 192.168.20.40 PS5 ready",
                "21:40:13 [DISCOVERY] sweep 192.168.30.0/24 (other subnet)", "21:40:14 [DISCOVERY] reply 192.168.30.12 PS4 standby" },
            .enabled = true };
    }
    auto discoveryLogVersion() const -> std::uint64_t override { return 3; }
    void clearDiscoveryLog() override {}
    void runBenchmark(std::function<void(std::string)> line, std::function<void()> done) override
    {
        for (const char* shown : { "========================================", "        GHASH Benchmark Results",
                 "========================================", "", "Iterations per test: 10000", "",
                 "----------------------------------------", "Testing 64 byte blocks...", "",
                 "  [PMULL] Running 10000 iterations...", "  [PMULL] 412305 ops/s | 25.17 MB/s | 24.3 ms total" })
            line(shown);
        done();
    }
    void stopBenchmark() override {}
};

class SamplePads final : public akira::settings::PadBench {
public:
    auto scan() -> std::vector<Pad> override
    {
        return {
            Pad{ .label = "Pro Controller", .key = "switch", .summary = Summary::SwitchProfile, .tunesMotors = true },
            Pad{ .label = "DualSense", .key = "dualsense", .summary = Summary::Native, .direct = true, .tunesMotors = true,
                .drivesLightbar = true },
            Pad{ .label = "Joy-Con (L/R)", .key = "joycon", .summary = Summary::DefaultProfile, .tunesMotors = true,
                .joyCon = true },
        };
    }
    void use(std::size_t, const akira::play::RumbleProfile&) override {}
    void refreshOutputGates(std::size_t) override {}
    void buzz(std::size_t, const akira::play::RumbleProfile&) override {}
};

class ScriptedCapture final : public akira::play::ButtonCapture {
public:
    void begin() override {}
    auto held() -> std::uint64_t override
    {
        return akira::play::bits(akira::play::SwitchButton::ZL) | akira::play::bits(akira::play::SwitchButton::A);
    }
    void end() override {}
};

class QuietTunnel final : public akira::network::Tunnel {
public:
    auto configured() const -> bool override { return true; }
    auto connected() const -> bool override { return open; }
    auto mode() const -> akira::network::TunnelMode override { return chosen; }
    void setMode(akira::network::TunnelMode mode) override { chosen = mode; }
    auto localAddress() const -> std::string override { return local; }
    auto homeLook() const -> HomeLook override
    {
        return [home = home](const std::atomic<bool>&) { return home; };
    }
    auto address() const -> std::string override { return "10.8.0.6"; }
    auto lastError() const -> std::string override { return {}; }
    auto connect() -> bool override { return open = reachable; }
    void disconnect() override { open = false; }
    void restartSearch() override {}

    bool open = true;
    bool reachable = true;
    bool home = false;
    std::string local = "192.168.1.50";
    akira::network::TunnelMode chosen = akira::network::TunnelMode::Manual;
};

class QuietNotifier final : public akira::app::Notifier {
public:
    void notify(std::string) override {}
};

class Shots {
public:
    static constexpr int settleFrames = 90;
    static constexpr std::chrono::milliseconds frameStep{ 16 };
    static constexpr provider::SurfaceSize handheld{ .width = provider::SurfaceWidth{ 1280 },
        .height = provider::SurfaceHeight{ 720 } };
    static constexpr provider::SurfaceSize switch2Handheld{ .width = provider::SurfaceWidth{ 1920 },
        .height = provider::SurfaceHeight{ 1080 } };

    Shots()
        : root(std::filesystem::temp_directory_path() / ("akira-shots-" + std::to_string(counter++)))
        , store(root)
        , stream(store, false)
        , controllers(store)
        , network(store, [](const std::vector<libchiaking::platform::IpAddress>&) {})
        , developer(store)
        , appSettings(store)
        , automatic(store, false)
        , picture(stream, automatic, store, false)
        , sound(stream, store)
        , controls(controllers, store)
        , help(std::filesystem::path(AKIRA_RESOURCES_DIR) / "help", std::getenv("HELP_LANGUAGE") ? std::getenv("HELP_LANGUAGE") : "")
        , packs(AKIRA_RESOURCES_DIR)
        , settings(akira::settings::ui::SettingsModel::Parts{
              .store = store,
              .developer = developer,
              .stream = stream,
              .controllers = controllers,
              .network = network,
              .app = appSettings,
              .maintenance = maintenance,
              .pads = pads,
              .capture = capture,
              .notifier = notifier,
              .features = akira::settings::DeviceFeatures{ .selfUpdate = true, .statsExport = true, .accounts = true,
                  .configFile = std::filesystem::path(AKIRA_RESOURCES_DIR) / ".." / "tests" / "arisa" / "sample_akira.toml",
                  .buildInfoFile = std::filesystem::path(AKIRA_RESOURCES_DIR) / ".." / "tests" / "arisa" / "sample_build_info.txt",
                  .logFolder = root / "logs",
                  .takionPs4 = { 9 }, .takionPs5 = { 20 } },
          })
        , mapping(controllers, store, controls, capture)
        , tunnelControl(dispatcher, tunnel)
        , logs(root / "logs")
    {
        store.finishLoading();
        seedLogs();
        developer.setPowerUserMenuUnlocked(true);
        loadAssets();
        strings.emplace(providers.assets(), StringCatalog::fallbackLocale);
        nat.emplace(
            dispatcher,
            [] {
                return akira::network::NatReport(libchiaking::play::NatType::type2);
            },
            *strings);
        couch.emplace(couchTable, *strings);
        accounts.emplace(akira::accounts::ui::AccountModel::Parts{ .desk = desk, .notifier = notifier, .strings = *strings });
        accounts->reload();
        parts = ShellScreen::Parts{
            .shelf = &shelf,
            .consoles = &consoles,
            .stream = &streamCommands,
            .settings = akira::settings::ui::SettingsScreen::Parts{
                .picture = &picture,
                .model = &settings,
                .mapping = &mapping,
                .nat = &*nat,
                .tunnel = &tunnelControl,
                .help = &help,
                .accounts = &*accounts,
                .logs = &logs,
            },
        };
    }

    ~Shots()
    {
        std::error_code error;
        std::filesystem::remove_all(root, error);
    }

    Shots(const Shots&) = delete;
    Shots& operator=(const Shots&) = delete;

    std::optional<float> uiScale;

    void speak(std::string_view language) { strings->choose(language); }
    std::optional<arisa::theme::DynamicTypeSize> typeSize;

    auto slide(std::string_view key, float from, float to) -> bool
    {
        const std::optional<composition::Rect> row = areaOf(key);
        if (!row)
            return false;
        const auto at = [&](float share) {
            return pixel(composition::Point{ .x = row->x + row->width * share, .y = row->y + row->height - 12.0F });
        };
        return touch(at(from), provider::TouchPhase::began, 2) && touch(at(to), provider::TouchPhase::moved, 2)
            && touch(at(to), provider::TouchPhase::ended, 12);
    }

    /// The rows of the page the pad never stops on, going down from the top.
    auto rowsStepped() -> std::vector<std::string>
    {
        const auto rowOf = [&](std::optional<composition::NodeId> at) {
            std::string row;
            while (at)
            {
                const auto record = introspection().node(*at);
                if (!record)
                    break;
                if (!row.empty() && !record->key.empty())
                    return record->key + "/" + row;
                if (record->key.starts_with("arisa.list.row."))
                    row = record->key;
                at = record->parent;
            }
            return row;
        };
        std::set<std::string> visited;
        static_cast<void>(pad(provider::Buttons{ provider::Button::dpad_right }));
        for (const provider::Button way : { provider::Button::dpad_up, provider::Button::dpad_down })
            for (std::optional<composition::NodeId> last; focused() != last;)
            {
                last = focused();
                if (way == provider::Button::dpad_down)
                    visited.insert(rowOf(last));
                static_cast<void>(pad(provider::Buttons{ way }));
            }
        std::set<std::string> all;
        for (const runtime::Introspection::NodeRecord& record : introspection().nodes())
            if (record.key.starts_with("arisa.list.row."))
                all.insert(rowOf(record.id));
        std::vector<std::string> missed;
        std::ranges::set_difference(all, visited, std::back_inserter(missed));
        return missed;
    }

    /// Brings a row of the settings into view, as the pad does on its way down.
    auto reach(std::string_view key) -> bool
    {
        if (focusedWithin("settings.pages") && !pad(provider::Buttons{ provider::Button::dpad_right }))
            return false;
        for (const provider::Button way : { provider::Button::dpad_down, provider::Button::dpad_up })
            for (std::optional<composition::NodeId> last; focused() != last && !focusedWithin(key);)
            {
                last = focused();
                if (!pad(provider::Buttons{ way }))
                    return false;
            }
        return focusedWithin(key);
    }

    /// Whether the accent colour is drawn there, about `up` points above the bottom of the element: a scrolled page moves by parts of a point.
    auto accentAt(std::string_view key, float share, float up) -> bool
    {
        const std::optional<composition::Rect> row = areaOf(key);
        const auto image = providers.gpu().capture();
        if (!row || !image)
            return false;
        for (const float off : { 0.0F, 1.0F, -1.0F, 2.0F, -2.0F })
        {
            const provider::PixelPoint at
                = pixel(composition::Point{ .x = row->x + row->width * share, .y = row->y + row->height - up - off });
            if (at.x < 0 || at.y < 0 || static_cast<std::uint32_t>(at.x) >= image->width() || static_cast<std::uint32_t>(at.y) >= image->height())
                continue;
            const std::size_t first
                = (static_cast<std::size_t>(at.y) * image->width() + static_cast<std::size_t>(at.x)) * 4;
            const auto channel = [&](std::size_t index) { return static_cast<int>(image->pixels()[first + index]); };
            if (channel(2) > 200 && channel(0) < 60)
                return true;
        }
        return false;
    }

    auto tunnelStatus() const { return tunnelControl.view().get(); }
    auto tunnelKeeper() -> akira::network::ui::TunnelControl& { return tunnelControl; }
    auto link() -> QuietTunnel& { return tunnel; }

    auto localBitrate() const -> int { return picture.profile(akira::play::StreamProfile::Local).bitrate(); }

    auto connectingOf(const akira::play::ConnectFlow::Ring& ring) -> akira::play::ui::ConnectingScreen::Progress
    {
        return akira::play::ui::ConnectingScreen::progressOf(ring, "Living room", *strings);
    }
    auto shell() -> composition::Element { return ShellScreen(model, notices, parts, *strings); }

    auto consoleCard(const akira::consoles::ui::ConsoleShelf::Card& card,
        std::optional<akira::consoles::ui::RecentShelf::Banner> banner) -> composition::Element
    {
        return akira::consoles::ui::ConsoleCard(card, false, consoles, *strings, std::nullopt, std::move(banner));
    }

    auto start(composition::Element screen, std::string_view theme = ThemePacks::standard,
        appearance::ColorSchemePreference scheme = appearance::ColorSchemePreference::dark,
        provider::SurfaceSize size = handheld, provider::DisplayMode mode = provider::DisplayMode::handheld) -> bool
    {
        surfaceSize = size;
        providers.surface().set_display_mode(mode);
        providers.surface().resize(size);
        providers.surface().set_scale(provider::SurfaceScale::for_pixels(size));
        providers.gpu().rasterize(size);
        runtime::AppearanceOptions look = packs.options(theme);
        look.policy.defaults.color_scheme = scheme;
        if (uiScale)
            look.policy.defaults.ui_scale = look.policy.defaults.ui_scale.with(mode, *uiScale);
        if (typeSize)
            look.policy.defaults.dynamic_type_size = *typeSize;
        auto created = runtime::Application::create(providers, std::move(screen),
            runtime::ApplicationOptions{ .appearance = std::move(look) });
        if (!created)
            return false;
        application.emplace(std::move(*created));
        return settle();
    }

    auto settle(int frames = settleFrames) -> bool
    {
        for (int frame = 0; frame < frames; ++frame)
        {
            if (!providers.clock().advance(frameStep).has_value() || !application->frame().has_value())
                return false;
        }
        return true;
    }

    void checkNat() { nat->start(); }

    auto focusedWithin(std::string_view key) const -> bool
    {
        std::optional<composition::NodeId> at = application->introspection().focus().focused;
        while (at)
        {
            const std::optional<runtime::Introspection::NodeRecord> record = application->introspection().node(*at);
            if (!record)
                return false;
            if (record->key == key)
                return true;
            at = record->parent;
        }
        return false;
    }

    auto press(std::string_view key) -> bool
    {
        return application->root().activate(composition::ElementKey{ std::string(key) }) && settle();
    }

    auto pressWithin(std::string_view scope, std::string_view key) -> bool
    {
        const runtime::Introspection& look = application->introspection();
        for (const runtime::Introspection::NodeRecord& record : look.nodes())
            if (record.key == key && within(record.id, scope))
                return application->root().activate(record.id) && settle();
        return false;
    }

    auto settingsTab(std::size_t index) -> bool
    {
        return press(akira::settings::ui::SettingsScreen::menuKey(akira::settings::ui::SettingsScreen::pages(settings).at(index)));
    }

    auto themeLoaded() -> bool
    {
        bool clean = true;
        for (const provider::Diagnostic& reported : providers.diagnostics().snapshot())
        {
            if (reported.category != "theme")
                continue;
            std::printf("      theme: %s\n", reported.message.c_str());
            clean = false;
        }
        return clean;
    }

    auto write(std::string_view name) -> bool
    {
        const auto image = providers.gpu().capture();
        if (!image)
            return false;
        std::filesystem::create_directories(AKIRA_SHOTS_DIR);
        const std::string path = (std::filesystem::path(AKIRA_SHOTS_DIR) / (std::string(name) + ".png")).string();
        const int width = static_cast<int>(image->width());
        const int height = static_cast<int>(image->height());
        return stbi_write_png(path.c_str(), width, height, 4, image->pixels().data(), width * 4) != 0;
    }

    static auto facts(std::string name, bool ps5, bool paired, bool standby) -> ConsoleFacts
    {
        ConsoleFacts made;
        made.catalogName = name;
        made.name = std::move(name);
        made.type = HostType::Discovered;
        made.ps5 = ps5;
        made.paired = paired;
        made.discovered = true;
        made.hasAddress = true;
        made.presence = standby ? libchiaking::consoles::Presence::rest_mode : libchiaking::consoles::Presence::ready;
        return made;
    }

    void showConsoles(std::vector<ConsoleFacts> listed)
    {
        shelf.show(ConsoleList(std::move(listed), ConsoleList::Profile::Signed));
    }

    void showHouse()
    {
        showConsoles({ facts("Living room", true, true, false), facts("Bedroom", false, true, true),
            facts("Study", true, false, false) });
    }

    static auto video() -> composition::Element
    {
        const graphics::Gradient sky(std::vector<theme::ColourValue>{ theme::Colour::hex(0x7FB6D9),
            theme::Colour::hex(0x1C3346), theme::Colour::hex(0x0D1A24) });
        return composition::Element(components::ZStack())
            .frame({ .max_width = composition::infinity, .max_height = composition::infinity })
            .background(graphics::ShapeStyle(graphics::LinearGradient{ .gradient = sky }));
    }

    auto dock() -> composition::Element
    {
        using Control = akira::play::StreamControls::Control;
        return components::ZStack(components::ZStackOptions{ .alignment = composition::Alignment::bottom }, video(),
            akira::play::ui::StreamDock(
                akira::play::ui::StreamDock::Session{
                    .console = "Living room",
                    .controls = { Control::Power, Control::Stats, Control::Pad, Control::Motion },
                    .sleepOffered = true,
                    .diagnostics = { .level = akira::play::DiagnosticsAppearance::Level::Compact },
                },
                streamCommands, controls, mapping, nullptr, *strings));
    }

    auto streamDock() -> composition::Element
    {
        using Control = akira::play::StreamControls::Control;
        return components::ZStack(components::ZStackOptions{ .alignment = composition::Alignment::bottom }, video(),
            akira::play::ui::StreamDock(
                akira::play::ui::StreamDock::Session{
                    .console = "Living room",
                    .controls = { Control::Power, Control::Stats, Control::Pad, Control::Motion },
                    .sleepOffered = true,
                    .homeOffered = true,
                    .diagnostics = {},
                    .profile = akira::play::StreamProfile::Local,
                    .analysing = analysing,
                    .automatic = automaticInUse,
                    .help = &help,
                },
                streamCommands, controls, &picture, &sound, mapping, nullptr, *strings));
    }

    auto playersDock() -> composition::Element
    {
        using Control = akira::play::StreamControls::Control;
        return components::ZStack(components::ZStackOptions{ .alignment = composition::Alignment::bottom }, video(),
            akira::play::ui::StreamDock(
                akira::play::ui::StreamDock::Session{
                    .console = "Living room",
                    .controls = { Control::Power, Control::Stats, Control::Pad, Control::Players, Control::Motion },
                    .sleepOffered = true,
                    .diagnostics = {},
                    .players = true,
                    .opening = Control::Players,
                },
                streamCommands, controls, mapping, &*couch, *strings));
    }

    /// The menu as opened while the network is weak, either from the strip or by itself.
    auto weakDock(bool fromStrip) -> composition::Element
    {
        using Control = akira::play::StreamControls::Control;
        return components::ZStack(components::ZStackOptions{ .alignment = composition::Alignment::bottom }, video(),
            akira::play::ui::StreamDock(
                akira::play::ui::StreamDock::Session{
                    .console = "Living room",
                    .controls = { Control::Power, Control::Stats, Control::Pad, Control::Motion },
                    .sleepOffered = true,
                    .homeOffered = true,
                    .diagnostics = {},
                    .profile = akira::play::StreamProfile::LocalTv,
                    .lighter = akira::play::StreamPicture{}.lighter(),
                    .lighterFirst = fromStrip,
                },
                streamCommands, controls, &picture, &sound, mapping, nullptr, *strings));
    }

    auto pixels() -> std::string
    {
        const auto image = providers.gpu().capture();
        return image ? std::string(reinterpret_cast<const char*>(image->pixels().data()),
                   static_cast<std::size_t>(image->width()) * image->height() * 4)
                     : std::string();
    }

    auto upkeep() -> QuietMaintenance& { return maintenance; }

    auto overVideo(composition::Element shown) -> composition::Element
    {
        return components::ZStack(video(), std::move(shown));
    }

    auto hud(akira::play::DiagnosticsAppearance chosen, bool upscaled) -> composition::Element
    {
        statsBoard.show(chosen);
        statsBoard.refresh(QuietStream::report(upscaled));
        statsBoard.place(hudPlacement.origin(), hudPlacement.scale());
        return overVideo(akira::play::ui::DiagnosticsOverlay(statsBoard, hudPlacement, *strings));
    }

    auto followHud() -> bool
    {
        statsBoard.place(hudPlacement.origin(), hudPlacement.scale());
        return settle();
    }

    void dragHud(akira::play::TouchClaim::Fraction from, akira::play::TouchClaim::Fraction to)
    {
        hudPlacement.show(true);
        if (hudPlacement.grab(from))
        {
            hudPlacement.drag(to);
            hudPlacement.release();
        }
        statsBoard.place(hudPlacement.origin(), hudPlacement.scale());
    }

    void seatCouch()
    {
        couchTable.listed = {
            tests::FakeCouchTable::pad(0, "Pro Controller", akira::play::CouchTable::PadKind::SwitchPro, false, false),
            tests::FakeCouchTable::pad(1, "DualSense", akira::play::CouchTable::PadKind::PlayStation, true, true),
            tests::FakeCouchTable::pad(2, "DualShock 4", akira::play::CouchTable::PadKind::PlayStation, true, true),
        };
        couchTable.listed[2].art = "img/pads/dualshock4.png";
        couchTable.choices = { akira::play::CouchProfileChoice{ .profileId = tests::FakeCouchTable::profile(7), .label = "Couch guest" },
            akira::play::CouchProfileChoice{ .profileId = tests::FakeCouchTable::profile(8), .label = "mika" },
            akira::play::CouchProfileChoice{ .profileId = tests::FakeCouchTable::profile(9), .label = "aoi" } };
        couchTable.seatPad(1, 1, akira::play::CouchSeat{ .phase = akira::play::SeatPhase::Playing, .accountLabel = "mika" });
        couch->refresh();
    }

    auto modal(composition::Element content) -> bool
    {
        modalShown.emplace(application->root().overlays().show(composition::OverlayLayer::dialog, std::move(content),
            runtime::OverlayBehaviour{ .input = composition::OverlayInput::modal, .alignment = composition::Alignment::center }));
        return settle();
    }

    void playedLately(akira::consoles::ui::RecentShelf& recent, const std::string& console)
    {
        using akira::consoles::RecentPlay;
        std::vector<RecentPlay::Title> titles;
        for (const char* name : { "Astro Bot", "Returnal", "Ghost of Tsushima", "Gran Turismo 7", "Sackboy" })
            titles.push_back(RecentPlay::Title{ .titleId = name, .name = name, .lastUsed = RecentPlay::Clock::now(), .recentlyPlayed = true });
        recent.show(console, console, RecentPlay(std::move(titles)));
        parts.recent = &recent;
    }

    void closeDock()
    {
        dockShown.reset();
        dockPassed.reset();
        streamBlocked.reset();
        exclusive.reset();
    }

    void streamWithDock()
    {
        using Control = akira::play::StreamControls::Control;
        exclusive.emplace(application->exclusive_frame(composition::ExclusiveFrame::Options{
            .keep = { composition::OverlayLayer::dialog, composition::OverlayLayer::toast } }));
        streamBlocked.emplace(application->block_input());
        dockPassed.emplace(application->pass_input(akira::play::ui::StreamDock::passedButtons,
            akira::play::ui::StreamDock::passedInput));
        dockShown.emplace(application->root().overlays().show(composition::OverlayLayer::dialog,
            akira::play::ui::StreamDock(
                akira::play::ui::StreamDock::Session{
                    .console = "Living room",
                    .controls = { Control::Power, Control::Stats, Control::Pad, Control::Motion },
                    .sleepOffered = true,
                    .homeOffered = true,
                    .diagnostics = {},
                    .opening = Control::Power,
                },
                streamCommands, controls, mapping, nullptr, *strings),
            runtime::OverlayBehaviour{ .input = composition::OverlayInput::modal, .alignment = composition::Alignment::bottom }));
    }

    auto pad(provider::Buttons held, provider::Stick left = {}) -> bool
    {
        provider::InputFrame down;
        down.pads[0].connected = true;
        down.pads[0].buttons = held;
        down.pads[0].left = left;
        providers.input().push(down);
        if (!settle(6))
            return false;
        provider::InputFrame up;
        up.pads[0].connected = true;
        providers.input().push(up);
        return settle(12);
    }

    auto touchAt(float x, float y) -> bool
    {
        const provider::PixelPoint point = pixel(composition::Point{ .x = x, .y = y });
        return touch(point, provider::TouchPhase::began, 4) && touch(point, provider::TouchPhase::ended, 12);
    }

    auto catalog() const -> const akira::app::Strings& { return *strings; }

    auto tap(std::string_view key) -> bool
    {
        const std::optional<composition::Rect> area = areaOf(key);
        if (!area)
            return false;
        const provider::PixelPoint point = pixel(centre(*area));
        return touch(point, provider::TouchPhase::began, 4) && touch(point, provider::TouchPhase::ended, 12);
    }

    auto drag(std::string_view key, float rise) -> bool
    {
        constexpr int steps = 8;
        const std::optional<composition::Rect> area = areaOf(key);
        if (!area)
            return false;
        const composition::Point from = centre(*area);
        if (!touch(pixel(from), provider::TouchPhase::began, 1))
            return false;
        for (int step = 1; step <= steps; ++step)
        {
            const float travelled = rise * static_cast<float>(step) / static_cast<float>(steps);
            if (!touch(pixel(composition::Point{ .x = from.x, .y = from.y - travelled }), provider::TouchPhase::moved, 1))
                return false;
        }
        return touch(pixel(composition::Point{ .x = from.x, .y = from.y - rise }), provider::TouchPhase::ended, 30);
    }

    auto areaOf(std::string_view key) -> std::optional<composition::Rect>
    {
        for (const runtime::Introspection::NodeRecord& record : application->introspection().nodes())
            if (record.key == key)
                return record.bounds.width > 0.0F ? record.bounds : record.frame;
        return std::nullopt;
    }

    auto viewportWidth() -> float { return application->introspection().viewport().width; }

    auto shows(std::string_view key) -> bool
    {
        const std::vector<runtime::Introspection::NodeRecord> all = application->introspection().nodes();
        return std::ranges::any_of(all, [key](const runtime::Introspection::NodeRecord& record) { return record.key == key; });
    }

    auto focused() -> std::optional<composition::NodeId>
    {
        return application->introspection().focus().focused;
    }

    auto focusedWithin(std::string_view key) -> bool
    {
        const std::optional<composition::NodeId> at = focused();
        return at && within(*at, key);
    }

    auto topOf(std::string_view key) -> float
    {
        for (const runtime::Introspection::NodeRecord& record : application->introspection().nodes())
            if (record.key == key)
                return record.bounds.y;
        return 0.0F;
    }

    auto heightOf(std::string_view key) -> float
    {
        for (const runtime::Introspection::NodeRecord& record : application->introspection().nodes())
            if (record.key == key)
                return record.bounds.height;
        return 0.0F;
    }

    /// The buttons drawn past the edge of the screen, where nothing scrolls them back.
    auto cutOff() -> std::vector<std::string>
    {
        constexpr float slack = 0.5F;
        const runtime::Introspection& look = application->introspection();
        const auto screen = look.viewport();
        std::vector<std::string> found;
        for (const runtime::Introspection::NodeRecord& record : look.nodes())
        {
            const auto& box = record.bounds;
            if (record.name != "Button" || box.width <= 0.0F || scrolled(record.id))
                continue;
            if (box.x < -slack || box.y < -slack || box.x + box.width > screen.width + slack
                || box.y + box.height > screen.height + slack)
                found.push_back(std::format("{} at {:.0f},{:.0f} {:.0f}x{:.0f}", record.key, box.x, box.y, box.width, box.height));
        }
        return found;
    }

    auto scrolled(composition::NodeId id) -> bool
    {
        for (std::optional<composition::NodeId> at = id; at;)
        {
            const auto record = application->introspection().node(*at);
            if (!record)
                return false;
            if (record->name == "ScrollView")
                return true;
            at = record->parent;
        }
        return false;
    }

    auto spills(std::string_view scope) -> std::vector<std::string>
    {
        constexpr float slack = 0.5F;
        const runtime::Introspection& look = application->introspection();
        std::optional<runtime::Introspection::NodeRecord> box;
        for (const runtime::Introspection::NodeRecord& record : look.nodes())
            if (record.flags.glass && within(record.id, scope) && (!box || record.depth < box->depth))
                box = record;
        if (!box)
            return { "no glass box inside " + std::string(scope) };
        const float left = box->bounds.x - slack;
        const float right = box->bounds.x + box->bounds.width + slack;
        std::vector<std::string> found;
        for (const runtime::Introspection::NodeRecord& record : look.nodes())
        {
            if (record.id == box->id || record.bounds.width <= 0.0F || !within(record.id, box->id)
                || clipped(record.id, box->id))
                continue;
            if (record.bounds.x < left || record.bounds.x + record.bounds.width > right)
                found.push_back(std::format("{} '{}' x {:.0f}..{:.0f} outside {:.0f}..{:.0f}", record.name, record.key,
                    record.bounds.x, record.bounds.x + record.bounds.width, box->bounds.x,
                    box->bounds.x + box->bounds.width));
        }
        return found;
    }

    auto clipped(composition::NodeId node, composition::NodeId box) -> bool
    {
        const runtime::Introspection& look = application->introspection();
        std::optional<composition::NodeId> at = look.node(node) ? look.node(node)->parent : std::nullopt;
        while (at && *at != box)
        {
            const std::optional<runtime::Introspection::NodeRecord> record = look.node(*at);
            if (!record)
                return false;
            if (record->flags.clips)
                return true;
            at = record->parent;
        }
        return false;
    }

    auto within(composition::NodeId node, composition::NodeId ancestor) -> bool
    {
        std::optional<composition::NodeId> at = node;
        const runtime::Introspection& look = application->introspection();
        while (at)
        {
            if (*at == ancestor)
                return true;
            const std::optional<runtime::Introspection::NodeRecord> record = look.node(*at);
            if (!record)
                return false;
            at = record->parent;
        }
        return false;
    }

    auto within(composition::NodeId node, std::string_view key) -> bool
    {
        std::optional<composition::NodeId> at = node;
        const runtime::Introspection& look = application->introspection();
        while (at)
        {
            const std::optional<runtime::Introspection::NodeRecord> record = look.node(*at);
            if (!record)
                return false;
            if (record->key == key)
                return true;
            at = record->parent;
        }
        return false;
    }

    auto settingsModel() -> akira::settings::ui::SettingsModel& { return settings; }
    auto consoleCommands() -> QuietConsoles& { return consoles; }
    auto streamControls() -> QuietStream& { return streamCommands; }
    auto automaticPicture() -> akira::play::AutoPicture& { return automatic; }
    /// Analyses a pretended network that carries so much, as a game would.
    void measured(akira::play::StreamProfile way, double carries, double hiccups = 0.0, double motion = 0.92)
    {
        automatic.enter(way, "home");
        akira::play::PictureAnalysis analysis(automatic, way);
        for (int each = 0; each < 200 && !analysis.done(); ++each)
        {
            const akira::play::StreamPicture asked = analysis.picture();
            const double wanted = asked.bitrate / 1000.0 * motion;
            const bool wrong = wanted > carries || (hiccups > 0.0 && each % static_cast<int>(1.0 / hiccups) == 0);
            static_cast<void>(analysis.learn(akira::play::LinkWindow{ .picture = asked, .receivedMbps = std::min(wanted, carries),
                .roundTrip = 38.0, .slowRoundTrip = wrong ? 121.0 : 52.0, .lossPercent = wrong ? 3.4 : 0.1,
                .picturesLost = wrong ? 8U : 0U, .decodeMs = 5.0 }));
        }
        picture.measured();
    }
    auto pictureOptions() -> akira::settings::ui::PictureOptions& { return picture; }
    auto soundOptions() -> akira::settings::ui::SoundOptions& { return sound; }
    auto streamSettings() -> akira::play::StreamSettings& { return stream; }
    auto board() -> akira::play::ui::Mapping& { return mapping; }
    auto couchModel() -> akira::play::ui::Couch& { return *couch; }
    auto accountModel() -> akira::accounts::ui::AccountModel& { return *accounts; }
    auto accountDesk() -> tests::FakeAccountDesk& { return desk; }
    auto table() -> tests::FakeCouchTable& { return couchTable; }
    auto text() -> const StringCatalog& { return *strings; }

    ShellModel model;
    Notices notices;
    ConsoleShelf shelf;
    bool analysing = false;
    bool automaticInUse = false;

    auto introspection() -> const runtime::Introspection& { return application->introspection(); }

private:
    void loadAssets()
    {
        const std::filesystem::path fonts = std::filesystem::path(ARISA_ASSETS_DIR) / "arisa" / "fonts";
        const std::filesystem::path resources(AKIRA_RESOURCES_DIR);
        add("arisa/fonts/InterVariable.ttf", fonts / "InterVariable.ttf");
        add("arisa/fonts/MaterialSymbolsRounded.ttf", fonts / "MaterialSymbolsRounded.ttf");
        add("arisa/fonts/MaterialSymbolsRoundedFilled.ttf", fonts / "MaterialSymbolsRoundedFilled.ttf");
        add("arisa/fonts/JetBrainsMono-Regular.ttf", fonts / "JetBrainsMono-Regular.ttf");
        add("img/chiaking.png", resources / "img" / "chiaking.png");
        add("img/console/ps5.png", resources / "img" / "console" / "ps5.png");
        add("img/console/ps4.png", resources / "img" / "console" / "ps4.png");
        add("img/icon.jpg", resources / "img" / "icon.jpg");
        for (const auto& entry : std::filesystem::directory_iterator(resources / "img" / "brand"))
            add("img/brand/" + entry.path().filename().string(), entry.path());
        for (const auto& entry : std::filesystem::directory_iterator(resources / "platform" / "nx" / "img" / "pads"))
            if (entry.path().extension() == ".png")
                add("img/pads/" + entry.path().filename().string(), entry.path());
        for (const char* folder : { "ps5", "buttons" })
            for (const auto& entry : std::filesystem::directory_iterator(resources / "img" / folder))
                add("img/" + std::string(folder) + "/" + entry.path().filename().string(), entry.path());
        for (const std::string language : { "en", "fr", "pt", "zh-Hans", "zh-Hant" })
            add("strings/" + language + ".toml", resources / "strings" / (language + ".toml"));
    }

    void seedLogs()
    {
        const std::filesystem::path folder = root / "logs";
        std::filesystem::create_directories(folder / "connections");
        std::ofstream(folder / "akira.log") << "21:40:12 [INFO] akira 2.4 starting on nx\n"
                                               "21:40:12 [INFO] [ARISA] ui thread core 0\n"
                                               "21:40:13 [DEBUG] discovery reply 192.168.20.40 PS5 ready\n"
                                               "21:40:13 [WARN] console clock is 4 s ahead\n"
                                               "21:40:14 [ERROR] takion: retransmit window exhausted\n"
                                               "    at Connection::feed\n"
                                               "21:40:15 [INFO] stream recovered\n";
        std::ofstream(folder / "connections" / "living-room.log") << "21:41:02 [INFO] rtt 12 ms loss 0.0%\n";
    }

    void add(std::string_view at, const std::filesystem::path& file)
    {
        std::ifstream stream(file, std::ios::binary);
        const std::vector<char> raw{ std::istreambuf_iterator<char>(stream), std::istreambuf_iterator<char>() };
        std::vector<std::byte> bytes(raw.size());
        std::ranges::transform(raw, bytes.begin(), [](char value) { return std::byte(value); });
        if (auto path = provider::AssetPath::create(at))
            providers.assets().add(std::move(*path), bytes);
    }

    static auto centre(composition::Rect area) -> composition::Point
    {
        return composition::Point{ .x = area.x + (area.width * 0.5F), .y = area.y + (area.height * 0.5F) };
    }

    auto pixel(composition::Point point) -> provider::PixelPoint
    {
        const float factor = static_cast<float>(surfaceSize.width.value()) / viewportWidth();
        return provider::PixelPoint{ .x = point.x * factor, .y = point.y * factor };
    }

    auto touch(provider::PixelPoint point, provider::TouchPhase phase, int frames) -> bool
    {
        provider::InputFrame frame;
        frame.touches.push_back(provider::Touch{ .id = provider::TouchId{ 1 }, .position = point, .phase = phase });
        providers.input().push(frame);
        return settle(frames);
    }

    static inline std::atomic<int> counter{ 0 };
    provider::SurfaceSize surfaceSize = handheld;
    provider::headless::HeadlessProviderFactory providers;
    std::filesystem::path root;
    akira::settings::SettingsStore store;
    akira::play::StreamSettings stream;
    akira::play::ControllerSettings controllers;
    akira::network::NetworkSettings network;
    akira::settings::DeveloperSettings developer;
    akira::app::AppSettings appSettings;
    akira::play::AutoPicture automatic;
    akira::settings::ui::PictureOptions picture;
    akira::settings::ui::SoundOptions sound;
    akira::settings::ui::ControlOptions controls;
    akira::settings::HelpCatalog help;
    ThemePacks packs;
    QuietMaintenance maintenance;
    SamplePads pads;
    ScriptedCapture capture;
    QuietNotifier notifier;
    QuietTunnel tunnel;
    tests::FakeUiDispatcher dispatcher;
    akira::settings::ui::SettingsModel settings;
    akira::play::ui::Mapping mapping;
    akira::network::ui::TunnelControl tunnelControl;
    QuietConsoles consoles;
    QuietStream streamCommands;
    std::optional<StringCatalog> strings;
    std::optional<akira::network::ui::NatCheck> nat;
    ShellScreen::Parts parts;
    akira::play::ui::StatsBoard statsBoard;
    akira::play::StatsHudPlacement hudPlacement;
    std::optional<runtime::Application> application;
    std::optional<composition::ExclusiveFrame> exclusive;
    std::optional<runtime::OverlayHandle> dockShown;
    std::optional<runtime::OverlayHandle> modalShown;
    std::optional<runtime::InputBlock> streamBlocked;
    std::optional<runtime::InputPassthrough> dockPassed;
    tests::FakeCouchTable couchTable;
    std::optional<akira::play::ui::Couch> couch;
    tests::FakeAccountDesk desk;
    std::optional<akira::accounts::ui::AccountModel> accounts;
    akira::log::ui::LogShelf logs;
};

}

TEST(arisa_rail_stops_are_named_and_tall)
{
    Shots shots;
    shots.model.ready();
    shots.showHouse();
    REQUIRE(shots.start(shots.shell()));
    std::optional<arisa::runtime::Introspection::NodeRecord> stop;
    for (const arisa::runtime::Introspection::NodeRecord& record : shots.introspection().nodes())
        if (record.key == "rail.stop.0")
            stop = record;
    REQUIRE(stop.has_value());
    CHECK(stop->bounds.width > akira::app::arisa::Rail::stopHeight * 2.0F);
    CHECK(std::abs(stop->bounds.height - akira::app::arisa::Rail::stopHeight) < 0.5F);
}

TEST(arisa_pad_alone_reaches_and_leaves_every_settings_page)
{
    using provider::Button;
    using Screen = akira::settings::ui::SettingsScreen;
    Shots shots;
    shots.model.ready();
    shots.showConsoles({ Shots::facts("Living room", true, true, false) });
    REQUIRE(shots.start(shots.shell()));
    CHECK(shots.focusedWithin("Living room.primary"));
    REQUIRE(shots.pad(provider::Buttons{ Button::dpad_down }));
    CHECK(shots.focusedWithin("shell.page"));
    REQUIRE(shots.pad(provider::Buttons{ Button::dpad_left }));
    CHECK(shots.focusedWithin("rail.stop.0"));
    REQUIRE(shots.pad(provider::Buttons{ Button::dpad_down }));
    CHECK(shots.focusedWithin("rail.stop.1"));
    REQUIRE(shots.pad(provider::Buttons{ Button::a }));
    CHECK(shots.focusedWithin(Screen::menuKey(Screen::Page::General)));
    REQUIRE(shots.pad(provider::Buttons{ Button::dpad_right }));
    CHECK(shots.focusedWithin("settings.content"));
    REQUIRE(shots.pad(provider::Buttons{ Button::b }));
    CHECK(shots.focusedWithin(Screen::menuKey(Screen::Page::General)));
    shots.settingsModel().open(akira::settings::ui::SettingsModel::Detail::Mapping);
    REQUIRE(shots.settle());
    CHECK(shots.spills("settings.panel").empty());
    REQUIRE(shots.pad(provider::Buttons{ Button::b }));
    CHECK(shots.focusedWithin(Screen::menuKey(Screen::Page::General)));
    const std::vector<Screen::Page> pages = Screen::pages(shots.settingsModel());
    for (std::size_t step = 2; step < pages.size(); ++step)
    {
        REQUIRE(shots.pad(provider::Buttons{ Button::dpad_down }));
        CHECK(shots.focusedWithin(Screen::menuKey(pages[step])));
    }
    REQUIRE(shots.pad(provider::Buttons{ Button::b }));
    CHECK(shots.focusedWithin("rail.stop.1"));
}

TEST(arisa_probe_rail_on_trophies)
{
    for (const std::string_view pack : ThemePacks::names)
        for (const float scale : { 1.25F, 2.0F })
        {
            Shots shots;
            shots.uiScale = scale;
            shots.model.ready();
            shots.showHouse();
            shots.model.offer(true);
            REQUIRE(shots.start(shots.shell(), pack, appearance::ColorSchemePreference::dark, Shots::switch2Handheld,
                provider::DisplayMode::handheld));
            shots.model.show(ShellModel::Page::Trophies);
            REQUIRE(shots.settle());
            for (const arisa::runtime::Introspection::NodeRecord& record : shots.introspection().nodes())
                if (record.key == "rail" || record.key == "rail.stop.0" || record.key == "shell.page" || record.key == "trophies.screen")
                    std::fprintf(stderr, "PROBE %.*s %.2f %s bounds %.1f,%.1f %.1fx%.1f\n", static_cast<int>(pack.size()),
                        pack.data(), scale, record.key.c_str(), record.bounds.x, record.bounds.y, record.bounds.width,
                        record.bounds.height);
            std::fprintf(stderr, "PROBE %.*s %.2f viewport %.1f\n", static_cast<int>(pack.size()), pack.data(), scale,
                shots.viewportWidth());
            CHECK(shots.write(std::format("rail_trophies_{}_{}", pack, static_cast<int>(scale * 100.0F))));
        }
}

TEST(arisa_layered_card_stage_fills_the_card)
{
    Shots shots;
    shots.model.ready();
    shots.showHouse();
    const akira::consoles::ui::ConsoleShelf::Card card = shots.shelf.view().get().cards.front();
    akira::consoles::ui::RecentShelf::Banner banner{ .catalogName = card.catalogName,
        .titleId = "PPSA00000_00",
        .background = "https://example.invalid/cover.jpg",
        .logo = "https://example.invalid/logo.png" };
    composition::Element shown = shots.consoleCard(card, banner)
                                     .frame({ .width = 1100.0F })
                                     .padding(theme::Space{ 40.0F })
                                     .frame({ .max_width = composition::infinity, .max_height = composition::infinity,
                                         .alignment = composition::Alignment::top_leading });
    REQUIRE(shots.start(std::move(shown)));
    const std::optional<composition::Rect> stage = shots.areaOf("card.stage");
    const std::optional<composition::Rect> whole = shots.areaOf(card.catalogName);
    REQUIRE(stage.has_value());
    REQUIRE(whole.has_value());
    std::fprintf(stderr, "PROBE stage %.1f,%.1f %.1fx%.1f card %.1f,%.1f %.1fx%.1f\n", stage->x, stage->y, stage->width,
        stage->height, whole->x, whole->y, whole->width, whole->height);
    CHECK(shots.write("layered_card"));
    CHECK(std::abs(stage->width - whole->width) < 1.0F);
    CHECK(std::abs(stage->height - whole->height) < 1.0F);
}

TEST(arisa_shot_consoles)
{
    Shots shots;
    shots.model.ready();
    shots.showHouse();
    REQUIRE(shots.start(shots.shell()));
    CHECK(shots.write("consoles"));
}

TEST(arisa_shot_network_facts)
{
    const provider::SurfaceSize switch2{ .width = provider::SurfaceWidth{ 1920 }, .height = provider::SurfaceHeight{ 1080 } };
    const akira::network::NetworkFacts reachable{ .address = "192.168.20.50",
        .systemDns = { "192.168.20.1" },
        .akiraDns = { "1.1.1.1", "8.8.8.8" },
        .psn = akira::network::NetworkFacts::Psn::Reachable };
    akira::network::NetworkFacts unreachable = reachable;
    unreachable.psn = akira::network::NetworkFacts::Psn::Unreachable;
    for (const auto& [facts, scheme, name] : { std::tuple{ reachable, appearance::ColorSchemePreference::light, "network_facts_light" },
             std::tuple{ unreachable, appearance::ColorSchemePreference::dark, "network_facts_unreachable_dark" } })
    {
        Shots shots;
        shots.model.ready();
        shots.showHouse();
        shots.model.learn(facts);
        REQUIRE(shots.start(shots.shell(), ThemePacks::standard, scheme, switch2));
        CHECK(shots.write(name));
    }
}

namespace {

struct Asked {
    int waits = 0;
    int restarts = 0;
    int quits = 0;

    auto trouble(Shots& shots, akira::play::ui::GameNotice::Shown& notice) -> composition::Element
    {
        notice.set({ .title = shots.text().text("akira/stream/link_lost"),
            .detail = shots.text().format("akira/stream/link_lost_detail", "Living room", 7),
            .symbol = "wifi_off",
            .working = true });
        std::vector<akira::play::ui::GameQuestion::Answer> answers;
        answers.push_back({ .label = shots.text().text("akira/stream/link_wait"), .key = "trouble.wait", .chosen = [this] { ++waits; } });
        answers.push_back({ .label = shots.text().text("akira/stream/link_restart"), .key = "trouble.restart", .chosen = [this] { ++restarts; } });
        answers.push_back({ .label = shots.text().text("akira/stream/link_quit"), .key = "trouble.quit", .chosen = [this] { ++quits; } });
        return shots.overVideo(akira::play::ui::GameQuestion("trouble", notice, std::move(answers)));
    }
};

}

TEST(arisa_lost_connection_is_told_and_waiting_is_the_safe_answer)
{
    using provider::Button;
    for (const std::string_view language : { "en", "fr", "pt-BR", "zh-Hans" })
    {
        Shots shots;
        shots.speak(language);
        akira::play::ui::GameNotice::Shown notice;
        Asked asked;
        REQUIRE(shots.start(asked.trouble(shots, notice)));
        // It can appear under a thumb that is busy playing.
        CHECK(shots.focusedWithin("trouble.wait"));
        CHECK(shots.shows("trouble.restart"));
        CHECK(shots.shows("trouble.quit"));
        CHECK(shots.write("trouble_" + std::string(language)));
        akira::play::ui::GameNotice next = notice.get();
        next.title = shots.text().format("akira/stream/link_again", "Living room");
        next.detail = shots.text().format("akira/stream/link_again_detail", 34);
        notice.set(next);
        REQUIRE(shots.settle());
        // The text moves on under the player without taking the choice away.
        CHECK(shots.focusedWithin("trouble.wait"));
        CHECK(shots.write("trouble_again_" + std::string(language)));
        REQUIRE(shots.pad(provider::Buttons{ Button::b }));
        CHECK_EQ(asked.waits, 1);
        REQUIRE(shots.press("trouble.restart"));
        CHECK_EQ(asked.restarts, 1);
        REQUIRE(shots.press("trouble.quit"));
        CHECK_EQ(asked.quits, 1);
    }
}

TEST(arisa_game_strip_leaves_the_game_alone)
{
    Shots shots;
    shots.speak("fr");
    akira::play::ui::GameNotice::Shown notice;
    notice.set({ .title = shots.text().text("akira/stream/weak_title"),
        .detail = shots.text().format("akira/stream/weak_detail", "540p"),
        .symbol = "warning" });
    REQUIRE(shots.start(components::ZStack(components::ZStackOptions{ .alignment = composition::Alignment::top }, Shots::video(),
        akira::play::ui::GameBanner(notice))));
    CHECK(shots.shows("game-banner"));
    CHECK(!shots.focused().has_value());
    CHECK(shots.write("strip_weak"));
    notice.set({ .title = shots.text().text("akira/stream/link_lost"),
        .detail = shots.text().format("akira/stream/link_lost_detail", "PS5 du salon", 27),
        .symbol = "wifi_off",
        .working = true });
    REQUIRE(shots.settle());
    CHECK(shots.write("strip_lost"));
}

TEST(arisa_game_names_the_controller_that_runs_out)
{
    Shots shots;
    shots.speak("fr");
    REQUIRE(shots.start(components::ZStack(Shots::video(), akira::app::arisa::StageScreen(shots.notices))));
    CHECK(shots.write("pad_low_before"));
    const std::string before = shots.pixels();
    shots.notices.notify(shots.text().format("akira/stream/pad_low", "Pro Controller"));
    REQUIRE(shots.settle());
    CHECK(shots.pixels() != before);
    CHECK(shots.write("pad_low"));
}

TEST(arisa_menu_offers_a_lighter_picture_while_the_network_is_weak)
{
    for (const bool fromStrip : { true, false })
    {
        Shots shots;
        shots.speak("fr");
        REQUIRE(shots.start(shots.weakDock(fromStrip)));
        CHECK(shots.shows("stream-dock.lighter"));
        CHECK(shots.focusedWithin(fromStrip ? "stream-dock.lighter" : "stream-dock.continue"));
        CHECK(shots.write(fromStrip ? "dock_lighter_first" : "dock_lighter"));
        REQUIRE(shots.press("stream-dock.lighter"));
        CHECK_EQ(shots.streamControls().lightened, 1);
    }
    Shots fine;
    REQUIRE(fine.start(fine.streamDock()));
    CHECK(!fine.shows("stream-dock.lighter"));
}

TEST(arisa_picture_settings_keep_the_two_screens_apart)
{
    using akira::play::StreamProfile;
    using akira::play::VideoResolution;
    Shots shots;
    shots.speak("fr");
    shots.model.ready();
    shots.showHouse();
    shots.model.showSettings(true);
    REQUIRE(shots.start(shots.shell()));
    REQUIRE(shots.settingsTab(2));
    CHECK(shots.shows("picture.screen"));
    CHECK(shots.write("picture_handheld"));
    const auto bitrate = [&](StreamProfile which) { return shots.pictureOptions().profile(which).bitrate(); };
    const int handheld = bitrate(StreamProfile::Local);
    const int tv = bitrate(StreamProfile::LocalTv);
    REQUIRE(shots.slide("picture.screen", 0.9F, 0.9F));
    REQUIRE(shots.settle(60));
    CHECK(shots.write("picture_tv"));
    REQUIRE(shots.reach("picture.bitrate"));
    REQUIRE(shots.slide("picture.bitrate", 0.5F, 0.97F));
    CHECK_EQ(bitrate(StreamProfile::Local), handheld);
    CHECK(bitrate(StreamProfile::LocalTv) > tv);

    // On a TV the page starts with what is on the TV.
    Shots docked;
    docked.upkeep().onTv = true;
    docked.model.ready();
    docked.showHouse();
    docked.model.showSettings(true);
    REQUIRE(docked.start(docked.shell()));
    REQUIRE(docked.settingsTab(2));
    const int before = docked.pictureOptions().profile(StreamProfile::LocalTv).bitrate();
    REQUIRE(docked.reach("picture.bitrate"));
    REQUIRE(docked.slide("picture.bitrate", 0.5F, 0.97F));
    CHECK(docked.pictureOptions().profile(StreamProfile::LocalTv).bitrate() > before);
}

TEST(arisa_settings_pad_steps_over_no_row)
{
    using akira::settings::ui::SettingsScreen;
    const char* only = std::getenv("PAGE_INDEX");
    Shots probe;
    const std::size_t pages = SettingsScreen::pages(probe.settingsModel()).size();
    for (std::size_t page = 0; page < pages; ++page)
    {
        if (only && static_cast<std::size_t>(std::atoi(only)) != page)
            continue;
        Shots shots;
        shots.streamSettings().setDitheringEnabled(true);
        shots.model.ready();
        shots.showHouse();
        shots.model.showSettings(true);
        REQUIRE(shots.start(shots.shell()));
        REQUIRE(shots.settingsTab(page));
        const std::vector<std::string> missed = shots.rowsStepped();
        for (const std::string& row : missed)
            std::printf("      page %zu steps over %s\n", page, row.c_str());
        CHECK(missed.empty());
    }
}

TEST(arisa_picture_settings_say_what_a_choice_gives)
{
    using akira::play::StreamProfile;
    Shots shots;
    shots.speak("fr");
    shots.model.ready();
    shots.showHouse();
    shots.model.showSettings(true);
    REQUIRE(shots.start(shots.shell()));
    REQUIRE(shots.settingsTab(2));
    CHECK(shots.shows("picture.outcome"));
    akira::settings::ui::PictureOptions& edit = shots.pictureOptions();
    edit.chooseUpscale(StreamProfile::Local, 1080);
    REQUIRE(shots.settle());
    for (const std::string_view row : { "picture.upscale", "picture.bitrate", "picture.rcas" })
    {
        const bool reached = shots.reach(row);
        if (!reached)
            std::printf("      not reached: %s\n", std::string(row).c_str());
        CHECK(reached);
        // The explanation comes to a player who stops on a row.
        REQUIRE(shots.settle(70));
        CHECK(shots.write("explained_" + std::string(row.substr(8))));
    }
    REQUIRE(shots.pad(provider::Buttons{ provider::Button::dpad_up }));
    REQUIRE(shots.focusedWithin("picture.advised"));
    REQUIRE(shots.pad(provider::Buttons{ provider::Button::a }));
    CHECK(!edit.profile(StreamProfile::Local).upscaling());
    CHECK_EQ(edit.profile(StreamProfile::Local).bitrate(), 10000);
}

TEST(arisa_automatic_picture_says_what_it_chose_and_why)
{
    using akira::play::StreamProfile;
    struct Case { const char* name; double carries; double hiccups; double motion; };
    for (const Case& each : { Case{ "start", 0.0, 0.0, 0.0 }, Case{ "best", 60.0, 0.0, 0.92 }, Case{ "limit", 6.0, 0.0, 0.92 },
             Case{ "unsteady", 60.0, 0.34, 0.92 }, Case{ "partial", 60.0, 0.0, 0.2 } })
    {
        const bool known = each.carries > 0.0;
        Shots shots;
        shots.speak("fr");
        if (known)
            shots.measured(StreamProfile::Local, each.carries, each.hiccups, each.motion);
        shots.pictureOptions().setAutomatic(true);
        shots.model.ready();
        shots.showHouse();
        shots.model.showSettings(true);
        REQUIRE(shots.start(shots.shell()));
        REQUIRE(shots.settingsTab(2));
        CHECK(shots.shows("picture.auto.why"));
        CHECK(!shots.shows("picture.bitrate"));
        CHECK(shots.shows("picture.auto.analyse"));
        CHECK(shots.shows("picture.auto.yours"));
        CHECK(shots.shows("picture.auto.picture") == known);
        CHECK(shots.shows("picture.auto.balance") == known);
        CHECK(shots.write(std::string("auto_") + each.name));
    }
}

TEST(arisa_automatic_picture_never_measured_says_so_and_changes_nothing)
{
    using akira::play::StreamProfile;
    Shots shots;
    shots.speak("fr");
    int started = 0;
    shots.pictureOptions().analyseWith([&started] { ++started; });
    shots.model.ready();
    shots.showHouse();
    shots.model.showSettings(true);
    REQUIRE(shots.start(shots.shell()));
    REQUIRE(shots.settingsTab(2));
    const auto own = shots.pictureOptions().profile(StreamProfile::Local);
    REQUIRE(shots.reach("picture.auto"));
    REQUIRE(shots.pad(provider::Buttons{ provider::Button::a }));
    REQUIRE(shots.settle());
    CHECK(!shots.pictureOptions().choice(StreamProfile::Local).known());
    CHECK(shots.pictureOptions().profile(StreamProfile::Local) == own);
    REQUIRE(shots.reach("picture.auto.analyse"));
    CHECK(shots.write("auto_analyse"));
    REQUIRE(shots.pad(provider::Buttons{ provider::Button::a }));
    CHECK_EQ(started, 1);
}

TEST(arisa_automatic_picture_keeps_its_choice_and_says_when_to_analyse_again)
{
    using akira::play::StreamProfile;
    for (const bool docked : { false, true })
    {
        Shots shots;
        shots.speak("fr");
        shots.measured(StreamProfile::Local, 60.0);
        shots.pictureOptions().setAutomatic(true);
        const akira::play::StreamPicture chosen = shots.automaticPicture().choose(StreamProfile::Local).picture;
        for (int each = 0; !docked && each < 60; ++each)
            shots.automaticPicture().learn(akira::play::LinkWindow{ .picture = chosen, .receivedMbps = 4.0, .roundTrip = 38.0,
                .slowRoundTrip = 121.0, .lossPercent = 3.4, .picturesLost = 8 });
        CHECK(shots.automaticPicture().choose(StreamProfile::Local).picture == chosen);
        shots.pictureOptions().measured();
        shots.model.ready();
        shots.showHouse();
        shots.model.showSettings(true);
        REQUIRE(shots.start(shots.shell()));
        REQUIRE(shots.settingsTab(2));
        if (docked)
            REQUIRE(shots.slide("picture.screen", 0.9F, 0.9F));
        REQUIRE(shots.settle(60));
        CHECK(shots.shows("picture.auto.why"));
        CHECK(shots.write(docked ? "auto_room" : "auto_worse"));
    }
}

TEST(arisa_analysis_tells_how_far_it_is_over_the_game)
{
    using akira::play::AnalysisRun;
    using Phase = AnalysisRun::Told::Phase;
    Shots shots;
    shots.measured(akira::play::StreamProfile::Local, 6.0);
    const auto chosen = shots.automaticPicture().choose(akira::play::StreamProfile::Local);
    struct Case { const char* name; AnalysisRun::Told told; };
    const std::array cases{
        Case{ "measuring", { .phase = Phase::Measuring, .progress = { .percent = 35, .attempt = 1, .left = std::chrono::seconds(45) } } },
        Case{ "still", { .phase = Phase::Measuring, .progress = { .percent = 35, .attempt = 2, .left = std::chrono::seconds(45), .still = true } } },
        Case{ "changing", { .phase = Phase::Changing, .left = std::chrono::seconds(5), .choice = chosen } },
        Case{ "applying", { .phase = Phase::Applying, .left = std::chrono::seconds(5), .choice = chosen } },
        Case{ "outcome", { .phase = Phase::Outcome, .choice = chosen } } };
    for (const char* language : { "fr", "en", "pt-BR", "zh-Hans", "zh-Hant" })
        for (const Case& each : cases)
        {
            Shots over;
            over.speak(language);
            akira::play::ui::GameNotice::Shown told;
            told.set(akira::play::ui::AnalysisWords(each.told, over.text()).notice());
            REQUIRE(over.start(components::ZStack(components::ZStackOptions{ .alignment = composition::Alignment::top }, Shots::video(),
                akira::play::ui::GameBanner(told))));
            if (language == std::string_view("fr"))
                CHECK(over.write(std::string("analysis_") + each.name));
            const std::optional<composition::Rect> strip = over.areaOf("game-banner");
            REQUIRE(strip.has_value());
            CHECK(strip->x >= 0.0F);
            CHECK(strip->x + strip->width <= 1280.0F);
            CHECK(strip->y + strip->height < 200.0F);
        }
}

TEST(arisa_turning_the_automatic_picture_off_brings_back_every_choice)
{
    using akira::play::StreamProfile;
    Shots shots;
    shots.speak("fr");
    akira::settings::ui::PictureOptions& edit = shots.pictureOptions();
    edit.chooseUpscale(StreamProfile::Local, 1080);
    edit.chooseBitrate(StreamProfile::Local, 7500);
    edit.chooseFps(StreamProfile::Vpn, akira::play::VideoFps::Fps30);
    edit.setRcas(true);
    edit.setRcasStrength(35);
    shots.measured(StreamProfile::Local, 6.0);
    const auto before = edit.view().get();
    const std::array stored{ shots.streamSettings().picture(StreamProfile::Local), shots.streamSettings().picture(StreamProfile::Vpn) };
    shots.model.ready();
    shots.showHouse();
    shots.model.showSettings(true);
    REQUIRE(shots.start(shots.shell()));
    REQUIRE(shots.settingsTab(2));
    REQUIRE(shots.reach("picture.auto"));
    REQUIRE(shots.settle(70));
    CHECK(shots.write("auto_help"));
    REQUIRE(shots.pad(provider::Buttons{ provider::Button::a }));
    CHECK(edit.view().get().automatic);
    CHECK(shots.shows("picture.auto.why"));
    CHECK(!shots.shows("picture.rcas"));
    REQUIRE(shots.pad(provider::Buttons{ provider::Button::a }));
    CHECK(edit.view().get() == before);
    CHECK(shots.streamSettings().picture(StreamProfile::Local) == stored[0]);
    CHECK(shots.streamSettings().picture(StreamProfile::Vpn) == stored[1]);
    CHECK(shots.shows("picture.outcome"));
}

TEST(arisa_automatic_picture_is_reached_with_the_pad)
{
    Shots shots;
    shots.speak("fr");
    shots.measured(akira::play::StreamProfile::Local, 6.0);
    int started = 0;
    shots.pictureOptions().analyseWith([&started] { ++started; });
    shots.streamSettings().setDitheringEnabled(true);
    shots.pictureOptions().setAutomatic(true);
    shots.model.ready();
    shots.showHouse();
    shots.model.showSettings(true);
    REQUIRE(shots.start(shots.shell()));
    REQUIRE(shots.settingsTab(2));
    for (const std::string& row : shots.rowsStepped())
    {
        std::printf("      steps over %s\n", row.c_str());
        CHECK(false);
    }
    REQUIRE(shots.reach("picture.auto.analyse"));
    CHECK(shots.write("auto_again"));
    REQUIRE(shots.pad(provider::Buttons{ provider::Button::a }));
    CHECK_EQ(started, 1);
    // The last analysis is worth something until the next one is done.
    CHECK(shots.pictureOptions().choice(akira::play::StreamProfile::Local).known());
}

TEST(arisa_menu_over_a_game_leaves_the_picture_to_akira)
{
    const auto open = [](Shots& shots) {
        shots.speak("fr");
        return shots.start(shots.streamDock()) && shots.press(structure::DockBar::key_of(structure::DockBar::tab_key, 1));
    };
    const auto walk = [](Shots& shots, std::string_view to, provider::Button way) {
        for (int step = 0; step < 14 && !shots.focusedWithin(to); ++step)
            if (!shots.pad(provider::Buttons{ way }))
                return false;
        return shots.focusedWithin(to);
    };
    {
        Shots shots;
        shots.measured(akira::play::StreamProfile::Local, 6.0);
        REQUIRE(open(shots));
        REQUIRE(walk(shots, "stream-dock.auto", provider::Button::dpad_up));
        CHECK(shots.write("auto_menu_off"));
        REQUIRE(shots.pad(provider::Buttons{ provider::Button::a }));
        CHECK(shots.pictureOptions().view().get().automatic);
        REQUIRE(shots.settle(60));
        CHECK(shots.shows("stream-dock.auto-why"));
        // Pressed again right away, it would go back.
        CHECK(shots.focusedWithin("stream-dock.auto"));
        REQUIRE(shots.pad(provider::Buttons{ provider::Button::a }));
        REQUIRE(shots.settle(60));
        CHECK(!shots.pictureOptions().view().get().automatic);
        CHECK(shots.focusedWithin("stream-dock.auto"));
        REQUIRE(shots.pad(provider::Buttons{ provider::Button::a }));
        REQUIRE(shots.settle(60));
        CHECK(shots.pictureOptions().view().get().automatic);
        const std::optional<composition::Rect> again = shots.areaOf("stream-dock.auto-analyse");
        const std::optional<composition::Rect> bar = shots.areaOf(structure::DockBar::key_of(structure::DockBar::tab_key, 1));
        REQUIRE(again && bar);
        CHECK(again->y + again->height < bar->y);
        CHECK(shots.shows("stream-dock.restart"));
        CHECK(shots.write("auto_menu_on"));
        REQUIRE(walk(shots, "stream-dock.restart", provider::Button::dpad_down));
        REQUIRE(walk(shots, "stream-dock.auto-analyse", provider::Button::dpad_down));
        REQUIRE(shots.pad(provider::Buttons{ provider::Button::a }));
        CHECK_EQ(shots.streamControls().analyses, 1);
    }
    {
        Shots shots;
        shots.pictureOptions().setAutomatic(true);
        REQUIRE(open(shots));
        CHECK(!shots.shows("stream-dock.restart"));
        CHECK(shots.shows("stream-dock.auto-analyse"));
        REQUIRE(shots.settle(60));
        CHECK(shots.write("auto_menu_unknown"));
    }
    {
        Shots shots;
        shots.measured(akira::play::StreamProfile::Local, 6.0);
        shots.pictureOptions().setAutomatic(true);
        shots.automaticInUse = true;
        REQUIRE(open(shots));
        CHECK(!shots.shows("stream-dock.restart"));
        CHECK(shots.shows("stream-dock.auto-analyse"));
        CHECK(shots.write("auto_menu_used"));
    }
    {
        Shots shots;
        shots.pictureOptions().setAutomatic(true);
        shots.analysing = true;
        REQUIRE(open(shots));
        CHECK(!shots.shows("stream-dock.auto-analyse"));
        CHECK(shots.write("auto_menu_running"));
        REQUIRE(walk(shots, "stream-dock.auto-stop", provider::Button::dpad_down));
        REQUIRE(shots.pad(provider::Buttons{ provider::Button::a }));
        CHECK_EQ(shots.streamControls().analysesStopped, 1);
    }
}

TEST(arisa_menu_over_a_game_explains_the_picture)
{
    Shots shots;
    shots.speak("fr");
    REQUIRE(shots.start(shots.streamDock()));
    REQUIRE(shots.press(structure::DockBar::key_of(structure::DockBar::tab_key, 1)));
    CHECK(shots.shows("stream-dock.outcome"));
    // The longest form of the panel, and still nothing to scroll.
    CHECK(shots.shows("stream-dock.resolution"));
    const std::optional<composition::Rect> title = shots.areaOf("stream-dock.outcome");
    for (int step = 0; step < 12 && !shots.focusedWithin("stream-dock.resolution"); ++step)
        REQUIRE(shots.pad(provider::Buttons{ provider::Button::dpad_up }));
    REQUIRE(shots.focusedWithin("stream-dock.resolution"));
    CHECK(shots.areaOf("stream-dock.outcome") == title);
    CHECK(shots.write("explained_menu_native"));
    REQUIRE(shots.press(structure::DockBar::key_of(structure::DockBar::tab_key, 1)));
    shots.pictureOptions().chooseUpscale(akira::play::StreamProfile::Local, 1080);
    shots.pictureOptions().chooseBitrate(akira::play::StreamProfile::Local, 20000);
    REQUIRE(shots.settle());
    CHECK(shots.write("explained_menu"));
    for (int step = 0; step < 12 && !shots.focusedWithin("stream-dock.bitrate"); ++step)
        REQUIRE(shots.pad(provider::Buttons{ provider::Button::dpad_up }));
    REQUIRE(shots.focusedWithin("stream-dock.bitrate"));
    REQUIRE(shots.settle(90));
    CHECK(shots.write("explained_menu_bitrate"));
}

TEST(arisa_card_puts_playing_first_and_deleting_away)
{
    Shots shots;
    shots.speak("fr");
    shots.model.ready();
    shots.showHouse();
    shots.model.learn({ .address = "192.168.20.50", .systemDns = { "192.168.20.1" }, .akiraDns = { "1.1.1.1" },
        .psn = akira::network::NetworkFacts::Psn::Reachable });
    REQUIRE(shots.start(shots.shell()));
    CHECK(shots.write("home_fr"));
    CHECK(shots.focusedWithin("Living room.primary"));
    CHECK(!shots.shows("Living room.delete"));
    CHECK(shots.shows("Living room.edit"));
}

TEST(arisa_shot_card_focus_walk)
{
    const provider::SurfaceSize switch2{ .width = provider::SurfaceWidth{ 1920 }, .height = provider::SurfaceHeight{ 1080 } };
    Shots shots;
    shots.model.ready();
    shots.showHouse();
    REQUIRE(shots.start(shots.shell(), ThemePacks::standard, appearance::ColorSchemePreference::dark, switch2));
    CHECK(shots.write("focus_card_0"));
    const std::array<provider::Button, 5> moves{ provider::Button::dpad_right, provider::Button::dpad_right,
        provider::Button::dpad_up, provider::Button::dpad_right, provider::Button::dpad_left };
    int step = 1;
    for (const provider::Button move : moves)
    {
        REQUIRE(shots.pad(provider::Buttons{ move }));
        CHECK(shots.write("focus_card_" + std::to_string(step++)));
    }
}

TEST(arisa_shot_consoles_single)
{
    Shots shots;
    shots.model.ready();
    shots.showConsoles({ Shots::facts("Living room", true, true, false) });
    REQUIRE(shots.start(shots.shell()));
    CHECK(shots.write("consoles_single"));
}

TEST(arisa_shot_consoles_empty)
{
    Shots shots;
    shots.model.ready();
    shots.showConsoles({});
    REQUIRE(shots.start(shots.shell()));
    CHECK(shots.write("consoles_empty"));
}

TEST(arisa_first_visit_says_what_was_taken_over)
{
    for (const std::string language : { "fr", "en", "pt-BR", "zh-Hans", "zh-Hant" })
        for (const char* const key : { "first_visit", "first_visit_failed" })
        {
            Shots shots;
            shots.speak(language);
            shots.model.ready();
            shots.showHouse();
            REQUIRE(shots.start(shots.shell()));
            shots.notices.notify(shots.text().text(std::string("akira/app/") + key));
            REQUIRE(shots.settle(40));
            CHECK(shots.write(std::string(key) + "_" + language));
        }
}

TEST(arisa_notice_leaves_the_card_of_the_connection_alone)
{
    using akira::play::ComeBack;
    Shots shots;
    shots.speak("fr");
    shots.model.ready();
    shots.showHouse();
    REQUIRE(shots.start(shots.shell()));
    akira::play::ConnectFlow flow;
    flow.restart(std::chrono::seconds(60), true);
    const auto now = ComeBack::Clock::now();
    shots.model.connecting(akira::play::ui::ConnectingScreen::progressOf(ComeBack(ComeBack::Why::Connection, now), flow, "Living room", shots.catalog(), now + ComeBack::unstoppable));
    REQUIRE(shots.settle());
    shots.notices.notify(shots.text().text("akira/connection/fail_rp_disabled"));
    static_cast<void>(shots.settle(20));
    REQUIRE(shots.shows("notice"));
    CHECK(shots.write("connecting_notice"));
    CHECK(shots.topOf("notice") > shots.topOf("connecting.cancel") + shots.heightOf("connecting.cancel"));
    CHECK(shots.topOf("notice") + shots.heightOf("notice") < 720.0F);
}

TEST(arisa_shot_toast)
{
    Shots shots;
    shots.model.ready();
    shots.showHouse();
    REQUIRE(shots.start(shots.shell()));
    shots.notices.notify("Wake-up signal sent to Bedroom");
    REQUIRE(shots.settle());
    CHECK(shots.write("toast"));
}

TEST(arisa_shot_add_console)
{
    Shots shots;
    shots.model.ready();
    ConsoleFacts attic = Shots::facts("Attic", true, false, true);
    attic.address = "192.168.20.52";
    ConsoleFacts cabin = Shots::facts("Cabin PS5", true, false, false);
    cabin.type = HostType::Remote;
    cabin.discovered = true;
    cabin.canPairOverInternet = true;
    ConsoleFacts office = Shots::facts("Office PS5", true, false, false);
    office.type = HostType::Remote;
    office.discovered = true;
    office.canPairOverInternet = true;
    office.remotePlayDisabled = true;
    ConsoleFacts study = Shots::facts("Study", true, false, false);
    study.address = "192.168.20.44";
    ConsoleFacts loft = Shots::facts("Loft", true, false, false);
    loft.address = "192.168.20.60";
    shots.showConsoles({ loft, Shots::facts("Living room", true, true, false), Shots::facts("Bedroom", false, true, true), study,
        attic, cabin, office });
    shots.shelf.offerAccount(true);
    shots.shelf.openAdd(true);
    shots.shelf.scanned(ConsoleShelf::Scan{ .running = true, .searched = true, .broadcast = "192.168.20.0/24",
        .unicast = { "192.168.30.0/24" }, .address = "192.168.20.31" });
    REQUIRE(shots.start(shots.shell()));
    CHECK(shots.shows("add-console.nearby.Study"));
    CHECK(shots.shows("add-console.nearby.Attic"));
    CHECK(!shots.shows("Study.primary"));
    CHECK(shots.cutOff().empty());
    CHECK(shots.heightOf("add-console") <= 512.0F);
    CHECK(shots.write("add_console"));
    shots.shelf.chooseMode(ConsoleShelf::AddMode::Manual);
    REQUIRE(shots.settle());
    CHECK(shots.shows("add-console.address"));
    CHECK(shots.cutOff().empty());
    CHECK(shots.heightOf("add-console") <= 512.0F);
    CHECK(shots.write("add_console_manual"));
    shots.shelf.chooseMode(ConsoleShelf::AddMode::PlayStation);
    shots.shelf.lookup(ConsoleShelf::Lookup::Ready);
    REQUIRE(shots.settle());
    CHECK(shots.shows("add-console.account.Cabin PS5"));
    CHECK(shots.cutOff().empty());
    CHECK(shots.heightOf("add-console") <= 512.0F);
    CHECK(shots.write("add_console_playstation"));
    shots.shelf.lookup(ConsoleShelf::Lookup::Failed);
    REQUIRE(shots.settle());
    CHECK(shots.shows("add-console.account-retry"));
    CHECK(shots.cutOff().empty());
    CHECK(shots.heightOf("add-console") <= 512.0F);
    CHECK(shots.write("add_console_playstation_failed"));
}

TEST(arisa_shot_console_editor)
{
    Shots shots;
    shots.model.ready();
    shots.showHouse();
    shots.shelf.edit(ConsoleShelf::Editing{ .catalogName = "Living room",
        .name = "Living room",
        .ps5 = true,
        .values = ConsoleShelf::Edit{ .address = "192.168.20.40", .pin = "1234", .takion = 0 },
        .address = true,
        .pin = true,
        .takion = { "Follow settings (v20)", "v12", "v20" },
        .deletable = true });
    REQUIRE(shots.start(shots.shell()));
    CHECK(shots.shows("console-editor.save"));
    CHECK(shots.write("console_editor"));
}

TEST(arisa_shot_exit_confirm)
{
    Shots shots;
    shots.model.ready();
    shots.showHouse();
    REQUIRE(shots.start(shots.shell()));
    REQUIRE(shots.pad(provider::Buttons{ provider::Button::b }));
    CHECK(shots.model.view().get().exiting);
    CHECK(shots.shows("exit.confirm"));
    CHECK(shots.write("exit_confirm"));
    REQUIRE(shots.press("exit.cancel"));
    CHECK(!shots.model.view().get().exiting);
    shots.model.askExit();
    REQUIRE(shots.settle());
    REQUIRE(shots.press("exit.confirm"));
    CHECK(shots.model.view().get().exitConfirmed);
}

TEST(arisa_shot_delete_console)
{
    using provider::Button;
    Shots shots;
    shots.model.ready();
    shots.showHouse();
    REQUIRE(shots.start(shots.shell()));
    shots.shelf.ask(ConsoleShelf::Prompt{ .ask = ConsoleShelf::Ask::Delete, .catalogName = "Study", .text = "Delete Study?" });
    REQUIRE(shots.settle(60));
    CHECK(shots.focusedWithin("consoles.delete-keep"));
    CHECK(shots.write("delete_console"));
    REQUIRE(shots.pad(provider::Buttons{ Button::dpad_right }));
    CHECK(shots.focusedWithin("consoles.delete-confirm"));
    REQUIRE(shots.pad(provider::Buttons{ Button::b }));
    CHECK(!shots.shelf.view().get().prompt.has_value());
}

TEST(arisa_buttons_and_rows_are_large_enough_for_a_finger)
{
    Shots shots;
    shots.model.ready();
    shots.showHouse();
    shots.model.warnDns("m.np.playstation.com", "192.168.20.1", std::chrono::steady_clock::now());
    REQUIRE(shots.start(shots.shell()));
    CHECK(shots.heightOf("dns.ok") >= 40.0F);
    shots.model.tick(std::chrono::steady_clock::now() + std::chrono::seconds(6));
    REQUIRE(shots.settle());
    CHECK(shots.focusedWithin("dns.ok"));
    REQUIRE(shots.pad(provider::Buttons{ provider::Button::a }));
    CHECK(!shots.model.view().get().dns.has_value());
    shots.settingsModel().close();
    shots.model.showSettings(true);
    REQUIRE(shots.settle(60));
    CHECK(shots.heightOf("arisa.list.row.0") >= akira::app::arisa::touchRow);
}

TEST(arisa_shot_pin)
{
    Shots shots;
    shots.model.ready();
    shots.showHouse();
    shots.shelf.ask(ConsoleShelf::Prompt{ .ask = ConsoleShelf::Ask::Pin, .catalogName = "Study" });
    REQUIRE(shots.start(shots.shell()));
    REQUIRE(shots.press(structure::DigitKeypad::key_of('4')));
    REQUIRE(shots.press(structure::DigitKeypad::key_of('8')));
    REQUIRE(shots.press(structure::DigitKeypad::key_of('2')));
    CHECK(shots.write("pin"));
}

TEST(arisa_shot_registration)
{
    Shots shots;
    shots.model.ready();
    shots.showHouse();
    shots.shelf.registering(ConsoleShelf::Registering{ .catalogName = "Study", .stage = "Step 2/4: Finding your console" });
    REQUIRE(shots.start(shots.shell()));
    CHECK(shots.write("registration"));
}

TEST(arisa_shot_connecting)
{
    Shots shots;
    shots.model.ready();
    shots.showHouse();
    shots.model.connecting("Living room");
    shots.model.stage(akira::play::ui::ConnectingScreen::Progress{
        .console = "Living room", .status = "Requesting the session", .step = 3, .steps = 6 });
    REQUIRE(shots.start(shots.shell()));
    CHECK(shots.write("connecting"));
}

TEST(arisa_shot_connecting_waits)
{
    using libchiaking::play::ConnectProgress;
    using libchiaking::play::ConnectStep;
    using libchiaking::play::EndReason;
    using std::chrono::seconds;
    Shots shots;
    shots.model.ready();
    shots.showHouse();
    shots.model.connecting("Living room");
    REQUIRE(shots.start(shots.shell()));
    const auto began = akira::play::ConnectFlow::Clock::now();
    const auto show = [&](EndReason::Cause cause, const char* name) {
        akira::play::ConnectFlow flow;
        flow.restart(seconds(60));
        ConnectProgress progress{ .step = ConnectStep::waking_console };
        progress.wait = libchiaking::progress::Wait{ libchiaking::progress::WaitReason::console_waking, seconds(2) };
        progress.previous_failure = libchiaking::play::AttemptFailure{ .cause = cause };
        flow.follow(progress, began);
        shots.model.stage(shots.connectingOf(flow.ring(began + seconds(18))));
        REQUIRE(shots.settle(60));
        CHECK(shots.cutOff().empty());
        CHECK(shots.write(name));
        CHECK(shots.shows("connecting.activity"));
        CHECK(shots.shows("connecting.details"));
    };
    show(EndReason::Cause::session_request_timeout, "connecting_waking");
    show(EndReason::Cause::session_request_refused, "connecting_not_accepting");
}

TEST(arisa_shot_session_ended_alerts)
{
    Shots shots;
    shots.model.ready();
    shots.showHouse();
    shots.model.ended(ShellModel::Ending{ .title = "Couldn't connect",
        .message = "The console didn't answer. Check that it's on and on the same network, then try again." });
    REQUIRE(shots.start(shots.shell()));
    CHECK(shots.write("alert_connect_failed"));
    Shots reconnect;
    reconnect.model.ready();
    reconnect.showHouse();
    reconnect.model.ended(ShellModel::Ending{ .title = "The stream was lost while akira was in the background. Reconnect?",
        .reconnect = true });
    REQUIRE(reconnect.start(reconnect.shell()));
    CHECK(reconnect.focusedWithin("ending.yes"));
    CHECK(reconnect.write("alert_reconnect"));
    REQUIRE(reconnect.press("ending.no"));
    CHECK(!reconnect.model.view().get().ending.has_value());
    Shots rest;
    bool turnedOff = false;
    std::vector<akira::app::arisa::Confirmation::Choice> choices;
    choices.push_back(akira::app::arisa::Confirmation::Choice{ .label = rest.text().text("akira/stream/keep_on"),
        .chosen = [] {},
        .key = "leave-confirm.keep" });
    choices.push_back(akira::app::arisa::Confirmation::Choice{ .label = rest.text().text("akira/stream/turn_off"),
        .chosen = [&turnedOff] { turnedOff = true; },
        .emphasis = akira::app::arisa::Confirmation::Emphasis::Prominent,
        .key = "leave-confirm.turn-off" });
    REQUIRE(rest.start(rest.overVideo(akira::app::arisa::Confirmation(rest.text().format("akira/stream/turn_off_title",
                                                                           std::string("Living room")),
        rest.text().text("akira/stream/turn_off_message"), std::move(choices), [] {})
                                          .dimmed("leave-confirm"))));
    CHECK(rest.write("alert_rest_on_exit"));
    REQUIRE(rest.press("leave-confirm.turn-off"));
    CHECK(turnedOff);
}

TEST(arisa_shot_stats_hud)
{
    using Appearance = akira::play::DiagnosticsAppearance;
    struct Case {
        const char* name;
        Appearance appearance;
        bool upscaled;
    };
    const std::array cases{
        Case{ "stats_hud_compact", { .level = Appearance::Level::Compact }, false },
        Case{ "stats_hud_compact_clear", { .level = Appearance::Level::Compact, .glass = Appearance::Glass::Clear }, true },
        Case{ "stats_hud_standard_sheet", { .level = Appearance::Level::Standard }, false },
        Case{ "stats_hud_standard_floating",
            { .level = Appearance::Level::Standard, .layout = Appearance::Layout::Floating }, true },
        Case{ "stats_hud_standard_dimmed",
            { .level = Appearance::Level::Standard, .glass = Appearance::Glass::ClearDimmed }, false },
        Case{ "stats_hud_standard_health",
            { .level = Appearance::Level::Standard, .glass = Appearance::Glass::HealthTint, .layout = Appearance::Layout::Floating },
            false },
        Case{ "stats_hud_full_sheet", { .level = Appearance::Level::Full, .glass = Appearance::Glass::Solid }, true },
        Case{ "stats_hud_full_floating",
            { .level = Appearance::Level::Full, .glass = Appearance::Glass::Clear, .layout = Appearance::Layout::Floating }, true },
    };
    for (const Case& shown : cases)
    {
        Shots shots;
        REQUIRE(shots.start(shots.hud(shown.appearance, shown.upscaled)));
        REQUIRE(shots.followHud());
        CHECK(shots.write(shown.name));
    }
    Shots dragged;
    REQUIRE(dragged.start(dragged.hud({ .level = Appearance::Level::Standard }, true)));
    dragged.dragHud({ .x = 60.0F / 1280.0F, .y = 60.0F / 720.0F }, { .x = 400.0F / 1280.0F, .y = 300.0F / 720.0F });
    REQUIRE(dragged.settle());
    CHECK(dragged.write("stats_hud_standard_dragged"));
}

TEST(arisa_shot_settings_pages)
{
    constexpr std::array names{ "settings_account", "settings_general", "settings_picture", "settings_controls",
        "settings_updates", "settings_network", "settings_debug", "settings_config", "settings_power_user",
        "settings_developer", "settings_build_info", "settings_about" };
    Shots shots;
    shots.model.ready();
    shots.showHouse();
    shots.model.showSettings(true);
    REQUIRE(shots.start(shots.shell()));
    for (std::size_t index = 0; index < names.size(); ++index)
    {
        REQUIRE(shots.settingsTab(index));
        CHECK(shots.write(names[index]));
    }
    shots.checkNat();
    REQUIRE(shots.settle());
    REQUIRE(shots.settingsTab(5));
    CHECK(shots.write("settings_network_checked"));
}

TEST(arisa_settings_stay_inside_their_box_at_every_scale)
{
    constexpr std::array scales{ 1.25F, 1.5F, 2.0F };
    constexpr std::array sizes{ arisa::theme::DynamicTypeSize::large, arisa::theme::DynamicTypeSize::xxx_large };
    constexpr std::size_t pageCount = 12;
    std::size_t failures = 0;
    for (const float scale : scales)
        for (const arisa::theme::DynamicTypeSize size : sizes)
        {
            Shots shots;
            shots.uiScale = scale;
            shots.typeSize = size;
            shots.model.ready();
            shots.showHouse();
            shots.model.showSettings(true);
            REQUIRE(shots.start(shots.shell()));
            for (std::size_t index = 0; index < pageCount; ++index)
            {
                REQUIRE(shots.settingsTab(index));
                const std::vector<std::string> spilled = shots.spills("settings.panel");
                for (const std::string& line : spilled)
                    std::fprintf(stderr, "SPILL scale %.2f size %d page %zu: %s\n", scale, static_cast<int>(size), index,
                        line.c_str());
                std::fprintf(stderr, "CHECKED scale %.2f size %d page %zu: %zu spill(s)\n", scale, static_cast<int>(size),
                    index, spilled.size());
                failures += spilled.size();
                if (!spilled.empty() || (scale == 2.0F && size == arisa::theme::DynamicTypeSize::xxx_large))
                    CHECK(shots.write(std::format("settings_spill_{}_{}_{}", static_cast<int>(scale * 100.0F),
                        static_cast<int>(size), index)));
            }
        }
    CHECK(failures == 0);
}

TEST(arisa_shot_mapping_board)
{
    const provider::SurfaceSize switch2{ .width = provider::SurfaceWidth{ 1920 }, .height = provider::SurfaceHeight{ 1080 } };
    for (const auto scheme : { appearance::ColorSchemePreference::light, appearance::ColorSchemePreference::dark })
    {
        const std::string tone = scheme == appearance::ColorSchemePreference::light ? "light" : "dark";
        Shots shots;
        shots.model.ready();
        shots.showHouse();
        shots.model.showSettings(true);
        shots.settingsModel().open(akira::settings::ui::SettingsModel::Detail::Mapping);
        REQUIRE(shots.start(shots.shell(), ThemePacks::standard, scheme, switch2));
        CHECK(shots.write("mapping_board_" + tone));
        for (int step = 0; step < 12; ++step)
            REQUIRE(shots.pad(provider::Buttons{ provider::Button::dpad_down }));
        CHECK(shots.write("mapping_board_lower_" + tone));
    }
}

TEST(arisa_shot_settings_details)
{
    Shots shots;
    shots.model.ready();
    shots.showHouse();
    shots.model.showSettings(true);
    shots.settingsModel().scanPads();
    shots.settingsModel().open(akira::settings::ui::SettingsModel::Detail::Mapping);
    REQUIRE(shots.start(shots.shell()));
    CHECK(shots.write("settings_mapping"));
    shots.board().capture(akira::play::RemapTarget::Cross);
    REQUIRE(shots.settle());
    CHECK(shots.write("settings_mapping_capture"));
    shots.board().cancel();
    shots.settingsModel().open(akira::settings::ui::SettingsModel::Detail::Pad, 1);
    REQUIRE(shots.settle());
    CHECK(shots.write("settings_pad_dualsense"));
    shots.settingsModel().open(akira::settings::ui::SettingsModel::Detail::Pad, 0);
    REQUIRE(shots.settle());
    CHECK(shots.write("settings_pad_pro"));
    shots.settingsModel().close();
    shots.settingsModel().ask(akira::settings::ui::SettingsModel::Entry::Subnet);
    REQUIRE(shots.settle());
    CHECK(shots.write("settings_subnet_entry"));
}

TEST(arisa_settings_capture_assigns_the_combo)
{
    Shots shots;
    akira::play::ui::Mapping& board = shots.board();
    const akira::play::RemapTarget cross = akira::play::RemapTarget::Cross;
    board.capture(cross);
    REQUIRE(board.view().get().capturing.has_value());
    board.cancel();
    CHECK(!board.view().get().capturing.has_value());
    board.reset(cross);
    CHECK(board.board().isDefault(cross));
}

TEST(arisa_shot_stream_dock_stream_panel)
{
    constexpr std::size_t colourTabs = AKIRA_PLATFORM_OUNCE ? 1 : 0;
    Shots shots;
    REQUIRE(shots.start(shots.streamDock()));
    REQUIRE(shots.press(structure::DockBar::key_of(structure::DockBar::tab_key, 1)));
    CHECK(shots.shows("stream-dock.restart"));
    CHECK(shots.write("stream_dock_stream"));
    if constexpr (AKIRA_PLATFORM_OUNCE)
    {
        REQUIRE(shots.press(structure::DockBar::key_of(structure::DockBar::tab_key, 2)));
        CHECK(shots.shows("stream-dock.akira/stream_menu/colour_gamma"));
        CHECK(shots.write("stream_dock_colour"));
    }
    REQUIRE(shots.press(structure::DockBar::key_of(structure::DockBar::tab_key, 2 + colourTabs)));
    CHECK(shots.shows("stream-dock.volume"));
    CHECK(shots.write("stream_dock_sound"));
    REQUIRE(shots.press(structure::DockBar::key_of(structure::DockBar::tab_key, 0)));
    CHECK(shots.shows("stream-dock.disconnect"));
    CHECK(shots.shows("stream-dock.home"));
    CHECK(shots.write("stream_dock_session_home"));
    REQUIRE(shots.press("stream-dock.home"));
    CHECK_EQ(shots.streamControls().homes, 1);
}

TEST(arisa_stream_dock_colour_and_volume_apply_live_and_persist)
{
    Shots shots;
    REQUIRE(shots.start(shots.streamDock()));
    if constexpr (AKIRA_PLATFORM_OUNCE)
    {
        REQUIRE(shots.press(structure::DockBar::key_of(structure::DockBar::tab_key, 2)));
        CHECK(shots.shows("stream-dock.colour-reset"));
        shots.pictureOptions().setColour(akira::play::ColourAdjustments(0.1, 1.2, 0.8, 1.4));
        REQUIRE(shots.settle());
        CHECK(shots.write("stream_dock_colour_adjusted"));
        REQUIRE(shots.press("stream-dock.colour-reset"));
        CHECK(shots.streamControls().colour.isNeutral());
        CHECK(shots.pictureOptions().view().get().colour.isNeutral());
        CHECK(shots.streamSettings().colour().isNeutral());
    }
    shots.soundOptions().setVolume(akira::play::Volume(0.4));
    CHECK(std::abs(shots.streamSettings().volume().level() - 0.4) < 1e-9);
}

TEST(arisa_shot_stream_dock)
{
    Shots shots;
    REQUIRE(shots.start(shots.dock()));
    CHECK(shots.write("stream_dock_session"));
    REQUIRE(shots.press(structure::DockBar::key_of(structure::DockBar::tab_key, 1)));
    CHECK(shots.write("stream_dock_stats"));
    REQUIRE(shots.press(structure::DockBar::key_of(structure::DockBar::tab_key, 2)));
    CHECK(shots.write("stream_dock_controls"));
    REQUIRE(shots.press("stream-dock.mapping-open"));
    CHECK(shots.heightOf("stream-dock.mapping") <= 556.0F);
    CHECK(shots.shows("stream-dock.mapping-back"));
    CHECK(shots.write("stream_dock_mapping"));
    REQUIRE(shots.press("stream-dock.mapping-back"));
    CHECK(shots.shows("stream-dock.panel"));
}

TEST(arisa_menu_opens_on_keep_playing_and_the_pad_reaches_every_choice)
{
    Shots shots;
    REQUIRE(shots.start(Shots::video()));
    shots.streamWithDock();
    REQUIRE(shots.settle());
    CHECK(shots.focusedWithin("stream-dock.continue"));
    REQUIRE(shots.pad(provider::Buttons{ provider::Button::a }));
    CHECK_EQ(shots.streamControls().resumes, 1);
    REQUIRE(shots.pad(provider::Buttons{ provider::Button::b }));
    CHECK_EQ(shots.streamControls().resumes, 2);
    std::set<std::string> reached;
    REQUIRE(shots.pad(provider::Buttons{ provider::Button::dpad_down }));
    for (int step = 0; step < 4; ++step)
        REQUIRE(shots.pad(provider::Buttons{ provider::Button::dpad_left }));
    for (int step = 0; step < 4; ++step)
    {
        for (const char* key : { "stream-dock.home", "stream-dock.sleep", "stream-dock.disconnect" })
            if (shots.focusedWithin(key))
                reached.insert(key);
        REQUIRE(shots.pad(provider::Buttons{ provider::Button::dpad_right }));
    }
    CHECK_EQ(reached.size(), std::size_t{ 3 });
    CHECK(shots.focusedWithin("stream-dock.disconnect"));
    REQUIRE(shots.pad(provider::Buttons{ provider::Button::a }));
    REQUIRE(shots.pad(provider::Buttons{ provider::Button::dpad_left }));
    REQUIRE(shots.pad(provider::Buttons{ provider::Button::a }));
    CHECK(shots.streamControls().rests == std::vector<bool>({ false, true }));
    REQUIRE(shots.pad(provider::Buttons{ provider::Button::dpad_left }));
    REQUIRE(shots.pad(provider::Buttons{ provider::Button::a }));
    CHECK_EQ(shots.streamControls().homes, 1);
}

TEST(arisa_menu_shoulders_turn_the_tabs_and_a_touch_outside_resumes)
{
    Shots shots;
    REQUIRE(shots.start(Shots::video()));
    shots.streamWithDock();
    REQUIRE(shots.settle());
    REQUIRE(shots.pad(provider::Buttons{ provider::Button::r }));
    CHECK(shots.shows("stream-dock.akira/diagnostics/level"));
    REQUIRE(shots.pad(provider::Buttons{ provider::Button::l }));
    CHECK(shots.shows("stream-dock.continue"));
    REQUIRE(shots.pad(provider::Buttons{ provider::Button::l }));
    CHECK(shots.shows("stream-dock.mapping-open"));
    REQUIRE(shots.pad(provider::Buttons{ provider::Button::r }));
    CHECK(shots.shows("stream-dock.continue"));
    // A touch on the panel itself, between two controls, is not a way out.
    const std::optional<composition::Rect> panel = shots.areaOf("stream-dock.panel");
    REQUIRE(panel.has_value());
    REQUIRE(shots.touchAt(panel->x + 8.0F, panel->y + 8.0F));
    CHECK_EQ(shots.streamControls().resumes, 0);
    REQUIRE(shots.touchAt(40.0F, 40.0F));
    CHECK_EQ(shots.streamControls().resumes, 1);
    for (const char* key : { "stream-dock.continue", "stream-dock.home", "stream-dock.sleep", "stream-dock.disconnect" })
        CHECK(shots.heightOf(key) >= 60.0F);
}

TEST(arisa_menu_stays_on_the_screen_at_every_scale_in_french)
{
    using Size = arisa::theme::DynamicTypeSize;
    std::size_t failures = 0;
    for (const float scale : { 1.0F, 1.25F, 1.5F, 2.0F })
        for (const Size size : { Size::large, Size::xxx_large })
        {
            Shots shots;
            shots.speak("fr");
            shots.uiScale = scale;
            shots.typeSize = size;
            REQUIRE(shots.start(shots.streamDock()));
            for (std::size_t tab = 0; tab < 5; ++tab)
            {
                REQUIRE(shots.press(structure::DockBar::key_of(structure::DockBar::tab_key, tab)));
                const std::optional<composition::Rect> panel = shots.areaOf("stream-dock.panel");
                REQUIRE(panel.has_value());
                const std::optional<composition::Rect> bar = shots.areaOf("stream-dock.tabs");
                REQUIRE(bar.has_value());
                const auto screen = shots.introspection().viewport();
                const bool fits = panel->y >= 0.0F && panel->x >= 0.0F && panel->x + panel->width <= screen.width
                    && panel->y + panel->height <= bar->y && bar->x >= 0.0F && bar->x + bar->width <= screen.width
                    && bar->y + bar->height <= screen.height;
                failures += fits ? 0 : 1;
                std::fprintf(stderr, "CHECKED scale %.2f size %d tab %zu: panel y %.0f h %.0f %s\n", scale, static_cast<int>(size),
                    tab, panel->y, panel->height, fits ? "fits" : "SPILLS");
                CHECK(shots.write(std::format("menu_fr_{}_{}_{}", static_cast<int>(scale * 100.0F), static_cast<int>(size), tab)));
            }
        }
    CHECK(failures == 0);
}

TEST(arisa_french_fits_the_consoles_and_every_settings_page)
{
    Shots shots;
    shots.speak("fr");
    shots.model.ready();
    shots.showHouse();
    REQUIRE(shots.start(shots.shell()));
    CHECK(shots.cutOff().empty());
    CHECK(shots.write("fr_home"));
    akira::consoles::ConsoleFacts lost = Shots::facts("Living room", true, true, false);
    lost.presence = libchiaking::consoles::Presence::not_nearby;
    lost.discovered = false;
    const float card = shots.areaOf("Living room")->width;
    shots.showConsoles({ lost });
    REQUIRE(shots.settle());
    CHECK(shots.write("fr_home_lost"));
    CHECK(shots.cutOff().empty());
    CHECK(shots.areaOf("Living room")->width <= card);
    shots.model.showSettings(true);
    REQUIRE(shots.settle());
    for (std::size_t index = 0; index < 12; ++index)
    {
        REQUIRE(shots.settingsTab(index));
        const std::vector<std::string> spilled = shots.spills("settings.panel");
        for (const std::string& line : spilled)
            std::fprintf(stderr, "SPILL page %zu: %s\n", index, line.c_str());
        CHECK(spilled.empty());
        CHECK(shots.write(std::format("fr_settings_{}", index)));
    }
}

TEST(arisa_pad_is_back_on_play_after_a_game)
{
    using provider::Button;
    const auto press = [](Shots& shots, Button button) { return shots.pad(provider::Buttons{ button }); };
    for (const bool menu : { false, true })
    {
        Shots shots;
        akira::consoles::ui::RecentShelf recent;
        shots.playedLately(recent, "Living room");
        shots.model.ready();
        shots.showHouse();
        REQUIRE(shots.start(shots.shell()));
        REQUIRE(shots.focusedWithin("Living room.primary"));
        shots.model.connecting("Living room");
        REQUIRE(shots.settle());
        shots.model.streaming();
        REQUIRE(shots.settle());
        if (menu)
        {
            shots.streamWithDock();
            REQUIRE(shots.settle());
            REQUIRE(press(shots, Button::dpad_down));
            REQUIRE(press(shots, Button::dpad_right));
            shots.closeDock();
        }
        shots.model.home();
        REQUIRE(shots.settle());
        CHECK(shots.focusedWithin("Living room.primary"));
    }
}

TEST(arisa_pad_is_back_where_it_was_after_a_card)
{
    using provider::Button;
    Shots shots;
    akira::consoles::ui::RecentShelf recent;
    shots.playedLately(recent, "Living room");
    shots.model.ready();
    shots.showHouse();
    REQUIRE(shots.start(shots.shell()));
    REQUIRE(shots.pad(provider::Buttons{ Button::dpad_right }));
    REQUIRE(shots.focusedWithin("Living room.edit"));
    shots.model.askExit();
    REQUIRE(shots.settle());
    CHECK(shots.shows("exit.cancel"));
    shots.model.dismissExit();
    REQUIRE(shots.settle());
    CHECK(shots.focusedWithin("Living room.edit"));
    shots.model.ended(ShellModel::Ending{ .title = "Cut", .message = "Again?", .reconnect = true });
    REQUIRE(shots.settle());
    CHECK(shots.focusedWithin("ending.yes"));
    shots.model.dismissEnding();
    REQUIRE(shots.settle());
    CHECK(shots.focusedWithin("Living room.edit"));
}

TEST(arisa_pad_is_back_on_play_after_a_game_that_came_back)
{
    using akira::play::ComeBack;
    for (const bool stopped : { false, true })
    {
        Shots shots;
        akira::consoles::ui::RecentShelf recent;
        shots.playedLately(recent, "Living room");
        shots.model.ready();
        shots.showHouse();
        REQUIRE(shots.start(shots.shell()));
        shots.model.connecting("Living room");
        REQUIRE(shots.settle());
        shots.model.streaming();
        REQUIRE(shots.settle());
        const auto now = ComeBack::Clock::now();
        akira::play::ConnectFlow flow;
        flow.restart(std::chrono::seconds(60), true);
        shots.model.connecting(akira::play::ui::ConnectingScreen::progressOf(ComeBack(ComeBack::Why::Settings, now), flow, "Living room", shots.catalog(), now));
        REQUIRE(shots.settle());
        if (!stopped)
        {
            shots.model.streaming();
            REQUIRE(shots.settle());
        }
        shots.model.home();
        REQUIRE(shots.settle());
        CHECK(shots.focusedWithin("Living room.primary"));
    }
}

TEST(arisa_pad_is_back_on_play_after_a_failed_or_cut_connection)
{
    for (const auto& [again, played] : { std::pair(false, false), std::pair(true, false), std::pair(true, true) })
    {
        Shots shots;
        akira::consoles::ui::RecentShelf recent;
        shots.playedLately(recent, "Living room");
        shots.model.ready();
        shots.showHouse();
        REQUIRE(shots.start(shots.shell()));
        shots.model.connecting("Living room");
        REQUIRE(shots.settle());
        REQUIRE(shots.focusedWithin("connecting.cancel"));
        if (played)
        {
            shots.model.streaming();
            REQUIRE(shots.settle());
        }
        shots.model.ended(ShellModel::Ending{ .title = "Refused", .message = "No", .reconnect = again });
        REQUIRE(shots.settle());
        CHECK(shots.focusedWithin(again ? "ending.yes" : "ending.ok"));
        shots.model.dismissEnding();
        REQUIRE(shots.settle());
        CHECK(shots.focusedWithin("Living room.primary"));
    }
}

/// A game that comes back by itself, from the picture to the connection and to the picture again.
TEST(arisa_game_that_comes_back_never_shows_the_home_screen)
{
    using akira::play::ComeBack;
    using provider::Button;
    using std::chrono::seconds;
    Shots shots;
    akira::consoles::ui::RecentShelf recent;
    shots.playedLately(recent, "Living room");
    shots.model.ready();
    shots.showHouse();
    REQUIRE(shots.start(shots.shell()));
    shots.model.connecting("Living room");
    REQUIRE(shots.settle());
    shots.model.streaming();
    REQUIRE(shots.settle());
    CHECK(shots.shows("game.cover"));
    CHECK(shots.write("return_cover"));
    const auto began = ComeBack::Clock::now();
    const ComeBack back(ComeBack::Why::BestPicture, began);
    akira::play::ConnectFlow flow;
    flow.restart(seconds(60), true);
    const auto at = [&](seconds later) {
        return akira::play::ui::ConnectingScreen::progressOf(back, flow, "Living room", shots.catalog(), began + later);
    };
    shots.model.connecting(at(seconds(0)));
    for (const int step : { 1, 2, 3, 4, 6, 8 })
    {
        static_cast<void>(shots.settle(step));
        CHECK(shots.write("return_step_" + std::to_string(step)));
    }
    REQUIRE(shots.settle());
    CHECK(shots.cutOff().empty());
    CHECK(shots.write("return_promised"));
    // The thumb is still playing: none of this may stop the return, or reach the home screen underneath.
    for (const Button pressed : { Button::a, Button::b, Button::x, Button::y, Button::plus, Button::dpad_left, Button::a })
        REQUIRE(shots.pad(provider::Buttons{ pressed }));
    CHECK(shots.streamControls().cancels == 0);
    CHECK(shots.consoleCommands().primaries.empty());
    CHECK(!shots.model.view().get().exiting);
    CHECK(!shots.model.view().get().settings);
    CHECK(shots.model.view().get().phase == ShellModel::Phase::Connecting);
    // Much later than it should take, there is a way out.
    shots.model.stage(at(ComeBack::unstoppable));
    REQUIRE(shots.settle());
    CHECK(shots.write("return_stoppable"));
    REQUIRE(shots.pad(provider::Buttons{ Button::b }));
    CHECK(shots.streamControls().cancels == 1);
}

/// Two home screens that differ, and not one pixel of difference while the game comes back.
TEST(arisa_home_screen_never_shows_through_a_game_that_comes_back)
{
    using akira::play::ComeBack;
    const auto now = ComeBack::Clock::now();
    const auto filmed = [now](bool consoles, bool& plain) {
        std::vector<std::string> film;
        Shots shots;
        shots.model.ready();
        if (consoles)
            shots.showHouse();
        else
            shots.showConsoles({});
        if (!shots.start(shots.shell()))
            return film;
        shots.model.connecting("Living room");
        static_cast<void>(shots.settle());
        shots.model.streaming();
        static_cast<void>(shots.settle());
        film.push_back(shots.pixels());
        const std::string& cover = film.front();
        plain = cover.size() > 4 && cover.compare(4, std::string::npos, cover, 0, cover.size() - 4) == 0;
        akira::play::ConnectFlow flow;
        flow.restart(std::chrono::seconds(60), true);
        shots.model.connecting(akira::play::ui::ConnectingScreen::progressOf(ComeBack(ComeBack::Why::BestPicture, now), flow, "Living room", shots.catalog(), now));
        for (int frame = 0; frame < 24; ++frame)
        {
            static_cast<void>(shots.settle(1));
            film.push_back(shots.pixels());
        }
        shots.model.streaming();
        for (int frame = 0; frame < 24; ++frame)
        {
            static_cast<void>(shots.settle(1));
            film.push_back(shots.pixels());
        }
        return film;
    };
    bool plain = false;
    const std::vector<std::string> full = filmed(true, plain);
    CHECK(plain);
    const std::vector<std::string> empty = filmed(false, plain);
    CHECK(plain);
    REQUIRE(full.size() == 49 && empty.size() == full.size());
    // The edge of a letter may round one level apart, as the letters are kept in another order.
    const auto same = [](char left, char right) {
        return std::abs(static_cast<int>(static_cast<unsigned char>(left)) - static_cast<int>(static_cast<unsigned char>(right))) <= 1;
    };
    for (std::size_t frame = 0; frame < full.size(); ++frame)
        CHECK(std::ranges::equal(full[frame], empty[frame], same));
}

TEST(arisa_game_that_comes_back_says_why_in_every_language)
{
    using akira::play::ComeBack;
    using Why = ComeBack::Why;
    for (const std::string language : { "en", "fr", "pt-BR", "zh-Hans", "zh-Hant" })
    {
        Shots shots;
        shots.speak(language);
        shots.model.ready();
        shots.showHouse();
        REQUIRE(shots.start(shots.shell()));
        const auto now = ComeBack::Clock::now();
        akira::play::ConnectFlow flow;
        flow.restart(std::chrono::seconds(60), true);
        for (const Why why : { Why::BestPicture, Why::OtherPicture, Why::Analysis, Why::Settings, Why::Lighter, Why::Television, Why::Vpn, Why::Pin, Why::Connection })
        {
            const auto shown = akira::play::ui::ConnectingScreen::progressOf(ComeBack(why, now), flow, "Living room", shots.catalog(), now);
            CHECK(!shown.title.starts_with("akira/"));
            CHECK(!shown.promise.starts_with("akira/"));
            shots.model.connecting(shown);
            static_cast<void>(shots.settle(4));
            CHECK(shots.cutOff().empty());
            if (why == Why::Lighter || why == Why::Connection)
                CHECK(shots.write("return_" + language + (why == Why::Lighter ? "_lighter" : "_lost")));
        }
    }
}

TEST(arisa_shot_menu_hold_hint)
{
    Shots shots;
    akira::play::ui::MenuHoldHint::Progress progress;
    progress.set(0.3F);
    REQUIRE(shots.start(shots.overVideo(akira::play::ui::MenuHoldHint(progress, shots.catalog()))));
    CHECK(shots.shows("menu-hold.progress"));
    CHECK(shots.write("menu_hold_hint"));
}

TEST(arisa_shot_theme_packs)
{
    for (const std::string_view pack : ThemePacks::names)
    {
        Shots shots;
        shots.model.ready();
        shots.showHouse();
        REQUIRE(shots.start(shots.shell(), pack));
        CHECK(shots.themeLoaded());
        CHECK(shots.write(std::string("theme_") + std::string(pack)));
    }
    Shots light;
    light.model.ready();
    light.showHouse();
    REQUIRE(light.start(light.shell(), "akira-anniversary", appearance::ColorSchemePreference::light));
    CHECK(light.write("theme_akira-anniversary_light"));
}

TEST(arisa_touch_drives_the_shell_on_every_pack)
{
    for (const provider::SurfaceSize size : { Shots::handheld, Shots::switch2Handheld })
    {
        for (const std::string_view pack : ThemePacks::names)
        {
            Shots shots;
            shots.model.ready();
            shots.showHouse();
            REQUIRE(shots.start(shots.shell(), pack, appearance::ColorSchemePreference::dark, size));
            CHECK(shots.viewportWidth() == 1024.0F);
            REQUIRE(shots.tap("Living room.primary"));
            CHECK(shots.consoleCommands().primaries == std::vector<std::string>{ "Living room" });
        }
        Shots settings;
        settings.model.ready();
        settings.showHouse();
        settings.model.showSettings(true);
        REQUIRE(settings.start(settings.shell(), ThemePacks::standard, appearance::ColorSchemePreference::dark, size));
        REQUIRE(settings.settingsTab(1));
        const std::optional<composition::Rect> before = settings.areaOf("general.accent");
        REQUIRE(before.has_value());
        REQUIRE(settings.drag("general.accent", 240.0F));
        const std::optional<composition::Rect> after = settings.areaOf("general.accent");
        REQUIRE(after.has_value());
        CHECK(after->y < before->y - 100.0F);
    }
    for (const std::string_view pack : ThemePacks::names)
    {
        Shots docked;
        docked.model.ready();
        docked.showHouse();
        REQUIRE(docked.start(docked.shell(), pack, appearance::ColorSchemePreference::dark, Shots::switch2Handheld,
            provider::DisplayMode::docked));
        CHECK(docked.viewportWidth() == 1024.0F);
    }
}

TEST(arisa_stream_dock_focus_moves_with_the_dock_buttons)
{
    Shots shots;
    REQUIRE(shots.start(Shots::video()));
    shots.streamWithDock();
    REQUIRE(shots.settle());
    CHECK(shots.focusedWithin("stream-dock.continue"));
    for (int step = 0; step < 4 && !shots.focusedWithin("stream-dock.tabs"); ++step)
        REQUIRE(shots.pad(provider::Buttons{ provider::Button::dpad_down }));
    REQUIRE(shots.focusedWithin("stream-dock.tabs"));
    const std::optional<composition::NodeId> start = shots.focused();
    REQUIRE(shots.pad(provider::Buttons{ provider::Button::dpad_right }));
    const std::optional<composition::NodeId> right = shots.focused();
    CHECK(right.has_value() && right != start);
    CHECK(shots.focusedWithin("stream-dock.tabs"));
    REQUIRE(shots.pad(provider::Buttons{}, provider::Stick{ .x = -1.0F, .y = 0.0F }));
    CHECK(shots.focused() == start);
    REQUIRE(shots.pad(provider::Buttons{}, provider::Stick{ .x = 1.0F, .y = 0.0F }));
    CHECK(shots.focused() == right);
    REQUIRE(shots.pad(provider::Buttons{ provider::Button::dpad_up }));
    CHECK(shots.focusedWithin("stream-dock.panel"));
    REQUIRE(shots.pad(provider::Buttons{}, provider::Stick{ .x = 0.0F, .y = -1.0F }));
    CHECK(shots.focusedWithin("stream-dock.tabs"));
    CHECK(!shots.shows("stream-dock.akira/diagnostics/level"));
    REQUIRE(shots.tap(structure::DockBar::key_of(structure::DockBar::tab_key, 1)));
    CHECK(shots.shows("stream-dock.akira/diagnostics/level"));
}

TEST(arisa_shot_couch_players)
{
    Shots shots;
    shots.seatCouch();
    REQUIRE(shots.start(shots.playersDock()));
    CHECK(shots.write("couch_players"));
    shots.table().progress = 0.0F;
    shots.couchModel().invite();
    REQUIRE(shots.settle());
    CHECK(shots.couchModel().view().get().mode == akira::play::ui::Couch::Mode::ChoosingProfile);
    CHECK(shots.write("couch_choose_profile"));
    shots.couchModel().selectProfile(tests::FakeCouchTable::profile(9));
    shots.table().progress = 0.35F;
    shots.couchModel().refresh();
    REQUIRE(shots.settle());
    CHECK(shots.couchModel().view().get().mode == akira::play::ui::Couch::Mode::Claiming);
    CHECK(shots.write("couch_claiming"));
}

TEST(arisa_shot_couch_refused_seat)
{
    Shots shots;
    shots.seatCouch();
    shots.table().seatPad(2, 2, akira::play::CouchSeat{ .phase = akira::play::SeatPhase::Failed,
        .refusal = libchiaking::play::SeatRefusal::account_not_on_console(libchiaking::controllers::SeatNumber::masked(2)),
        .profileId = tests::FakeCouchTable::profile(7) });
    shots.couchModel().refresh();
    REQUIRE(shots.start(shots.playersDock()));
    CHECK(shots.write("couch_refused"));
}

TEST(arisa_french_pad_picker_fits_with_every_pad)
{
    for (const std::size_t pads : { 1U, 2U, 3U, 4U })
    {
        Shots shots;
        shots.speak("fr");
        shots.seatCouch();
        std::vector<akira::play::CouchTable::Pad>& listed = shots.table().listed;
        while (listed.size() < pads)
            listed.push_back(tests::FakeCouchTable::pad(static_cast<int>(listed.size()), "DualSense", akira::play::CouchTable::PadKind::PlayStation, true, true));
        listed.resize(pads);
        const auto now = akira::play::ui::Couch::Clock::now();
        shots.couchModel().askPad(shots.table().pads(), now, [](akira::play::ui::Couch::Pick, std::optional<akira::play::PadId>) {});
        shots.couchModel().tick(now);
        REQUIRE(shots.start(shots.overVideo(akira::play::ui::PadPicker(shots.couchModel(), shots.text()))));
        const std::optional<composition::Rect> panel = shots.areaOf("pad-picker");
        REQUIRE(panel.has_value());
        CHECK(panel->x >= 0.0F && panel->x + panel->width <= shots.viewportWidth());
        CHECK(shots.write(std::format("fr_pads_{}", pads)));
    }
}

TEST(arisa_french_account_questions_fit)
{
    Shots shots;
    shots.speak("fr");
    shots.model.ready();
    shots.showHouse();
    shots.model.showSettings(true);
    REQUIRE(shots.start(shots.shell()));
    REQUIRE(shots.settingsTab(0));
    shots.accountModel().askRemove(2);
    REQUIRE(shots.settle());
    CHECK(shots.write("fr_account_remove"));
    shots.accountModel().dismissRemove();
    shots.accountModel().askClear();
    REQUIRE(shots.settle());
    CHECK(shots.write("fr_account_clear"));
}

TEST(arisa_shot_couch_pad_picker)
{
    Shots shots;
    shots.seatCouch();
    const auto now = akira::play::ui::Couch::Clock::now();
    shots.couchModel().askPad(shots.table().pads(), now, [](akira::play::ui::Couch::Pick, std::optional<akira::play::PadId>) {});
    shots.table().picked.clear();
    shots.couchModel().tick(now);
    REQUIRE(shots.start(shots.overVideo(akira::play::ui::PadPicker(shots.couchModel(), shots.text()))));
    REQUIRE(shots.couchModel().view().get().picker.has_value());
    CHECK(shots.couchModel().view().get().picker->pads.size() == shots.table().pads().size());
    CHECK(shots.write("couch_pad_picker"));
}

TEST(arisa_shot_couch_arrival_and_passcode)
{
    Shots shots;
    shots.seatCouch();
    shots.couchModel().arrived([](akira::play::ui::Couch::Arrival) {});
    REQUIRE(shots.start(shots.overVideo(akira::play::ui::CouchPrompt(shots.couchModel(), shots.text()))));
    CHECK(shots.write("couch_arrival"));
    Shots passcode;
    passcode.seatCouch();
    passcode.couchModel().askPasscode(tests::FakeCouchTable::number(1), true, [] {});
    REQUIRE(passcode.start(passcode.overVideo(akira::play::ui::SeatPasscode(passcode.couchModel(), passcode.text()))));
    CHECK(passcode.write("couch_passcode"));
}

TEST(arisa_seat_passcode_exit_command_clears_the_typed_digits)
{
    Shots shots;
    shots.seatCouch();
    shots.couchModel().askPasscode(tests::FakeCouchTable::number(1), false, [] {});
    REQUIRE(shots.start(shots.overVideo(akira::play::ui::SeatPasscode(shots.couchModel(), shots.text()))));
    REQUIRE(shots.press(structure::DigitKeypad::key_of('1')));
    REQUIRE(shots.press(structure::DigitKeypad::key_of('2')));
    REQUIRE(shots.pad(provider::Buttons{ provider::Button::b }));
    CHECK(!shots.couchModel().view().get().passcode.has_value());
    shots.couchModel().askPasscode(tests::FakeCouchTable::number(1), false, [] {});
    REQUIRE(shots.settle());
    for (const char digit : { '3', '4', '5', '6' })
        REQUIRE(shots.press(structure::DigitKeypad::key_of(digit)));
    REQUIRE(!shots.table().passcodes.empty());
    CHECK_EQ(shots.table().passcodes.back().second, std::string("3456"));
}

TEST(arisa_shot_onboarding)
{
    Shots shots;
    shots.model.ready();
    shots.showHouse();
    shots.accountModel().welcome(false, true);
    REQUIRE(shots.start(shots.shell()));
    CHECK(shots.write("onboarding_welcome"));
    shots.accountModel().startQr();
    shots.accountDesk().qr(akira::accounts::AccountDesk::QrProgress{ .step = akira::accounts::AccountDesk::QrStep::Waiting,
        .url = "https://my.account.sony.com/central/signin/qr?code=482113&client=akira",
        .expires = std::chrono::system_clock::now() + std::chrono::seconds{ 299 } });
    REQUIRE(shots.settle());
    CHECK(shots.write("onboarding_qr"));
    shots.accountDesk().qr(akira::accounts::AccountDesk::QrProgress{ .step = akira::accounts::AccountDesk::QrStep::Failed,
        .failureKey = "akira/qr_sign_in/status_declined" });
    REQUIRE(shots.settle());
    CHECK(shots.write("onboarding_qr_failed"));
    shots.accountModel().startCompanion();
    REQUIRE(shots.settle());
    CHECK(shots.write("onboarding_companion"));
    shots.accountModel().startLegacy();
    shots.accountModel().createLegacy("bad", "");
    REQUIRE(shots.settle());
    CHECK(shots.write("onboarding_legacy"));
}

TEST(arisa_pad_reaches_every_account_token_action)
{
    using provider::Button;
    Shots shots;
    shots.model.ready();
    shots.showHouse();
    shots.model.showSettings(true);
    REQUIRE(shots.start(shots.shell()));
    REQUIRE(shots.settingsTab(0));
    REQUIRE(shots.pad(provider::Buttons{ Button::dpad_right }));
    const auto inRow = [&] {
        return shots.focusedWithin("account.reveal") || shots.focusedWithin("account.refresh") || shots.focusedWithin("account.clear");
    };
    for (int step = 0; step < 30 && !inRow(); ++step)
        REQUIRE(shots.pad(provider::Buttons{ Button::dpad_down }));
    CHECK(inRow());
    for (int step = 0; step < 2 && !shots.focusedWithin("account.reveal"); ++step)
        REQUIRE(shots.pad(provider::Buttons{ Button::dpad_left }));
    CHECK(shots.focusedWithin("account.reveal"));
    REQUIRE(shots.pad(provider::Buttons{ Button::dpad_right }));
    CHECK(shots.focusedWithin("account.refresh"));
    REQUIRE(shots.pad(provider::Buttons{ Button::dpad_right }));
    CHECK(shots.focusedWithin("account.clear"));
}

TEST(arisa_pad_moves_a_slider_only_after_a)
{
    using provider::Button;
    Shots shots;
    shots.model.ready();
    shots.showHouse();
    shots.model.showSettings(true);
    REQUIRE(shots.start(shots.shell()));
    REQUIRE(shots.settingsTab(2));
    const auto bitrate = [&] { return shots.localBitrate(); };
    const auto press = [&](Button button) { return shots.pad(provider::Buttons{ button }); };
    const auto reach = [&] {
        for (int step = 0; step < 12 && !shots.focusedWithin("picture.bitrate"); ++step)
            REQUIRE(press(Button::dpad_down));
        CHECK(shots.focusedWithin("picture.bitrate"));
    };
    const int start = bitrate();
    REQUIRE(press(Button::dpad_right));
    reach();
    REQUIRE(press(Button::dpad_right));
    CHECK_EQ(bitrate(), start);
    CHECK(shots.focusedWithin("picture.bitrate"));
    CHECK(shots.write("slider_resting"));
    REQUIRE(press(Button::dpad_left));
    CHECK_EQ(bitrate(), start);
    CHECK(shots.focusedWithin("settings.pages"));

    REQUIRE(press(Button::dpad_right));
    reach();
    REQUIRE(press(Button::a));
    REQUIRE(press(Button::dpad_right));
    const int raised = bitrate();
    CHECK(raised > start);
    CHECK(shots.focusedWithin("picture.bitrate"));
    REQUIRE(shots.settle(60));
    CHECK(shots.write("slider_editing"));
    REQUIRE(press(Button::b));
    CHECK_EQ(bitrate(), start);
    CHECK(shots.focusedWithin("picture.bitrate"));

    REQUIRE(press(Button::a));
    REQUIRE(press(Button::dpad_right));
    REQUIRE(press(Button::a));
    CHECK_EQ(bitrate(), raised);
    REQUIRE(press(Button::dpad_left));
    CHECK_EQ(bitrate(), raised);
    CHECK(shots.focusedWithin("settings.pages"));

    REQUIRE(press(Button::dpad_right));
    reach();
    REQUIRE(press(Button::a));
    REQUIRE(press(Button::dpad_left));
    REQUIRE(press(Button::dpad_down));
    CHECK(!shots.focusedWithin("picture.bitrate"));
    CHECK_EQ(bitrate(), start);
    REQUIRE(press(Button::dpad_up));
    CHECK(shots.focusedWithin("picture.bitrate"));
    REQUIRE(press(Button::dpad_right));
    CHECK_EQ(bitrate(), start);
}

TEST(arisa_pad_changes_a_dock_choice_only_after_a)
{
    using provider::Button;
    Shots shots;
    REQUIRE(shots.start(shots.streamDock()));
    REQUIRE(shots.press(structure::DockBar::key_of(structure::DockBar::tab_key, 1)));
    const auto fps = [&] {
        return shots.pictureOptions().profile(akira::play::StreamProfile::Local).fps();
    };
    const auto press = [&](Button button) { return shots.pad(provider::Buttons{ button }); };
    for (int step = 0; step < 12 && !shots.focusedWithin("stream-dock.fps"); ++step)
        REQUIRE(press(Button::dpad_up));
    REQUIRE(shots.focusedWithin("stream-dock.fps"));
    REQUIRE(fps() == akira::play::VideoFps::Fps60);
    CHECK(shots.write("dock_choice_resting"));
    REQUIRE(press(Button::dpad_left));
    REQUIRE(press(Button::dpad_right));
    CHECK(fps() == akira::play::VideoFps::Fps60);
    for (int step = 0; step < 12 && !shots.focusedWithin("stream-dock.fps"); ++step)
        REQUIRE(press(Button::dpad_up));
    REQUIRE(shots.focusedWithin("stream-dock.fps"));

    REQUIRE(press(Button::a));
    REQUIRE(press(Button::dpad_left));
    CHECK(fps() == akira::play::VideoFps::Fps30);
    REQUIRE(press(Button::dpad_left));
    CHECK(fps() == akira::play::VideoFps::Fps30);
    CHECK(shots.focusedWithin("stream-dock.fps"));
    REQUIRE(shots.settle(60));
    CHECK(shots.accentAt("stream-dock.fps", 0.1F, 18.0F));
    CHECK(!shots.accentAt("stream-dock.fps", 0.9F, 18.0F));
    CHECK(shots.write("dock_choice_editing"));
    REQUIRE(press(Button::b));
    CHECK(fps() == akira::play::VideoFps::Fps60);
    CHECK(shots.focusedWithin("stream-dock.fps"));

    REQUIRE(press(Button::a));
    REQUIRE(press(Button::dpad_left));
    REQUIRE(press(Button::a));
    REQUIRE(press(Button::dpad_right));
    CHECK(fps() == akira::play::VideoFps::Fps30);
}

TEST(arisa_slider_draws_its_value_and_edits_the_route_shown)
{
    using provider::Button;
    Shots shots;
    shots.model.ready();
    shots.showHouse();
    shots.model.showSettings(true);
    REQUIRE(shots.start(shots.shell()));
    REQUIRE(shots.settingsTab(2));
    const auto bitrate = [&](akira::play::StreamProfile which) { return shots.pictureOptions().profile(which).bitrate(); };
    const int local = bitrate(akira::play::StreamProfile::Local);
    const int vpn = bitrate(akira::play::StreamProfile::Vpn);
    REQUIRE(shots.reach("picture.bitrate"));
    REQUIRE(shots.settle());
    CHECK(!shots.accentAt("picture.bitrate", 0.9F, 13.0F));
    REQUIRE(shots.slide("picture.bitrate", 0.5F, 0.97F));
    REQUIRE(shots.settle(60));
    CHECK(shots.localBitrate() > local);
    CHECK(shots.accentAt("picture.bitrate", 0.9F, 13.0F));
    const int raised = bitrate(akira::play::StreamProfile::Local);

    REQUIRE(shots.reach("picture.route"));
    REQUIRE(shots.settle());
    REQUIRE(shots.slide("picture.route", 0.9F, 0.9F));
    REQUIRE(shots.settle(60));
    CHECK(shots.write("slider_other_route"));
    REQUIRE(shots.reach("picture.bitrate"));
    REQUIRE(shots.settle());
    REQUIRE(shots.slide("picture.bitrate", 0.5F, 0.97F));
    CHECK_EQ(bitrate(akira::play::StreamProfile::Local), raised);
    CHECK(bitrate(akira::play::StreamProfile::Vpn) != vpn);
}

TEST(arisa_finger_changes_a_dock_choice_at_once)
{
    Shots shots;
    REQUIRE(shots.start(shots.streamDock()));
    REQUIRE(shots.press(structure::DockBar::key_of(structure::DockBar::tab_key, 1)));
    const auto fps = [&] {
        return shots.pictureOptions().profile(akira::play::StreamProfile::Local).fps();
    };
    REQUIRE(fps() == akira::play::VideoFps::Fps60);
    REQUIRE(shots.slide("stream-dock.fps", 0.25F, 0.25F));
    CHECK(fps() == akira::play::VideoFps::Fps30);
}

TEST(arisa_pad_reaches_the_tunnel_and_hands_it_over)
{
    using provider::Button;
    using akira::network::TunnelMode;
    Shots shots;
    shots.model.ready();
    shots.showHouse();
    shots.model.showSettings(true);
    REQUIRE(shots.start(shots.shell()));
    REQUIRE(shots.settingsTab(5));
    REQUIRE(shots.pad(provider::Buttons{ Button::dpad_right }));
    for (int step = 0; step < 30 && !shots.focusedWithin("tunnel.mode"); ++step)
        REQUIRE(shots.pad(provider::Buttons{ Button::dpad_up }));
    REQUIRE(shots.focusedWithin("tunnel.mode"));
    REQUIRE(shots.tunnelStatus().mode == TunnelMode::Manual);
    for (int step = 0; step < 4 && !shots.focusedWithin("tunnel.disconnect"); ++step)
        REQUIRE(shots.pad(provider::Buttons{ Button::dpad_down }));
    CHECK(shots.focusedWithin("tunnel.disconnect"));
    CHECK(shots.write("settings_network_tunnel_manual"));
    for (int step = 0; step < 4 && !shots.focusedWithin("tunnel.mode"); ++step)
        REQUIRE(shots.pad(provider::Buttons{ Button::dpad_up }));
    // Passing by must not change it: A first, then left, then A.
    REQUIRE(shots.pad(provider::Buttons{ Button::a }));
    REQUIRE(shots.pad(provider::Buttons{ Button::dpad_left }));
    REQUIRE(shots.pad(provider::Buttons{ Button::a }));
    CHECK(shots.tunnelStatus().mode == TunnelMode::Automatic);
    CHECK(shots.shows("tunnel.check"));
    CHECK(shots.focusedWithin("tunnel.mode"));
    REQUIRE(shots.settle(60));
    CHECK(shots.write("settings_network_tunnel"));
}

TEST(arisa_shot_console_waits_for_the_network)
{
    using akira::network::Reach;
    const std::pair<Reach, const char*> states[] = { { Reach::Offline, "offline" }, { Reach::Looking, "looking" },
        { Reach::Opening, "opening" }, { Reach::Unreachable, "unreachable" }, { Reach::Away, "away" } };
    for (const auto& [reach, name] : states)
    {
        Shots shots;
        shots.model.ready();
        akira::consoles::ConsoleFacts lost = Shots::facts("Living room", true, true, false);
        lost.presence = libchiaking::consoles::Presence::not_nearby;
        lost.discovered = false;
        shots.showConsoles({ lost });
        REQUIRE(shots.start(shots.shell()));
        REQUIRE(shots.focusedWithin("Living room.primary"));
        shots.shelf.reached(reach);
        REQUIRE(shots.settle());
        // The pad stays on the button, which only has to be pressed once it is ready.
        CHECK(shots.focusedWithin("Living room.primary"));
        CHECK(shots.cutOff().empty());
        CHECK(shots.write(std::string("console_network_") + name));
    }
}

TEST(arisa_finger_moves_a_slider_at_once)
{
    Shots shots;
    shots.model.ready();
    shots.showHouse();
    shots.model.showSettings(true);
    REQUIRE(shots.start(shots.shell()));
    REQUIRE(shots.settingsTab(2));
    const int start = shots.localBitrate();
    // Further down the page than the screen is tall.
    REQUIRE(shots.reach("picture.bitrate"));
    REQUIRE(shots.settle());
    REQUIRE(shots.slide("picture.bitrate", 0.5F, 0.8F));
    CHECK(shots.localBitrate() > start);
}

TEST(arisa_shot_settings_account_dialogs)
{
    Shots shots;
    shots.model.ready();
    shots.showHouse();
    shots.model.showSettings(true);
    REQUIRE(shots.start(shots.shell()));
    REQUIRE(shots.settingsTab(0));
    shots.accountModel().askRemove(2);
    REQUIRE(shots.settle());
    CHECK(shots.write("settings_account_remove"));
    shots.accountModel().dismissRemove();
    shots.accountModel().reveal(true);
    REQUIRE(shots.settle());
    CHECK(shots.write("settings_account_revealed"));
}

TEST(arisa_shot_consoles_set_up)
{
    Shots shots;
    shots.model.ready();
    shots.shelf.show(ConsoleList({}, ConsoleList::Profile::None));
    REQUIRE(shots.start(shots.shell()));
    CHECK(shots.write("consoles_set_up"));
}

TEST(arisa_shot_settings_tools)
{
    Shots shots;
    shots.model.ready();
    shots.showHouse();
    shots.model.showSettings(true);
    REQUIRE(shots.start(shots.shell()));
    shots.settingsModel().open(akira::settings::ui::SettingsModel::Detail::Logs);
    REQUIRE(shots.settle());
    CHECK(shots.write("settings_logs"));
    REQUIRE(shots.press("logs.entry.akira.log"));
    CHECK(shots.write("settings_log_file"));
    shots.settingsModel().openDiscoveryLog();
    REQUIRE(shots.settle());
    CHECK(shots.write("settings_discovery_log"));
    shots.settingsModel().runBenchmark();
    REQUIRE(shots.settle());
    CHECK(!shots.settingsModel().view().get().benchmarking);
    CHECK(shots.settingsModel().view().get().benchmark.size() == 11);
    CHECK(shots.write("settings_benchmark"));
    shots.settingsModel().close();
    REQUIRE(shots.settle());
    REQUIRE(shots.settingsTab(11));
    REQUIRE(shots.press("about.project.chiaki-ng"));
    CHECK(shots.shows("link-code"));
    CHECK(shots.write("settings_about_qr"));
}

TEST(arisa_settings_discovery_log_follows_the_journal)
{
    Shots shots;
    akira::settings::ui::SettingsModel& settings = shots.settingsModel();
    settings.openDiscoveryLog();
    CHECK(settings.view().get().detail == akira::settings::ui::SettingsModel::Detail::DiscoveryLog);
    CHECK(settings.view().get().discovery.lines.size() == 4);
    CHECK(settings.view().get().discovery.enabled);
    settings.refreshDiscoveryLog();
    CHECK(settings.view().get().discovery.version == 3);
    settings.close();
    CHECK(settings.view().get().detail == akira::settings::ui::SettingsModel::Detail::None);
}

TEST(arisa_shot_applet_notice)
{
    Shots shots;
    shots.model.restricted();
    REQUIRE(shots.start(shots.shell()));
    CHECK(shots.shows("applet.message"));
    CHECK(!shots.shows("shell.page"));
    CHECK(shots.write("applet_notice"));
    REQUIRE(shots.press("applet.exit"));
    CHECK(shots.model.view().get().exitConfirmed);
}

TEST(arisa_shot_dns_warning)
{
    using namespace std::chrono_literals;
    Shots shots;
    shots.model.ready();
    shots.showHouse();
    const auto opened = std::chrono::steady_clock::now();
    shots.model.warnDns("m.np.playstation.com", "192.168.20.1", opened);
    REQUIRE(shots.start(shots.shell()));
    CHECK(shots.shows("dns.ok"));
    CHECK(shots.write("dns_warning"));
    REQUIRE(shots.press("dns.ok"));
    CHECK(shots.model.view().get().dns.has_value());
    shots.model.tick(opened + 6s);
    REQUIRE(shots.settle());
    REQUIRE(shots.press("dns.ok"));
    CHECK(!shots.model.view().get().dns.has_value());
}

TEST(arisa_shot_file_logging_question)
{
    Shots shots;
    shots.model.ready();
    shots.showHouse();
    bool turnedOff = false;
    std::vector<akira::app::arisa::Confirmation::Choice> choices;
    choices.push_back(akira::app::arisa::Confirmation::Choice{
        .label = shots.text().text("akira/connection/file_logging_keep_on"), .chosen = [] {}, .key = "file-logging.keep" });
    choices.push_back(akira::app::arisa::Confirmation::Choice{ .label = shots.text().text("akira/connection/file_logging_turn_off"),
        .chosen = [&turnedOff] { turnedOff = true; },
        .emphasis = akira::app::arisa::Confirmation::Emphasis::Prominent,
        .key = "file-logging.turn-off" });
    REQUIRE(shots.start(shots.shell()));
    REQUIRE(shots.modal(akira::app::arisa::Confirmation(shots.text().text("akira/connection/file_logging_title"),
        shots.text().text("akira/connection/file_logging_warning"), std::move(choices), [] {})
            .dimmed("file-logging")));
    CHECK(shots.write("file_logging_question"));
    REQUIRE(shots.press("file-logging.turn-off"));
    CHECK(turnedOff);
}

TEST(arisa_shot_connecting_log_and_login_pin)
{
    Shots shots;
    shots.model.ready();
    shots.showHouse();
    shots.model.connecting("Living room");
    akira::play::ui::ConnectingScreen::Progress shown{ .console = "Living room", .stages = false };
    for (const char* line : { "21:40:12 Starting connection...", "21:40:12 [ARISA] starting stream to Living room",
             "21:40:12 [SESSION] requesting session at 192.168.20.40", "21:40:13 [SESSION] ctrl connected, auth ok",
             "21:40:13 [TAKION] negotiating protocol version 12", "21:40:13 [TAKION] measuring the connection",
             "21:40:14 [SESSION] the console asks for its login PIN" })
        shown.log.push_back(line);
    shots.model.stage(shown);
    REQUIRE(shots.start(shots.shell()));
    CHECK(shots.shows("connecting.log"));
    CHECK(shots.write("connecting_log"));
    Shots pin;
    pin.model.ready();
    pin.showHouse();
    pin.model.connecting("Living room");
    pin.model.stage(shown);
    REQUIRE(pin.start(pin.shell()));
    REQUIRE(pin.modal(akira::play::ui::LoginPinCard(false, pin.streamControls(), pin.text())));
    REQUIRE(pin.press(structure::DigitKeypad::key_of('4')));
    REQUIRE(pin.press(structure::DigitKeypad::key_of('2')));
    CHECK(pin.write("login_pin"));
    Shots retry;
    retry.model.ready();
    retry.showHouse();
    retry.model.connecting("Living room");
    REQUIRE(retry.start(retry.shell()));
    REQUIRE(retry.modal(akira::play::ui::LoginPinCard(true, retry.streamControls(), retry.text())));
    CHECK(retry.shows("login-pin.error"));
    CHECK(retry.write("login_pin_retry"));
    REQUIRE(retry.press("login-pin.cancel"));
    CHECK(retry.streamControls().pinCancels == 1);
}

TEST(arisa_shot_fake_consoles)
{
    Shots shots;
    shots.model.ready();
    shots.showConsoles(akira::consoles::DebugConsoles::facts());
    REQUIRE(shots.start(shots.shell()));
    CHECK(shots.shows("PS5-Debug-1.primary"));
    CHECK(shots.write("consoles_fake"));
}
