#include "play/ui/analysis_words.hpp"

#include <utility>

#include "settings/ui/automatic_words.hpp"

namespace akira::play::ui {

AnalysisWords::AnalysisWords(AnalysisRun::Told told, const app::Strings& strings)
    : told(std::move(told))
    , strings(&strings)
{
}

auto AnalysisWords::notice() const -> GameNotice
{
    using Phase = AnalysisRun::Told::Phase;
    const settings::ui::AutomaticWords words(told.choice, *strings);
    switch (told.phase)
    {
        case Phase::Measuring: {
            const PictureAnalysis::Progress& progress = told.progress;
            return GameNotice{ .title = progress.attempt > 1 ? strings->format("akira/stream/analysis_title_more", progress.attempt)
                                                             : strings->text("akira/stream/analysis_title"),
                .detail = progress.still ? strings->text("akira/stream/analysis_still")
                                         : strings->format("akira/stream/analysis_left", progress.left.count()),
                .working = true,
                .progress = progress.percent };
        }
        case Phase::Changing:
            return GameNotice{ .title = strings->text("akira/stream/analysis_change"),
                .detail = strings->format("akira/stream/analysis_change_detail", words.picture(), told.left.count()),
                .working = true };
        case Phase::Applying:
            return GameNotice{ .title = strings->text("akira/stream/analysis_apply"),
                .detail = strings->format("akira/stream/analysis_apply_detail", words.picture(), told.left.count()),
                .symbol = "check_circle",
                .good = true };
        case Phase::Outcome: break;
    }
    return GameNotice{ .title = strings->text("akira/stream/analysis_done"),
        .detail = words.picture() + "\n" + words.balance(),
        .symbol = "check_circle",
        .good = true };
}

}
