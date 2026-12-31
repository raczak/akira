#pragma once

#include <vector>

#include "play/stream_picture.hpp"
#include "play/stream_profile.hpp"
#include "play/way_record.hpp"

namespace akira::play {

/// Rates every picture that could be asked for against what is known of the
/// way to the console, and finds the one with the best balance.
///
/// Three marks, each from 0 to 1: how good the picture looks on this screen,
/// how surely it arrives whole, how soon the game answers. They are multiplied
/// rather than added, so that no strength makes up for a real weakness.
class PictureScore {
public:
    struct Rated {
        StreamPicture picture;
        /// The lines the picture is rebuilt to, or its own when nothing is gained.
        int lines = 0;
        /// How much edges are brought back, in percent; zero leaves them alone.
        int sharpening = 0;
        double image = 0.0;
        double steadiness = 0.0;
        double reaction = 0.0;
        double total = 0.0;
    };

    /// How good the connection is, in the words of the player.
    enum class Level { Excellent, VeryGood, Good, Fair, Weak };

    PictureScore(StreamProfile profile, bool fsr4k, const WayRecord& known);

    /// Every picture this way can be trusted with, the best first; never empty.
    auto ranked() const -> std::vector<Rated>;
    auto rate(const StreamPicture& picture) const -> Rated;
    /// Whether nothing that was measured speaks against that picture.
    auto allows(const StreamPicture& picture) const -> bool;
    /// What would be best if nothing had ever gone wrong on this way.
    auto ideal() const -> Rated;
    /// Whether the network fails whatever is asked of it.
    auto unsteady() const -> bool { return hopeless; }
    /// The network by itself, and how much it carries of what that screen would like.
    auto level() const -> Level;
    /// Whether that much detail is more than the Switch decodes in time.
    auto tooHeavy(const StreamPicture& picture) const -> bool;

    /// How many lines the screen shows.
    static auto screenLines(StreamProfile profile, bool fsr4k) -> int;
    static auto candidates(StreamProfile profile, bool fsr4k) -> std::vector<StreamPicture>;

private:
    auto imageOf(const StreamPicture& picture) const -> double;
    auto steadinessOf(const StreamPicture& picture) const -> double;
    auto reactionOf(const StreamPicture& picture) const -> double;
    /// How cleanly the console can draw the picture with that much data.
    static auto clarity(const StreamPicture& picture) -> double;
    static auto careful(StreamProfile profile, bool fsr4k) -> int;

    StreamProfile profile;
    bool fsr4k;
    int screen;
    const WayRecord* known;
    /// The most this way was shown to carry, and the least it failed with; zero when unknown.
    int proven = 0;
    int broken = 0;
    double brokenShare = 0.0;
    /// What came through while it failed, in kilobits per second.
    int ceiling = 0;
    /// The most that may be asked; zero when there is no reason for a limit.
    int limit = 0;
    bool hopeless = false;
};

}
