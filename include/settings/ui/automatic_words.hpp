#pragma once

#include <string>
#include <vector>

#include <arisa/composition/element.hpp>

#include "app/strings.hpp"
#include "play/auto_picture.hpp"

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

    auto why() const -> std::string;
    auto note() const -> ::arisa::composition::Element;
    auto facts() const -> std::vector<Fact>;
    auto measured() const -> bool { return choice.minutes > 0; }

private:
    play::AutoPicture::Choice choice;
    const app::Strings* strings;
};

}
