#include "app/arisa/notice_toast.hpp"

#include <arisa/components/text.hpp>
#include <arisa/composition/binding.hpp>
#include <arisa/composition/toast_options.hpp>
#include <arisa/presentation/presentations.hpp>
#include <arisa/theme/colour_value.hpp>
#include <arisa/theme/typography.hpp>

#include <chrono>
#include <optional>
#include <utility>

namespace akira::app::arisa {

namespace components = ::arisa::components;
namespace composition = ::arisa::composition;
namespace theme = ::arisa::theme;

auto NoticeToast::attach(composition::Element content, Notices& notices, Place place) -> composition::Element
{
    Notices* held = &notices;
    composition::Binding<std::optional<Notices::Notice>> shown(
        [held, place] { return place == Place::Covered ? std::nullopt : held->view().get(); },
        [held, place](std::optional<Notices::Notice> value) {
            if (!value && place != Place::Covered)
                held->clear();
        });
    composition::ToastOptions placement{ .alignment = place == Place::Connecting || place == Place::Game ? composition::Alignment::bottom : composition::Alignment::top };
    if (place == Place::Game)
        placement.tint = theme::ColourValue(theme::ColourRole::orange).opacity(streamingOpacity);
    return std::move(content).toast(std::move(shown), std::chrono::seconds{ 3 }, placement,
        [](const Notices::Notice& notice) { return composition::Element(components::Text(notice.text).font(theme::Font::subheadline)).id(composition::ElementKey{ "notice" }); });
}

}
