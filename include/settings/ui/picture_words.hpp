#pragma once

#include <string>

#include <arisa/composition/element.hpp>

#include "app/strings.hpp"
#include "play/picture_advice.hpp"

namespace akira::settings::ui {

/// Says what a picture choice gives, for the settings and for the menu over a game.
class PictureWords {
public:
    PictureWords(const play::PictureProfile& picture, const app::Strings& strings);

    auto outcome() const -> std::string;
    auto rate() const -> std::string;
    auto balanced() const -> bool { return advice.rate() == play::PictureAdvice::Rate::Balanced; }
    auto bitrate() const -> std::string;

    /// The outcome with a mark: whether the choice suits the screen.
    auto outcomeNote() const -> ::arisa::composition::Element;
    auto rateNote() const -> ::arisa::composition::Element;

private:
    /// A number of tenths, the way the language writes it.
    auto tenths(int value) const -> std::string;

    play::PictureAdvice advice;
    int kbps;
    const app::Strings* strings;
};

}
