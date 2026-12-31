#include "settings/ui/picture_section.hpp"
#include "settings/ui/pad_slider.hpp"

#include <arisa/components/button_sizing.hpp>
#include <arisa/components/button.hpp>
#include <arisa/components/button_style.hpp>
#include <arisa/components/image.hpp>
#include <arisa/components/group.hpp>
#include <arisa/components/hstack.hpp>
#include <arisa/components/labeled_content.hpp>
#include <arisa/components/spacer.hpp>
#include <arisa/components/text.hpp>
#include <arisa/components/vstack.hpp>
#include <arisa/composition/binding.hpp>
#include <arisa/controls/picker.hpp>
#include <arisa/controls/picker_style.hpp>
#include <arisa/controls/slider.hpp>
#include <arisa/controls/toggle.hpp>
#include <arisa/presentation/help.hpp>
#include <arisa/structure/form.hpp>
#include <arisa/structure/section.hpp>
#include <arisa/theme/space.hpp>
#include <arisa/theme/typography.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <format>
#include <iterator>
#include <utility>
#include <vector>

#include "play/stream_settings.hpp"
#include "settings/ui/automatic_words.hpp"
#include "settings/ui/picture_words.hpp"
#include "util/text_format.hpp"

namespace akira::settings::ui {

namespace components = ::arisa::components;
namespace composition = ::arisa::composition;
namespace controls = ::arisa::controls;
namespace structure = ::arisa::structure;
namespace theme = ::arisa::theme;

namespace {

auto currentScreen(const SettingsModel& model) -> play::Screen
{
    return model.parts().maintenance.docked() ? play::Screen::Tv : play::Screen::Handheld;
}

}

PictureSection::PictureSection(PictureOptions& options, SettingsModel& model, const HelpCatalog& help,
    const app::Strings& strings)
    : options(&options)
    , model(&model)
    , help(&help)
    , strings(&strings)
{
}

auto PictureSection::upscaleLabel(int target) const -> std::string
{
    if (target <= 0)
        return strings->text("akira/settings/upscale_off");
    return play::toString(play::resolutionFromHeight(target));
}

auto PictureSection::body(composition::Context& context) const -> composition::Element
{
    const PictureOptions::Values& values = context.read(options->view());
    static_cast<void>(context.read(model->view()));
    const bool legacy = model->parts().maintenance.legacyProfile();
    const auto chosen = context.state(route);
    const play::StreamProfile shown = shownRoute(*options, chosen.get(), legacy);
    const auto picked = context.state(screen);
    const play::StreamProfile which = play::shownOn(shown, picked.get().value_or(currentScreen(*model)));
    const play::PictureProfile& profile = options->profile(which);
    const SettingRows rows(*model, *help, *strings);
    std::vector<composition::Element> sections;
    sections.push_back(automaticSwitch());
    sections.push_back(structure::Section(screenPicker(picked), routePicker(chosen, legacy)));
    if (values.automatic)
        sections.push_back(automaticWay(which));
    else
    {
        sections.push_back(size(profile));
        sections.push_back(flow(profile));
    }
    sections.push_back(finish(values, rows));
    if (std::vector<composition::Element> choices = renderer(rows); !choices.empty())
        sections.push_back(rows.section(rows.text("akira/settings/renderer"), std::move(choices)));
    return structure::Form(std::move(sections));
}

auto PictureSection::shownRoute(const PictureOptions& options, std::optional<play::StreamProfile> picked, bool legacy) -> play::StreamProfile
{
    const play::StreamProfile wanted = picked.value_or(options.usualWay());
    return legacy && wanted == play::StreamProfile::Remote ? play::StreamProfile::Local : wanted;
}

auto PictureSection::automaticSwitch() const -> composition::Element
{
    PictureOptions* edit = options;
    return structure::Section(controls::Toggle(strings->text("akira/settings/auto_picture"),
        composition::Binding<bool>([edit] { return edit->view().get().automatic; }, [edit](bool value) { edit->setAutomatic(value); }))
            .help(help->title("settings/autoPicture"), help->body("settings/autoPicture"))
            .id(composition::ElementKey{ "picture.auto" }));
}

auto PictureSection::automaticWay(play::StreamProfile profile) const -> composition::Element
{
    PictureOptions* edit = options;
    const AutomaticWords words(edit->choice(profile), *strings);
    std::vector<composition::Element> rows;
    for (const AutomaticWords::Fact& fact : words.beside(edit->profile(profile)))
        rows.push_back(components::LabeledContent(fact.label, fact.value).id(composition::ElementKey{ "picture.auto." + fact.key }));
    composition::Element analyse = components::Button(
        strings->text(words.known() ? "akira/settings/auto_again" : "akira/settings/auto_analyse"),
        components::Image::SystemName{ words.known() ? "restart_alt" : "wifi_find" }, [edit] { edit->analyse(); })
                                       .button_style(words.known() ? components::ButtonStyle::glass(theme::Glass::clear())
                                                                   : components::ButtonStyle::glass_prominent())
                                       .button_sizing(components::ButtonSizing::flexible)
                                       .id(composition::ElementKey{ "picture.auto.analyse" });
    // What to do comes first as long as there is nothing else to read.
    if (words.known())
        rows.push_back(std::move(analyse).help(help->title("settings/autoAgain"), help->body("settings/autoAgain")));
    else
        rows.insert(rows.begin(), std::move(analyse));
    return structure::Section(
        structure::Section::Labels{ .header = components::VStack(
                                        components::VStackOptions{ .alignment = components::HorizontalAlignment::leading,
                                            .spacing = theme::space::xs },
                                        components::Text(strings->text(words.known() ? "akira/settings/auto_result" : "akira/settings/auto_unknown_short")),
                                        words.note().id(composition::ElementKey{ "picture.auto.why" })) },
        std::move(rows));
}

auto PictureSection::finish(const PictureOptions::Values& values, const SettingRows& rows) const -> composition::Element
{
    play::StreamSettings& stream = model->parts().stream;
    PictureOptions* edit = options;
    std::vector<composition::Element> shown;
    if (!values.automatic)
        shown.push_back(controls::Toggle(strings->text("akira/settings/rcas"),
        composition::Binding<bool>([edit] { return edit->view().get().rcas; },
            [edit](bool value) { edit->setRcas(value); }))
                       .help(help->title("settings/rcasEnabled"), help->body("settings/rcasEnabled"))
                       .id(composition::ElementKey{ "picture.rcas" }));
    if (!values.automatic && values.rcas)
        shown.push_back(components::VStack(components::VStackOptions{ .alignment = components::HorizontalAlignment::leading,
                                              .spacing = theme::space::xs },
            components::HStack(components::Text(strings->text("akira/settings/rcas_strength")), components::Spacer(),
                components::Text(strings->format("akira/settings/percent_format", values.rcasStrength))
                    .foreground_style(theme::ColourRole::secondary_label)),
            PadSlider(composition::Binding<double>([edit] { return static_cast<double>(edit->view().get().rcasStrength); },
                                 [edit](double value) { edit->setRcasStrength(static_cast<int>(std::lround(value))); }),
                controls::ClosedRange<double>{ .lower_bound = 0.0, .upper_bound = 100.0 }, 5.0,
                strings->text("akira/settings/rcas_strength"), *strings))
                           .help(help->title("settings/rcasSharpness"), help->body("settings/rcasSharpness"))
                           .id(composition::ElementKey{ "picture.rcas-strength" }));
    shown.push_back(rows.toggle(rows.text("akira/settings/enable_dithering"), "settings/enableDithering",
        [&stream] { return stream.ditheringEnabled(); }, [&stream](bool value) { stream.setDitheringEnabled(value); }));
    if (stream.ditheringEnabled())
        shown.push_back(rows.slider(rows.text("akira/settings/dithering_strength"), "settings/ditheringStrength",
        controls::ClosedRange<double>{ .lower_bound = 1.0, .upper_bound = 10.0 }, 1.0,
        [&stream] { return static_cast<double>(stream.ditheringStrength()); },
        [&stream](double value) { stream.setDitheringStrength(static_cast<float>(std::floor(value))); },
        akira::text::format("{}", static_cast<int>(stream.ditheringStrength()))));
    return rows.section(rows.text("akira/settings/picture_finish"), std::move(shown));
}

auto PictureSection::renderer(const SettingRows& rows) const -> std::vector<composition::Element>
{
    play::StreamSettings& stream = model->parts().stream;
    const DeviceFeatures& features = model->features();
    std::vector<composition::Element> shown;
    if (features.renderers.size() > 1)
    {
        std::vector<std::pair<play::RendererKind, std::string>> choices;
        for (const DeviceFeatures::Renderer& choice : features.renderers)
            choices.emplace_back(choice.kind, choice.label);
        shown.push_back(rows.picker<play::RendererKind>(rows.text("akira/settings/renderer_choice"), "settings/rendererChoice",
            std::move(choices), [&stream] { return stream.videoRenderer(); },
            [&stream](play::RendererKind kind) { stream.setVideoRenderer(kind); }));
    }
    if (features.softwareHevc || features.zeroCopy)
        shown.push_back(rows.value(rows.text("akira/settings/renderer"), features.videoName));
    if (features.softwareHevc)
        shown.push_back(rows.toggle(rows.text("akira/settings/software_hevc"), "settings/softwareHevc",
            [&stream] { return stream.softwareHevc(); }, [&stream](bool value) { stream.setSoftwareHevc(value); }));
    if (features.zeroCopy)
        shown.push_back(rows.toggle(rows.text("akira/settings/zero_copy"), "settings/zeroCopy",
            [&stream] { return stream.zeroCopyVideo(); }, [&stream](bool value) { stream.setZeroCopyVideo(value); }));
    return shown;
}

auto PictureSection::screenPicker(composition::StateHandle<std::optional<play::Screen>> chosen) const -> composition::Element
{
    const std::string handheld = strings->text("akira/settings/screen_handheld");
    const std::string tv = strings->text("akira/settings/screen_tv");
    return controls::Picker(strings->text("akira/settings/screen_for"),
        composition::Binding<play::Screen>([chosen, model = model] { return chosen.get().value_or(currentScreen(*model)); },
            [chosen](play::Screen value) { chosen.set(value); }),
        [handheld, tv] {
            return composition::Element(components::Group(components::Text(handheld).tag(play::Screen::Handheld),
                components::Text(tv).tag(play::Screen::Tv)));
        })
        .picker_style(controls::PickerStyle::segmented())
        .help(help->title("settings/screenFor"), help->body("settings/screenFor"))
        .id(composition::ElementKey{ "picture.screen" });
}

auto PictureSection::routePicker(composition::StateHandle<std::optional<play::StreamProfile>> chosen, bool legacy) const
    -> composition::Element
{
    const std::string local = strings->text("akira/settings/profile_local");
    const std::string remote = strings->text("akira/settings/profile_remote");
    const std::string vpn = strings->text("akira/settings/profile_vpn");
    return controls::Picker(strings->text("akira/settings/stream_settings_for"),
        composition::Binding<play::StreamProfile>(
            [chosen, legacy, options = options] { return shownRoute(*options, chosen.get(), legacy); },
            [chosen](play::StreamProfile value) { chosen.set(value); }),
        [local, remote, vpn, legacy] {
            std::vector<composition::Element> items;
            items.push_back(components::Text(local).tag(play::StreamProfile::Local));
            if (!legacy)
                items.push_back(components::Text(remote).tag(play::StreamProfile::Remote));
            items.push_back(components::Text(vpn).tag(play::StreamProfile::Vpn));
            return composition::Element(components::Group(std::move(items)));
        })
        .picker_style(controls::PickerStyle::segmented())
        .help(help->title("settings/streamProfile"), help->body("settings/streamProfile"))
        .id(composition::ElementKey{ "picture.route" });
}

auto PictureSection::size(const play::PictureProfile& profile) const -> composition::Element
{
    const play::StreamProfile which = profile.profile();
    PictureOptions* edit = options;
    std::vector<composition::Element> rows;
    const PictureWords words(profile, *strings);
    if (!profile.upscaling())
    {
        std::vector<std::pair<play::VideoResolution, std::string>> choices;
        for (const play::VideoResolution resolution : play::PictureProfile::resolutions())
            choices.emplace_back(resolution, strings->text("akira/settings/res_" + play::toString(resolution)));
        rows.push_back(controls::Picker(strings->text("akira/settings/resolution"),
            composition::Binding<play::VideoResolution>(
                [edit, which] { return edit->profile(which).resolution(); },
                [edit, which](play::VideoResolution value) { edit->chooseResolution(which, value); }),
            [choices] {
                std::vector<composition::Element> items;
                for (const auto& [resolution, label] : choices)
                    items.push_back(components::Text(label).tag(resolution));
                return composition::Element(components::Group(std::move(items)));
            })
                           .help(help->title("settings/pictureResolution"), help->body("settings/pictureResolution"))
                           .id(composition::ElementKey{ "picture.resolution" }));
    }
    else
        rows.push_back(components::LabeledContent(strings->text("akira/settings/streams_at"),
            play::toString(profile.resolution()))
                           .id(composition::ElementKey{ "picture.source" }));
    std::vector<std::pair<int, std::string>> targets{ { 0, upscaleLabel(0) } };
    for (const int target : profile.upscaleTargets())
        targets.emplace_back(target, upscaleLabel(target));
    rows.push_back(controls::Picker(strings->text("akira/settings/upscale_to"),
        composition::Binding<int>([edit, which] { return edit->profile(which).upscaleTarget(); },
            [edit, which](int value) { edit->chooseUpscale(which, value); }),
        [targets] {
            std::vector<composition::Element> items;
            for (const auto& [target, label] : targets)
                items.push_back(components::Text(label).tag(target));
            return composition::Element(components::Group(std::move(items)));
        })
                       // Opens over the outcome, and so repeats it.
                       .help(help->title("settings/upscaleTarget"), words.outcome() + "\n" + help->body("settings/upscaleTarget"))
                       .id(composition::ElementKey{ "picture.upscale" }));
    return structure::Section(
        structure::Section::Labels{ .header = components::VStack(
                                        components::VStackOptions{ .alignment = components::HorizontalAlignment::leading,
                                            .spacing = theme::space::xs },
                                        components::Text(strings->text("akira/settings/picture_size")),
                                        words.outcomeNote().id(composition::ElementKey{ "picture.outcome" })) },
        std::move(rows));
}

auto PictureSection::flow(const play::PictureProfile& profile) const -> composition::Element
{
    const play::StreamProfile which = profile.profile();
    const PictureWords words(profile, *strings);
    PictureOptions* edit = options;
    std::vector<composition::Element> rows;
    const std::string fps30 = strings->text("akira/settings/fps_30");
    const std::string fps60 = strings->text("akira/settings/fps_60");
    rows.push_back(controls::Picker(strings->text("akira/settings/frame_rate"),
        composition::Binding<play::VideoFps>([edit, which] { return edit->profile(which).fps(); },
            [edit, which](play::VideoFps value) { edit->chooseFps(which, value); }),
        [fps30, fps60] {
            return composition::Element(components::Group(components::Text(fps30).tag(play::VideoFps::Fps30),
                components::Text(fps60).tag(play::VideoFps::Fps60)));
        })
                       // As wide as the slider under it: the pad would step over a small one.
                       .picker_style(controls::PickerStyle::segmented())
                       .help(help->title("settings/pictureFps"), help->body("settings/pictureFps"))
                       .id(composition::ElementKey{ "picture.fps" }));
    composition::Element slider = components::VStack(
        components::VStackOptions{ .alignment = components::HorizontalAlignment::leading, .spacing = theme::space::xs },
        components::HStack(components::Text(strings->text("akira/settings/bitrate_short")), components::Spacer(),
            components::Text(words.bitrate())
                .foreground_style(theme::ColourRole::secondary_label)),
        PadSlider(composition::Binding<double>(
                             [edit, which] { return static_cast<double>(edit->profile(which).bitrate()); },
                             [edit, which](double value) { edit->chooseBitrate(which, static_cast<int>(std::lround(value))); }),
            controls::ClosedRange<double>{ .lower_bound = static_cast<double>(profile.minBitrate()),
                .upper_bound = static_cast<double>(profile.maxBitrate()) },
            static_cast<double>(play::PictureProfile::bitrateStep),
            strings->text("akira/settings/bitrate_short"), *strings))
                                      .id(composition::ElementKey{ "picture.bitrate" });
    rows.push_back(components::VStack(
        components::VStackOptions{ .alignment = components::HorizontalAlignment::leading, .spacing = theme::space::xs },
        std::move(slider), words.rateNote())
                       .help(help->title("settings/pictureBitrate"), help->body("settings/pictureBitrate"))
                       .id(composition::ElementKey{ "picture.rate" }));
    rows.push_back(components::Button(strings->text("akira/settings/use_advised"),
        components::Image::SystemName{ "restart_alt" }, [edit, which] { edit->useAdvised(which); })
                       .button_style(components::ButtonStyle::glass(theme::Glass::clear()))
                       .help(help->title("settings/pictureAdvised"), help->body("settings/pictureAdvised"))
                       .id(composition::ElementKey{ "picture.advised" }));
    return structure::Section(
        structure::Section::Labels{ .header = components::Text(strings->text("akira/settings/picture_flow")) }, std::move(rows));
}

}
