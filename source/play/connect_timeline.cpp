#include "play/connect_timeline.hpp"

#include <algorithm>

#include "play/connect_words.hpp"
#include "util/text_format.hpp"

namespace akira::play {

void ConnectTimeline::start(std::string_view first, Clock::time_point now)
{
    parts.clear();
    began = now;
    since = now;
    doing = first;
}

void ConnectTimeline::enter(std::string_view next, Clock::time_point now)
{
    if (next == doing)
        return;
    close(now);
    doing = next;
}

void ConnectTimeline::follow(const libchiaking::play::ConnectProgress& progress, Clock::time_point now)
{
    enter(progress.wait ? ConnectWords::of(ConnectFlow::noticeOf(progress)) : ConnectWords::of(progress.step), now);
}

void ConnectTimeline::close(Clock::time_point now)
{
    const auto known = std::ranges::find(parts, doing, &Part::doing);
    if (known == parts.end())
        parts.push_back(Part{ .doing = doing, .spent = now - since });
    else
        known->spent += now - since;
    since = now;
}

auto ConnectTimeline::line(Clock::time_point now) const -> std::string
{
    ConnectTimeline ended = *this;
    ended.close(now);
    std::string text = seconds(now - began);
    const char* before = ": ";
    for (const Part& part : ended.parts)
    {
        text += before + part.doing + " " + seconds(part.spent);
        before = ", ";
    }
    return text;
}

auto ConnectTimeline::seconds(Clock::duration spent) -> std::string
{
    const auto tenths = std::chrono::duration_cast<std::chrono::milliseconds>(spent).count() / 100;
    return akira::text::format("{}.{} s", tenths / 10, tenths % 10);
}

}
