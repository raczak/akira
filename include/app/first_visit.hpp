#pragma once

#include <cstdint>
#include <filesystem>
#include <string_view>

namespace akira::app {

/// Pakira lives beside Akira. The first time it starts, it takes a copy of what
/// Akira already knows: consoles, accounts, the VPN and the settings. Akira's
/// own folder is only ever read, and nothing is shared afterwards.
class FirstVisit {
public:
    enum class Outcome {
        /// Not the first time, or no Akira to take anything from.
        Nothing,
        Brought,
        /// The configuration of Akira is there, but could not be copied.
        Failed,
    };

    static constexpr const char* akiraFolder = "sdmc:/switch/akira";
    static constexpr const char* ownFolder = "sdmc:/switch/pakira";

    /// Must run before anything reads the settings.
    static auto bring(const std::filesystem::path& akira = akiraFolder, const std::filesystem::path& own = ownFolder) -> Outcome;

private:
    /// Settings are a few kilobytes: anything this large is something else.
    static constexpr std::uintmax_t largest = 4U << 20U;
    static constexpr int attempts = 3;

    static auto present(const std::filesystem::path& file) -> bool;
    static auto wanted(std::string_view name) -> bool;
    static auto copy(const std::filesystem::path& from, const std::filesystem::path& to) -> bool;
};

}
