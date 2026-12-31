#include "app/first_visit.hpp"

#include <algorithm>
#include <array>
#include <cstdio>
#include <fstream>
#include <iterator>
#include <string>
#include <vector>

#include <dirent.h>
#include <sys/stat.h>

#include "log/log.hpp"

namespace akira::app {

namespace {

constexpr const char* settingsFile = "akira.toml";
constexpr const char* settingsBefore = "akira.toml.previous";
constexpr const char* legacyFile = "akira.conf";

}

auto FirstVisit::present(const std::filesystem::path& file) -> bool
{
    struct stat found{};
    return stat(file.c_str(), &found) == 0 && S_ISREG(found.st_mode);
}

auto FirstVisit::wanted(std::string_view name) -> bool
{
    // The settings come last, by themselves; copies Akira put aside, applications and half-written files stay there.
    if (name.starts_with('.') || name.starts_with("akira.toml") || name == legacyFile)
        return false;
    constexpr std::array<std::string_view, 5> left{".nro", ".new", ".bak", ".tmp", ".zip"};
    return std::ranges::none_of(left, [name](std::string_view end) { return name.ends_with(end); });
}

auto FirstVisit::copy(const std::filesystem::path& from, const std::filesystem::path& to) -> bool
{
    std::filesystem::path half = to;
    half += ".tmp";
    for (int each = 0; each < attempts; ++each) {
        std::ifstream in(from, std::ios::binary);
        const std::vector<char> bytes{std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
        if (!in.is_open() || in.bad())
            continue;
        {
            std::ofstream out(half, std::ios::binary | std::ios::trunc);
            out.write(bytes.data(), static_cast<std::streamsize>(bytes.size()));
            out.close();
            if (!out)
                continue;
        }
        struct stat written{};
        if (stat(half.c_str(), &written) == 0 && static_cast<std::size_t>(written.st_size) == bytes.size()
            && std::rename(half.c_str(), to.c_str()) == 0)
            return true;
    }
    std::remove(half.c_str());
    return false;
}

auto FirstVisit::bring(const std::filesystem::path& akira, const std::filesystem::path& own) -> Outcome
{
    for (const char* const name : {settingsFile, settingsBefore, legacyFile})
        if (present(own / name))
            return Outcome::Nothing;

    const std::array<const char*, 3> known{settingsFile, settingsBefore, legacyFile};
    const auto source = std::ranges::find_if(known, [&akira](const char* name) { return present(akira / name); });
    if (source == known.end())
        return Outcome::Nothing;

    mkdir(own.c_str(), 0755);
    std::vector<std::string> names;
    if (DIR* const folder = opendir(akira.c_str())) {
        while (const dirent* const entry = readdir(folder))
            if (wanted(entry->d_name))
                names.emplace_back(entry->d_name);
        closedir(folder);
    }
    for (const std::string& name : names) {
        struct stat found{};
        const std::filesystem::path file = akira / name;
        if (stat(file.c_str(), &found) != 0 || !S_ISREG(found.st_mode) || static_cast<std::uintmax_t>(found.st_size) > largest)
            continue;
        // What the player already put here wins.
        if (present(own / name))
            continue;
        if (!copy(file, own / name))
            log::warning("[HOME] {} could not be copied from Akira", name);
    }
    // Last, so that a copy cut short starts over the next time.
    const char* const target = *source == known[2] ? legacyFile : settingsFile;
    if (!copy(akira / *source, own / target)) {
        log::error("[HOME] the settings of Akira could not be copied");
        return Outcome::Failed;
    }
    log::info("[HOME] first start: took over the settings of Akira and {} more files", names.size());
    return Outcome::Brought;
}

}
