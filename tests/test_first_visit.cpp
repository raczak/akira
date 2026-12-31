#include "test_util.hpp"

#include <chrono>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <map>
#include <string>

#include "app/app_settings.hpp"
#include "app/first_visit.hpp"
#include "settings/settings_store.hpp"

using akira::app::FirstVisit;
using Outcome = FirstVisit::Outcome;

namespace {

/// A pretended SD card with Akira on it.
struct Card {
    Card()
        : root(std::filesystem::temp_directory_path() / "akira-first-visit")
        , akira(root / "akira")
        , own(root / "pakira")
    {
        std::filesystem::remove_all(root);
        std::filesystem::create_directories(akira / "logs");
        std::filesystem::create_directories(akira / "cache" / "art");
    }

    static void write(const std::filesystem::path& file, const std::string& text) { std::ofstream(file, std::ios::binary) << text; }

    static auto read(const std::filesystem::path& file) -> std::string
    {
        std::ifstream in(file, std::ios::binary);
        return { std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>() };
    }

    void furnish() const
    {
        write(akira / "akira.toml", settings);
        write(akira / "wg0.conf", tunnel);
        write(akira / "appearance.json", "{}");
        write(akira / "akira.nro", "the application itself");
        write(akira / "akira.nro.bak", "an older one");
        write(akira / "akira.toml.broken-20260101-101010", "put aside");
        write(akira / "logs" / "akira.log", "log");
    }

    /// Everything in Akira's folder, with when it was last written.
    auto state() const -> std::map<std::string, std::pair<std::string, std::filesystem::file_time_type>>
    {
        std::map<std::string, std::pair<std::string, std::filesystem::file_time_type>> found;
        for (const auto& each : std::filesystem::recursive_directory_iterator(akira))
            found[each.path().string()] = { each.is_regular_file() ? read(each.path()) : std::string(), each.last_write_time() };
        return found;
    }

    std::filesystem::path root;
    std::filesystem::path akira;
    std::filesystem::path own;
    std::string settings = "version = 5\n[updates]\ninstall_path = \"sdmc:/switch/akira/akira.nro\"\n";
    std::string tunnel = std::string("[Interface]\nAddress = 10.0.0.2/32\n") + '\0' + "end";
};

}

TEST(first_visit_takes_a_copy_of_akira_and_leaves_it_as_it_was)
{
    Card card;
    card.furnish();
    const auto before = card.state();
    CHECK(FirstVisit::bring(card.akira, card.own) == Outcome::Brought);
    CHECK(card.state() == before);
    CHECK_EQ(Card::read(card.own / "akira.toml"), card.settings);
    CHECK_EQ(Card::read(card.own / "wg0.conf"), card.tunnel);
    CHECK_EQ(Card::read(card.own / "appearance.json"), std::string("{}"));
    std::size_t files = 0;
    for (const auto& each : std::filesystem::recursive_directory_iterator(card.own))
        files += each.is_regular_file() ? 1 : 0;
    CHECK_EQ(files, std::size_t{ 3 });

    // What is changed here afterwards stays here, and the settings are read without a hitch.
    {
        akira::settings::SettingsStore store(card.own);
        akira::app::AppSettings app(store);
        store.finishLoading();
        CHECK(store.trySave());
    }
    CHECK(card.state() == before);
}

TEST(first_visit_happens_once)
{
    Card card;
    card.furnish();
    CHECK(FirstVisit::bring(card.akira, card.own) == Outcome::Brought);
    Card::write(card.own / "akira.toml", "version = 5\n# mine\n");
    std::filesystem::remove(card.own / "wg0.conf");
    Card::write(card.akira / "akira.toml", "version = 5\n# changed in akira\n");
    CHECK(FirstVisit::bring(card.akira, card.own) == Outcome::Nothing);
    CHECK_EQ(Card::read(card.own / "akira.toml"), std::string("version = 5\n# mine\n"));
    CHECK(!std::filesystem::exists(card.own / "wg0.conf"));
    // Caught between two files while saving: the previous settings are ours too.
    std::filesystem::rename(card.own / "akira.toml", card.own / "akira.toml.previous");
    CHECK(FirstVisit::bring(card.akira, card.own) == Outcome::Nothing);
}

TEST(first_visit_starts_over_when_it_was_cut_short)
{
    Card card;
    card.furnish();
    std::filesystem::create_directories(card.own);
    Card::write(card.own / "wg0.conf", "put there by the player");
    Card::write(card.own / "akira.toml.tmp", "half");
    CHECK(FirstVisit::bring(card.akira, card.own) == Outcome::Brought);
    CHECK_EQ(Card::read(card.own / "akira.toml"), card.settings);
    CHECK_EQ(Card::read(card.own / "wg0.conf"), std::string("put there by the player"));
    CHECK(!std::filesystem::exists(card.own / "akira.toml.tmp"));
}

TEST(first_visit_without_akira_is_an_ordinary_first_start)
{
    Card card;
    CHECK(FirstVisit::bring(card.akira, card.own) == Outcome::Nothing);
    std::filesystem::remove_all(card.akira);
    CHECK(FirstVisit::bring(card.akira, card.own) == Outcome::Nothing);
    CHECK(!std::filesystem::exists(card.own / "akira.toml"));
}

TEST(first_visit_knows_the_older_kinds_of_settings)
{
    {
        Card card;
        Card::write(card.akira / "akira.conf", "[Settings]\n");
        CHECK(FirstVisit::bring(card.akira, card.own) == Outcome::Brought);
        CHECK_EQ(Card::read(card.own / "akira.conf"), std::string("[Settings]\n"));
    }
    {
        Card card;
        Card::write(card.akira / "akira.toml.previous", card.settings);
        CHECK(FirstVisit::bring(card.akira, card.own) == Outcome::Brought);
        CHECK_EQ(Card::read(card.own / "akira.toml"), card.settings);
    }
}

TEST(first_visit_says_so_when_the_settings_cannot_be_copied)
{
    Card card;
    card.furnish();
    std::filesystem::create_directories(card.own / "akira.toml");
    CHECK(FirstVisit::bring(card.akira, card.own) == Outcome::Failed);
}
