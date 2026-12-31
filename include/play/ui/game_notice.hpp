#pragma once

#include <functional>
#include <optional>
#include <string>
#include <vector>

#include <arisa/composition/component.hpp>
#include <arisa/composition/context.hpp>
#include <arisa/composition/element.hpp>
#include <arisa/composition/namespace.hpp>
#include <arisa/composition/observable.hpp>

namespace akira::play::ui {

/// What the player is told over the game, kept up to date while it shows.
struct GameNotice {
    std::string title;
    std::string detail;
    /// A name from the icon font.
    std::string symbol;
    /// Whether Akira is busy with it, which shows as a turning wheel instead.
    bool working = false;
    /// How far along it is, in percent.
    std::optional<int> progress;
    /// Good news, in green.
    bool good = false;

    friend bool operator==(const GameNotice&, const GameNotice&) = default;

    using Shown = ::arisa::composition::Observable<GameNotice>;
};

/// A strip at the top that leaves the game its controller.
class GameBanner final : public ::arisa::composition::Component {
public:
    static constexpr float textWidth = 540.0F;
    static constexpr float progressWidth = 320.0F;
    static constexpr float top = 24.0F;
    static constexpr float scrimOpacity = 0.88F;

    explicit GameBanner(const GameNotice::Shown& notice);

    bool operator==(const GameBanner& other) const = default;

    auto body(::arisa::composition::Context& context) const -> ::arisa::composition::Element override;

private:
    const GameNotice::Shown* notice;
};

/// A question over the game. The safe answer comes first and has the focus, since
/// it can appear under a thumb that is busy playing.
class GameQuestion final : public ::arisa::composition::Component {
public:
    struct Answer {
        std::string label;
        std::string key;
        std::function<void()> chosen;
    };

    static constexpr float width = 600.0F;

    GameQuestion(std::string key, const GameNotice::Shown& notice, std::vector<Answer> answers);

    /// Never the same: an answer cannot be compared.
    bool operator==(const GameQuestion&) const { return false; }

    auto body(::arisa::composition::Context& context) const -> ::arisa::composition::Element override;

private:
    std::string key;
    const GameNotice::Shown* notice;
    std::vector<Answer> answers;
};

}
