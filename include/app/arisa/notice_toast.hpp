#pragma once

#include <arisa/composition/element.hpp>

#include "app/arisa/notices.hpp"

namespace akira::app::arisa {

class NoticeToast {
public:
    static constexpr float streamingOpacity = 0.85F;

    /// Covered keeps the shell the same tree while the game's own screen shows the notices.
    enum class Place { Shell, Game, Covered };

    static auto attach(::arisa::composition::Element content, Notices& notices, Place place)
        -> ::arisa::composition::Element;
};

}
