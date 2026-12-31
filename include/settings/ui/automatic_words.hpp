#pragma once

#include <string>
#include <vector>

#include <arisa/composition/element.hpp>

#include "app/strings.hpp"
#include "play/auto_picture.hpp"
#include "play/picture_profile.hpp"

namespace akira::settings::ui {

/// Says what Akira chose by itself and what it is based on, for the settings and for the menu over a game.
class AutomaticWords {
public:
    struct Fact {
        std::string key;
        std::string label;
        std::string value;
    };

    AutomaticWords(play::AutoPicture::Choice choice, const app::Strings& strings);

    /// Also tells what the player gets back by turning this off.
    auto beside(const play::PictureProfile& own) const -> std::vector<Fact>;
    auto picture() const -> std::string;
    auto balance() const -> std::string;

    auto why() const -> std::string;
    auto note() const -> ::arisa::composition::Element;
    auto facts() const -> std::vector<Fact>;
    auto known() const -> bool { return choice.known(); }

private:
    auto described(const play::StreamPicture& picture, int lines) const -> std::string;
    auto when() const -> std::string;

    play::AutoPicture::Choice choice;
    const app::Strings* strings;
};

}
