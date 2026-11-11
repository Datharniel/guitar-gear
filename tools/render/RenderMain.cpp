// Offline render: a clean guitar recording through pedals, an amp capture and a
// cab IR, written to a stereo WAV file, with the levels printed so they can be
// checked without listening.
//
//   dsg_render --in clean.wav --out result.wav [--amp capture.nam] [--cab ir.wav]
//              [--gain dB] [--level dB] [--gate dB] [--rate 48000]
//              [--pedal overdrive] [--set od_drive=6] [--tail seconds] [--loop times]
//
// --cab simple uses a rough speaker-like IR built from filters (for quick
// checks when no real IR is at hand; it is not a real cab). --loop repeats a
// short input.
//
// --pedal switches a pedal on (its preset-file key: compressor, boost, overdrive,
// distortion, fuzz, wah, gate, chorus, phaser, flanger, tremolo, vibrato,
// digitalDelay, tapeDelay, reverb, graphicEq, volume); --set changes any pedal
// control by parameter ID. Both can repeat. Pedals sit in their default places.
//
// --preset file.dsgpreset [--scene N] plays the input through a whole preset
// (scene N, 1-8, default 1) with the plugin itself, as REAPER would; the other
// options except --gain, --tail and --loop are ignored then. --gain sets the
// input level. Set DSG_SUPPORT_FOLDER to a scratch folder to keep the user's
// settings untouched.

#include "engine/Engine.h"
#include "dsp/Biquad.h"
#include "engine/PedalCatalog.h"
#include "plugin/PluginProcessor.h"
#include "plugin/Rig.h"

#include <juce_audio_formats/juce_audio_formats.h>
#include <juce_gui_basics/juce_gui_basics.h>

#include <chrono>
#include <iostream>
#include <thread>

namespace
{

struct Options
{
    juce::File input, output, amp, cab, preset;
    int scene = 1;
    float gainDb = 0.0f, levelDb = 0.0f;
    std::optional<float> gateDb;
    double rate = 0.0; // 0 = the input file's rate
    std::vector<std::pair<juce::String, float>> pedalValues;
    double tailSeconds = -1.0; // -1 = 3 s when a delay or the reverb is on, otherwise none
    int loops = 1;
    bool simpleCab = false;
};

/** A rough 4x12-like response from filters: not a real cab, only for quick renders. */
bool writeSimpleCab(const juce::File& file, double rate)
{
    juce::AudioBuffer<float> ir(1, 4096);
    ir.clear();
    ir.setSample(0, 0, 1.0f);
    float* x = ir.getWritePointer(0);

    for (const auto& k : { dsg::Biquad::highPass(rate, 85.0, 0.8), dsg::Biquad::peak(rate, 110.0, 1.2, 4.0),
                           dsg::Biquad::peak(rate, 2400.0, 1.0, 4.0), dsg::Biquad::peak(rate, 600.0, 0.8, -3.0),
                           dsg::Biquad::lowPass(rate, 5000.0, 0.9), dsg::Biquad::lowPass(rate, 6500.0, 0.7) })
    {
        dsg::Biquad filter;
        filter.setCoefficients(k);
        filter.process(x, ir.getNumSamples());
    }

    juce::WavAudioFormat wav;
    std::unique_ptr<juce::OutputStream> stream(file.createOutputStream());
    auto writer = stream != nullptr ? wav.createWriterFor(stream, juce::AudioFormatWriterOptions {}.withSampleRate(rate).withNumChannels(1).withBitsPerSample(24))
                                    : nullptr;
    return writer != nullptr && writer->writeFromAudioSampleBuffer(ir, 0, ir.getNumSamples());
}

std::optional<Options> parse(const juce::StringArray& args)
{
    Options o;
    const auto cwd = juce::File::getCurrentWorkingDirectory();

    for (int i = 0; i + 1 < args.size(); i += 2)
    {
        const auto& key = args[i];
        const auto& value = args[i + 1];

        if (key == "--in") o.input = cwd.getChildFile(value);
        else if (key == "--out") o.output = cwd.getChildFile(value);
        else if (key == "--amp") o.amp = cwd.getChildFile(value);
        else if (key == "--cab" && value == "simple") o.simpleCab = true;
        else if (key == "--cab") o.cab = cwd.getChildFile(value);
        else if (key == "--preset") o.preset = cwd.getChildFile(value);
        else if (key == "--scene") o.scene = juce::jlimit(1, 8, value.getIntValue());
        else if (key == "--loop") o.loops = juce::jlimit(1, 100, value.getIntValue());
        else if (key == "--gain") o.gainDb = value.getFloatValue();
        else if (key == "--level") o.levelDb = value.getFloatValue();
        else if (key == "--gate") o.gateDb = value.getFloatValue();
        else if (key == "--rate") o.rate = value.getDoubleValue();
        else if (key == "--tail") o.tailSeconds = value.getDoubleValue();
        else if (key == "--pedal")
        {
            const auto unit = dsg::pedalUnitFromKey(value); // "overdrive", or a copy: "overdrive_2"

            if (! unit)
            {
                std::cerr << "Unknown pedal: " << value << std::endl;
                return std::nullopt;
            }

            o.pedalValues.emplace_back(dsg::unitInfo(*unit).onId, 1.0f);
        }
        else if (key == "--set" && value.contains("="))
            o.pedalValues.emplace_back(value.upToFirstOccurrenceOf("=", false, false), value.fromFirstOccurrenceOf("=", false, false).getFloatValue());
        else return std::nullopt;
    }

    if (o.input == juce::File() || o.output == juce::File())
        return std::nullopt;

    return o;
}

bool waitForSlot(dsg::Engine& engine, dsg::SlotKind kind)
{
    std::vector<float> silence(128);
    const dsg::Engine::Settings settings;

    for (int i = 0; i < 4000 && engine.getSlotStatus(kind, 0).state == dsg::Engine::SlotStatus::State::loading; ++i)
    {
        std::fill(silence.begin(), silence.end(), 0.0f);
        engine.process(silence.data(), 128, settings);
        engine.update();
        std::this_thread::sleep_for(std::chrono::milliseconds(2));
    }

    const auto status = engine.getSlotStatus(kind, 0);

    if (status.state != dsg::Engine::SlotStatus::State::loaded)
    {
        std::cerr << "Could not load " << status.pendingFile.getFullPathName() << ": " << status.error << std::endl;
        return false;
    }

    std::cout << (kind == dsg::SlotKind::amp ? "Amp: " : "Cab: ") << status.file.getFileName() << " (" << status.detail << ")" << std::endl;
    return true;
}

void printLevels(const char* label, const juce::AudioBuffer<float>& buffer)
{
    const float peak = buffer.getMagnitude(0, buffer.getNumSamples());
    const float rms = buffer.getRMSLevel(0, 0, buffer.getNumSamples());
    std::cout << label << ": peak " << juce::Decibels::gainToDecibels(peak, -200.0f) << " dBFS, RMS "
              << juce::Decibels::gainToDecibels(rms, -200.0f) << " dBFS" << std::endl;
}

bool writeOutput(const juce::File& output, const juce::AudioBuffer<float>& audio, double rate)
{
    output.deleteFile();
    juce::WavAudioFormat wav;
    std::unique_ptr<juce::OutputStream> stream(output.createOutputStream());
    auto writer = stream != nullptr ? wav.createWriterFor(stream, juce::AudioFormatWriterOptions {}
                                                                      .withSampleRate(rate)
                                                                      .withNumChannels(2)
                                                                      .withBitsPerSample(24))
                                    : nullptr;

    if (writer == nullptr || ! writer->writeFromAudioSampleBuffer(audio, 0, audio.getNumSamples()))
    {
        std::cerr << "Could not write " << output.getFullPathName() << std::endl;
        return false;
    }

    std::cout << "Wrote " << output.getFullPathName() << std::endl;
    return true;
}

/** The input through a whole preset and scene, with the plugin itself. */
int renderPreset(const Options& options, juce::AudioBuffer<float>& audio, double rate)
{
    constexpr int block = 128;
    dsg::PluginProcessor processor;
    processor.prepareToPlay(rate, block);

    juce::String error;

    if (! processor.getRig().loadPresetFile(options.preset, error))
    {
        std::cerr << "Could not load the preset: " << error << std::endl;
        return 1;
    }

    if (error.isNotEmpty())
        std::cout << "Preset warnings: " << error << std::endl;

    processor.getRig().selectScene(options.scene - 1);

    // Let the slots load and the scene reach the parameters, as the plugin's timer would.
    juce::AudioBuffer<float> silence(2, block);
    juce::MidiBuffer midi;
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(20);

    for (int i = 0; i < 400 || (processor.getEngine().isLoading() && std::chrono::steady_clock::now() < deadline); ++i)
    {
        silence.clear();
        processor.processBlock(silence, midi);
        processor.updateFromEngine();

        if (processor.getEngine().isLoading())
            std::this_thread::sleep_for(std::chrono::milliseconds(2));
    }

    for (const auto kind : { dsg::SlotKind::amp, dsg::SlotKind::cab })
        for (int slot = 0; slot < dsg::Engine::numSlots; ++slot)
        {
            const auto status = processor.getEngine().getSlotStatus(kind, slot);

            if (status.state == dsg::Engine::SlotStatus::State::failed)
                std::cerr << (kind == dsg::SlotKind::amp ? "Amp" : "Cab") << " slot " << slot + 1 << " failed: " << status.error << std::endl;
        }

    const auto& scene = processor.getRig().getPreset().scenes[(size_t) (options.scene - 1)];
    std::cout << "Preset: " << processor.getRig().getPreset().name << ", scene " << options.scene << " (" << scene.name << ")" << std::endl;

    juce::AudioBuffer<float> chunk(2, block);
    const auto started = std::chrono::steady_clock::now();

    for (int offset = 0; offset < audio.getNumSamples(); offset += block)
    {
        const int n = std::min(block, audio.getNumSamples() - offset);
        chunk.setSize(2, n, false, false, true);
        chunk.copyFrom(0, 0, audio, 0, offset, n);
        chunk.copyFrom(1, 0, audio, 0, offset, n);
        processor.processBlock(chunk, midi);
        audio.copyFrom(0, offset, chunk, 0, 0, n);
        audio.copyFrom(1, offset, chunk, 1, 0, n);

        if ((offset / block) % 20 == 0)
            processor.updateFromEngine();
    }

    const double seconds = std::chrono::duration<double>(std::chrono::steady_clock::now() - started).count();
    printLevels("Output", audio);
    std::cout << "Rendered " << audio.getNumSamples() / rate << " s of audio in " << seconds << " s ("
              << 100.0 * seconds * rate / audio.getNumSamples() << "% of real time)." << std::endl;
    return writeOutput(options.output, audio, rate) ? 0 : 1;
}

} // namespace

int main(int argc, char** argv)
{
    const juce::ScopedJuceInitialiser_GUI juceInit; // the plugin (for --preset) needs the message manager
    const auto options = parse(juce::StringArray(argv + 1, argc - 1));

    if (! options)
    {
        std::cerr << "Usage: dsg_render --in clean.wav --out result.wav [--amp capture.nam] [--cab ir.wav]\n"
                     "                  [--gain dB] [--level dB] [--gate thresholdDb] [--rate 48000]\n"
                     "                  [--pedal overdrive] [--set od_drive=6] [--tail seconds] [--loop times]\n"
                     "       dsg_render --in clean.wav --out result.wav --preset file.dsgpreset [--scene 1-8] [--gain dB]" << std::endl;
        return 2;
    }

    juce::AudioFormatManager formats;
    formats.registerBasicFormats();
    std::unique_ptr<juce::AudioFormatReader> reader(formats.createReaderFor(options->input));

    if (reader == nullptr)
    {
        std::cerr << "Could not read " << options->input.getFullPathName() << std::endl;
        return 1;
    }

    const double rate = options->rate > 0.0 ? options->rate : reader->sampleRate;

    if (std::abs(rate - reader->sampleRate) > 0.5)
    {
        std::cerr << "The input is " << reader->sampleRate << " Hz; resample it first or omit --rate." << std::endl;
        return 1;
    }

    dsg::Engine::Settings settings;
    bool trails = false;

    for (const auto& [id, value] : options->pedalValues)
    {
        if (! settings.pedals.set(id, value))
        {
            std::cerr << "Unknown pedal control: " << id << std::endl;
            return 2;
        }
    }

    for (int copy = 0; copy < dsg::maxPedalCopies; ++copy)
        for (auto type : { dsg::PedalType::digitalDelay, dsg::PedalType::tapeDelay, dsg::PedalType::reverb })
            trails = trails || settings.pedals.on[(size_t) dsg::PedalUnit(type, copy).index()];

    const double tail = options->tailSeconds >= 0.0 ? options->tailSeconds : (trails || options->preset != juce::File() ? 3.0 : 0.0);
    const int fileLength = (int) reader->lengthInSamples;
    const int inputLength = fileLength * options->loops;
    juce::AudioBuffer<float> audio(2, inputLength + (int) (tail * rate));
    audio.clear();
    reader->read(&audio, 0, fileLength, 0, true, false);
    audio.clear(1, 0, audio.getNumSamples());

    for (int loop = 1; loop < options->loops; ++loop)
        audio.copyFrom(0, loop * fileLength, audio, 0, 0, fileLength);
    printLevels("Input ", audio);

    if (options->preset != juce::File())
    {
        audio.applyGain(0, 0, audio.getNumSamples(), juce::Decibels::decibelsToGain(options->gainDb));
        return renderPreset(*options, audio, rate);
    }

    constexpr int block = 128;
    dsg::Engine engine;
    engine.prepare(rate, block);

    // Every pedal in its default place; a copy switched on goes right after its original's zone.
    auto layout = dsg::BoardLayout::allPedals();
    dsg::PedalMask used; // pedals switched on count their latency, as in the plugin

    for (int u = 0; u < dsg::numPedalUnits; ++u)
    {
        const auto unit = dsg::PedalUnit::fromIndex(u);

        if (! settings.pedals.on[(size_t) u])
            continue;

        used.set((size_t) u);

        if (unit.copy > 0)
            layout.place(unit, layout.zoneOf(unit.type).value_or(dsg::describe(unit.type).defaultZone), dsg::numPedalUnits);
    }

    engine.setBoardLayout(layout);
    engine.setLatencyCompensated(used);
    engine.prepare(rate, block);

    if (options->amp != juce::File())
    {
        engine.requestLoad(dsg::SlotKind::amp, 0, options->amp);

        if (! waitForSlot(engine, dsg::SlotKind::amp))
            return 1;
    }

    const juce::TemporaryFile simpleCab(".wav");

    if (options->simpleCab && ! writeSimpleCab(simpleCab.getFile(), rate))
        return 1;

    if (options->cab != juce::File() || options->simpleCab)
    {
        engine.requestLoad(dsg::SlotKind::cab, 0, options->simpleCab ? simpleCab.getFile() : options->cab);

        if (! waitForSlot(engine, dsg::SlotKind::cab))
            return 1;
    }

    settings.amp.gainDb = options->gainDb;
    settings.amp.levelDb = options->levelDb;

    if (options->gateDb)
    {
        settings.gate.enabled = true;
        settings.gate.thresholdDb = *options->gateDb;
    }
    else
    {
        settings.gate.enabled = false;
    }

    float* left = audio.getWritePointer(0);
    float* right = audio.getWritePointer(1);
    const int total = audio.getNumSamples();
    const auto started = std::chrono::steady_clock::now();

    for (int offset = 0; offset < total; offset += block)
        engine.process(left + offset, right + offset, std::min(block, total - offset), settings);

    const double seconds = std::chrono::duration<double>(std::chrono::steady_clock::now() - started).count();
    printLevels("Output", audio);
    std::cout << "Latency: " << engine.getLatencySamples() << " samples. Rendered " << (double) total / rate
              << " s of audio in " << seconds << " s." << std::endl;

    return writeOutput(options->output, audio, rate) ? 0 : 1;
}
