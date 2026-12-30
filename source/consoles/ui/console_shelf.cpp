#include "consoles/ui/console_shelf.hpp"

#include <algorithm>
#include <utility>

namespace akira::consoles::ui {

auto ConsoleShelf::cardFor(const ConsoleEntry& entry, std::optional<ConsoleEntry::Route> chosen) -> Card
{
    const std::vector<ConsoleEntry::Route> routes = entry.routes();
    const ConsoleEntry::Route route
        = chosen && std::ranges::contains(routes, *chosen) ? *chosen : entry.preferredRoute();
    const ConsoleEntry reached = entry.over(route);
    return Card{
        .catalogName = entry.facts().catalogName,
        .name = entry.displayName(),
        .ps5 = entry.facts().ps5,
        .badge = reached.badge(),
        .status = reached.status(),
        .presence = reached.facts().presence,
        .dimmed = reached.dimmed(),
        .action = reached.primaryAction(),
        .options = entry.options(),
        .target = reached.facts().catalogName,
        .route = route,
        .routes = routes,
    };
}

auto ConsoleShelf::onGrid(const ConsoleEntry& entry) -> bool
{
    if (entry.primaryAction() != ConsoleEntry::Action::Register)
        return true;
    return entry.facts().type == HostType::Manual;
}

auto ConsoleShelf::nearbyFor(const ConsoleEntry& entry) -> std::optional<Nearby>
{
    const ConsoleFacts& facts = entry.facts();
    if (onGrid(entry) || facts.type == HostType::Remote || !facts.discovered)
        return std::nullopt;
    return Nearby{ .catalogName = facts.catalogName,
        .name = entry.displayName(),
        .ps5 = facts.ps5,
        .standby = facts.standby(),
        .address = facts.address };
}

auto ConsoleShelf::accountFor(const ConsoleEntry& entry) -> std::optional<AccountConsole>
{
    const ConsoleFacts& facts = entry.facts();
    if (onGrid(entry) || facts.type != HostType::Remote)
        return std::nullopt;
    return AccountConsole{ .catalogName = facts.catalogName,
        .name = entry.displayName(),
        .ps5 = facts.ps5,
        .remotePlay = !facts.remotePlayDisabled };
}

auto ConsoleShelf::card(const std::string& catalogName) const -> std::optional<Card>
{
    const std::vector<Card>& cards = state.get().cards;
    const auto found = std::ranges::find(cards, catalogName, &Card::catalogName);
    if (found == cards.end())
        return std::nullopt;
    return *found;
}

auto ConsoleShelf::modes() const -> std::vector<AddMode>
{
    std::vector<AddMode> offered{ AddMode::Automatic, AddMode::Manual };
    if (state.get().accountOffered)
        offered.push_back(AddMode::PlayStation);
    return offered;
}

auto ConsoleShelf::presenceOf(const Card& card) -> Presence
{
    switch (card.status)
    {
        case ConsoleEntry::Status::Ready: return Presence::Ready;
        case ConsoleEntry::Status::Standby: return Presence::RestMode;
        case ConsoleEntry::Status::Presence:
            return card.badge == ConsoleEntry::Badge::Remote || !card.action ? Presence::Unknown : Presence::NotNearby;
        case ConsoleEntry::Status::Link:
        case ConsoleEntry::Status::Register: break;
    }
    return Presence::Unknown;
}

auto ConsoleShelf::gateOf(const Card& card, network::Reach reach) -> Gate
{
    if (!card.action || (*card.action != ConsoleEntry::Action::Connect && *card.action != ConsoleEntry::Action::Wake))
        return Gate::Open;
    if (reach == network::Reach::Offline)
        return Gate::NoNetwork;
    // The console itself answering is worth more than any guess about the way to it.
    const Presence presence = presenceOf(card);
    if (card.badge == ConsoleEntry::Badge::Remote || presence == Presence::Ready || presence == Presence::RestMode)
        return Gate::Open;
    switch (reach)
    {
        case network::Reach::Looking: return Gate::Looking;
        case network::Reach::Opening: return Gate::Opening;
        case network::Reach::Unreachable: return Gate::Unreachable;
        case network::Reach::Offline:
        case network::Reach::Unmanaged:
        case network::Reach::Home:
        case network::Reach::Away: break;
    }
    return Gate::Open;
}

auto ConsoleShelf::gateKey(Gate gate) -> const char*
{
    switch (gate)
    {
        case Gate::NoNetwork: return "akira/hosts/gate_no_network";
        case Gate::Looking: return "akira/hosts/gate_looking";
        case Gate::Opening: return "akira/hosts/gate_opening";
        case Gate::Unreachable: return "akira/hosts/gate_unreachable";
        case Gate::Open: break;
    }
    return nullptr;
}

void ConsoleShelf::open(std::vector<Card>& cards, network::Reach reach)
{
    for (Card& card : cards)
    {
        card.gate = gateOf(card, reach);
        card.away = card.badge != ConsoleEntry::Badge::Remote && card.gate == Gate::Open
            && (reach == network::Reach::Away || reach == network::Reach::Opening);
    }
}

void ConsoleShelf::reached(network::Reach reach)
{
    if (state.get().reach == reach)
        return;
    state.update([reach](View& view) {
        view.reach = reach;
        open(view.cards, reach);
    });
}

void ConsoleShelf::show(const ConsoleList& list)
{
    std::vector<Card> cards;
    std::vector<Nearby> nearby;
    std::vector<AccountConsole> account;
    const std::map<std::string, ConsoleEntry::Route>& chosen = state.get().chosen;
    for (const ConsoleEntry& entry : list.shown())
    {
        if (onGrid(entry))
        {
            const auto picked = chosen.find(entry.facts().catalogName);
            cards.push_back(cardFor(entry,
                picked == chosen.end() ? std::nullopt : std::optional<ConsoleEntry::Route>(picked->second)));
        }
        else if (std::optional<Nearby> found = nearbyFor(entry))
            nearby.push_back(std::move(*found));
        else if (std::optional<AccountConsole> listed = accountFor(entry))
            account.push_back(std::move(*listed));
    }
    state.update([&](View& view) {
        view.cards = std::move(cards);
        open(view.cards, view.reach);
        view.nearby = std::move(nearby);
        view.account = std::move(account);
        view.linkTargets = list.linkTargets();
        view.hasProfile = list.hasProfile();
    });
}

void ConsoleShelf::chooseRoute(const std::string& catalogName, ConsoleEntry::Route route)
{
    state.update([&catalogName, route](View& view) { view.chosen[catalogName] = route; });
}

void ConsoleShelf::offerAccount(bool offered)
{
    state.update([offered](View& view) {
        view.accountOffered = offered;
        if (!offered && view.adding && view.adding->mode == AddMode::PlayStation)
            view.adding->mode = AddMode::Automatic;
    });
}

void ConsoleShelf::ask(Prompt prompt)
{
    state.write(&View::prompt, std::optional<Prompt>(std::move(prompt)));
}

void ConsoleShelf::dismiss()
{
    state.write(&View::prompt, std::optional<Prompt>());
}

void ConsoleShelf::openAdd(bool open)
{
    state.update([open](View& view) {
        if (!open)
            view.adding.reset();
        else if (!view.adding)
            view.adding = Adding{};
    });
}

void ConsoleShelf::chooseMode(AddMode mode)
{
    state.update([mode](View& view) {
        if (!view.adding || (mode == AddMode::PlayStation && !view.accountOffered))
            return;
        view.adding->mode = mode;
        view.adding->failure.reset();
    });
}

void ConsoleShelf::chooseAccountGeneration(bool ps5)
{
    state.update([ps5](View& view) {
        if (view.adding)
            view.adding->accountPs5 = ps5;
    });
}

void ConsoleShelf::lookup(Lookup phase)
{
    state.update([phase](View& view) {
        if (view.adding)
            view.adding->lookup = phase;
    });
}

void ConsoleShelf::addFailed(std::optional<std::string> failure)
{
    state.update([&failure](View& view) {
        if (view.adding)
            view.adding->failure = std::move(failure);
    });
}

void ConsoleShelf::scanned(Scan scan)
{
    state.write(&View::scan, std::move(scan));
}

void ConsoleShelf::edit(std::optional<Editing> editing)
{
    state.write(&View::editing, std::move(editing));
}

void ConsoleShelf::registering(std::optional<Registering> progress)
{
    state.write(&View::registering, std::move(progress));
}

}
