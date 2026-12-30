#include "test_util.hpp"

#include <atomic>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "accounts/ui/account_model.hpp"
#include "app/arisa/shell_model.hpp"
#include "consoles/console_list.hpp"
#include "consoles/debug_consoles.hpp"
#include "consoles/ui/console_shelf.hpp"
#include "play/ui/login_pin_card.hpp"
#include "app/notifier.hpp"
#include "fake_account_desk.hpp"
#include "fake_couch_table.hpp"
#include "fake_strings.hpp"
#include "fake_ui_dispatcher.hpp"
#include "network/tunnel.hpp"
#include "network/ui/tunnel_control.hpp"
#include "log/ui/log_shelf.hpp"
#include "play/ui/couch.hpp"

namespace {

using akira::accounts::AccountDesk;
using akira::accounts::ui::AccountModel;
using akira::play::CouchTable;
using akira::play::PadId;
using akira::play::SeatBoard;
using akira::play::SeatPhase;
using akira::play::ui::Couch;
using tests::FakeAccountDesk;
using tests::FakeCouchTable;

class RecordingNotifier final : public akira::app::Notifier {
public:
    void notify(std::string text) override { shown.push_back(std::move(text)); }

    std::vector<std::string> shown;
};

auto couchStrings() -> tests::FakeStrings
{
    return tests::FakeStrings({
        { "akira/couch/player_n", "Player {}" },
        { "akira/couch/player_ready", "Player {} · ready" },
        { "akira/couch/with_account", "{} · PSN: {}" },
        { "akira/couch/no_account", "{} · no PSN account configured" },
        { "akira/couch/joining", "Joining…" },
        { "akira/couch/failed_not_on_console", "Account is not registered on this PS5" },
        { "akira/couch/open_slot", "Open slot" },
        { "akira/couch/waiting_previous", "Waiting for the previous slot" },
    });
}

auto livingRoom() -> FakeCouchTable
{
    FakeCouchTable table;
    table.listed = {
        FakeCouchTable::pad(0, "Pro Controller", CouchTable::PadKind::SwitchPro, false, false),
        FakeCouchTable::pad(1, "DualSense", CouchTable::PadKind::PlayStation, true, true),
    };
    table.choices = { akira::play::CouchProfileChoice{ .profileId = FakeCouchTable::profile(7), .label = "Couch guest" },
        akira::play::CouchProfileChoice{ .profileId = FakeCouchTable::profile(8), .label = "mika" } };
    return table;
}

}

TEST(arisa_couch_roster_lists_the_primary_seats_and_open_slots)
{
    FakeCouchTable table = livingRoom();
    const tests::FakeStrings text = couchStrings();
    table.seatPad(1, 1, akira::play::CouchSeat{ .phase = SeatPhase::Joining, .accountLabel = "mika" });
    Couch couch(table, text);
    couch.refresh();
    const Couch::View& view = couch.view().get();
    REQUIRE(view.rows.size() == 4);
    CHECK(view.rows[0].device == "Pro Controller");
    CHECK(view.rows[0].status == "Player 1 · ready · PSN: kyogre_404");
    CHECK(view.rows[1].device == "DualSense");
    CHECK(view.rows[1].status == "Joining… · PSN: mika");
    CHECK(view.rows[1].pad == std::optional<PadId>(static_cast<PadId>(1)));
    CHECK(view.rows[2].open);
    CHECK(view.rows[2].action == SeatBoard::Action::Invite);
    CHECK(view.rows[3].status == "Waiting for the previous slot");
    CHECK(view.seated == 2);
    CHECK(!view.full);
}

TEST(arisa_couch_invite_on_ps5_chooses_a_profile_then_claims_a_pad)
{
    FakeCouchTable table = livingRoom();
    const tests::FakeStrings text = couchStrings();
    Couch couch(table, text);
    couch.refresh();
    couch.invite();
    CHECK(couch.view().get().mode == Couch::Mode::ChoosingProfile);
    CHECK(couch.view().get().profileSlot == FakeCouchTable::number(1));
    REQUIRE(couch.view().get().profiles.size() == 2);
    couch.selectProfile(FakeCouchTable::profile(8));
    CHECK(couch.view().get().mode == Couch::Mode::Claiming);
    CHECK(table.claims == 1);
    REQUIRE(couch.view().get().candidates.size() == 1);
    CHECK(couch.view().get().candidates.front().label == "DualSense");
    couch.joined(static_cast<PadId>(1), FakeCouchTable::number(1));
    CHECK(couch.view().get().mode == Couch::Mode::Roster);
    REQUIRE(table.added.size() == 1);
    CHECK(table.added.front().first == FakeCouchTable::number(1));
    CHECK(table.added.front().second == std::optional<akira::accounts::ProfileId>(FakeCouchTable::profile(8)));
}

TEST(arisa_couch_invite_on_ps4_claims_straight_away)
{
    FakeCouchTable table = livingRoom();
    table.console5 = false;
    const tests::FakeStrings text = couchStrings();
    Couch couch(table, text);
    couch.invite();
    CHECK(couch.view().get().mode == Couch::Mode::Claiming);
    table.progress = 0.42F;
    couch.tick(Couch::Clock::now());
    CHECK(table.ticks == 1);
    CHECK(couch.view().get().claimPercent == 42);
    CHECK(couch.back());
    CHECK(couch.view().get().mode == Couch::Mode::Roster);
    CHECK(table.cancels >= 1);
    CHECK(!couch.back());
}

TEST(arisa_couch_refused_join_offers_another_profile)
{
    FakeCouchTable table = livingRoom();
    const tests::FakeStrings text = couchStrings();
    table.seatPad(1, 1, akira::play::CouchSeat{ .phase = SeatPhase::Failed,
        .refusal = libchiaking::play::SeatRefusal::account_not_on_console(libchiaking::controllers::SeatNumber::masked(1)),
        .profileId = FakeCouchTable::profile(7) });
    Couch couch(table, text);
    couch.refresh();
    CHECK(couch.view().get().rows[1].action == SeatBoard::Action::ChooseProfile);
    CHECK(couch.view().get().rows[1].tone == SeatBoard::Tone::Failed);
    couch.chooseProfile(FakeCouchTable::number(1), true);
    CHECK(couch.view().get().rejected);
    couch.selectProfile(FakeCouchTable::profile(8));
    REQUIRE(!table.removed.empty());
    CHECK(table.removed.back() == FakeCouchTable::number(1));
    CHECK(table.added.back().second == std::optional<akira::accounts::ProfileId>(FakeCouchTable::profile(8)));
    CHECK(couch.view().get().mode == Couch::Mode::Roster);
}

TEST(arisa_couch_leave_releases_the_pad_and_the_seat)
{
    FakeCouchTable table = livingRoom();
    const tests::FakeStrings text = couchStrings();
    table.seatPad(1, 1, akira::play::CouchSeat{ .phase = SeatPhase::Playing });
    Couch couch(table, text);
    couch.refresh();
    couch.leave(static_cast<PadId>(1));
    REQUIRE(table.released.size() == 1);
    CHECK(table.released.front() == static_cast<PadId>(1));
    REQUIRE(table.removed.size() == 1);
    CHECK(table.removed.front() == FakeCouchTable::number(1));
}

TEST(arisa_couch_picker_uses_the_pad_on_a_fresh_shoulder_press)
{
    FakeCouchTable table = livingRoom();
    const tests::FakeStrings text = couchStrings();
    Couch couch(table, text);
    const auto start = Couch::Clock::now();
    std::optional<Couch::Pick> picked;
    std::optional<PadId> chosen;
    table.picked = { 1 };
    couch.askPad(table.pads(), start, [&](Couch::Pick pick, std::optional<PadId> pad) {
        picked = pick;
        chosen = pad;
    });
    REQUIRE(couch.view().get().picker.has_value());
    couch.tick(start);
    CHECK(!couch.view().get().picker->selected.has_value());
    table.picked.clear();
    couch.tick(start);
    CHECK(!picked.has_value());
    table.picked = { 1 };
    couch.tick(start);
    CHECK(picked == std::optional<Couch::Pick>(Couch::Pick::Chosen));
    CHECK(chosen == std::optional<PadId>(static_cast<PadId>(1)));
    CHECK(!couch.view().get().picker.has_value());
}

TEST(arisa_couch_picker_cancels_and_times_out)
{
    FakeCouchTable table = livingRoom();
    const tests::FakeStrings text = couchStrings();
    Couch couch(table, text);
    std::vector<Couch::Pick> picks;
    const auto start = Couch::Clock::now();
    couch.askPad(table.pads(), start, [&](Couch::Pick pick, std::optional<PadId>) { picks.push_back(pick); });
    couch.cancelPad();
    couch.askPad(table.pads(), start, [&](Couch::Pick pick, std::optional<PadId>) { picks.push_back(pick); });
    couch.tick(start + std::chrono::seconds{ 31 });
    REQUIRE(picks.size() == 2);
    CHECK(picks[0] == Couch::Pick::Cancelled);
    CHECK(picks[1] == Couch::Pick::Default);
}

TEST(arisa_couch_arrival_and_passcode_report_back)
{
    FakeCouchTable table = livingRoom();
    const tests::FakeStrings text = couchStrings();
    Couch couch(table, text);
    std::optional<Couch::Arrival> answer;
    couch.arrived([&](Couch::Arrival given) { answer = given; });
    CHECK(couch.view().get().arrival);
    couch.answerArrival(Couch::Arrival::AddPlayer);
    CHECK(answer == std::optional<Couch::Arrival>(Couch::Arrival::AddPlayer));
    CHECK(!couch.view().get().arrival);

    int closed = 0;
    couch.askPasscode(FakeCouchTable::number(2), true, [&] { ++closed; });
    REQUIRE(couch.view().get().passcode.has_value());
    CHECK(couch.view().get().passcode->retry);
    couch.askPasscode(FakeCouchTable::number(3), false, [&] { ++closed; });
    CHECK(couch.view().get().passcode->slot == FakeCouchTable::number(2));
    couch.submitPasscode(*libchiaking::AccessCode::parse("1234"));
    CHECK(closed == 1);
    REQUIRE(table.passcodes.size() == 1);
    CHECK(table.passcodes.front() == std::make_pair(FakeCouchTable::number(2), std::string("1234")));
    couch.askPasscode(FakeCouchTable::number(3), false, [&] { ++closed; });
    couch.cancelPasscode();
    CHECK(closed == 2);
    CHECK(table.removed.back() == FakeCouchTable::number(3));
}

TEST(arisa_account_model_reloads_profiles_and_secrets)
{
    FakeAccountDesk desk;
    RecordingNotifier notifier;
    const tests::FakeStrings text({});
    AccountModel model(AccountModel::Parts{ .desk = desk, .notifier = notifier, .strings = text });
    model.reload();
    const AccountModel::View& view = model.view().get();
    CHECK(view.entries.size() == 2);
    CHECK(view.identity.accountId == "****Js");
    CHECK(view.credentials.size() == 7);
    REQUIRE(view.summary.has_value());
    CHECK(view.summary->trophies->level == 412);
    model.reveal(true);
    CHECK(model.view().get().identity.accountId == "aGVsbG93b3Js");
}

TEST(arisa_account_model_walks_the_qr_sign_in)
{
    FakeAccountDesk desk;
    RecordingNotifier notifier;
    const tests::FakeStrings text({ { "akira/qr_sign_in/signed_in_fmt", "Signed in as {}" } });
    AccountModel model(AccountModel::Parts{ .desk = desk, .notifier = notifier, .strings = text });
    model.welcome(true);
    CHECK(model.view().get().flow == AccountModel::Flow::Welcome);
    model.startQr();
    CHECK(model.view().get().flow == AccountModel::Flow::Qr);
    CHECK(desk.creating);
    REQUIRE(desk.qr);
    desk.qr(AccountDesk::QrProgress{ .step = AccountDesk::QrStep::Waiting,
        .url = "https://my.account.sony.com/central/signin/qr?code=482113",
        .expires = std::chrono::system_clock::now() + std::chrono::seconds{ 299 } });
    CHECK(model.view().get().qr.code.has_value());
    CHECK(model.view().get().qr.secondsLeft >= 297);
    desk.qr(AccountDesk::QrProgress{ .step = AccountDesk::QrStep::Failed, .failureKey = "akira/qr_sign_in/status_declined" });
    CHECK(model.view().get().qr.failureKey == "akira/qr_sign_in/status_declined");
    CHECK(!model.view().get().qr.code.has_value());
    model.retryQr();
    desk.qr(AccountDesk::QrProgress{ .step = AccountDesk::QrStep::SignedIn, .onlineId = "kyogre_404" });
    CHECK(model.view().get().flow == AccountModel::Flow::None);
    REQUIRE(!notifier.shown.empty());
    CHECK(notifier.shown.back() == "Signed in as kyogre_404");
}

TEST(arisa_account_model_pairs_with_the_companion)
{
    FakeAccountDesk desk;
    RecordingNotifier notifier;
    const tests::FakeStrings text({});
    AccountModel model(AccountModel::Parts{ .desk = desk, .notifier = notifier, .strings = text });
    model.reload();
    model.startCompanion();
    CHECK(model.view().get().companion.pairing.code == "4821");
    CHECK(model.view().get().companion.secondsLeft == AccountDesk::pairWindowSeconds);
    desk.paired(AccountDesk::PairStep::TimedOut);
    CHECK(model.view().get().companion.pairing.code == "7310");
    desk.paired(AccountDesk::PairStep::BadCode);
    CHECK(model.view().get().companion.step == AccountDesk::PairStep::BadCode);
    desk.paired(AccountDesk::PairStep::LockedOut);
    CHECK(model.view().get().companion.secondsLeft == -1);
    desk.paired(AccountDesk::PairStep::Imported);
    CHECK(model.view().get().flow == AccountModel::Flow::None);
    CHECK(desk.closedPairings >= 1);
}

TEST(arisa_account_model_creates_legacy_profiles)
{
    FakeAccountDesk desk;
    RecordingNotifier notifier;
    const tests::FakeStrings text({});
    AccountModel model(AccountModel::Parts{ .desk = desk, .notifier = notifier, .strings = text });
    model.welcome(true);
    model.startLegacy();
    model.createLegacy("short", "");
    CHECK(model.view().get().legacyRefusal == AccountDesk::LegacyRefusal::InvalidAccount);
    CHECK(model.view().get().flow == AccountModel::Flow::Legacy);
    model.createLegacy("aGVsbG93b3Js", "");
    CHECK(model.view().get().legacyRefusal == AccountDesk::LegacyRefusal::MissingName);
    model.createLegacy(desk.heldAccount, "Den");
    CHECK(model.view().get().legacyRefusal == AccountDesk::LegacyRefusal::AccountInUse);
    model.createLegacy("aGVsbG93b3Js", "Couch guest");
    CHECK(model.view().get().legacyRefusal == AccountDesk::LegacyRefusal::NameInUse);
    CHECK(model.view().get().flow == AccountModel::Flow::Legacy);
    model.createLegacy("aGVsbG93b3Js", "Couch");
    CHECK(model.view().get().flow == AccountModel::Flow::None);
    CHECK(model.view().get().entries.size() == 3);
}

TEST(arisa_account_model_switches_and_reopens_expired_sign_ins)
{
    FakeAccountDesk desk;
    RecordingNotifier notifier;
    const tests::FakeStrings text({});
    AccountModel model(AccountModel::Parts{ .desk = desk, .notifier = notifier, .strings = text });
    model.reload();
    model.switchTo(1);
    CHECK(desk.switched.empty());
    desk.expired = true;
    model.switchTo(2);
    REQUIRE(desk.switched.size() == 1);
    CHECK(desk.switched.front() == 2);
    CHECK(model.view().get().flow == AccountModel::Flow::Qr);
}

TEST(arisa_account_model_removing_the_last_profile_returns_to_setup)
{
    FakeAccountDesk desk;
    RecordingNotifier notifier;
    const tests::FakeStrings text({});
    int emptied = 0;
    AccountModel model(AccountModel::Parts{ .desk = desk, .notifier = notifier, .strings = text, .emptied = [&] { ++emptied; } });
    model.reload();
    model.askRemove(2);
    CHECK(model.view().get().removing == std::optional<std::int64_t>(2));
    model.confirmRemove();
    CHECK(model.view().get().entries.size() == 1);
    CHECK(emptied == 0);
    model.askRemove(1);
    model.confirmRemove();
    CHECK(emptied == 1);
    CHECK(model.view().get().flow == AccountModel::Flow::Welcome);
    CHECK(model.view().get().firstRun);
}

TEST(arisa_account_model_validates_ports_and_refreshes_tokens)
{
    FakeAccountDesk desk;
    RecordingNotifier notifier;
    const tests::FakeStrings text({});
    AccountModel model(AccountModel::Parts{ .desk = desk, .notifier = notifier, .strings = text });
    model.reload();
    model.setCompanionPort("70000");
    CHECK(!notifier.shown.empty());
    CHECK(model.view().get().identity.companionPort == 9295);
    model.setCompanionPort("9300");
    CHECK(model.view().get().identity.companionPort == 9300);
    model.refreshToken();
    CHECK(desk.refreshes == 1);
    desk.refreshing = AccountDesk::Refresh{ .state = AccountDesk::RefreshState::NotLinked };
    const std::size_t before = notifier.shown.size();
    model.refreshToken();
    CHECK(desk.refreshes == 1);
    CHECK(notifier.shown.size() == before + 1);
    model.askClear();
    model.confirmClear();
    CHECK(desk.cleared == 1);
}

TEST(arisa_account_model_back_returns_to_the_right_place)
{
    FakeAccountDesk desk;
    RecordingNotifier notifier;
    const tests::FakeStrings text({});
    AccountModel model(AccountModel::Parts{ .desk = desk, .notifier = notifier, .strings = text });
    model.reload();
    model.welcome(true);
    model.startQr();
    model.back();
    CHECK(model.view().get().flow == AccountModel::Flow::Welcome);
    CHECK(desk.cancelledSignIns == 1);
    model.closeFlow();
    model.startCompanion();
    model.back();
    CHECK(model.view().get().flow == AccountModel::Flow::None);
}

TEST(arisa_log_shelf_walks_folders_and_files)
{
    const std::filesystem::path root = std::filesystem::temp_directory_path() / "akira-log-shelf";
    std::filesystem::remove_all(root);
    std::filesystem::create_directories(root / "connections");
    std::ofstream(root / "akira.log") << "[INFO] started\n[ERROR] boom\nstack line\n";
    std::ofstream(root / "connections" / "stream.log") << "[DEBUG] takion v20\n";
    akira::log::ui::LogShelf shelf(root);
    shelf.open();
    REQUIRE(shelf.view().get().entries.has_value());
    REQUIRE(shelf.view().get().entries->size() == 2);
    CHECK(shelf.view().get().entries->front().directory);
    const akira::log::LogFolder::Entry file = shelf.view().get().entries->back();
    shelf.enter(file);
    REQUIRE(shelf.view().get().excerpt.has_value());
    REQUIRE(shelf.view().get().excerpt->blocks().size() == 2);
    CHECK(shelf.view().get().excerpt->blocks()[1].level == akira::log::LogExcerpt::Level::Error);
    CHECK(shelf.back());
    CHECK(!shelf.view().get().file.has_value());
    shelf.enter(shelf.view().get().entries->front());
    CHECK(!shelf.atRoot());
    CHECK(shelf.view().get().entries->size() == 1);
    CHECK(shelf.back());
    CHECK(shelf.atRoot());
    CHECK(!shelf.back());
    std::filesystem::remove_all(root);
}

TEST(arisa_shell_model_restricts_only_from_starting)
{
    akira::app::arisa::ShellModel model;
    model.restricted();
    CHECK(model.view().get().phase == akira::app::arisa::ShellModel::Phase::Restricted);
    model.ready();
    CHECK(model.view().get().phase == akira::app::arisa::ShellModel::Phase::Restricted);
    akira::app::arisa::ShellModel home;
    home.ready();
    home.restricted();
    CHECK(home.view().get().phase == akira::app::arisa::ShellModel::Phase::Home);
}

TEST(arisa_shell_model_dns_warning_counts_down_before_it_can_close)
{
    using namespace std::chrono_literals;
    akira::app::arisa::ShellModel model;
    model.ready();
    const auto opened = std::chrono::steady_clock::now();
    model.warnDns("m.np.playstation.com", "192.168.1.1", opened);
    REQUIRE(model.view().get().dns.has_value());
    CHECK(model.view().get().dns->wait == 5);
    CHECK(model.view().get().dns->domain == "m.np.playstation.com");
    model.tick(opened + 2100ms);
    CHECK(model.view().get().dns->wait == 3);
    model.dismissDns();
    CHECK(model.view().get().dns.has_value());
    model.tick(opened + 5s);
    CHECK(model.view().get().dns->wait == 0);
    model.dismissDns();
    CHECK(!model.view().get().dns.has_value());
    model.tick(opened + 9s);
    CHECK(!model.view().get().dns.has_value());
}

TEST(arisa_login_pin_needs_four_digits)
{
    CHECK(!akira::play::ui::LoginPinCard::pin("").has_value());
    CHECK(!akira::play::ui::LoginPinCard::pin("123").has_value());
    CHECK(!akira::play::ui::LoginPinCard::pin("12a4").has_value());
    CHECK(!akira::play::ui::LoginPinCard::pin("12345").has_value());
    REQUIRE(akira::play::ui::LoginPinCard::pin("0420").has_value());
    CHECK(akira::play::ui::LoginPinCard::pin("0420")->text() == "0420");
}

TEST(arisa_fake_consoles_fill_the_grid_as_paired_consoles)
{
    akira::consoles::ui::ConsoleShelf shelf;
    shelf.show(akira::consoles::ConsoleList(akira::consoles::DebugConsoles::facts(), akira::consoles::ConsoleList::Profile::Signed));
    const auto& cards = shelf.view().get().cards;
    REQUIRE(cards.size() == static_cast<std::size_t>(akira::consoles::DebugConsoles::Count));
    CHECK(cards.front().name == "PS5-Debug-1");
    CHECK(akira::consoles::ui::ConsoleShelf::presenceOf(cards[0]) == akira::consoles::ui::ConsoleShelf::Presence::Ready);
    CHECK(akira::consoles::ui::ConsoleShelf::presenceOf(cards[3]) == akira::consoles::ui::ConsoleShelf::Presence::RestMode);
    CHECK(cards[0].badge == akira::consoles::ConsoleEntry::Badge::Manual);
    CHECK(cards[1].badge == akira::consoles::ConsoleEntry::Badge::Auto);
    CHECK(shelf.view().get().nearby.empty());
}

namespace {

using akira::network::Reach;
using akira::network::TunnelMode;
using Use = akira::network::ui::TunnelControl::Use;

class ScriptedTunnel final : public akira::network::Tunnel {
public:
    explicit ScriptedTunnel(TunnelMode mode)
        : chosen(mode)
    {
    }

    auto configured() const -> bool override { return true; }
    auto connected() const -> bool override { return open && !dead; }
    auto address() const -> std::string override { return "10.8.0.6"; }
    auto lastError() const -> std::string override { return {}; }
    auto connect() -> bool override
    {
        ++connects;
        if (meanwhile)
            std::exchange(meanwhile, nullptr)();
        open = reachable;
        dead = false;
        return open;
    }
    void disconnect() override { open = false; }
    void restartSearch() override { ++searches; }
    auto mode() const -> TunnelMode override { return chosen; }
    void setMode(TunnelMode mode) override { chosen = mode; }
    auto localAddress() const -> std::string override { return local; }
    auto homeLook() const -> HomeLook override
    {
        return [this](const std::atomic<bool>& dropped) {
            ++looks;
            if (duringLook)
                std::exchange(duringLook, nullptr)();
            return home && !dropped.load();
        };
    }

    bool open = false;
    bool dead = false;
    bool reachable = true;
    TunnelMode chosen = TunnelMode::Manual;
    std::string local = "192.168.1.50";
    bool home = false;
    mutable std::function<void()> duringLook;
    mutable int looks = 0;
    std::function<void()> meanwhile;
    int connects = 0;
    int searches = 0;
};

struct TunnelBench {
    explicit TunnelBench(TunnelMode mode = TunnelMode::Manual)
        : tunnel(mode)
    {
    }

    auto reach() const -> Reach { return control.view().get().reach; }

    void pass(std::chrono::seconds steps, Use use = Use::Idle)
    {
        for (auto step = std::chrono::seconds{0}; step < steps; ++step)
        {
            now += std::chrono::seconds{1};
            wall += std::chrono::seconds{1};
            control.tick(now, wall, use);
        }
    }

    tests::FakeUiDispatcher dispatcher;
    ScriptedTunnel tunnel;
    akira::network::ui::TunnelControl control{dispatcher, tunnel};
    std::chrono::steady_clock::time_point now{std::chrono::hours{1}};
    std::chrono::system_clock::time_point wall{std::chrono::hours{1}};
};

}

TEST(tunnel_control_reopens_a_tunnel_that_lost_its_session)
{
    TunnelBench bench;
    bench.pass(std::chrono::seconds{30});
    CHECK(bench.tunnel.connects == 0);
    bench.control.connect();
    bench.pass(std::chrono::seconds{30});
    CHECK(bench.tunnel.connects == 1);
    bench.tunnel.dead = true;
    bench.pass(std::chrono::seconds{2});
    CHECK(bench.tunnel.connects == 2);
    CHECK(bench.tunnel.searches == 2);
    CHECK(bench.control.view().get().connected);
}

TEST(tunnel_control_reopens_after_the_console_slept_but_not_while_playing)
{
    TunnelBench bench;
    bench.control.connect();
    bench.pass(std::chrono::seconds{3});
    bench.wall += std::chrono::minutes{5};
    bench.pass(std::chrono::seconds{5}, Use::Playing);
    CHECK(bench.tunnel.connects == 1);
    bench.pass(std::chrono::seconds{2});
    CHECK(bench.tunnel.connects == 2);
    bench.pass(std::chrono::seconds{60});
    CHECK(bench.tunnel.connects == 2);
}

TEST(tunnel_control_shows_a_dead_tunnel_and_keeps_trying_until_it_is_back)
{
    TunnelBench bench;
    bench.control.connect();
    bench.pass(std::chrono::seconds{3});
    bench.tunnel.dead = true;
    bench.tunnel.reachable = false;
    bench.pass(std::chrono::seconds{1});
    CHECK(!bench.control.view().get().connected);
    bench.pass(std::chrono::seconds{60});
    const int quick = bench.tunnel.connects;
    CHECK(quick >= 6 && quick <= 8);
    bench.pass(std::chrono::minutes{10});
    CHECK(bench.tunnel.connects - quick >= 19 && bench.tunnel.connects - quick <= 21);
    bench.tunnel.reachable = true;
    bench.pass(std::chrono::seconds{31});
    CHECK(bench.control.view().get().connected);
}

TEST(tunnel_control_shows_the_tunnel_lost_even_while_playing)
{
    TunnelBench bench;
    bench.control.connect();
    bench.pass(std::chrono::seconds{3});
    bench.tunnel.dead = true;
    bench.pass(std::chrono::seconds{2}, Use::Playing);
    CHECK(!bench.control.view().get().connected);
    CHECK(bench.tunnel.connects == 1);
    bench.tunnel.dead = false;
    bench.pass(std::chrono::seconds{2}, Use::Playing);
    CHECK(bench.control.view().get().connected);
}

TEST(tunnel_control_holds_a_connection_while_the_tunnel_comes_back)
{
    TunnelBench bench;
    CHECK(!bench.control.recovering(bench.wall));
    bench.control.connect();
    bench.pass(std::chrono::seconds{3});
    CHECK(!bench.control.recovering(bench.wall));
    // Pressing play right after a sleep, before anything noticed it.
    bench.wall += std::chrono::minutes{5};
    CHECK(bench.control.recovering(bench.wall));
    bench.tunnel.reachable = false;
    bench.pass(std::chrono::seconds{2});
    CHECK(bench.control.recovering(bench.wall));
    // Waited long enough: not again until it has worked.
    bench.control.stopHolding();
    CHECK(!bench.control.recovering(bench.wall));
    bench.tunnel.reachable = true;
    bench.pass(std::chrono::seconds{12});
    CHECK(!bench.control.recovering(bench.wall));
    bench.tunnel.dead = true;
    CHECK(bench.control.recovering(bench.wall));
}

TEST(tunnel_control_opens_nothing_by_itself_in_manual_mode)
{
    TunnelBench manual;
    manual.pass(std::chrono::seconds{60});
    CHECK(manual.tunnel.connects == 0);
    CHECK(manual.tunnel.looks == 0);
    CHECK(manual.reach() == Reach::Unmanaged);
    manual.tunnel.local.clear();
    manual.pass(std::chrono::seconds{2});
    CHECK(manual.reach() == Reach::Offline);
}

TEST(tunnel_control_keeps_the_tunnel_closed_at_home)
{
    TunnelBench bench(TunnelMode::Automatic);
    CHECK(bench.reach() == Reach::Looking);
    CHECK(bench.control.recovering(bench.wall));
    bench.tunnel.home = true;
    bench.pass(std::chrono::minutes{10});
    CHECK(bench.reach() == Reach::Home);
    CHECK(!bench.control.recovering(bench.wall));
    CHECK(bench.tunnel.connects == 0);
    CHECK(bench.tunnel.looks == 1);
}

TEST(tunnel_control_opens_the_tunnel_by_itself_away_from_home)
{
    TunnelBench bench(TunnelMode::Automatic);
    bench.tunnel.duringLook = [&bench] { CHECK(bench.reach() == Reach::Looking); };
    bench.tunnel.meanwhile = [&bench] {
        CHECK(bench.reach() == Reach::Opening);
        CHECK(bench.control.recovering(bench.wall));
    };
    bench.pass(std::chrono::seconds{2});
    CHECK(bench.reach() == Reach::Opening);
    CHECK(bench.control.view().get().connected);
    CHECK(!bench.control.recovering(bench.wall));
    bench.pass(std::chrono::seconds{10});
    CHECK(bench.reach() == Reach::Away);
    CHECK(bench.tunnel.connects == 1);
}

TEST(tunnel_control_waits_for_the_wifi_before_anything)
{
    TunnelBench bench(TunnelMode::Automatic);
    bench.tunnel.local.clear();
    bench.pass(std::chrono::minutes{2});
    CHECK(bench.reach() == Reach::Offline);
    CHECK(bench.tunnel.connects == 0);
    CHECK(bench.tunnel.looks == 0);
    bench.tunnel.local = "10.0.0.8";
    bench.pass(std::chrono::seconds{2});
    CHECK(bench.control.view().get().connected);
}

TEST(tunnel_control_follows_the_console_from_home_to_away_and_back)
{
    TunnelBench bench(TunnelMode::Automatic);
    bench.tunnel.home = true;
    bench.pass(std::chrono::seconds{30});
    CHECK(bench.reach() == Reach::Home);
    // Packed up, opened again at the in-laws, whose network hands out the same addresses.
    bench.tunnel.home = false;
    bench.wall += std::chrono::hours{3};
    CHECK(bench.control.recovering(bench.wall));
    bench.pass(std::chrono::seconds{10});
    CHECK(bench.reach() == Reach::Away);
    // Back home.
    bench.tunnel.home = true;
    bench.wall += std::chrono::hours{8};
    bench.pass(std::chrono::seconds{2});
    CHECK(bench.reach() == Reach::Home);
    CHECK(!bench.tunnel.open);
}

TEST(tunnel_control_notices_a_console_that_answers_late_at_home)
{
    TunnelBench bench(TunnelMode::Automatic);
    bench.pass(std::chrono::seconds{10});
    CHECK(bench.reach() == Reach::Away);
    bench.tunnel.home = true;
    // Not under a game, and not while one starts.
    bench.pass(std::chrono::minutes{2}, Use::Playing);
    bench.pass(std::chrono::minutes{2}, Use::Starting);
    CHECK(bench.tunnel.open);
    bench.pass(std::chrono::seconds{25});
    CHECK(bench.reach() == Reach::Home);
    CHECK(!bench.tunnel.open);
}

TEST(tunnel_control_says_when_home_cannot_be_reached_and_tries_quietly)
{
    TunnelBench bench(TunnelMode::Automatic);
    bench.tunnel.reachable = false;
    bench.pass(std::chrono::seconds{2});
    CHECK(bench.reach() == Reach::Unreachable);
    CHECK(!bench.control.recovering(bench.wall));
    bench.tunnel.meanwhile = [&bench] { CHECK(bench.reach() == Reach::Unreachable); };
    bench.pass(std::chrono::seconds{12});
    CHECK(bench.tunnel.connects == 2);
    // Asked for by hand, the same try shows.
    bench.tunnel.meanwhile = [&bench] { CHECK(bench.reach() == Reach::Opening); };
    bench.tunnel.reachable = true;
    bench.control.retry();
    CHECK(bench.control.view().get().connected);
}

TEST(tunnel_control_brings_back_a_tunnel_lost_away)
{
    TunnelBench bench(TunnelMode::Automatic);
    bench.pass(std::chrono::seconds{10});
    bench.tunnel.dead = true;
    bench.pass(std::chrono::seconds{30}, Use::Playing);
    CHECK(bench.tunnel.connects == 1);
    bench.pass(std::chrono::seconds{2});
    CHECK(bench.tunnel.connects == 2);
    CHECK(bench.control.view().get().connected);
}

TEST(tunnel_control_drops_a_try_when_the_wifi_goes)
{
    TunnelBench bench(TunnelMode::Automatic);
    bench.tunnel.duringLook = [&bench] {
        bench.tunnel.local.clear();
        bench.pass(std::chrono::seconds{2});
        CHECK(bench.reach() == Reach::Offline);
    };
    bench.pass(std::chrono::seconds{3});
    CHECK(bench.tunnel.connects == 0);
    CHECK(bench.reach() == Reach::Offline);
    CHECK(!bench.control.view().get().connecting);
}

TEST(tunnel_control_changes_hands_between_automatic_and_manual)
{
    TunnelBench bench(TunnelMode::Automatic);
    bench.pass(std::chrono::seconds{10});
    bench.control.choose(TunnelMode::Manual);
    CHECK(bench.tunnel.chosen == TunnelMode::Manual);
    CHECK(bench.tunnel.open);
    bench.control.disconnect();
    bench.pass(std::chrono::minutes{2});
    CHECK(!bench.tunnel.open);
    CHECK(bench.reach() == Reach::Unmanaged);
    bench.control.choose(TunnelMode::Automatic);
    bench.pass(std::chrono::seconds{2});
    CHECK(bench.tunnel.open);
    // Handed over in the middle of a try: that try does not count any more.
    bench.tunnel.dead = true;
    bench.tunnel.meanwhile = [&bench] { bench.control.choose(TunnelMode::Manual); };
    bench.pass(std::chrono::seconds{30});
    CHECK(!bench.tunnel.open);
    CHECK(!bench.control.view().get().connecting);
}

TEST(console_shelf_closes_the_gate_until_the_network_is_ready)
{
    using Gate = akira::consoles::ui::ConsoleShelf::Gate;
    using Entry = akira::consoles::ConsoleEntry;
    using libchiaking::consoles::Presence;
    akira::consoles::ui::ConsoleShelf::Card card;
    card.action = Entry::Action::Wake;
    const auto gate = [&card](Reach reach) { return akira::consoles::ui::ConsoleShelf::gateOf(card, reach); };
    CHECK(gate(Reach::Looking) == Gate::Looking);
    CHECK(gate(Reach::Opening) == Gate::Opening);
    CHECK(gate(Reach::Unreachable) == Gate::Unreachable);
    for (const Reach fine : { Reach::Unmanaged, Reach::Home, Reach::Away })
        CHECK(gate(fine) == Gate::Open);
    // An answer from the console itself opens it at once.
    card.status = Entry::Status::Ready;
    CHECK(gate(Reach::Looking) == Gate::Open);
    CHECK(gate(Reach::Offline) == Gate::NoNetwork);
    // Over the internet no tunnel is involved.
    card.status = Entry::Status::Presence;
    card.badge = Entry::Badge::Remote;
    CHECK(gate(Reach::Unreachable) == Gate::Open);
    CHECK(gate(Reach::Offline) == Gate::NoNetwork);
    card.badge = Entry::Badge::Local;
    card.action = Entry::Action::Link;
    CHECK(gate(Reach::Offline) == Gate::Open);
}

TEST(tunnel_control_cancels_a_connect_in_progress)
{
    TunnelBench bench;
    bench.tunnel.meanwhile = [&bench] {
        CHECK(bench.control.view().get().connecting);
        bench.control.disconnect();
    };
    bench.control.connect();
    CHECK(!bench.tunnel.open);
    CHECK(!bench.control.view().get().connected);
    CHECK(!bench.control.view().get().connecting);
    bench.pass(std::chrono::seconds{60});
    CHECK(bench.tunnel.connects == 1);
}

TEST(tunnel_control_leaves_a_tunnel_the_player_closed)
{
    TunnelBench bench;
    bench.control.connect();
    bench.pass(std::chrono::seconds{3});
    bench.control.disconnect();
    bench.wall += std::chrono::minutes{5};
    bench.pass(std::chrono::seconds{30});
    CHECK(bench.tunnel.connects == 1);
    CHECK(!bench.control.view().get().connected);
}
