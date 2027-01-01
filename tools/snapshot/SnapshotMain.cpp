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
//   dsg_snapshot amp-drawer|cab-drawer <output.png>
//       The amp or cab page with its slot drawer open (add "-light" after it for the light theme).
//
//   dsg_snapshot amp|cab <output.png> <scale> <look>
//       The amp or the cab drawn as a look: "head", "combo 2x12", "combo 1x10"...; "4x12", "2x12", "1x10"...
//
//   dsg_snapshot design <output-folder> [scale]
//       design-sheet-dark.png and design-sheet-light.png.

#include "plugin/Parameters.h"
#include "engine/DrumKitLibrary.h"
#include "plugin/PluginEditor.h"
#include "plugin/PluginProcessor.h"
#include "plugin/Rig.h"
#include "plugin/RigPage.h"
#include "plugin/RigPanels.h"
#include "AmpSheet.h"
#include "AppIcon.h"
#include "FontSheet.h"
#include "PedalSheet.h"
#include "ui/DesignSheet.h"
#include "ui/PedalArt.h"
#include "ui/PedalLooks.h"

#include <juce_audio_formats/juce_audio_formats.h>
#include <juce_gui_basics/juce_gui_basics.h>

#include <chrono>
#include <cstdlib>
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

int renderEditor(const juce::File& output, float scale, const juce::String& page, const juce::String& lookText = {})
{
    dsg::PluginProcessor processor;
    processor.prepareToPlay(48000.0, 128);

    if (page.startsWith("pedals") || page.startsWith("pre") || page.startsWith("post") || page.startsWith("copycat") || page.startsWith("looper")
        || page.startsWith("newpedals"))
    {
        processor.getRig().loadPreset(dsg::Preset::starterRig(), {});
        processor.getRig().selectScene(2);
    }

    // January 2027's pedals, and Hush with its new knobs, switched on.
    if (page.startsWith("pre2027") || page.startsWith("post2027"))
    {
        dsg::BoardLayout layout;
        layout.place(dsg::PedalType::dropTune, dsg::PedalZone::pre, 0);
        layout.place(dsg::PedalType::gate, dsg::PedalZone::pre, 1);
        layout.place(dsg::PedalType::overdrive, dsg::PedalZone::pre, 2);
        layout.place(dsg::PedalType::doubler, dsg::PedalZone::post, 0);
        layout.place(dsg::PedalType::reverb, dsg::PedalZone::post, 1);
        processor.getRig().setBoardLayout(layout);

        for (const char* id : { "slink_on", "xgate_on", "shadow_on" })
            processor.getParameters().getParameter(id)->setValueNotifyingHost(1.0f);
    }

    // The milestone 14 pedals before the amp, switched on (Old Tom goes after the cab).
    if (page.startsWith("newpedals"))
    {
        dsg::BoardLayout layout;
        int position = 0;

        for (auto type : { dsg::PedalType::attackDecay, dsg::PedalType::envelopeFilter, dsg::PedalType::optoFilter, dsg::PedalType::transparentDrive })
            layout.place(type, dsg::PedalZone::pre, position++);

        layout.place(dsg::PedalType::analogDelay, dsg::PedalZone::post, 0);
        processor.getRig().setBoardLayout(layout);

        for (const char* id : { "stalk_on", "snarl_on", "meow_on", "sphinx_on", "oldtom_on" })
            processor.getParameters().getParameter(id)->setValueNotifyingHost(1.0f);
    }

#ifdef DSG_NAM_EXAMPLES_DIR
    const juce::File examples(DSG_NAM_EXAMPLES_DIR);

    // DSG_SNAPSHOT_STARTER=1 keeps the Starter Rig's own amps (screenshots for the README); otherwise the
    // example captures and a missing file show every kind of slot screen.
    if (std::getenv("DSG_SNAPSHOT_STARTER") == nullptr)
    {
        processor.getEngine().requestLoad(dsg::SlotKind::amp, 0, examples.getChildFile("A2.nam"));
        processor.getEngine().requestLoad(dsg::SlotKind::amp, 1, examples.getChildFile("lstm.nam"));
        processor.getEngine().requestLoad(dsg::SlotKind::amp, 3, juce::File("/no/such/folder/Missing Capture.nam"));
    }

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

    // A look for the amp or the cab ("combo 2x12", "head"; "2x12", "1x10"...): the cab gets a small
    // impulse response to carry it (a look belongs to the file in the slot).
    const bool cabPage = page.startsWith("cab");

    if (lookText.isNotEmpty() && cabPage)
    {
        const auto file = juce::File::getSpecialLocation(juce::File::tempDirectory).getChildFile("dsg-snapshot-ir.wav");
        file.deleteFile();
        juce::AudioBuffer<float> impulse(1, 2048);
        impulse.clear();
        juce::Random random(3);

        for (int i = 0; i < impulse.getNumSamples(); ++i)
            impulse.setSample(0, i, (i == 0 ? 0.8f : 0.2f * (random.nextFloat() - 0.5f)) * std::exp(-(float) i / 300.0f));

        juce::WavAudioFormat wav;

        {
            std::unique_ptr<juce::OutputStream> stream(file.createOutputStream());

            if (auto writer = stream != nullptr ? wav.createWriterFor(stream, juce::AudioFormatWriterOptions {}.withSampleRate(48000.0).withNumChannels(1).withBitsPerSample(24)) : nullptr)
                writer->writeFromAudioSampleBuffer(impulse, 0, impulse.getNumSamples());
        }

        processor.getEngine().requestLoad(dsg::SlotKind::cab, 0, file);
    }

    waitForLoads(processor);

    if (lookText.isNotEmpty())
    {
        const auto kind = cabPage ? dsg::SlotKind::cab : dsg::SlotKind::amp;

        if (const auto look = dsg::gearLookFromText(lookText, kind))
            processor.getRig().setSlotLook(kind, 0, look);
        else
            std::cerr << "Unknown look: " << lookText << std::endl;
    }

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
    // the other modes.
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
                                            : dsg::FretMapMode::chords;
            s.positionMode = name == "fretmappractice" ? dsg::fret::PositionMode::threeNotesPerString : dsg::fret::PositionMode::caged;
            s.scale = name == "fretmappractice" ? "minor" : "minor_pent";
            s.boxIndex = 1;

            if (name == "fretmap13") // the biggest chord: six notes
                s.chord = "13";
            else if (name == "fretmapmajor") // a 7-note scale, which most chords fit
            {
                s.mode = dsg::FretMapMode::scales;
                s.scale = "major";
            }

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
    if (page.startsWith("tuner"))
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

    // "amp-drawer", "cab-drawer": with the slot drawer open.
    dsg::setSlotDrawerOpen(dsg::SlotKind::amp, page.contains("-drawer"));
    dsg::setSlotDrawerOpen(dsg::SlotKind::cab, page.contains("-drawer"));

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
            ours->showRigSection(name == "pre" || name == "pedals" || name == "copycat" || name == "newpedals" || name == "pre2027" ? Section::pre : name == "post" || name == "post2027" || name == "looper" ? Section::post : name == "cab" ? Section::cab : Section::amp);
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
    // fretmapscales, fretmaparps, fretmapname, fretmappractice), each with an optional "-light".
    if (args.size() >= 2 && juce::StringArray { "editor", "amp", "cab", "pre", "post", "pedals", "presets", "tone3000", "settings", "tuner", "tunerlcd", "copycat", "looper", "drums", "fretmap", "fretmapscales",
                                                     "fretmaparps", "fretmapname", "fretmappractice", "fretmapbass", "fretmap9", "fretmap13", "fretmapmajor", "newpedals", "pre2027", "post2027" }
                                .contains(args[0].upToFirstOccurrenceOf("-", false, false)))
        return renderEditor(juce::File::getCurrentWorkingDirectory().getChildFile(args[1]),
                            args.size() >= 3 ? args[2].getFloatValue() : 1.0f, args[0], args.size() >= 4 ? args[3] : juce::String());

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

    // The app's icon, 1024 pixels: assets/icon/DarkProwler-1024.png.
    if (args.size() >= 2 && args[0] == "appicon")
    {
        AppIcon icon;
        const auto image = icon.createComponentSnapshot(icon.getLocalBounds(), true, 1.0f);
        return writePng(image, juce::File::getCurrentWorkingDirectory().getChildFile(args[1])) ? 0 : 1;
    }

    // Every pedal alone, switched on, on a transparent background: <folder>/<key>.png (for documents).
    if (args.size() >= 2 && args[0] == "pedalimages")
    {
        struct OnePedal final : public juce::Component
        {
            explicit OnePedal(dsg::PedalType t) : type(t) { setSize(juce::roundToInt(330.0f * 0.62f * dsg::ui::widthFactor(t)), 330); }
            void paint(juce::Graphics& g) override { dsg::ui::drawPedal(g, getLocalBounds().toFloat().reduced(6.0f), dsg::ui::lookFor(type, nullptr, true)); }
            dsg::PedalType type;
        };

        const auto folder = juce::File::getCurrentWorkingDirectory().getChildFile(args[1]);
        folder.createDirectory();

        for (int t = 0; t < dsg::numPedalTypes; ++t)
        {
            OnePedal pedal((dsg::PedalType) t);
            const auto image = pedal.createComponentSnapshot(pedal.getLocalBounds(), true, args.size() >= 3 ? args[2].getFloatValue() : 2.0f);

            if (! writePng(image, folder.getChildFile(juce::String(dsg::describe((dsg::PedalType) t).key) + ".png")))
                return 1;
        }

        std::cout << "Wrote " << dsg::numPedalTypes << " pedals into " << folder.getFullPathName() << std::endl;
        return 0;
    }

    // The expression pedal's calibration panel, half way through (heel set at 9, the pedal now at 4).
    if (args.size() >= 2 && args[0] == "calibration")
    {
        dsg::PluginProcessor processor;
        dsg::MidiMapping pedal { { dsg::MidiSource::Type::controlChange, 0, 0 }, { dsg::MidiTarget::Kind::expression, 0, {} } };
        pedal.heelValue = 9;
        pedal.toeValue = 4;
        auto panel = dsg::createPedalCalibration(processor, pedal);
        const auto image = panel->createComponentSnapshot(panel->getLocalBounds(), true, args.size() >= 3 ? args[2].getFloatValue() : 1.0f);
        const auto file = juce::File::getCurrentWorkingDirectory().getChildFile(args[1]);
        return writePng(image, file) ? 0 : 1;
    }

    if (args.size() >= 3 && args[0] == "fonts")
        return renderFontSheet(juce::File::getCurrentWorkingDirectory().getChildFile(args[1]),
                               juce::File::getCurrentWorkingDirectory().getChildFile(args[2]));

    std::cerr << "Usage: dsg_snapshot fonts <folder-of-ttf> <output.png> |  editor|pedals|tone3000 <output.png> [scale] | design <folder> [scale]" << std::endl;
    return 2;
}
