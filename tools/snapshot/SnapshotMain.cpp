// Renders the plugin's interface (and, later, design sheets) to PNG files
// without opening a window, so the work can be reviewed as images.
//
//   dsg_snapshot editor <output.png> [scale]
//       The editor with the NAM example captures loaded in amp slots A and B.
//
//   dsg_snapshot design <output-folder> [scale]
//       design-sheet-dark.png and design-sheet-light.png.

#include "plugin/PluginProcessor.h"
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

int renderEditor(const juce::File& output, float scale)
{
    dsg::PluginProcessor processor;
    processor.prepareToPlay(48000.0, 128);

#ifdef DSG_NAM_EXAMPLES_DIR
    const juce::File examples(DSG_NAM_EXAMPLES_DIR);
    processor.getEngine().requestLoad(dsg::SlotKind::amp, 0, examples.getChildFile("A2.nam"));
    processor.getEngine().requestLoad(dsg::SlotKind::amp, 1, examples.getChildFile("lstm.nam"));
    processor.getEngine().requestLoad(dsg::SlotKind::amp, 3, juce::File("/no/such/folder/Missing Capture.nam"));
#endif

    waitForLoads(processor);

    std::unique_ptr<juce::AudioProcessorEditor> editor(processor.createEditorAndMakeActive());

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

} // namespace

int main(int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI juceInit;

    const juce::StringArray args(argv + 1, argc - 1);

    if (args.size() >= 2 && args[0] == "editor")
        return renderEditor(juce::File::getCurrentWorkingDirectory().getChildFile(args[1]),
                            args.size() >= 3 ? args[2].getFloatValue() : 1.0f);

    if (args.size() >= 2 && args[0] == "design")
        return renderDesignSheets(juce::File::getCurrentWorkingDirectory().getChildFile(args[1]),
                                  args.size() >= 3 ? args[2].getFloatValue() : 1.0f);

    std::cerr << "Usage: dsg_snapshot editor <output.png> [scale] | design <folder> [scale]" << std::endl;
    return 2;
}
