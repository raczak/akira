#pragma once

#include <chrono>
#include <optional>
#include <vector>

#include "play/auto_picture.hpp"

namespace akira::play {

/// Measures the way to the console during a game, starting with a little more
/// than the finest picture needs: that alone says enough about a good network, and on a poor one
/// what comes through tells at once what to try next.
///
/// What was known before is put aside, and comes back when this is given up.
class PictureAnalysis {
public:
    /// How many pictures are tried at most.
    static constexpr int mostTries = 4;
    /// A picture that settles nothing is not measured for longer than this.
    static constexpr int mostWindows = 42;
    /// A picture that hardly moves is told of after this many.
    static constexpr int stillAfter = 4;

    enum class Step {
        /// Keep on.
        Measuring,
        /// Another picture has to be asked of the console.
        Changing,
        /// Everything is known: what was chosen stands.
        Done,
    };

    struct Progress {
        int attempt = 1;
        /// Of this picture, in percent.
        int percent = 0;
        std::chrono::seconds left{0};
        /// Nothing moves on the screen, so that hardly any data is needed.
        bool still = false;

        friend bool operator==(const Progress&, const Progress&) = default;
    };

    /// @param automatic Already told, by enter(), which way the game takes.
    PictureAnalysis(AutoPicture& automatic, StreamProfile profile);
    /// Given up unless it came to its end.
    ~PictureAnalysis();

    PictureAnalysis(const PictureAnalysis&) = delete;
    PictureAnalysis& operator=(const PictureAnalysis&) = delete;

    /// The game measures so much more.
    [[nodiscard]] auto learn(const LinkWindow& window) -> Step;
    /// The connection stopped while this was being measured.
    [[nodiscard]] auto cut() -> Step;

    auto picture() const -> const StreamPicture& { return tried.back(); }
    auto progress() const -> Progress;
    auto done() const -> bool { return over; }
    /// Whether what was chosen is not what the console was asked for last.
    auto changes() const -> bool;

private:
    auto settle() -> Step;
    auto finish() -> Step;
    auto tally() const -> WayRecord::Tally;

    AutoPicture& automatic;
    StreamProfile profile;
    std::string way;
    std::optional<WayRecord> before;
    std::vector<StreamPicture> tried;
    bool moved = true;
    bool wasCut = false;
    bool over = false;
};

}
