// Offline render: a clean guitar recording through an amp capture and a cab IR,
// written to a WAV file, with the levels printed so they can be checked without
// listening.
//
//   dsg_render --in clean.wav --out result.wav [--amp capture.nam] [--cab ir.wav]
//              [--gain dB] [--level dB] [--gate dB] [--rate 48000]

#include "engine/Engine.h"

#include <juce_audio_formats/juce_audio_formats.h>

#include <chrono>
#include <iostream>
#include <thread>

namespace
{

struct Options
{
    juce::File input, output, amp, cab;
    float gainDb = 0.0f, levelDb = 0.0f;
    std::optional<float> gateDb;
    double rate = 0.0; // 0 = the input file's rate
};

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
        else if (key == "--cab") o.cab = cwd.getChildFile(value);
        else if (key == "--gain") o.gainDb = value.getFloatValue();
        else if (key == "--level") o.levelDb = value.getFloatValue();
        else if (key == "--gate") o.gateDb = value.getFloatValue();
        else if (key == "--rate") o.rate = value.getDoubleValue();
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
    const float peak = buffer.getMagnitude(0, 0, buffer.getNumSamples());
    const float rms = buffer.getRMSLevel(0, 0, buffer.getNumSamples());
    std::cout << label << ": peak " << juce::Decibels::gainToDecibels(peak, -200.0f) << " dBFS, RMS "
              << juce::Decibels::gainToDecibels(rms, -200.0f) << " dBFS" << std::endl;
}

} // namespace

int main(int argc, char** argv)
{
    const auto options = parse(juce::StringArray(argv + 1, argc - 1));

    if (! options)
    {
        std::cerr << "Usage: dsg_render --in clean.wav --out result.wav [--amp capture.nam] [--cab ir.wav]\n"
                     "                  [--gain dB] [--level dB] [--gate thresholdDb] [--rate 48000]" << std::endl;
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

    juce::AudioBuffer<float> audio(1, (int) reader->lengthInSamples);
    reader->read(&audio, 0, (int) reader->lengthInSamples, 0, true, false);
    printLevels("Input ", audio);

    constexpr int block = 128;
    dsg::Engine engine;
    engine.prepare(rate, block);

    if (options->amp != juce::File())
    {
        engine.requestLoad(dsg::SlotKind::amp, 0, options->amp);

        if (! waitForSlot(engine, dsg::SlotKind::amp))
            return 1;
    }

    if (options->cab != juce::File())
    {
        engine.requestLoad(dsg::SlotKind::cab, 0, options->cab);

        if (! waitForSlot(engine, dsg::SlotKind::cab))
            return 1;
    }

    dsg::Engine::Settings settings;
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

    float* samples = audio.getWritePointer(0);
    const int total = audio.getNumSamples();
    const auto started = std::chrono::steady_clock::now();

    for (int offset = 0; offset < total; offset += block)
        engine.process(samples + offset, std::min(block, total - offset), settings);

    const double seconds = std::chrono::duration<double>(std::chrono::steady_clock::now() - started).count();
    printLevels("Output", audio);
    std::cout << "Latency: " << engine.getLatencySamples() << " samples. Rendered " << (double) total / rate
              << " s of audio in " << seconds << " s." << std::endl;

    options->output.deleteFile();
    juce::WavAudioFormat wav;
    std::unique_ptr<juce::OutputStream> stream(options->output.createOutputStream());
    auto writer = stream != nullptr ? wav.createWriterFor(stream, juce::AudioFormatWriterOptions {}
                                                                      .withSampleRate(rate)
                                                                      .withNumChannels(1)
                                                                      .withBitsPerSample(24))
                                    : nullptr;

    if (writer == nullptr || ! writer->writeFromAudioSampleBuffer(audio, 0, total))
    {
        std::cerr << "Could not write " << options->output.getFullPathName() << std::endl;
        return 1;
    }

    std::cout << "Wrote " << options->output.getFullPathName() << std::endl;
    return 0;
}
