#include "TestHelpers.h"

#include "engine/Pedalboard.h"
#include "engine/TapTempo.h"

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <iostream>
#include <numbers>
#include <random>

namespace
{

using dsg::PedalType;

/** A pedal's parameter values: the catalog defaults, with some changed by ID. */
std::array<float, dsg::Pedal::maxParameters> defaults(PedalType type,
                                                      std::initializer_list<std::pair<const char*, float>> changes = {})
{
    std::array<float, dsg::Pedal::maxParameters> values {};
    const auto& specs = dsg::describe(type).parameters;

    for (size_t k = 0; k < specs.size(); ++k)
    {
        values[k] = specs[k].defaultValue;

        for (const auto& [id, value] : changes)
            if (juce::String(specs[k].id) == id)
                values[k] = value;
    }

    return values;
}

/** Example guitar from the NAM repository, from where the playing starts (about 0.5 s in). */
const std::vector<float>& guitar()
{
    static const std::vector<float> audio = []
    {
        auto all = dsg::test::readMonoFile(juce::File(DSG_NAM_EXAMPLE_AUDIO));
        const auto start = (size_t) std::distance(all.begin(), std::find_if(all.begin(), all.end(),
                                                                                   [](float v) { return std::abs(v) > 0.01f; }));
        return std::vector<float>(all.begin() + (std::ptrdiff_t) start, all.end());
    }();
    return audio;
}

/**
    Runs one pedal directly on `channels` copies of `input` in blocks of `blockSize`, with the
    pedal's own bypass (for trail pedals) switched on. Returns channel 0 and fills `right`.
*/
std::vector<float> runPedal(PedalType type, const std::vector<float>& input, const std::array<float, dsg::Pedal::maxParameters>& values,
                            double sampleRate = 48000.0, int blockSize = 128, int numChannels = 1,
                            std::vector<float>* right = nullptr)
{
    auto pedal = dsg::createPedal(type);
    pedal->prepare(sampleRate, 4096);
    pedal->reset();

    std::vector<float> left(input), other(input);
    dsg::PedalContext context;
    size_t position = 0;
    int block = 0;

    while (position < input.size())
    {
        // blockSize 0 = variable sizes from 16 to 4096
        const int size = blockSize > 0 ? blockSize : std::array { 16, 4096, 37, 128, 1000, 64, 2049 }[(size_t) (block++ % 7)];
        const int n = (int) std::min((size_t) size, input.size() - position);
        float* channels[] = { left.data() + position, other.data() + position };
        context.cleanInput = input.data() + position;

        pedal->setParameters(values.data());
        pedal->setActive(true);
        pedal->process(channels, numChannels, n, context);
        position += (size_t) n;
    }

    if (right != nullptr)
        *right = other;

    return left;
}

std::vector<float> sine(double frequency, double seconds, double sampleRate = 48000.0, float amplitude = 0.25f)
{
    std::vector<float> out((size_t) (seconds * sampleRate));

    for (size_t i = 0; i < out.size(); ++i)
        out[i] = amplitude * (float) std::sin(2.0 * std::numbers::pi * frequency * (double) i / sampleRate);

    return out;
}

float peak(const std::vector<float>& data, size_t start = 0)
{
    float result = 0.0f;

    for (size_t i = start; i < data.size(); ++i)
        result = std::max(result, std::abs(data[i]));

    return result;
}

float largestStep(const std::vector<float>& data, size_t start = 1)
{
    float result = 0.0f;

    for (size_t i = std::max<size_t>(1, start); i < data.size(); ++i)
        result = std::max(result, std::abs(data[i] - data[i - 1]));

    return result;
}

} // namespace

//==============================================================================
TEST_CASE("Every pedal: finite, bounded output at every rate, block size and parameter extreme", "[pedals]")
{
    std::mt19937 random(7);
    std::uniform_real_distribution<float> noise(-0.5f, 0.5f);
    std::vector<float> input(48000);

    for (auto& v : input)
        v = noise(random);

    for (const auto& descriptor : dsg::pedalCatalog())
    {
        INFO(descriptor.typeName);

        for (double rate : { 44100.0, 48000.0, 96000.0 })
        {
            for (int blockSize : { 16, 4096, 0 })
            {
                for (int extreme = 0; extreme < 3; ++extreme)
                {
                    auto values = defaults(descriptor.type);

                    for (size_t k = 0; k < descriptor.parameters.size(); ++k)
                    {
                        const auto& spec = descriptor.parameters[k];
                        values[k] = extreme == 0 ? spec.minimum : extreme == 1 ? spec.maximum : spec.defaultValue;
                    }

                    INFO("rate " << rate << ", block " << blockSize << ", extreme " << extreme);
                    std::vector<float> right;
                    const auto out = runPedal(descriptor.type, input, values, rate, blockSize, 2, &right);
                    REQUIRE(dsg::test::allFinite(out));
                    REQUIRE(dsg::test::allFinite(right));
                    // Stable, not quiet: maximum gain settings on loud noise may pass +28 dB transients.
                    REQUIRE(peak(out) < 20.0f);
                    REQUIRE(peak(right) < 20.0f);
                }
            }
        }
    }
}

TEST_CASE("Every pedal: silence in gives silence out", "[pedals]")
{
    const std::vector<float> silence(48000, 0.0f);

    for (const auto& descriptor : dsg::pedalCatalog())
    {
        INFO(descriptor.typeName);
        const auto out = runPedal(descriptor.type, silence, defaults(descriptor.type), 48000.0, 128, 2);
        REQUIRE(peak(out) < 1.0e-6f);
    }
}

TEST_CASE("Pedal loudness at the default settings stays near the bypassed level", "[pedals]")
{
    // Before the amp: the example guitar, repeated to 8 seconds so slow modulations go through whole cycles.
    std::vector<float> clean;

    while (clean.size() < 8 * 48000)
        clean.insert(clean.end(), guitar().begin(), guitar().end());

    // After the cab: band-limited noise (80 Hz to 4 kHz), much like an amp and cab's spectrum.
    std::vector<float> amped(clean.size());
    std::mt19937 random(3);
    std::normal_distribution<float> noise(0.0f, 0.1f);
    dsg::pedal::OnePole low, high;
    low.setCutoff(48000.0, 4000.0);
    high.setCutoff(48000.0, 80.0);

    for (auto& v : amped)
        v = high.highPass(low.lowPass(noise(random)));

    // Boost changes the level on purpose (+6 dB by default).
    for (const auto& descriptor : dsg::pedalCatalog())
    {
        const auto& in = descriptor.defaultZone == dsg::PedalZone::pre ? clean : amped;
        const auto inputDb = dsg::test::rmsDb(in);
        const auto out = runPedal(descriptor.type, in, defaults(descriptor.type));
        const float differenceDb = dsg::test::rmsDb(out) - inputDb;
        std::cout << "  " << descriptor.typeName << ": " << differenceDb << " dB, peak " << peak(out) << "\n";
        INFO(descriptor.typeName << " " << differenceDb << " dB");

        if (descriptor.type == PedalType::boost)
            REQUIRE(differenceDb == Catch::Approx(6.0f).margin(1.0f));
        else
            REQUIRE(std::abs(differenceDb) < 4.0f);
    }
}

//==============================================================================
namespace
{
/** A prepared board at 48 kHz with every pedal at its defaults and off. */
struct Board
{
    dsg::Pedalboard board;
    dsg::Pedalboard::Settings settings;
    dsg::PedalContext context;
    std::vector<float> clean;

    explicit Board(int maxBlock = 512)
    {
        for (const auto& d : dsg::pedalCatalog())
            settings.values[(size_t) d.type] = defaults(d.type);

        board.prepare(48000.0, maxBlock);
        clean.assign((size_t) maxBlock, 0.0f);
    }

    void set(PedalType type, const char* id, float value)
    {
        const auto& specs = dsg::describe(type).parameters;

        for (size_t k = 0; k < specs.size(); ++k)
            if (juce::String(specs[k].id) == id)
                settings.values[(size_t) type][k] = value;
    }

    void on(PedalType type, bool isOn) { settings.on[(size_t) type] = isOn; }

    /** Runs a mono signal through pre and post (as the engine does, without amp and cab). */
    std::vector<float> run(const std::vector<float>& input, int blockSize = 128, std::vector<float>* right = nullptr)
    {
        std::vector<float> left(input), other(input.size());

        for (size_t start = 0; start < input.size(); start += (size_t) blockSize)
        {
            const int n = (int) std::min((size_t) blockSize, input.size() - start);
            std::copy(input.begin() + (std::ptrdiff_t) start, input.begin() + (std::ptrdiff_t) start + n, clean.begin());
            context.cleanInput = clean.data();
            board.beginBlock();
            board.processPre(left.data() + start, n, settings, context);
            std::copy(left.begin() + (std::ptrdiff_t) start, left.begin() + (std::ptrdiff_t) start + n, other.begin() + (std::ptrdiff_t) start);
            float* channels[] = { left.data() + start, other.data() + start };
            board.processPost(channels, 2, n, settings, context);
        }

        if (right != nullptr)
            *right = other;

        return left;
    }
};

std::vector<float> impulse(size_t length, size_t at = 0)
{
    std::vector<float> v(length, 0.0f);
    v[at] = 1.0f;
    return v;
}

size_t firstAbove(const std::vector<float>& v, float threshold, size_t from = 0)
{
    for (size_t i = from; i < v.size(); ++i)
        if (std::abs(v[i]) > threshold)
            return i;

    return v.size();
}
} // namespace

TEST_CASE("Board layout: placing, removing, saving and loading", "[pedals][board]")
{
    REQUIRE(dsg::BoardLayout::defaultLayout().numPre + dsg::BoardLayout::defaultLayout().numPost == 0); // new presets: no pedals
    auto layout = dsg::BoardLayout::allPedals();
    REQUIRE(layout.numPre + layout.numPost == dsg::numPedalTypes);
    REQUIRE(layout.zoneOf(PedalType::chorus) == dsg::PedalZone::post);

    layout.place(PedalType::chorus, dsg::PedalZone::pre, 0); // chorus before the amp, first
    REQUIRE(layout.zone(dsg::PedalZone::pre)[0] == (std::int8_t) PedalType::chorus);
    layout.remove(PedalType::fuzz);
    REQUIRE_FALSE(layout.contains(PedalType::fuzz));

    const auto restored = dsg::BoardLayout::fromVar(juce::JSON::parse(juce::JSON::toString(layout.toVar())));
    REQUIRE(restored == layout);

    // Unknown names are skipped; anything that is not a layout gives the default board.
    const auto partial = dsg::BoardLayout::fromVar(juce::JSON::parse(R"({"pre":["wah","laser"],"post":["reverb"]})"));
    REQUIRE(partial.numPre == 1);
    REQUIRE(partial.numPost == 1);
    REQUIRE(dsg::BoardLayout::fromVar(juce::var()) == dsg::BoardLayout::defaultLayout()); // older presets: no pedals
    REQUIRE(dsg::BoardLayout::fromVar(juce::var(juce::Array<juce::var>())) == dsg::BoardLayout::defaultLayout());
}

TEST_CASE("A pedal off the board does nothing, even when switched on", "[pedals][board]")
{
    Board b;
    auto layout = dsg::BoardLayout::allPedals();
    layout.remove(PedalType::boost);
    b.board.setLayout(layout);
    b.board.prepare(48000.0, 512); // takes the layout at once (no fade)
    b.on(PedalType::boost, true);

    const auto in = sine(220.0, 0.5);
    const auto out = b.run(in);
    REQUIRE(dsg::test::maxAbsDifference(in, out) < 1.0e-6f);
}

TEST_CASE("Switching pedals on and off while playing makes no clicks", "[pedals][board]")
{
    const auto in = sine(220.0, 4.0);

    for (auto type : { PedalType::boost, PedalType::overdrive, PedalType::distortion, PedalType::fuzz, PedalType::wah,
                       PedalType::chorus, PedalType::phaser, PedalType::flanger, PedalType::tremolo, PedalType::vibrato,
                       PedalType::digitalDelay, PedalType::reverb, PedalType::compressor })
    {
        INFO(dsg::describe(type).typeName);
        Board b;
        b.board.setLatencyCompensated(0x1FFFF);
        b.board.prepare(48000.0, 512);
        b.set(PedalType::boost, "boost_gain", 0.0f); // compare like with like

        // The effect's own largest step while it runs (hard clipping makes big ones).
        Board always;
        always.board.setLatencyCompensated(0x1FFFF);
        always.board.prepare(48000.0, 512);
        always.set(PedalType::boost, "boost_gain", 0.0f);
        always.on(type, true);
        const float ownStep = std::max(largestStep(in), largestStep(always.run(in), 4800));

        std::vector<float> left(in);
        const int block = 128;

        for (size_t start = 0; start < in.size(); start += block)
        {
            b.on(type, (start / 9600) % 2 == 1); // toggles every 200 ms
            const int n = (int) std::min((size_t) block, in.size() - start);
            std::vector<float> right(left.begin() + (std::ptrdiff_t) start, left.begin() + (std::ptrdiff_t) start + n);
            std::copy(in.begin() + (std::ptrdiff_t) start, in.begin() + (std::ptrdiff_t) start + n, b.clean.begin());
            b.context.cleanInput = b.clean.data();
            b.board.beginBlock();
            b.board.processPre(left.data() + start, n, b.settings, b.context);
            float* channels[] = { left.data() + start, right.data() };
            b.board.processPost(channels, 2, n, b.settings, b.context);
        }

        // A switch never jumps more than the effect or the dry sine do by themselves.
        REQUIRE(largestStep(left, 4800) < 1.5f * ownStep + 0.01f);
    }
}

TEST_CASE("Oversampled pedals: latency is reported, compensated when bypassed, and absent when unused", "[pedals][board]")
{
    Board b;
    const int latency = b.board.getPedalLatency(PedalType::overdrive);
    REQUIRE(latency >= 1);
    REQUIRE(latency <= 4); // about 3.4 samples, approved by the player

    // Unused: no latency at all.
    REQUIRE(b.board.getLatencySamples() == 0);
    auto out = b.run(impulse(1000, 100));
    REQUIRE(firstAbove(out, 0.5f) == 100);

    // Used by the preset: compensated even while bypassed, so on and off line up.
    b.board.setLatencyCompensated(1u << (unsigned) PedalType::overdrive);
    b.board.prepare(48000.0, 512);
    REQUIRE(b.board.getLatencySamples() == latency);
    out = b.run(impulse(48000, 100));
    REQUIRE(firstAbove(out, 0.5f, 50) == (size_t) (100 + latency));
}

TEST_CASE("Delay and reverb trails ring on after switching off, then stop costing CPU", "[pedals][board]")
{
    for (auto type : { PedalType::digitalDelay, PedalType::tapeDelay, PedalType::reverb })
    {
        INFO(dsg::describe(type).typeName);
        Board b;
        b.set(PedalType::reverb, "reverb_decay", 0.6f);
        b.set(PedalType::digitalDelay, "delay_feedback", 30.0f);
        b.set(PedalType::tapeDelay, "tape_feedback", 30.0f);

        b.on(type, true);
        auto burst = sine(330.0, 0.3);
        burst.resize(48000 * 6, 0.0f);

        // Switch off right after the burst: the tail must still be there.
        std::vector<float> out;
        const int block = 128;

        for (size_t start = 0; start < burst.size(); start += block)
        {
            if (start == 15360)
                b.on(type, false);

            std::vector<float> chunk(burst.begin() + (std::ptrdiff_t) start, burst.begin() + (std::ptrdiff_t) std::min(burst.size(), start + block));
            const auto processed = b.run(chunk, block);
            out.insert(out.end(), processed.begin(), processed.end());
        }

        REQUIRE(dsg::test::rmsDb(out.data() + 24000, 9600) > -50.0f); // 0.2 s after the switch, still ringing
        REQUIRE(b.board.pedal(type).isFinished());                    // and later finished
        REQUIRE(peak(out, (size_t) (48000 * 5)) < 1.0e-5f);
    }
}

TEST_CASE("Delay time follows the tempo in sync, and ping-pong alternates sides", "[pedals]")
{
    Board b;
    b.on(PedalType::digitalDelay, true);
    b.set(PedalType::digitalDelay, "delay_sync", 2.0f); // 1/4
    b.set(PedalType::digitalDelay, "delay_mix", 50.0f);
    b.context.tempoBpm = 120.0;
    std::vector<float> right;
    auto out = b.run(impulse(48000, 1000), 128, &right); // after the 10 ms fade-in of a delay switched on
    REQUIRE(firstAbove(out, 0.1f, 1010) == Catch::Approx(25000).margin(2));

    Board pingPong;
    pingPong.on(PedalType::digitalDelay, true);
    pingPong.set(PedalType::digitalDelay, "delay_time", 250.0f);
    pingPong.set(PedalType::digitalDelay, "delay_feedback", 60.0f);
    pingPong.set(PedalType::digitalDelay, "delay_pingpong", 1.0f);
    pingPong.set(PedalType::digitalDelay, "delay_mix", 50.0f);
    out = pingPong.run(impulse(36000, 1000), 128, &right);
    REQUIRE(peak(std::vector<float>(out.begin() + 12900, out.begin() + 13100)) > 0.1f);    // first repeat on the left
    REQUIRE(peak(std::vector<float>(right.begin() + 12900, right.begin() + 13100)) < 0.01f);
    REQUIRE(peak(std::vector<float>(right.begin() + 24900, right.begin() + 25100)) > 0.05f); // second on the right
    REQUIRE(peak(std::vector<float>(out.begin() + 24900, out.begin() + 25100)) < 0.01f);
}

TEST_CASE("Tap tempo averages the last taps and restarts after a pause", "[pedals][midi]")
{
    dsg::TapTempo tap;
    REQUIRE_FALSE(tap.tap(10.0).has_value());
    REQUIRE(*tap.tap(10.5) == Catch::Approx(120.0));
    REQUIRE(*tap.tap(11.0) == Catch::Approx(120.0));
    REQUIRE(*tap.tap(11.6) == Catch::Approx(60.0 * 3 / 1.6));
    REQUIRE_FALSE(tap.tap(20.0).has_value()); // more than 2 s later: a new count
    REQUIRE(*tap.tap(20.25) == Catch::Approx(240.0));
}

TEST_CASE("Reverb decay time matches the Decay control in every mode", "[pedals]")
{
    for (int mode = 0; mode < 3; ++mode)
    {
        for (float decay : { 1.0f, 3.0f })
        {
            INFO("mode " << mode << ", decay " << decay);
            auto values = defaults(PedalType::reverb, { { "reverb_mode", (float) mode }, { "reverb_decay", decay },
                                                        { "reverb_predelay", 0.0f }, { "reverb_mix", 100.0f },
                                                        { "reverb_damping", 0.0f } });
            const auto out = runPedal(PedalType::reverb, impulse((size_t) (48000 * (decay * 1.5f + 0.5f)), 1000), values);

            // Energy in 20 ms windows; T60 from the -5 to -25 dB slope.
            std::vector<double> energyDb;

            for (size_t s = 0; s + 960 <= out.size(); s += 960)
                energyDb.push_back(dsg::test::rmsDb(out.data() + s, 960));

            const double top = *std::max_element(energyDb.begin(), energyDb.end());
            const auto crossing = [&](double drop)
            {
                const auto start = std::max_element(energyDb.begin(), energyDb.end());
                const auto it = std::find_if(start, energyDb.end(), [&](double e) { return e < top - drop; });
                return (double) std::distance(energyDb.begin(), it) * 0.02;
            };

            const double t60 = (crossing(25.0) - crossing(5.0)) * 3.0;
            std::cout << "  reverb mode " << mode << " decay " << decay << ": measured T60 " << t60 << " s\n";
            REQUIRE(t60 == Catch::Approx(decay).epsilon(0.35));
        }
    }
}

TEST_CASE("Reverb modes have similar wet levels", "[pedals]")
{
    std::mt19937 random(5);
    std::normal_distribution<float> noise(0.0f, 0.1f);
    std::vector<float> in(48000 * 3);

    for (auto& v : in)
        v = noise(random);

    std::array<float, 3> levels {};

    for (int mode = 0; mode < 3; ++mode)
    {
        const auto out = runPedal(PedalType::reverb, in, defaults(PedalType::reverb, { { "reverb_mode", (float) mode }, { "reverb_mix", 100.0f } }));
        levels[(size_t) mode] = dsg::test::rmsDb(out, 48000) - dsg::test::rmsDb(in, 48000);
        std::cout << "  reverb mode " << mode << " wet level " << levels[(size_t) mode] << " dB\n";
    }

    REQUIRE(*std::max_element(levels.begin(), levels.end()) - *std::min_element(levels.begin(), levels.end()) < 4.0f);
    REQUIRE(std::abs(levels[1]) < 6.0f);
}

TEST_CASE("Graphic EQ bands boost and cut at their centre frequencies", "[pedals]")
{
    for (auto [id, frequency, gain] : { std::tuple { "geq_800", 800.0, 12.0f }, std::tuple { "geq_6400", 6400.0, -12.0f },
                                        std::tuple { "geq_100", 100.0, 6.0f } })
    {
        INFO(id);
        const auto in = sine(frequency, 1.0);
        const auto out = runPedal(PedalType::graphicEq, in, defaults(PedalType::graphicEq, { { id, gain } }));
        REQUIRE(dsg::test::rmsDb(out, 24000) - dsg::test::rmsDb(in, 24000) == Catch::Approx(gain).margin(0.7));
    }
}

TEST_CASE("The extra gate closes on the clean signal wherever it sits", "[pedals]")
{
    // The processed signal is noisy, but the clean guitar has stopped: the gate closes.
    const auto note = sine(110.0, 0.5, 48000.0, 0.2f);
    std::vector<float> cleanSignal(note);
    cleanSignal.resize(48000, 0.0f);
    std::vector<float> noisy(cleanSignal);
    std::mt19937 random(1);
    std::normal_distribution<float> noise(0.0f, 0.02f);

    for (auto& v : noisy)
        v += noise(random);

    Board b;
    b.on(PedalType::gate, true);
    auto layout = dsg::BoardLayout::allPedals();
    layout.place(PedalType::gate, dsg::PedalZone::post, 99); // after the amp
    b.board.setLayout(layout);
    b.board.prepare(48000.0, 512);

    std::vector<float> out;

    for (size_t start = 0; start < noisy.size(); start += 128)
    {
        std::copy(cleanSignal.begin() + (std::ptrdiff_t) start, cleanSignal.begin() + (std::ptrdiff_t) start + 128, b.clean.begin());
        b.context.cleanInput = b.clean.data();
        std::vector<float> l(noisy.begin() + (std::ptrdiff_t) start, noisy.begin() + (std::ptrdiff_t) start + 128), r(l);
        b.board.beginBlock();
        b.board.processPre(l.data(), 128, b.settings, b.context);
        float* channels[] = { l.data(), r.data() };
        b.board.processPost(channels, 2, 128, b.settings, b.context);
        out.insert(out.end(), l.begin(), l.end());
    }

    REQUIRE(dsg::test::rmsDb(out.data() + 12000, 6000) > -20.0f); // open while playing
    REQUIRE(peak(out, 40000) < 1.0e-4f);                           // closed after the note, despite the noise
}

TEST_CASE("Auto-wah opens with the pick attack", "[pedals]")
{
    // A loud then quiet 1.5 kHz tone: in auto mode the filter moves up towards it when loud.
    auto loud = sine(1500.0, 0.3, 48000.0, 0.4f);
    const auto quiet = sine(1500.0, 0.3, 48000.0, 0.004f);
    const auto values = defaults(PedalType::wah, { { "wah_mode", 1.0f }, { "wah_position", 0.0f } });
    const auto loudOut = runPedal(PedalType::wah, loud, values);
    const auto quietOut = runPedal(PedalType::wah, quiet, values);
    const float loudGain = dsg::test::rmsDb(loudOut, 4800) - dsg::test::rmsDb(loud, 4800);
    const float quietGain = dsg::test::rmsDb(quietOut, 4800) - dsg::test::rmsDb(quiet, 4800);
    REQUIRE(loudGain > quietGain + 6.0f);
}
