// Performance measurement for PLANO.md's reference chain at 48 kHz, 128 samples:
// one NAM capture, one cab and six pedals (compressor, overdrive, chorus,
// digital delay, reverb, graphic EQ), on one core.
// The target is under 40% of real time.
//
//   dsg_bench <capture.nam> [seconds] [maxPercent]
//
// Exit code 1 if the measured load exceeds maxPercent (default 40).

#include "engine/Engine.h"

#include <juce_audio_formats/juce_audio_formats.h>

#include <chrono>
#include <iostream>
#include <numbers>
#include <thread>

namespace
{
using Clock = std::chrono::steady_clock;

bool waitLoaded(dsg::Engine& engine)
{
    std::vector<float> silence(128);
    const dsg::Engine::Settings settings;

    for (int i = 0; i < 5000 && engine.isLoading(); ++i)
    {
        std::fill(silence.begin(), silence.end(), 0.0f);
        engine.process(silence.data(), 128, settings);
        engine.update();
        std::this_thread::sleep_for(std::chrono::milliseconds(2));
    }

    // Let JUCE install the IR and finish its crossfade.
    for (int i = 0; i < 100; ++i)
    {
        std::fill(silence.begin(), silence.end(), 0.0f);
        engine.process(silence.data(), 128, settings);
        engine.update();
        std::this_thread::sleep_for(std::chrono::milliseconds(2));
    }

    return engine.getSlotStatus(dsg::SlotKind::amp, 0).state == dsg::Engine::SlotStatus::State::loaded
        && engine.getSlotStatus(dsg::SlotKind::cab, 0).state == dsg::Engine::SlotStatus::State::loaded;
}
} // namespace

int main(int argc, char** argv)
{
    if (argc < 2)
    {
        std::cerr << "Usage: dsg_bench <capture.nam> [seconds] [maxPercent]" << std::endl;
        return 2;
    }

    const juce::File capture = juce::File::getCurrentWorkingDirectory().getChildFile(argv[1]);
    const double seconds = argc > 2 ? std::atof(argv[2]) : 20.0;
    const double maxPercent = argc > 3 ? std::atof(argv[3]) : 40.0;
    constexpr double rate = 48000.0;
    constexpr int block = 128;

    // A typical cab IR length (about 85 ms), written to a temporary file.
    const juce::TemporaryFile irFile(".wav");
    {
        juce::AudioBuffer<float> ir(1, 4096);
        juce::Random random(3);

        for (int i = 0; i < ir.getNumSamples(); ++i)
            ir.setSample(0, i, (random.nextFloat() * 2.0f - 1.0f) * std::exp(-(float) i / 600.0f));

        juce::WavAudioFormat wav;
        std::unique_ptr<juce::OutputStream> stream(irFile.getFile().createOutputStream());
        auto writer = wav.createWriterFor(stream, juce::AudioFormatWriterOptions {}.withSampleRate(rate).withNumChannels(1).withBitsPerSample(24));
        writer->writeFromAudioSampleBuffer(ir, 0, ir.getNumSamples());
    }

    dsg::Engine engine;
    engine.prepare(rate, block);
    engine.requestLoad(dsg::SlotKind::amp, 0, capture);
    engine.requestLoad(dsg::SlotKind::cab, 0, irFile.getFile());

    if (! waitLoaded(engine))
    {
        std::cerr << "Loading failed: " << engine.getSlotStatus(dsg::SlotKind::amp, 0).error << " "
                  << engine.getSlotStatus(dsg::SlotKind::cab, 0).error << std::endl;
        return 1;
    }

    std::cout << "Pedals: compressor, overdrive (4x oversampled), chorus, digital delay, reverb (hall), graphic EQ" << std::endl;
    std::cout << "Capture: " << capture.getFileName() << " (" << engine.getSlotStatus(dsg::SlotKind::amp, 0).detail << ")" << std::endl;

    // A guitar-like test signal (decaying plucks with harmonics), level around -18 dBFS.
    const int totalBlocks = (int) (seconds * rate / block);
    std::vector<float> buffer(block);
    dsg::Engine::Settings settings;
    settings.gate.enabled = true;

    for (const char* id : { "comp_on", "od_on", "chorus_on", "delay_on", "reverb_on", "geq_on" })
        settings.pedals.set(id, 1.0f);

    settings.pedals.set("geq_800", 3.0f);
    settings.pedals.set("geq_3200", -2.0f);
    engine.setLatencyCompensated(dsg::PedalMask().set((size_t) dsg::PedalType::overdrive));
    engine.prepare(rate, block); // takes the compensation at once

    std::vector<float> right(block);
    double phase = 0.0;
    std::int64_t n = 0;
    std::vector<double> blockTimes;
    blockTimes.reserve((size_t) totalBlocks);

    for (int b = 0; b < totalBlocks; ++b)
    {
        for (auto& s : buffer)
        {
            const double envelope = std::exp(-(double) (n % 48000) / 12000.0);
            s = (float) (0.15 * envelope * (std::sin(phase) + 0.5 * std::sin(2.0 * phase) + 0.25 * std::sin(3.0 * phase)));
            phase += 2.0 * std::numbers::pi * 82.41 / rate;
            ++n;
        }

        const auto start = Clock::now();
        engine.process(buffer.data(), right.data(), block, settings);
        blockTimes.push_back(std::chrono::duration<double>(Clock::now() - start).count());
    }

    double total = 0.0;

    for (double t : blockTimes)
        total += t;

    std::sort(blockTimes.begin(), blockTimes.end());
    const double blockDuration = block / rate;
    const double average = 100.0 * total / (totalBlocks * blockDuration);
    const double p99 = 100.0 * blockTimes[(size_t) (0.99 * (double) (blockTimes.size() - 1))] / blockDuration;
    const double worst = 100.0 * blockTimes.back() / blockDuration;

    std::cout.setf(std::ios::fixed);
    std::cout.precision(1);
    std::cout << "48 kHz, " << block << " samples, " << seconds << " s: average " << average << "% of real time, 99th percentile "
              << p99 << "%, worst block " << worst << "% (target: average under " << maxPercent << "%)" << std::endl;

    return average <= maxPercent ? 0 : 1;
}
