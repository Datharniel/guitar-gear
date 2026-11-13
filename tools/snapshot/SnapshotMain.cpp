// Renders the plugin's interface (and, later, design sheets) to PNG files
// without opening a window, so the work can be reviewed as images.
//
//   dsg_snapshot editor <output.png> [scale]
//       The editor with the NAM example captures loaded in amp slots A and B.
//
//   dsg_snapshot pedals <output.png> [scale]
//       The editor's Pedals page, on the starter rig's Ambient Clean scene.
//
//   dsg_snapshot tone3000 <output.png> [scale]
//       The editor's TONE3000 page.
//
//   dsg_snapshot design <output-folder> [scale]
//       design-sheet-dark.png and design-sheet-light.png.

#include "plugin/Parameters.h"
#include "engine/DrumKitLibrary.h"
#include "plugin/PluginEditor.h"
#include "plugin/PluginProcessor.h"
#include "plugin/Rig.h"
#include "AmpSheet.h"
#include "FontSheet.h"
#include "PedalSheet.h"
#include "ui/DesignSheet.h"

#include <juce_gui_basics/juce_gui_basics.h>

#include <chrono>
#include <iostream>
#include <thread>

namespace
{

bool writePng(const juce::Image& image, const juce::File& file)
{
    file.getParentDirectory().createDirectory();
    file.deleteFile();
    juce::FileOutputStream stream(file);
    juce::PNGImageFormat png;
    return stream.openedOk() && png.writeImageToStream(image, stream);
}

void waitForLoads(dsg::PluginProcessor& processor)
{
    juce::AudioBuffer<float> silence(2, 128);
    juce::MidiBuffer midi;
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(10);

    do
    {
        silence.clear();
        processor.processBlock(silence, midi);
        processor.updateFromEngine();
        std::this_thread::sleep_for(std::chrono::milliseconds(5));
    } while (processor.getEngine().isLoading() && std::chrono::steady_clock::now() < deadline);

    processor.updateFromEngine();
}

int renderEditor(const juce::File& output, float scale, const juce::String& page)
{
    dsg::PluginProcessor processor;
    processor.prepareToPlay(48000.0, 128);

    if (page.startsWith("pedals") || page.startsWith("pre") || page.startsWith("post") || page.startsWith("copycat") || page.startsWith("looper"))
    {
        processor.getRig().loadPreset(dsg::Preset::starterRig(), {});
        processor.getRig().selectScene(2);
    }

#ifdef DSG_NAM_EXAMPLES_DIR
    const juce::File examples(DSG_NAM_EXAMPLES_DIR);
    processor.getEngine().requestLoad(dsg::SlotKind::amp, 0, examples.getChildFile("A2.nam"));
    processor.getEngine().requestLoad(dsg::SlotKind::amp, 1, examples.getChildFile("lstm.nam"));
    processor.getEngine().requestLoad(dsg::SlotKind::amp, 3, juce::File("/no/such/folder/Missing Capture.nam"));

    // Two Copycats with captures in them (the example amp captures stand in for pedals), and a second overdrive.
    if (page.startsWith("copycat"))
    {
        auto layout = processor.getRig().getBoardLayout();
        layout.place(dsg::PedalType::capture, dsg::PedalZone::pre, 0);
        layout.place({ dsg::PedalType::capture, 1 }, dsg::PedalZone::pre, 1);
        layout.place({ dsg::PedalType::overdrive, 1 }, dsg::PedalZone::pre, 4);
        processor.getRig().setBoardLayout(layout);

        for (const char* id : { "cap_on", "od_on_2" })
            processor.getParameters().getParameter(id)->setValueNotifyingHost(1.0f);

        processor.getEngine().requestLoad(dsg::SlotKind::pedal, 0, examples.getChildFile("A2.nam"));
        processor.getEngine().requestLoad(dsg::SlotKind::pedal, 1, examples.getChildFile("lstm.nam"));
    }
#endif

    waitForLoads(processor);

    // The looper first on the post board, playing a two-second loop it has just recorded.
    if (page.startsWith("looper"))
    {
        auto layout = processor.getRig().getBoardLayout();
        layout.place(dsg::PedalType::looper, dsg::PedalZone::post, 0);
        processor.getRig().setBoardLayout(layout);
        processor.prepareToPlay(48000.0, 128); // takes the layout at once

        juce::AudioBuffer<float> audio(2, 128);
        juce::MidiBuffer midi;
        double phase = 0.0;

        const auto play = [&](int blocks)
        {
            for (int block = 0; block < blocks; ++block)
            {
                for (int i = 0; i < 128; ++i)
                {
                    const auto v = (float) (0.2 * std::sin(phase));
                    phase += juce::MathConstants<double>::twoPi * 196.0 / 48000.0;
                    audio.setSample(0, i, v);
                    audio.setSample(1, i, v);
                }

                processor.processBlock(audio, midi);
            }
        };

        processor.looperCommand(dsg::LooperCommand::recordPlayDub);
        play(750); // 2 s
        processor.looperCommand(dsg::LooperCommand::recordPlayDub);
        play(300);
    }

    // The drums page: playing, 1.2 bars in (the playhead and the beat on the screen show).
    if (page.startsWith("drums"))
    {
        // The first recorded kit in DrumKits, if there is one (not made the default for new instances).
        if (const auto kits = dsg::scanDrumKits(dsg::drumKitsFolder()); ! kits.empty())
        {
            processor.setDrumKit(kits.front().folderName, false);

            for (int i = 0; i < 3000 && processor.getDrumKitStatus().loading; ++i)
            {
                juce::Thread::sleep(10);
                processor.updateFromEngine();
            }
        }

        processor.getParameters().getParameter(dsg::params::id::drumsOn)->setValueNotifyingHost(1.0f);
        processor.getParameters().getParameter(dsg::params::id::tempoFollowsHost)->setValueNotifyingHost(0.0f);
        juce::AudioBuffer<float> audio(2, 128);
        juce::MidiBuffer midi;

        for (int block = 0; block < 450; ++block) // 1.2 s: in the third beat at 120 BPM
        {
            audio.clear();
            processor.processBlock(audio, midi);
        }

        processor.updateFromEngine();
    }

    // The FretMap page (milestone 13): fretmap shows a chord; fretmapscales, fretmaparps, fretmapname, fretmappractice and
    // fretmaptuner the other modes (the tuner hears the flat low E below).
    if (page.startsWith("fretmap"))
    {
        const auto name = page.upToFirstOccurrenceOf("-", false, false);
        processor.getFretMap().change([&name](dsg::FretMapState& s)
        {
            s = {};
            s.root = { 9, 5 }; // A
            s.chord = "m7";
            s.scale = "minor_pent";
            s.voicing = 2;
            s.picked = { -1, 0, 2, 0, 1, 0 };
            s.mode = name == "fretmapscales" ? dsg::FretMapMode::scales
                   : name == "fretmaparps" ? dsg::FretMapMode::arpeggios
                   : name == "fretmapname" ? dsg::FretMapMode::nameChord
                   : name == "fretmappractice" ? dsg::FretMapMode::practice
                   : name == "fretmaptuner" ? dsg::FretMapMode::tuner
                                            : dsg::FretMapMode::chords;
            s.positionMode = name == "fretmappractice" ? dsg::fret::PositionMode::threeNotesPerString : dsg::fret::PositionMode::caged;
            s.scale = name == "fretmappractice" ? "minor" : "minor_pent";
            s.boxIndex = 1;

            if (name == "fretmapbass") // a 5-string bass, left-handed, a scale on one string, intervals
            {
                s.mode = dsg::FretMapMode::scales;
                s.instrument = "5-string bass";
                s.tuningId = "bass_5";
                s.tuning = { 23, 28, 33, 38, 43 };
                s.leftHanded = true;
                s.positionMode = dsg::fret::PositionMode::string;
                s.positionString = 1;
                s.intervalLabels = true;
            }
            else if (name == "fretmap9") // a 9-string in drop B, 24 frets, an arpeggio in sharps
            {
                s.mode = dsg::FretMapMode::arpeggios;
                s.instrument = "9-string guitar";
                s.tuningId = "drop_b9";
                s.tuning = { 23, 30, 35, 40, 45, 50, 55, 59, 64 };
                s.frets = 24;
                s.root = { 6, 3 };
                s.accidentals = dsg::fret::Accidentals::sharps;
                s.chord = "madd9";
                s.positionMode = dsg::fret::PositionMode::neck;
            }
        }, false);
    }

    // The tuner pages: play a slightly flat low E (82.0 Hz) so the tuner has a note to show.
    if (page.startsWith("tuner") || page.startsWith("fretmaptuner"))
    {
        if (page.startsWith("tuner") && ! page.startsWith("tunerlcd"))
            processor.getParameters().getParameter(dsg::params::id::tunerOn)->setValueNotifyingHost(1.0f);

        juce::AudioBuffer<float> tone(2, 128);
        juce::MidiBuffer midi;
        double phase = 0.0;

        for (int block = 0; block < 200; ++block)
        {
            for (int i = 0; i < 128; ++i)
            {
                const auto v = (float) (0.3 * std::sin(phase));
                phase += juce::MathConstants<double>::twoPi * 82.0 / 48000.0;
                tone.setSample(0, i, v);
                tone.setSample(1, i, v);
            }

            processor.processBlock(tone, midi);
        }

        processor.updateFromEngine();
    }

    std::unique_ptr<juce::AudioProcessorEditor> editor(processor.createEditorAndMakeActive());

    if (auto* ours = dynamic_cast<dsg::PluginEditor*>(editor.get()))
    {
        using Page = dsg::PluginEditor::Page;
        using Section = dsg::ChainStrip::Section;
        const auto name = page.upToFirstOccurrenceOf("-", false, false);

        if (page.endsWith("-light"))
            ours->setTheme("Light");
        else
            ours->setTheme("Dark");

        if (name == "presets") ours->showPage(Page::presets);
        else if (name == "tone3000") ours->showPage(Page::tone3000);
        else if (name == "settings") ours->showPage(Page::settings);
        else if (name == "drums") ours->showPage(Page::drums);
        else if (name.startsWith("fretmap")) ours->showPage(Page::fretMap);
        else
        {
            ours->showPage(Page::rig);
            ours->showRigSection(name == "pre" || name == "pedals" || name == "copycat" ? Section::pre : name == "post" || name == "looper" ? Section::post : name == "cab" ? Section::cab : Section::amp);
        }

        // Let the editor read the parameters, as its timer would.
        for (int i = 0; i < 3; ++i)
            ours->refreshNow();

        // Practice: the click running for a moment, so the walk has lit a note.
        if (name == "fretmappractice")
        {
            processor.getParameters().getParameter(dsg::params::id::tempoFollowsHost)->setValueNotifyingHost(0.0f);
            processor.getParameters().getParameter(dsg::params::id::metronomeOn)->setValueNotifyingHost(1.0f);
            juce::AudioBuffer<float> audio(2, 128);
            juce::MidiBuffer midi;

            for (int block = 0; block < 1900; ++block) // about 5 s at 120 BPM: the 11th beat
            {
                audio.clear();
                processor.processBlock(audio, midi);
            }

            ours->refreshNow();
        }
    }

    const auto image = editor->createComponentSnapshot(editor->getLocalBounds(), true, scale);

    if (! writePng(image, output))
    {
        std::cerr << "Could not write " << output.getFullPathName() << std::endl;
        return 1;
    }

    std::cout << "Wrote " << output.getFullPathName() << " (" << image.getWidth() << "x" << image.getHeight() << ")" << std::endl;
    return 0;
}

int renderDesignSheets(const juce::File& folder, float scale)
{
    for (const auto& theme : { dsg::ui::Theme::dark(), dsg::ui::Theme::light() })
    {
        dsg::ui::DesignSheet sheet(theme);
        const auto image = sheet.createComponentSnapshot(sheet.getLocalBounds(), true, scale);
        const auto file = folder.getChildFile("design-sheet-" + theme.name.toLowerCase() + ".png");

        if (! writePng(image, file))
        {
            std::cerr << "Could not write " << file.getFullPathName() << std::endl;
            return 1;
        }

        std::cout << "Wrote " << file.getFullPathName() << std::endl;
    }

    return 0;
}

int renderFontSheet(const juce::File& folder, const juce::File& output)
{
    std::vector<FontSheet::Family> families;

    for (const auto& [file, name] : { std::pair { "Barlow", "Barlow" }, std::pair { "Inter", "Inter" }, std::pair { "SpaceGrotesk", "Space Grotesk" } })
    {
        FontSheet::Family f;
        f.name = name;
        f.licence = "SIL OFL 1.1";
        f.regular = FontSheet::load(folder.getChildFile(juce::String(file) + "-Regular.ttf"));
        f.medium = FontSheet::load(folder.getChildFile(juce::String(file) + "-Medium.ttf"));
        f.semibold = FontSheet::load(folder.getChildFile(juce::String(file) + "-SemiBold.ttf"));
        f.bold = FontSheet::load(folder.getChildFile(juce::String(file) + "-Bold.ttf"));

        if (f.regular == nullptr || f.medium == nullptr || f.semibold == nullptr || f.bold == nullptr)
        {
            std::cerr << "Missing a weight of " << name << " in " << folder.getFullPathName() << std::endl;
            return 1;
        }

        families.push_back(f);
    }

    for (const auto& theme : { dsg::ui::Theme::dark(), dsg::ui::Theme::light() })
    {
        FontSheet sheet(families, theme);
        const auto image = sheet.createComponentSnapshot(sheet.getLocalBounds(), true, 1.0f);
        const auto file = output.getSiblingFile(output.getFileNameWithoutExtension() + "-" + theme.name.toLowerCase() + ".png");

        if (! writePng(image, file))
            return 1;

        std::cout << "Wrote " << file.getFullPathName() << std::endl;
    }

    return 0;
}

} // namespace

int main(int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI juceInit;

    const juce::StringArray args(argv + 1, argc - 1);

    // editor | amp | cab | pre | post | pedals | presets | tone3000 | settings | tuner | tunerlcd | copycat | looper | drums | fretmap (and
    // fretmapscales, fretmaparps, fretmapname, fretmappractice, fretmaptuner), each with an optional "-light".
    if (args.size() >= 2 && juce::StringArray { "editor", "amp", "cab", "pre", "post", "pedals", "presets", "tone3000", "settings", "tuner", "tunerlcd", "copycat", "looper", "drums", "fretmap", "fretmapscales",
                                                     "fretmaparps", "fretmapname", "fretmappractice", "fretmaptuner", "fretmapbass", "fretmap9" }
                                .contains(args[0].upToFirstOccurrenceOf("-", false, false)))
        return renderEditor(juce::File::getCurrentWorkingDirectory().getChildFile(args[1]),
                            args.size() >= 3 ? args[2].getFloatValue() : 1.0f, args[0]);

    if (args.size() >= 2 && args[0] == "design")
        return renderDesignSheets(juce::File::getCurrentWorkingDirectory().getChildFile(args[1]),
                                  args.size() >= 3 ? args[2].getFloatValue() : 1.0f);

    if (args.size() >= 2 && args[0] == "pedalart")
    {
        for (const auto& theme : { dsg::ui::Theme::dark(), dsg::ui::Theme::light() })
        {
            PedalSheet sheet(theme);
            const auto image = sheet.createComponentSnapshot(sheet.getLocalBounds(), true, args.size() >= 3 ? args[2].getFloatValue() : 1.0f);
            const auto folder = juce::File::getCurrentWorkingDirectory().getChildFile(args[1]);
            const auto file = folder.getChildFile("design-sheet-3-pedals-" + theme.name.toLowerCase() + ".png");

            if (! writePng(image, file))
                return 1;

            std::cout << "Wrote " << file.getFullPathName() << std::endl;
        }

        return 0;
    }

    if (args.size() >= 2 && args[0] == "ampart")
    {
        for (const auto& theme : { dsg::ui::Theme::dark(), dsg::ui::Theme::light() })
        {
            AmpSheet sheet(theme);
            const auto image = sheet.createComponentSnapshot(sheet.getLocalBounds(), true, args.size() >= 3 ? args[2].getFloatValue() : 1.0f);
            const auto file = juce::File::getCurrentWorkingDirectory().getChildFile(args[1]).getChildFile("design-sheet-4-amp-" + theme.name.toLowerCase() + ".png");

            if (! writePng(image, file))
                return 1;

            std::cout << "Wrote " << file.getFullPathName() << std::endl;
        }

        return 0;
    }

    if (args.size() >= 3 && args[0] == "fonts")
        return renderFontSheet(juce::File::getCurrentWorkingDirectory().getChildFile(args[1]),
                               juce::File::getCurrentWorkingDirectory().getChildFile(args[2]));

    std::cerr << "Usage: dsg_snapshot fonts <folder-of-ttf> <output.png> |  editor|pedals|tone3000 <output.png> [scale] | design <folder> [scale]" << std::endl;
    return 2;
}
