#include "settings/ui/pad_choice.hpp"

#include <algorithm>
#include <cstddef>
#include <utility>

#include <arisa/components/group.hpp>
#include <arisa/components/text.hpp>
#include <arisa/components/vstack.hpp>
#include <arisa/controls/picker.hpp>
#include <arisa/controls/picker_style.hpp>
#include <arisa/theme/shape.hpp>
#include <arisa/theme/space.hpp>

#include "settings/ui/pad_edit.hpp"

namespace akira::settings::ui {

namespace components = ::arisa::components;
namespace composition = ::arisa::composition;
namespace controls = ::arisa::controls;
namespace theme = ::arisa::theme;

PadChoice::PadChoice(std::string title, std::vector<std::string> labels, composition::Binding<int> chosen, const app::Strings& strings)
    : title(std::move(title))
    , labels(std::move(labels))
    , chosen(std::move(chosen))
    , strings(&strings)
{
}

auto PadChoice::body(composition::Context&) const -> composition::Element
{
    const double last = static_cast<double>(labels.size()) - 1.0;
    return PadEdit(
        [name = title, options = labels, held = chosen] {
            composition::Element picker = controls::Picker(name, held, [options] {
                std::vector<composition::Element> items;
                for (std::size_t index = 0; index < options.size(); ++index)
                    items.push_back(components::Text(options[index]).tag(static_cast<int>(index)));
                return composition::Element(components::Group(std::move(items)));
            });
            return composition::Element(components::VStack(
                                            std::move(picker).picker_style(controls::PickerStyle::segmented()).labels_hidden().focusable(false)))
                .padding(theme::Space{ inset });
        },
        composition::Binding<double>([held = chosen] { return static_cast<double>(held.get()); },
            [held = chosen](double index) { held.set(static_cast<int>(index)); }),
        [last](double from, composition::MoveCommandDirection direction) {
            const double by = direction == composition::MoveCommandDirection::left ? -1.0 : 1.0;
            return std::clamp(from + by, 0.0, last);
        },
        theme::Shape::rounded(cornerRadius, true), tint, *strings);
}

}
