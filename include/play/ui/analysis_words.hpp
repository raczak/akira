#pragma once

#include "app/strings.hpp"
#include "play/analysis_run.hpp"
#include "play/ui/game_notice.hpp"

namespace akira::play::ui {

/// Says over the game how far the analysis of the network is, and what came of it.
class AnalysisWords {
public:
    AnalysisWords(AnalysisRun::Told told, const app::Strings& strings);

    auto notice() const -> GameNotice;

private:
    AnalysisRun::Told told;
    const app::Strings* strings;
};

}
