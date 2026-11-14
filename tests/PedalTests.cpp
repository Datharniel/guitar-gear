#include "TestHelpers.h"

#include "dsp/Biquad.h"
#include "engine/Pedalboard.h"
#include "engine/TapTempo.h"
#include "ui/PedalLooks.h"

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
    // Before the amp: 16 s of guitar-like playing (the example "guitar" is a steady sine, which made the
    // gain pedals and the compressor 8 to 17 dB too loud on real playing; fixed 12 Nov 2026).
    const auto clean = dsg::test::guitarDi();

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
        else if (descriptor.type == PedalType::wah)
            REQUIRE(std::abs(differenceDb) < 5.0f); // the synthetic strings are brighter at the wah's peak; on the player's DIs it is -1.6 to +1.0 dB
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

TEST_CASE("Pedal copies: their own names and parameter IDs, saved by name in the layout", "[pedals][board][copies]")
{
    const auto& second = dsg::unitInfo({ PedalType::overdrive, 1 });
    REQUIRE(second.key == "overdrive_2");
    REQUIRE(second.onId == "od_on_2");
    REQUIRE(second.displayName == "Purr Drive 2");
    REQUIRE(second.typeName == "Overdrive 2");
    REQUIRE(second.parameterIds[0] == "od_drive_2");
    REQUIRE(dsg::unitInfo(PedalType::overdrive).onId == "od_on"); // the original keeps its IDs
    REQUIRE(dsg::copyParameterId("geq_100", 2) == "geq_100_3");

    const auto ref = dsg::findPedalParameter("od_drive_3");
    REQUIRE(ref.has_value());
    REQUIRE(ref->unit == dsg::PedalUnit(PedalType::overdrive, 2));
    REQUIRE(ref->control == 0);
    REQUIRE(dsg::findPedalParameter("od_on")->control == -1);
    REQUIRE_FALSE(dsg::findPedalParameter("amp_gain").has_value());

    // Every ID of every copy is unique and short enough for JUCE.
    juce::StringArray all;

    for (int u = 0; u < dsg::numPedalUnits; ++u)
    {
        const auto& info = dsg::unitInfo(dsg::PedalUnit::fromIndex(u));
        all.add(info.onId);
        all.addArray(info.parameterIds);
    }

    for (const auto& id : all)
        REQUIRE(id.length() <= 31);

    auto unique = all;
    unique.removeDuplicates(false);
    REQUIRE(unique.size() == all.size());

    // Up to three of a pedal on the board, kept by name.
    dsg::BoardLayout layout;
    REQUIRE(layout.freeCopy(PedalType::overdrive) == dsg::PedalUnit(PedalType::overdrive, 0));
    layout.place(PedalType::overdrive, dsg::PedalZone::pre, 0);
    layout.place({ PedalType::overdrive, 1 }, dsg::PedalZone::pre, 1);
    REQUIRE(layout.freeCopy(PedalType::overdrive) == dsg::PedalUnit(PedalType::overdrive, 2));
    layout.place({ PedalType::overdrive, 2 }, dsg::PedalZone::post, 0);
    REQUIRE_FALSE(layout.freeCopy(PedalType::overdrive).has_value());
    REQUIRE(layout.countOf(PedalType::overdrive) == 3);

    const auto json = juce::JSON::toString(layout.toVar());
    REQUIRE(json.contains("\"overdrive_2\""));
    REQUIRE(dsg::BoardLayout::fromVar(juce::JSON::parse(json)) == layout);

    // Settings by ID reach the right copy.
    auto settings = dsg::Pedalboard::Settings::defaults();
    REQUIRE(settings.set("od_drive_3", 9.0f));
    REQUIRE(settings.set("od_on_2", 1.0f));
    REQUIRE(settings.values[(size_t) dsg::PedalUnit(PedalType::overdrive, 2).index()][0] == 9.0f);
    REQUIRE(settings.values[(size_t) PedalType::overdrive][0] == dsg::describe(PedalType::overdrive).parameters[0].defaultValue);
    REQUIRE(settings.on[(size_t) dsg::PedalUnit(PedalType::overdrive, 1).index()]);
    REQUIRE_FALSE(settings.on[(size_t) PedalType::overdrive]);
}

TEST_CASE("Two copies of a pedal play in series, each with its own settings", "[pedals][board][copies]")
{
    Board b;
    b.settings = dsg::Pedalboard::Settings::defaults();
    dsg::BoardLayout layout;
    layout.place(PedalType::graphicEq, dsg::PedalZone::post, 0);
    layout.place({ PedalType::graphicEq, 1 }, dsg::PedalZone::post, 1);
    b.board.setLayout(layout);
    b.board.prepare(48000.0, 512);

    REQUIRE(b.settings.set("geq_on", 1.0f));
    REQUIRE(b.settings.set("geq_level", -6.0f));
    REQUIRE(b.settings.set("geq_on_2", 1.0f));
    REQUIRE(b.settings.set("geq_level_2", -6.0f));

    const auto in = sine(1000.0, 0.5);
    const auto gainDb = [&in](const std::vector<float>& out)
    { return juce::Decibels::gainToDecibels(peak(out, out.size() / 2) / peak(in, in.size() / 2)); };

    REQUIRE(gainDb(b.run(in)) == Catch::Approx(-12.0f).margin(0.3f));

    // The second copy off: only the first one's cut.
    REQUIRE(b.settings.set("geq_on_2", 0.0f));
    REQUIRE(gainDb(b.run(in)) == Catch::Approx(-6.0f).margin(0.3f));

    // A copy off the board plays nothing, even switched on.
    REQUIRE(b.settings.set("geq_on_2", 1.0f));
    layout.remove({ PedalType::graphicEq, 1 });
    b.board.setLayout(layout);
    b.board.prepare(48000.0, 512);
    REQUIRE(gainDb(b.run(in)) == Catch::Approx(-6.0f).margin(0.3f));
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
    for (int mode = 0; mode < 5; ++mode)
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

            if (mode == 3)
                REQUIRE(t60 == Catch::Approx(decay).epsilon(0.6)); // shimmer: the octave fed back lengthens the tail a little
            else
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

    std::array<float, 8> levels {};
    REQUIRE(dsg::describe(PedalType::reverb).parameters[0].choices.size() == levels.size());

    for (int mode = 0; mode < (int) levels.size(); ++mode)
    {
        const auto out = runPedal(PedalType::reverb, in, defaults(PedalType::reverb, { { "reverb_mode", (float) mode }, { "reverb_mix", 100.0f } }));
        levels[(size_t) mode] = dsg::test::rmsDb(out, 48000) - dsg::test::rmsDb(in, 48000);
        std::cout << "  reverb mode " << mode << " wet level " << levels[(size_t) mode] << " dB\n";
    }

    REQUIRE(*std::max_element(levels.begin(), levels.end()) - *std::min_element(levels.begin(), levels.end()) < 4.0f);
    REQUIRE(std::abs(levels[1]) < 6.0f);
}

namespace
{
/** Energy (dB) of each 50 ms window. */
std::vector<double> windowEnergy(const std::vector<float>& out, size_t window = 2400)
{
    std::vector<double> energy;

    for (size_t s = 0; s + window <= out.size(); s += window)
        energy.push_back(dsg::test::rmsDb(out.data() + s, window));

    return energy;
}

/** Runs the reverb in 128-sample blocks, calling `change(seconds, values)` before each block. */
template <typename Change>
std::vector<float> runReverb(const std::vector<float>& input, std::array<float, dsg::Pedal::maxParameters> values, Change&& change)
{
    auto pedal = dsg::createPedal(PedalType::reverb);
    pedal->prepare(48000.0, 4096);
    pedal->reset();
    std::vector<float> left(input), right(input);
    dsg::PedalContext context;

    for (size_t position = 0; position < input.size(); position += 128)
    {
        const int n = (int) std::min<size_t>(128, input.size() - position);
        float* channels[] = { left.data() + position, right.data() + position };
        change((double) position / 48000.0, values);
        pedal->setParameters(values.data());
        pedal->setActive(true);
        pedal->process(channels, 2, n, context);
    }

    return left;
}
} // namespace

TEST_CASE("Reverb, Reverse: the reverb of a note swells up instead of dying away", "[pedals]")
{
    // Decay 2.5 s: 1 s segments. The note at 0.1 s is recorded in the first and played backwards in the
    // second (1 to 2 s): its tail rises towards the note, near the segment's end.
    const auto out = runPedal(PedalType::reverb, impulse(48000 * 3, 4800),
                              defaults(PedalType::reverb, { { "reverb_mode", 5.0f }, { "reverb_decay", 2.5f }, { "reverb_predelay", 0.0f },
                                                            { "reverb_mix", 100.0f } }));
    const double early = dsg::test::rmsDb(out.data() + (size_t) (48000 * 1.1), 14400);
    const double late = dsg::test::rmsDb(out.data() + (size_t) (48000 * 1.6), 14400);
    const auto energy = windowEnergy(out);
    const double loudestAt = (double) std::distance(energy.begin(), std::max_element(energy.begin(), energy.end())) * 0.05;
    std::cout << "  reverse: " << early << " dB early in the segment, " << late << " dB late, loudest at " << loudestAt << " s\n";
    REQUIRE(dsg::test::allFinite(out));
    REQUIRE(late > early + 15.0);
    REQUIRE(loudestAt > 1.5);
    REQUIRE(loudestAt < 2.0);
}

TEST_CASE("Reverb, Echo: repeats a quarter note apart at the tempo, dying away as Decay says", "[pedals]")
{
    // The context's tempo is 120 BPM: a repeat every 0.5 s (the note at 0.1 s).
    const auto out = runPedal(PedalType::reverb, impulse(48000 * 3, 4800),
                              defaults(PedalType::reverb, { { "reverb_mode", 7.0f }, { "reverb_decay", 3.0f }, { "reverb_predelay", 0.0f },
                                                            { "reverb_mix", 100.0f }, { "reverb_damping", 0.0f } }));
    const auto peakNear = [&](double seconds)
    {
        float result = 0.0f;

        for (size_t i = (size_t) ((seconds - 0.01) * 48000); i < (size_t) ((seconds + 0.01) * 48000); ++i)
            result = std::max(result, std::abs(out[i]));

        return result;
    };

    const float first = peakNear(0.6), second = peakNear(1.1), between = peakNear(0.85);
    std::cout << "  echo: " << first << " at 0.6 s, " << second << " at 1.1 s, " << between << " between\n";
    REQUIRE(first > 0.05f);
    REQUIRE(second < first);
    REQUIRE(second > first * 0.12f); // 3 s to -60 dB: -10 dB a repeat, and each repeat is a little duller (a click loses its peak)
    REQUIRE(between < first * 0.01f);
}

TEST_CASE("Reverb, Infinite: what rings holds, nothing new goes in, and letting go lets it die away", "[pedals]")
{
    std::mt19937 random(11);
    std::normal_distribution<float> noise(0.0f, 0.1f);
    std::vector<float> in(48000 * 9, 0.0f);

    // A burst of noise, silence while it is held, another burst while held, then silence after letting go.
    for (size_t i = 0; i < 24000; ++i)
        in[i] = noise(random);

    for (size_t i = 48000 * 3; i < 48000 * 3 + 24000; ++i)
        in[i] = noise(random);

    for (int mode : { 0, 1, 2, 3, 4, 5, 6, 7 })
    {
        INFO("mode " << mode);
        const auto out = runReverb(in, defaults(PedalType::reverb, { { "reverb_mode", (float) mode }, { "reverb_decay", 1.0f },
                                                                      { "reverb_mix", 100.0f } }),
                                   [](double t, auto& v) { v[5] = t > 0.6 && t < 5.0 ? 1.0f : 0.0f; });
        const double held = dsg::test::rmsDb(out.data() + 48000 * 1, 48000);
        const double later = dsg::test::rmsDb(out.data() + (size_t) (48000 * 4.5), 24000);
        const double afterBurst = dsg::test::rmsDb(out.data() + (size_t) (48000 * 3.5), 24000);
        const double released = dsg::test::rmsDb(out.data() + 48000 * 8, 48000);
        std::cout << "  infinite mode " << mode << ": " << held << " dB held, " << afterBurst << " after a burst, " << later
                  << " later, " << released << " after letting go\n";
        REQUIRE(dsg::test::allFinite(out));
        REQUIRE(held > -60.0);
        REQUIRE(std::abs(later - held) < 6.0);    // still there 3.5 s on (a 1 s decay would be 200 dB down)
        REQUIRE(afterBurst - held < 3.0);         // the second burst did not go in
        REQUIRE(released < held - 40.0);          // let go: it dies away
    }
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

//==============================================================================
namespace
{
/** Power of one frequency in a stretch of signal (Goertzel). */
double toneEnergy(const std::vector<float>& x, size_t start, size_t end, double frequency, double sampleRate = 48000.0)
{
    const double w = 2.0 * std::numbers::pi * frequency / sampleRate;
    const double coefficient = 2.0 * std::cos(w);
    double s1 = 0.0, s2 = 0.0;

    for (size_t i = start; i < end; ++i)
    {
        const double s0 = x[i] + coefficient * s1 - s2;
        s2 = s1;
        s1 = s0;
    }

    return s1 * s1 + s2 * s2 - coefficient * s1 * s2;
}

/** A plucked string: strong second harmonic (as low strings have), decaying, at `frequency` from `start` for `seconds`. */
void addString(std::vector<float>& x, double frequency, size_t start, double seconds, double sampleRate = 48000.0)
{
    constexpr double harmonics[] { 1.0, 0.9, 0.5, 0.3, 0.2, 0.1 };
    const auto length = (size_t) (seconds * sampleRate);

    for (size_t i = 0; i < length && start + i < x.size(); ++i)
    {
        const double t = (double) i / sampleRate;
        double v = 0.0;

        for (size_t h = 0; h < std::size(harmonics); ++h)
            v += harmonics[h] * std::sin(2.0 * std::numbers::pi * frequency * (double) (h + 1) * t + 0.3 * (double) h);

        x[start + i] += (float) (0.12 * v * std::exp(-t / 2.0) * std::min(1.0, t / 0.002));
    }
}
} // namespace

TEST_CASE("Octaver: one octave down tracks from E1 up, with no octave errors from the second harmonic", "[pedals][pitch]")
{
    const auto values = defaults(PedalType::octaver, { { "oct_down", 100.0f }, { "oct_up", 0.0f }, { "oct_dry", 0.0f } });

    for (const double f : { 41.2, 46.25, 55.0, 61.7, 82.41, 110.0, 146.8, 196.0, 329.6, 523.3 })
    {
        std::vector<float> input(48000 + 9600, 0.0f);
        addString(input, f, 0, 1.2);
        const auto out = runPedal(PedalType::octaver, input, values);
        REQUIRE(dsg::test::allFinite(out));

        // From 0.2 s (the tracker has settled) to the end of the note.
        const double sub = toneEnergy(out, 9600, 57600, f / 2.0);
        const double original = toneEnergy(out, 9600, 57600, f);
        const double ratioDb = 10.0 * std::log10(sub / std::max(original, 1.0e-12));
        std::cout << "  octaver " << f << " Hz: octave down " << ratioDb << " dB above the played note\n";
        INFO(f << " Hz: " << ratioDb << " dB");
        REQUIRE(ratioDb > 12.0);
    }
}

TEST_CASE("Octaver: follows note changes (legato) and an octave up doubles the note", "[pedals][pitch]")
{
    // E1, then B1, then E2, each 0.6 s, no gap.
    std::vector<float> input(3 * 28800, 0.0f);
    const double notes[] { 41.2, 61.74, 82.41 };

    for (size_t k = 0; k < 3; ++k)
        addString(input, notes[k], k * 28800, 0.6);

    const auto down = runPedal(PedalType::octaver, input, defaults(PedalType::octaver, { { "oct_down", 100.0f }, { "oct_up", 0.0f }, { "oct_dry", 0.0f } }));

    for (size_t k = 0; k < 3; ++k)
    {
        const size_t from = k * 28800 + 7200, to = (k + 1) * 28800; // 150 ms after each change
        const double ratioDb = 10.0 * std::log10(toneEnergy(down, from, to, notes[k] / 2.0) / std::max(toneEnergy(down, from, to, notes[k]), 1.0e-12));
        INFO(notes[k] << " Hz: " << ratioDb << " dB");
        REQUIRE(ratioDb > 12.0);
    }

    std::vector<float> a(48000, 0.0f);
    addString(a, 110.0, 0, 1.0);
    const auto up = runPedal(PedalType::octaver, a, defaults(PedalType::octaver, { { "oct_down", 0.0f }, { "oct_up", 100.0f }, { "oct_dry", 0.0f } }));
    const double upDb = 10.0 * std::log10(toneEnergy(up, 9600, 48000, 220.0) / std::max(toneEnergy(up, 9600, 48000, 110.0), 1.0e-12));
    INFO("octave up: " << upDb << " dB");
    REQUIRE(upDb > 6.0); // rectified, like the classic octave-up pedals: some of the played note stays
}

TEST_CASE("Pitch shifter (whammy): toe down shifts by the interval from E1 up; heel down is the dry guitar", "[pedals][pitch]")
{
    struct Case
    {
        double frequency;
        float intervalIndex, semitones;
    };

    // Interval choices: 0 "+2 Oct", 1 "+1 Oct", 2 "+5th", 3 "+4th", 4 "-2nd", 5 "-4th", 6 "-5th", 7 "-1 Oct", 8 "-2 Oct".
    for (const auto& c : { Case { 41.2, 1, 12 }, Case { 46.25, 1, 12 }, Case { 41.2, 2, 7 }, Case { 82.41, 7, -12 }, Case { 82.41, 1, 12 },
                           Case { 110.0, 0, 24 }, Case { 196.0, 6, -7 }, Case { 329.6, 4, -2 }, Case { 523.3, 1, 12 } })
    {
        std::vector<float> input(57600, 0.0f);
        addString(input, c.frequency, 0, 1.2);
        const auto out = runPedal(PedalType::pitchShifter, input,
                                  defaults(PedalType::pitchShifter, { { "yowl_position", 100.0f }, { "yowl_interval", c.intervalIndex } }));
        REQUIRE(dsg::test::allFinite(out));

        const double target = c.frequency * std::pow(2.0, c.semitones / 12.0);
        const double atTarget = toneEnergy(out, 9600, 57600, target);
        const double played = toneEnergy(out, 9600, 57600, c.frequency);
        const double nearby = std::max(toneEnergy(out, 9600, 57600, target * std::pow(2.0, 1.0 / 24.0)),
                                       toneEnergy(out, 9600, 57600, target * std::pow(2.0, -1.0 / 24.0)));
        const double overPlayed = 10.0 * std::log10(atTarget / std::max(played, 1.0e-12));
        const double overNearby = 10.0 * std::log10(atTarget / std::max(nearby, 1.0e-12));
        std::cout << "  whammy " << c.frequency << " Hz " << c.semitones << " st: " << overPlayed << " dB over the played note, "
                  << overNearby << " dB over a quarter-tone either side\n";
        INFO(c.frequency << " Hz, " << c.semitones << " st");

        if (c.semitones < -12.0f || target < 30.0)
            continue; // below 30 Hz the result is felt more than heard; just keep it finite

        // A whole octave down puts the string's second harmonic right on the played note, so that check means nothing there.
        if (c.semitones != -12.0f)
            REQUIRE(overPlayed > 15.0);

        REQUIRE(overNearby > 10.0);
    }

    // Heel down: the guitar itself, with no delay.
    std::vector<float> input(24000, 0.0f);
    addString(input, 82.41, 0, 0.5);
    const auto heel = runPedal(PedalType::pitchShifter, input, defaults(PedalType::pitchShifter, { { "yowl_position", 0.0f } }));
    REQUIRE(dsg::test::maxAbsDifference(heel, input) < 1.0e-6f);
}

TEST_CASE("Shimmer reverb: the tail climbs an octave", "[pedals][pitch]")
{
    // A 330 Hz note for half a second, then the tail.
    std::vector<float> input(48000 * 4, 0.0f);

    for (size_t i = 0; i < 24000; ++i)
        input[i] = 0.2f * (float) std::sin(2.0 * std::numbers::pi * 330.0 * (double) i / 48000.0);

    const auto settings = [](float mode)
    {
        return defaults(PedalType::reverb, { { "reverb_mode", mode }, { "reverb_decay", 4.0f }, { "reverb_mix", 100.0f }, { "reverb_damping", 2.0f } });
    };

    const auto hall = runPedal(PedalType::reverb, input, settings(1.0f));
    const auto shimmer = runPedal(PedalType::reverb, input, settings(3.0f));
    REQUIRE(dsg::test::allFinite(shimmer));

    // In the tail (1 to 3 s): the octave above, against the note, compared with the plain hall.
    const auto octaveOverNote = [](const std::vector<float>& x)
    {
        return 10.0 * std::log10(toneEnergy(x, 48000, 144000, 660.0) / std::max(toneEnergy(x, 48000, 144000, 330.0), 1.0e-12));
    };

    std::cout << "  hall: octave " << octaveOverNote(hall) << " dB against the note; shimmer: " << octaveOverNote(shimmer) << " dB\n";
    REQUIRE(octaveOverNote(shimmer) > octaveOverNote(hall) + 15.0);
    REQUIRE(octaveOverNote(shimmer) > -6.0);
}

//==============================================================================
namespace
{
/** The looper on its own, fed in blocks; commands go in between blocks, as the plugin does. */
struct LooperBench
{
    std::unique_ptr<dsg::Pedal> looper = dsg::createPedal(PedalType::looper);
    std::array<float, dsg::Pedal::maxParameters> values = defaults(PedalType::looper);
    dsg::PedalContext context;
    static constexpr int block = 128;

    LooperBench() { looper->prepare(48000.0, 512); }

    void command(dsg::LooperCommand c) { looper->looperCommand(c); }

    static float rms(const std::vector<float>& data, size_t start = 4800)
    {
        double sum = 0.0;

        for (size_t i = start; i < data.size(); ++i)
            sum += (double) data[i] * data[i];

        return (float) std::sqrt(sum / (double) (data.size() - start));
    }
    dsg::LooperStatus status() const { return looper->getLooperStatus(); }

    /** Plays `input` (mono, or the same on both sides) through the looper; returns the left and the right channel. */
    std::pair<std::vector<float>, std::vector<float>> run(const std::vector<float>& input, int numChannels = 1)
    {
        std::vector<float> left(input), right(input);

        for (size_t start = 0; start < input.size(); start += block)
        {
            const int n = (int) std::min((size_t) block, input.size() - start);
            float* channels[] = { left.data() + start, right.data() + start };
            looper->setParameters(values.data());
            looper->process(channels, numChannels, n, context);
        }

        return { left, right };
    }
};
} // namespace

TEST_CASE("Looper: records, then plays the loop over and over with no click at the seam", "[pedals][looper]")
{
    LooperBench b;
    REQUIRE(b.status().state == dsg::LooperStatus::State::empty);
    const auto silence = std::vector<float>(48000, 0.0f);
    REQUIRE(peak(b.run(silence).first) == 0.0f); // empty: the guitar passes, nothing added

    // One second of a 220 Hz tone (a whole number of cycles, so the seam is a clean join).
    b.command(dsg::LooperCommand::recordPlayDub);
    const auto tone = sine(220.0, 1.0);
    const auto whileRecording = b.run(tone).first;
    REQUIRE(dsg::test::maxAbsDifference(whileRecording, tone) < 1.0e-6f); // recording: you hear only yourself
    REQUIRE(b.status().state == dsg::LooperStatus::State::recording);

    b.command(dsg::LooperCommand::recordPlayDub);
    REQUIRE(b.status().state == dsg::LooperStatus::State::playing);
    REQUIRE(b.status().lengthSeconds == Catch::Approx(1.0).margin(0.01));

    // With the guitar silent, the loop plays: the tone again, twice, and no step at the seam.
    const auto played = b.run(std::vector<float>(96000, 0.0f)).first;
    REQUIRE(peak(played, 4800) == Catch::Approx(0.25f).margin(0.01f));
    REQUIRE(std::abs(played[48000 + 24000] - played[24000]) < 1.0e-4f); // the second pass equals the first
    REQUIRE(largestStep(played, 10) < 0.01f);                           // a 220 Hz tone steps under 0.0073 per sample

    // Level turns the loop down.
    b.values[0] = -6.0f;
    const auto quieter = b.run(std::vector<float>(48000, 0.0f)).first;
    REQUIRE(peak(quieter, 4800) == Catch::Approx(0.25f * 0.501f).margin(0.01f));
}

TEST_CASE("Looper: overdub adds a layer; undo takes it off and redo puts it back; stop, play and clear", "[pedals][looper]")
{
    LooperBench b;
    const auto tone = sine(220.0, 1.0);
    b.command(dsg::LooperCommand::recordPlayDub);
    b.run(tone);
    b.command(dsg::LooperCommand::recordPlayDub); // play
    REQUIRE_FALSE(b.status().canUndo);            // the first take is cleared, not undone
    b.run(std::vector<float>(24000, 0.0f));       // half a second: the next tap is not a double tap

    // Overdub a second tone (660 Hz) for one whole loop. The first 0.4 s wait for the gesture, then go in where they were played.
    b.command(dsg::LooperCommand::recordPlayDub);
    REQUIRE(b.status().state == dsg::LooperStatus::State::overdubbing);
    b.run(sine(660.0, 1.0, 48000.0, 0.2f));
    b.command(dsg::LooperCommand::recordPlayDub); // back to playing
    REQUIRE(b.status().canUndo);

    const auto silence = std::vector<float>(48000, 0.0f);
    const float bothLayers = std::sqrt(0.25f * 0.25f / 2.0f + 0.2f * 0.2f / 2.0f), firstTake = 0.25f / std::sqrt(2.0f);
    REQUIRE(LooperBench::rms(b.run(silence).first) == Catch::Approx(bothLayers).margin(0.005f)); // the two layers

    b.command(dsg::LooperCommand::undo);
    b.run(std::vector<float>(1024, 0.0f)); // the swap fades in 4 ms
    REQUIRE(b.status().undone);
    REQUIRE(LooperBench::rms(b.run(silence).first) == Catch::Approx(firstTake).margin(0.005f)); // only the first take

    b.command(dsg::LooperCommand::undo); // redo
    b.run(std::vector<float>(1024, 0.0f));
    REQUIRE_FALSE(b.status().undone);
    REQUIRE(LooperBench::rms(b.run(silence).first) == Catch::Approx(bothLayers).margin(0.005f));

    // Stop: the guitar alone (after a 4 ms fade). Play: from the start.
    b.command(dsg::LooperCommand::stop);
    b.run(std::vector<float>(24000, 0.0f));
    REQUIRE(b.status().state == dsg::LooperStatus::State::stopped);
    REQUIRE(peak(b.run(silence).first) == 0.0f);
    b.command(dsg::LooperCommand::recordPlayDub);
    REQUIRE(b.status().positionSeconds == 0.0);
    REQUIRE(LooperBench::rms(b.run(silence).first) == Catch::Approx(bothLayers).margin(0.005f));

    // Clear: empty again.
    b.command(dsg::LooperCommand::clear);
    b.run(std::vector<float>(1024, 0.0f));
    REQUIRE(b.status().state == dsg::LooperStatus::State::empty);
    REQUIRE(peak(b.run(silence).first) == 0.0f);
}

TEST_CASE("Looper: a mono loop plays on both sides; the loop survives the host preparing again", "[pedals][looper]")
{
    LooperBench b;
    b.command(dsg::LooperCommand::recordPlayDub);
    b.run(sine(220.0, 0.5));
    b.command(dsg::LooperCommand::recordPlayDub);

    const auto [left, right] = b.run(std::vector<float>(24000, 0.0f), 2);
    REQUIRE(peak(right, 2400) == Catch::Approx(0.25f).margin(0.01f));
    REQUIRE(dsg::test::maxAbsDifference(left, right) < 1.0e-6f);

    b.looper->prepare(48000.0, 1024); // same rate: kept
    b.looper->reset();
    REQUIRE(b.status().lengthSeconds == Catch::Approx(0.5).margin(0.01));
    REQUIRE(peak(b.run(std::vector<float>(24000, 0.0f)).first, 2400) == Catch::Approx(0.25f).margin(0.01f));

    // Too short to be a loop (a double tap): nothing is kept.
    LooperBench tap;
    tap.command(dsg::LooperCommand::recordPlayDub);
    tap.run(sine(220.0, 0.01));
    tap.command(dsg::LooperCommand::recordPlayDub);
    REQUIRE(tap.status().state == dsg::LooperStatus::State::empty);
}

TEST_CASE("Looper footswitch: two taps stop, holding undoes or clears, and a cancelled overdub leaves no trace", "[pedals][looper]")
{
    const auto silence = [](double seconds) { return std::vector<float>((size_t) (seconds * 48000.0), 0.0f); };
    const auto press = [](LooperBench& b) { b.command(dsg::LooperCommand::press); b.command(dsg::LooperCommand::release); };

    // Two quick taps from empty: nothing kept.
    {
        LooperBench b;
        press(b);
        b.run(sine(220.0, 0.2));
        press(b);
        REQUIRE(b.status().state == dsg::LooperStatus::State::empty);
    }

    LooperBench b;
    press(b); // record
    b.run(sine(220.0, 1.0));
    press(b); // play
    b.run(silence(0.5));
    const float firstTake = 0.25f / std::sqrt(2.0f);

    // Two quick taps while playing: stop, and the 0.2 s played between them never reaches the loop.
    press(b);
    REQUIRE(b.status().state == dsg::LooperStatus::State::overdubbing); // shown at once
    b.run(sine(660.0, 0.2, 48000.0, 0.5f));
    press(b);
    REQUIRE(b.status().state == dsg::LooperStatus::State::stopped);
    b.run(silence(0.5));
    press(b); // play again
    REQUIRE(LooperBench::rms(b.run(silence(1.0)).first) == Catch::Approx(firstTake).margin(0.005f));

    // An overdub (a tap, let go): it goes in after 0.4 s, with what was played from the tap on.
    press(b);
    b.run(sine(660.0, 1.0, 48000.0, 0.2f));
    press(b); // back to playing
    b.run(silence(0.5));
    const float bothLayers = std::sqrt(0.25f * 0.25f / 2.0f + 0.2f * 0.2f / 2.0f);
    REQUIRE(LooperBench::rms(b.run(silence(1.0)).first) == Catch::Approx(bothLayers).margin(0.005f));

    // Held for a second while playing: no new overdub, and the last layer comes off.
    b.command(dsg::LooperCommand::press);
    b.run(sine(440.0, 1.1, 48000.0, 0.3f)); // played while holding: not kept
    b.command(dsg::LooperCommand::release);
    b.run(silence(0.1));
    REQUIRE(b.status().undone);
    REQUIRE(b.status().state == dsg::LooperStatus::State::playing);
    REQUIRE(LooperBench::rms(b.run(silence(1.0)).first) == Catch::Approx(firstTake).margin(0.005f));

    // Stopped, then held: cleared.
    press(b);
    b.run(silence(0.1));
    press(b); // double tap: stop
    b.run(silence(0.5));
    b.command(dsg::LooperCommand::press);
    b.run(silence(1.1));
    b.command(dsg::LooperCommand::release);
    b.run(silence(0.1));
    REQUIRE(b.status().state == dsg::LooperStatus::State::empty);
}

//==============================================================================
namespace
{
/**
    How much of a pedal's output is aliasing: a held high note (a sine) through it, the power away from
    the note's harmonics against the power on them, in dB (Blackman-Harris window, 32768 points).
*/
float aliasingDb(PedalType type, std::initializer_list<std::pair<const char*, float>> settings, double frequency, float amplitude)
{
    constexpr int order = 15, size = 1 << order;
    const double rate = 48000.0;
    const auto in = sine(frequency, 1.5, rate, amplitude);
    const auto out = runPedal(type, in, defaults(type, settings), rate);

    std::vector<float> data(2 * size, 0.0f);
    std::copy(out.end() - size, out.end(), data.begin());
    juce::dsp::WindowingFunction<float>(size, juce::dsp::WindowingFunction<float>::blackmanHarris, false).multiplyWithWindowingTable(data.data(), size);
    juce::dsp::FFT(order).performFrequencyOnlyForwardTransform(data.data());

    double onHarmonics = 0.0, elsewhere = 0.0;
    const double binHz = rate / size;

    for (int bin = (int) (20.0 / binHz); bin < (int) (20000.0 / binHz); ++bin)
    {
        const double hz = bin * binHz;
        const double harmonic = std::round(hz / frequency);
        const bool nearHarmonic = harmonic >= 1.0 && std::abs(hz - harmonic * frequency) < 6.0 * binHz;
        const double power = (double) data[(size_t) bin] * data[(size_t) bin];
        (nearHarmonic ? onHarmonics : elsewhere) += power;
    }

    return (float) (10.0 * std::log10(elsewhere / std::max(onHarmonics, 1.0e-30)));
}
} // namespace

TEST_CASE("Gain pedals keep aliasing low on a high lead note at full gain", "[pedals][aliasing]")
{
    const double e6 = 1318.51;
    const float overdrive = aliasingDb(PedalType::overdrive, { { "od_drive", 10.0f } }, e6, 0.25f);
    const float distortion = aliasingDb(PedalType::distortion, { { "dist_gain", 10.0f } }, e6, 0.25f);
    const float distortionDefault = aliasingDb(PedalType::distortion, {}, e6, 0.25f);
    const float fuzz = aliasingDb(PedalType::fuzz, { { "fuzz_fuzz", 10.0f } }, e6, 0.25f);
    std::cout << "  aliasing at E6: overdrive " << overdrive << " dB, distortion " << distortion << " dB (default " << distortionDefault
              << "), fuzz " << fuzz << " dB\n";

    // Before anti-aliasing (12 Nov 2026): about -49, -40 (default -61) and -36 dB.
    REQUIRE(overdrive < -70.0f);
    REQUIRE(distortion < -65.0f);
    REQUIRE(distortionDefault < -80.0f);
    REQUIRE(fuzz < -45.0f);
}

//==============================================================================
namespace
{
/**
    The largest click a control makes: a steady 220 Hz note through the pedal, the control moved from
    `from` to `to` at 0.5 s; returns the peak above 6 kHz (where a clean note has nothing) in the 100 ms
    after the change, and in `steady` the larger of the same before the change and once the new setting
    has settled (a square tremolo has edges of its own).
*/
float clickPeak(PedalType type, const char* id, float from, float to, float& steady, std::initializer_list<std::pair<const char*, float>> settings = {})
{
    const double rate = 48000.0;
    const auto in = sine(220.0, 1.5, rate, 0.1f);
    auto pedal = dsg::createPedal(type);
    pedal->prepare(rate, 512);
    pedal->reset();
    std::vector<float> left(in), right(in);
    dsg::PedalContext context;

    auto values = defaults(type, settings);
    const auto& specs = dsg::describe(type).parameters;
    size_t index = 0;

    for (size_t k = 0; k < specs.size(); ++k)
        if (juce::String(specs[k].id) == id)
            index = k;

    for (size_t position = 0; position < in.size(); position += 128)
    {
        values[index] = position < (size_t) (0.5 * rate) ? from : to;
        const int n = (int) std::min<size_t>(128, in.size() - position);
        float* channels[] = { left.data() + position, right.data() + position };
        context.cleanInput = in.data() + position;
        pedal->setParameters(values.data());
        pedal->setActive(true);
        pedal->process(channels, 2, n, context);
    }

    dsg::Biquad first, second;
    first.setCoefficients(dsg::Biquad::highPass(rate, 6000.0, 0.707));
    second.setCoefficients(dsg::Biquad::highPass(rate, 6000.0, 0.707));
    float before = 0.0f, after = 0.0f, settled = 0.0f;

    for (size_t i = 0; i < left.size(); ++i)
    {
        const float high = std::abs(second.processSample(first.processSample(0.5f * (left[i] + right[i]))));

        if (i >= (size_t) (0.3 * rate) && i < (size_t) (0.5 * rate))
            before = std::max(before, high);
        else if (i >= (size_t) (0.5 * rate) && i < (size_t) (0.6 * rate))
            after = std::max(after, high);
        else if (i >= (size_t) (1.0 * rate))
            settled = std::max(settled, high);
    }

    steady = std::max(before, settled);
    return after;
}
} // namespace

TEST_CASE("Moving a control or a switch never clicks", "[pedals][clicks]")
{
    struct Case
    {
        PedalType type;
        const char* id;
        float from, to;
    };

    const Case cases[] {
        { PedalType::compressor, "comp_sustain", 0.0f, 10.0f },
        { PedalType::phaser, "phaser_stages", 0.0f, 4.0f },
        { PedalType::tremolo, "trem_wave", 0.0f, 2.0f },
        { PedalType::digitalDelay, "delay_feedback", 0.0f, 90.0f },
        { PedalType::digitalDelay, "delay_pingpong", 0.0f, 1.0f },
        { PedalType::tapeDelay, "tape_wow", 0.0f, 10.0f },
        { PedalType::reverb, "reverb_decay", 1.0f, 8.0f },
    };

    for (const auto& c : cases)
    {
        float steady = 0.0f;
        const float click = clickPeak(c.type, c.id, c.from, c.to, steady);
        const float clickDb = juce::Decibels::gainToDecibels(click, -200.0f);
        std::cout << "  " << c.id << ": " << clickDb << " dBFS above 6 kHz after the change (before: "
                  << juce::Decibels::gainToDecibels(steady, -200.0f) << ")\n";
        INFO(c.id << ": " << clickDb << " dBFS");
        // A -20 dBFS note: a click would be -60 to -30 dBFS. Nothing more than the settings make anyway.
        REQUIRE(clickDb < std::max(-80.0f, juce::Decibels::gainToDecibels(steady, -200.0f) + 6.0f));
    }
}

TEST_CASE("Compressor: Attack takes about as long as its label says", "[pedals]")
{
    // A quiet note, then a loud one: how long the gain takes to reach 90% of its final reduction.
    const double rate = 48000.0;

    for (const float attackMs : { 3.0f, 10.0f, 30.0f })
    {
        std::vector<float> in((size_t) (1.5 * rate));

        for (size_t i = 0; i < in.size(); ++i)
            in[i] = (i < (size_t) rate ? 0.01f : 0.5f) * (float) std::sin(2.0 * std::numbers::pi * 220.0 * (double) i / rate);

        const auto out = runPedal(PedalType::compressor, in, defaults(PedalType::compressor, { { "comp_attack", attackMs }, { "comp_blend", 100.0f } }), rate);

        // Gain = output / input peak over each 5 ms (a 220 Hz cycle is 4.5 ms).
        const auto gainAt = [&](size_t start)
        {
            float inPeak = 0.0f, outPeak = 0.0f;

            for (size_t i = start; i < start + 240; ++i)
            {
                inPeak = std::max(inPeak, std::abs(in[i]));
                outPeak = std::max(outPeak, std::abs(out[i]));
            }

            return juce::Decibels::gainToDecibels(outPeak / inPeak);
        };

        const float startDb = gainAt((size_t) rate - 240);
        const float endDb = gainAt(in.size() - 240);
        size_t reached = in.size();

        for (size_t start = (size_t) rate; start + 240 < in.size(); start += 48)
        {
            if (gainAt(start) - startDb <= 0.9f * (endDb - startDb))
            {
                reached = start + 120 - (size_t) rate;
                break;
            }
        }

        const double ms = 1000.0 * (double) reached / rate;
        std::cout << "  compressor attack " << attackMs << " ms: 90% in " << ms << " ms\n";
        REQUIRE(ms > 0.5 * attackMs);
        REQUIRE(ms < 2.0 * attackMs + 5.0);
    }
}

//==============================================================================
namespace
{
/** Power of `x[from..to)` at `hz` (Goertzel), Hann-windowed. */
double powerAt(const std::vector<float>& x, size_t from, size_t to, double hz, double rate = 48000.0)
{
    const double w = 2.0 * std::numbers::pi * hz / rate;
    const double coefficient = 2.0 * std::cos(w);
    double s1 = 0.0, s2 = 0.0;
    const double n = (double) (to - from);

    for (size_t i = from; i < to; ++i)
    {
        const double hann = 0.5 - 0.5 * std::cos(2.0 * std::numbers::pi * (double) (i - from) / n);
        const double s = hann * x[i] + coefficient * s1 - s2;
        s2 = s1;
        s1 = s;
    }

    return (s1 * s1 + s2 * s2 - coefficient * s1 * s2) / (n * n);
}

/** One plucked note after 0.3 s of silence, `seconds` long. */
std::vector<float> pluckedNote(double hz, double seconds, float level = 0.35f)
{
    std::vector<float> x((size_t) ((0.3 + seconds) * 48000.0), 0.0f);
    std::mt19937 random(5);
    dsg::test::pluck(x, 48000.0, 0.3, hz, seconds, 6.0, level, 0.6f, random);
    return x;
}
} // namespace

TEST_CASE("Octaver: the sub comes in quickly after a rest, and stays one octave down from E1 to E6", "[pedals][pitch]")
{
    const auto subOnly = defaults(PedalType::octaver, { { "oct_down", 100.0f }, { "oct_dry", 0.0f } });

    // Onset: when the sub reaches half the level it settles at, after the pick.
    for (const double hz : { 41.2, 82.41, 146.83 })
    {
        const auto in = pluckedNote(hz, 1.0);
        const auto out = runPedal(PedalType::octaver, in, subOnly);
        const size_t pick = (size_t) (0.3 * 48000.0), block = 240;

        const auto rmsFrom = [&](size_t start)
        {
            double sum = 0.0;

            for (size_t i = start; i < start + block; ++i)
                sum += (double) out[i] * out[i];

            return std::sqrt(sum / (double) block);
        };

        const double settled = rmsFrom(pick + (size_t) (0.35 * 48000.0));
        double onsetMs = 1000.0;

        for (size_t start = pick; start + block < out.size(); start += 48)
        {
            if (rmsFrom(start) >= 0.5 * settled)
            {
                onsetMs = 1000.0 * (double) (start + block / 2 - pick) / 48000.0;
                break;
            }
        }

        // Any tracker needs two or three periods of a note (a low E1 period is 24 ms); before 12 Nov 2026 it took 60 to 96 ms.
        const double limitMs = std::max(35.0, 2500.0 / hz + 12.0);
        std::cout << "  octaver onset at " << hz << " Hz: " << onsetMs << " ms (limit " << limitMs << ")\n";
        INFO(hz << " Hz: " << onsetMs << " ms");
        REQUIRE(onsetMs < limitMs);
    }

    // Chromatic-ish from E1 to E6: the sub at f/2, nothing at f/4.
    for (const double hz : { 41.2, 61.74, 82.41, 110.0, 164.81, 246.94, 329.63, 440.0, 659.26, 880.0, 1174.66, 1318.51 })
    {
        const auto in = pluckedNote(hz, 0.8);
        const auto out = runPedal(PedalType::octaver, in, subOnly);
        const size_t from = (size_t) (0.5 * 48000.0), to = (size_t) (1.0 * 48000.0);

        // The string's real pitch (a plucked string is a little off its nominal note, more so up high).
        double played = hz, playedPower = 0.0;

        for (double cents = -40.0; cents <= 40.0; cents += 0.5)
        {
            const double f = hz * std::pow(2.0, cents / 1200.0);

            if (const double power = powerAt(in, from, to, f); power > playedPower)
            {
                playedPower = power;
                played = f;
            }
        }

        const double half = powerAt(out, from, to, played / 2.0), quarter = powerAt(out, from, to, played / 4.0);
        const double ratioDb = 10.0 * std::log10(half / std::max(quarter, 1.0e-30));
        std::cout << "  octaver " << hz << " Hz: f/2 over f/4 " << ratioDb << " dB\n";
        INFO(hz << " Hz: f/2 over f/4 " << ratioDb << " dB");
        REQUIRE(ratioDb > 20.0);
    }
}

TEST_CASE("Whammy: octaves up and down are in tune on plucked notes from E2 to E5", "[pedals][pitch]")
{
    // Interval choices: 1 = +1 octave, 7 = -1 octave, 8 = -2 octaves.
    for (const auto& [choice, multiplier] : { std::pair { 1.0f, 2.0 }, std::pair { 7.0f, 0.5 }, std::pair { 8.0f, 0.25 } })
    for (const double hz : { 82.41, 146.83, 246.94, 329.63, 440.0, 659.26 })
    {
        if (hz * multiplier < 30.0)
            continue;

        const auto toeDown = defaults(PedalType::pitchShifter, { { "yowl_position", 100.0f }, { "yowl_interval", choice }, { "yowl_mix", 100.0f } });
        const auto in = pluckedNote(hz, 1.2);
        const auto out = runPedal(PedalType::pitchShifter, in, toeDown);
        const size_t from = (size_t) (0.6 * 48000.0), to = (size_t) (1.4 * 48000.0);

        // The strongest frequency within +/-40 cents, in 0.25-cent steps: of the note played (a plucked
        // string is never exactly at its nominal pitch) and of the octave up.
        const auto strongest = [&](const std::vector<float>& x, double around)
        {
            double bestCents = 0.0, bestPower = 0.0;

            for (double cents = -40.0; cents <= 40.0; cents += 0.25)
            {
                const double power = powerAt(x, from, to, around * std::pow(2.0, cents / 1200.0));

                if (power > bestPower)
                {
                    bestPower = power;
                    bestCents = cents;
                }
            }

            return bestCents;
        };

        const double bestCents = strongest(out, multiplier * hz) - strongest(in, hz);
        std::cout << "  whammy x" << multiplier << " at " << hz << " Hz: " << bestCents << " cents\n";
        INFO(hz << " Hz: " << bestCents << " cents");
        REQUIRE(std::abs(bestCents) <= 3.0);
    }
}

TEST_CASE("Octaver: the sub rings on as long as a low note does", "[pedals][pitch]")
{
    // A long, quiet F#1 on an 8-string: the sub must still be there 2.5 s in (it used to stop at about 2.3 s).
    std::vector<float> in((size_t) (4.0 * 48000.0), 0.0f);
    std::mt19937 random(9);
    dsg::test::pluck(in, 48000.0, 0.3, 46.25, 3.6, 8.0, 0.2f, 0.5f, random);
    const auto out = runPedal(PedalType::octaver, in, defaults(PedalType::octaver, { { "oct_down", 100.0f }, { "oct_dry", 0.0f } }));

    const size_t from = (size_t) (2.6 * 48000.0), to = (size_t) (3.1 * 48000.0);
    const double inDb = 10.0 * std::log10(powerAt(in, from, to, 46.25) + 1.0e-30);
    const double subDb = 10.0 * std::log10(powerAt(out, from, to, 46.25 / 2.0) + 1.0e-30);
    std::cout << "  octaver at 2.6 s: note " << inDb << " dB, sub " << subDb << " dB\n";
    REQUIRE(subDb > inDb - 12.0);
}

TEST_CASE("Reverb: the room, hall and shimmer are as loud on the left as on the right", "[pedals]")
{
    std::mt19937 random(11);
    std::normal_distribution<float> noise(0.0f, 0.1f);
    std::vector<float> in(4 * 48000);

    for (auto& v : in)
        v = noise(random);

    for (const float mode : { 0.0f, 1.0f, 3.0f })
    {
        std::vector<float> right;
        const auto left = runPedal(PedalType::reverb, in, defaults(PedalType::reverb, { { "reverb_mode", mode }, { "reverb_mix", 100.0f } }), 48000.0, 128, 2,
                                   &right);
        const float balanceDb = dsg::test::rmsDb(left, 48000) - dsg::test::rmsDb(right, 48000);
        std::cout << "  reverb mode " << mode << ": left - right " << balanceDb << " dB\n";
        REQUIRE(std::abs(balanceDb) < 0.75f); // measured 0.6 / 0.25 / 0.3 dB before the early reflections were evened (12 Nov 2026)
    }
}

TEST_CASE("Every choice of a pedal is on a screen; printed labels never change with the values", "[pedals][ui]")
{
    for (int t = 0; t < dsg::numPedalTypes; ++t)
    {
        const auto type = (PedalType) t;
        const auto& specs = dsg::describe(type).parameters;
        const auto controls = dsg::ui::controlsFor({ type, 0 });
        const auto plain = dsg::ui::lookFor({ type, 0 });

        size_t choices = 0;

        for (const auto& spec : specs)
            if (spec.kind == dsg::PedalParameterSpec::Kind::choice)
                ++choices;

        CAPTURE(dsg::describe(type).displayName);
        CHECK(controls.displays.size() == choices);
        REQUIRE(plain.displays.size() == choices);

        // Each choice, one at a time: the screen shows something different; the printed labels stay.
        for (size_t k = 0; k < specs.size(); ++k)
        {
            if (specs[k].kind != dsg::PedalParameterSpec::Kind::choice)
                continue;

            juce::StringArray shown;

            for (size_t c = 0; c < specs[k].choices.size(); ++c)
            {
                auto values = defaults(type);
                values[k] = (float) c;
                const auto look = dsg::ui::lookFor({ type, 0 }, values.data());

                for (size_t i = 0; i < look.toggles.size(); ++i)
                    CHECK(look.toggles[i].label == plain.toggles[i].label);

                for (size_t i = 0; i < look.displays.size(); ++i)
                    CHECK(look.displays[i].label == plain.displays[i].label);

                for (const auto& display : look.displays)
                    CHECK(display.text.isNotEmpty());

                shown.addIfNotAlreadyThere(look.displays[0].text + "|" + (look.displays.size() > 1 ? look.displays[1].text : juce::String()));
            }

            CHECK(shown.size() == (int) specs[k].choices.size());
        }
    }
}

//==============================================================================
// Milestone 14 pedals
namespace
{
/** Amplitude of one frequency in `signal` (a single DFT bin over a whole number of its periods). */
double amplitudeAt(const std::vector<float>& signal, double frequency, size_t start, double sampleRate = 48000.0)
{
    const auto periods = (size_t) std::floor((double) (signal.size() - start) * frequency / sampleRate);
    const auto length = (size_t) std::round((double) periods * sampleRate / frequency);
    double re = 0.0, im = 0.0;

    for (size_t i = 0; i < length; ++i)
    {
        const double phase = 2.0 * std::numbers::pi * frequency * (double) i / sampleRate;
        re += signal[start + i] * std::cos(phase);
        im += signal[start + i] * std::sin(phase);
    }

    return 2.0 * std::sqrt(re * re + im * im) / (double) length;
}

/** Harmonics 2 to 6 against the fundamental, in dB. */
double harmonicsDb(const std::vector<float>& out, double frequency)
{
    double sum = 0.0;

    for (int h = 2; h <= 6; ++h)
        sum += std::pow(amplitudeAt(out, frequency * h, 24000), 2.0);

    return 10.0 * std::log10(sum + 1.0e-30) - 20.0 * std::log10(amplitudeAt(out, frequency, 24000) + 1.0e-30);
}
} // namespace

TEST_CASE("Sphinx: nearly clean at low gain, more drive as Gain rises, always some clean, an active treble", "[pedals]")
{
    const auto note = sine(220.0, 1.5, 48000.0, 0.3f);
    const auto at = [&](float gain, float treble = 5.0f)
    { return runPedal(PedalType::transparentDrive, note, defaults(PedalType::transparentDrive, { { "sphinx_gain", gain }, { "sphinx_treble", treble } })); };

    const double low = harmonicsDb(at(0.0f), 220.0), middle = harmonicsDb(at(5.0f), 220.0), high = harmonicsDb(at(10.0f), 220.0);
    std::cout << "  sphinx harmonics: gain 0 " << low << " dB, 5 " << middle << " dB, 10 " << high << " dB\n";
    REQUIRE(low < -30.0);     // a clean boost at the bottom
    REQUIRE(middle > low + 6.0);
    REQUIRE(high > middle);
    REQUIRE(high < -3.0);     // the clean path stays in: never a square wave

    // Treble: -8 to +8 dB above about 1.2 kHz, flat at 5.
    const auto bright = sine(5000.0, 1.0, 48000.0, 0.01f);
    const auto trebleDb = [&](float treble)
    {
        const auto out = runPedal(PedalType::transparentDrive, bright,
                                  defaults(PedalType::transparentDrive, { { "sphinx_gain", 0.0f }, { "sphinx_treble", treble } }));
        return dsg::test::rmsDb(out, 24000);
    };

    const double flat = trebleDb(5.0f), up = trebleDb(10.0f), down = trebleDb(0.0f);
    std::cout << "  sphinx treble at 5 kHz: " << down - flat << " / " << up - flat << " dB\n";
    REQUIRE(up - flat == Catch::Approx(8.0).margin(1.5));
    REQUIRE(down - flat == Catch::Approx(-8.0).margin(1.5));
}

TEST_CASE("Old Tom: repeats at the Delay time, darker for long delays, running away at full Feedback, modulated by Depth", "[pedals]")
{
    using P = std::pair<const char*, float>;
    const auto run = [](const std::vector<float>& in, std::initializer_list<P> changes)
    { return runPedal(PedalType::analogDelay, in, defaults(PedalType::analogDelay, changes)); };

    // The first repeat of a click at 0.1 s, 300 ms later.
    {
        const auto out = run(impulse(48000, 4800), { P { "oldtom_blend", 100.0f }, P { "oldtom_depth", 0.0f } });
        const auto loudest = (size_t) std::distance(out.begin(), std::max_element(out.begin(), out.end(), [](float a, float b) { return std::abs(a) < std::abs(b); }));
        std::cout << "  old tom: first repeat at " << (double) (loudest - 4800) / 48.0 << " ms\n";
        REQUIRE((double) (loudest - 4800) / 48.0 == Catch::Approx(300.0).margin(3.0));
    }

    // Long delays are darker: the share of the echo above 4 kHz falls.
    std::mt19937 random(9);
    std::normal_distribution<float> noise(0.0f, 0.1f);
    std::vector<float> burst(48000 * 2, 0.0f);

    for (size_t i = 9600; i < 12000; ++i) // after the pedal's own fade in
        burst[i] = noise(random);

    const auto brightness = [&](float ms)
    {
        auto out = run(burst, { P { "oldtom_delay", ms }, P { "oldtom_blend", 100.0f }, P { "oldtom_feedback", 0.0f }, P { "oldtom_depth", 0.0f } });
        std::vector<float> high(out);
        dsg::Biquad first, second;
        first.setCoefficients(dsg::Biquad::highPass(48000.0, 4000.0));
        second.setCoefficients(dsg::Biquad::highPass(48000.0, 4000.0));
        first.process(high.data(), (int) high.size());
        second.process(high.data(), (int) high.size());

        return dsg::test::rmsDb(high) - dsg::test::rmsDb(out);
    };

    const double shortDelay = brightness(60.0f), longDelay = brightness(550.0f);
    std::cout << "  old tom: above 4 kHz " << shortDelay << " dB at 60 ms, " << longDelay << " dB at 550 ms\n";
    REQUIRE(longDelay < shortDelay - 6.0);

    // Full Feedback runs away: the repeats grow until the overload holds them; the default dies away.
    std::vector<float> longBurst(burst);
    longBurst.resize(48000 * 6, 0.0f);
    const auto tail = [&](float feedback, double from)
    {
        const auto out = run(longBurst, { P { "oldtom_delay", 200.0f }, P { "oldtom_blend", 100.0f }, P { "oldtom_feedback", feedback } });
        return dsg::test::rmsDb(out.data() + (size_t) (from * 48000), 48000);
    };

    const double early = tail(100.0f, 1.0), late = tail(100.0f, 5.0), normal = tail(35.0f, 1.0);
    std::cout << "  old tom: full feedback " << early << " dB at 1 s, " << late << " dB at 5 s; " << normal << " dB at 35%\n";
    REQUIRE(late > early + 3.0); // growing
    REQUIRE(late > -20.0);
    REQUIRE(late < 0.0);         // held by the overload
    REQUIRE(normal < early - 25.0);

    // Depth: the repeats of a steady note wobble in pitch (Vibrato), not at Depth 0.
    const auto note = sine(440.0, 2.0, 48000.0, 0.2f);
    const auto wobble = [&](float depthKnob)
    {
        const auto out = run(note, { P { "oldtom_blend", 100.0f }, P { "oldtom_feedback", 0.0f }, P { "oldtom_depth", depthKnob },
                                     P { "oldtom_rate", 2.0f } });
        // Zero-crossing intervals of the echo: their spread is the pitch wobble.
        std::vector<double> periods;
        size_t last = 0;

        for (size_t i = 48000; i < out.size(); ++i)
            if (out[i - 1] < 0.0f && out[i] >= 0.0f)
            {
                if (last > 0)
                    periods.push_back((double) (i - last));

                last = i;
            }

        const auto [low, high] = std::minmax_element(periods.begin(), periods.end());
        return *high - *low;
    };

    const double still = wobble(0.0f), moving = wobble(10.0f);
    std::cout << "  old tom: period spread " << still << " samples at Depth 0, " << moving << " at Depth 10\n";
    REQUIRE(still <= 2.0);
    REQUIRE(moving > 4.0);
}

namespace
{
/** A bright, steady note (a band-limited sawtooth at 110 Hz) at `amplitude`, from `start` to `end` seconds. */
std::vector<float> sawNote(double seconds, double start, double end, float amplitude, std::vector<float> into = {})
{
    if (into.empty())
        into.assign((size_t) (seconds * 48000.0), 0.0f);

    for (size_t i = (size_t) (start * 48000.0); i < (size_t) (end * 48000.0) && i < into.size(); ++i)
    {
        const double t = (double) i / 48000.0;
        double v = 0.0;

        for (int h = 1; h <= 30; ++h)
            v += std::sin(2.0 * std::numbers::pi * 110.0 * h * t) / h;

        into[i] += amplitude * (float) v * 0.5f;
    }

    return into;
}

/** Share of the energy above `hz` (1 kHz by default), in dB, over [from, to) seconds. */
double brightnessDb(const std::vector<float>& out, double from, double to, double hz = 1000.0)
{
    std::vector<float> part(out.begin() + (long) (from * 48000.0), out.begin() + (long) (to * 48000.0));
    std::vector<float> high(part);
    dsg::Biquad first, second;
    first.setCoefficients(dsg::Biquad::highPass(48000.0, hz));
    second.setCoefficients(dsg::Biquad::highPass(48000.0, hz));
    first.process(high.data(), (int) high.size());
    second.process(high.data(), (int) high.size());
    return dsg::test::rmsDb(high) - dsg::test::rmsDb(part);
}
} // namespace

TEST_CASE("Snarl and Meow: harder playing sweeps the filter (the other way with Down), Hi is brighter", "[pedals]")
{
    for (const auto type : { PedalType::envelopeFilter, PedalType::optoFilter })
    {
        const auto& d = dsg::describe(type);
        const juce::String prefix = type == PedalType::envelopeFilter ? "snarl_" : "meow_";
        INFO(d.displayName);

        const auto values = [&](bool down, bool high)
        {
            auto v = defaults(type);

            for (size_t k = 0; k < d.parameters.size(); ++k)
            {
                if (juce::String(d.parameters[k].id) == prefix + "down") v[k] = down ? 1.0f : 0.0f;
                if (juce::String(d.parameters[k].id) == prefix + "range") v[k] = high ? 1.0f : 0.0f;
            }

            return v;
        };

        const auto soft = sawNote(1.0, 0.1, 1.0, 0.01f), loud = sawNote(1.0, 0.1, 1.0, 0.25f);
        const auto bright = [&](const std::vector<float>& in, bool down, bool high, double hz = 1000.0)
        { return brightnessDb(runPedal(type, in, values(down, high)), 0.3, 0.8, hz); };

        const double upSoft = bright(soft, false, false), upLoud = bright(loud, false, false);
        const double downSoft = bright(soft, true, false), downLoud = bright(loud, true, false);
        const double lo = bright(loud, false, false, 2500.0), hi = bright(loud, false, true, 2500.0); // Lo peaks at 1.5 kHz, Hi at 3.5
        std::cout << "  " << d.displayName << ": up " << upSoft << " -> " << upLoud << " dB, down " << downSoft << " -> " << downLoud
                  << " dB, range lo " << lo << " hi " << hi << " dB\n";
        REQUIRE(upLoud > upSoft + 3.0);
        REQUIRE(downLoud < downSoft - 3.0);
        REQUIRE(hi > lo + 2.0);
    }
}

TEST_CASE("Meow: the photocell remembers a loud note for a while; Snarl lets go at once", "[pedals]")
{
    // A loud note, then (from 0.6 s) a soft one: just after the change, Meow's filter is still more open than
    // a second later; Snarl's has already closed.
    auto in = sawNote(2.2, 0.1, 0.6, 0.25f);
    in = sawNote(2.2, 0.6, 2.2, 0.01f, in);
    const auto change = [&](PedalType type)
    {
        const auto out = runPedal(type, in, defaults(type));
        return brightnessDb(out, 0.7, 0.85) - brightnessDb(out, 1.9, 2.1);
    };

    const double meow = change(PedalType::optoFilter), snarl = change(PedalType::envelopeFilter);
    std::cout << "  after a loud note: Meow " << meow << " dB brighter than later, Snarl " << snarl << " dB\n";
    REQUIRE(meow > 2.0);
    REQUIRE(meow > snarl + 1.5);
}

TEST_CASE("Stalk: notes swell in over Attack and fade over Decay; Poly swells a new note without dipping the others; Fuzz", "[pedals]")
{
    using P = std::pair<const char*, float>;
    const auto run = [](const std::vector<float>& in, std::initializer_list<P> changes)
    { return runPedal(PedalType::attackDecay, in, defaults(PedalType::attackDecay, changes)); };

    // A held note from 0.2 s: the pick attack is gone and the note rises over the Attack time.
    const auto note = sawNote(2.0, 0.2, 2.0, 0.2f);
    {
        const auto out = run(note, { P { "stalk_attack", 400.0f }, P { "stalk_decay", 8000.0f } });
        const double start = dsg::test::rmsDb(out.data() + (size_t) (0.2 * 48000), 960) - dsg::test::rmsDb(note.data() + (size_t) (0.2 * 48000), 960);
        const double middle = dsg::test::rmsDb(out.data() + (size_t) (0.38 * 48000), 960);
        const double full = dsg::test::rmsDb(out.data() + (size_t) (0.7 * 48000), 960);
        std::cout << "  stalk: first 20 ms " << start << " dB against the note; " << middle << " dB half way, " << full << " dB swelled\n";
        REQUIRE(start < -20.0);
        REQUIRE(middle < full - 3.0);
        REQUIRE(middle > full - 20.0);
    }

    // Decay 200 ms: the held note is gone a second later.
    {
        const auto out = run(note, { P { "stalk_attack", 50.0f }, P { "stalk_decay", 200.0f } });
        const double peakDb = dsg::test::rmsDb(out.data() + (size_t) (0.26 * 48000), 960);
        const double later = dsg::test::rmsDb(out.data() + (size_t) (1.2 * 48000), 960);
        std::cout << "  stalk: decay 200 ms, " << peakDb << " dB swelled, " << later << " dB a second later\n";
        REQUIRE(later < peakDb - 40.0);
    }

    // A low note held, a high one from 1 s: Mono starts the swell again for both, Poly leaves the low one be.
    std::vector<float> chord((size_t) (2.0 * 48000), 0.0f);

    for (size_t i = (size_t) (0.1 * 48000); i < chord.size(); ++i)
        chord[i] += 0.2f * (float) std::sin(2.0 * std::numbers::pi * 82.4 * (double) i / 48000.0);

    for (size_t i = 48000; i < chord.size(); ++i) // a picked note: a strong attack that dies down
    {
        const double t = (double) (i - 48000) / 48000.0;
        chord[i] += (float) ((0.15 + 0.5 * std::exp(-t / 0.15)) * std::sin(2.0 * std::numbers::pi * 2637.0 * t));
    }

    const auto lowDip = [&](float poly)
    {
        auto out = run(chord, { P { "stalk_attack", 300.0f }, P { "stalk_decay", 8000.0f }, P { "stalk_poly", poly } });
        dsg::Biquad lp;
        lp.setCoefficients(dsg::Biquad::lowPass(48000.0, 200.0));
        lp.process(out.data(), (int) out.size());
        return dsg::test::rmsDb(out.data() + (size_t) (1.02 * 48000), 2400) - dsg::test::rmsDb(out.data() + (size_t) (0.9 * 48000), 2400);
    };

    const double mono = lowDip(0.0f), poly = lowDip(1.0f);
    std::cout << "  stalk: the low note when a high one starts: mono " << mono << " dB, poly " << poly << " dB\n";
    REQUIRE(mono < -10.0);
    REQUIRE(poly > -3.0);

    // Fuzz on: a rich, sustained note.
    const auto sineNote = sine(220.0, 1.5, 48000.0, 0.2f);
    const double clean = harmonicsDb(run(sineNote, { P { "stalk_attack", 20.0f }, P { "stalk_decay", 8000.0f } }), 220.0);
    const double fuzzed = harmonicsDb(run(sineNote, { P { "stalk_attack", 20.0f }, P { "stalk_decay", 8000.0f }, P { "stalk_fuzz_on", 1.0f } }), 220.0);
    std::cout << "  stalk: harmonics " << clean << " dB clean, " << fuzzed << " dB with the fuzz\n";
    REQUIRE(fuzzed > clean + 20.0);
}

TEST_CASE("Old Tom, Sync: the delay snaps to the note value nearest the knob at the tempo", "[pedals]")
{
    // The context's tempo is 120 BPM. Knob at 300 ms: the quarter-note triplet (333 ms) is nearest in ratio;
    // at 480 ms the quarter (500 ms); at 130 ms the sixteenth (125 ms); at 260 ms the eighth (250 ms).
    for (const auto [knob, expected] : { std::pair { 300.0f, 333.3 }, std::pair { 480.0f, 500.0 }, std::pair { 130.0f, 125.0 },
                                         std::pair { 260.0f, 250.0 } })
    {
        const auto out = runPedal(PedalType::analogDelay, impulse(48000, 4800),
                                  defaults(PedalType::analogDelay, { { "oldtom_delay", knob }, { "oldtom_sync", 1.0f }, { "oldtom_blend", 100.0f },
                                                                     { "oldtom_depth", 0.0f }, { "oldtom_feedback", 0.0f } }));
        const auto loudest = (size_t) std::distance(out.begin(), std::max_element(out.begin(), out.end(), [](float a, float b) { return std::abs(a) < std::abs(b); }));
        INFO("knob " << knob);
        REQUIRE((double) (loudest - 4800) / 48.0 == Catch::Approx(expected).margin(4.0));
    }
}

TEST_CASE("Stalk, Loop: a held note pulses by itself; without it the note swells once", "[pedals]")
{
    const auto note = sawNote(3.0, 0.2, 3.0, 0.2f);
    const auto dips = [&](float loop)
    {
        const auto out = runPedal(PedalType::attackDecay, note,
                                  defaults(PedalType::attackDecay, { { "stalk_attack", 40.0f }, { "stalk_decay", 300.0f }, { "stalk_loop", loop } }));
        // Count the times the level (10 ms windows) falls 15 dB below the loudest after the first second.
        std::vector<double> level;

        for (size_t s = 48000; s + 480 <= out.size(); s += 480)
            level.push_back(dsg::test::rmsDb(out.data() + s, 480));

        const double top = *std::max_element(level.begin(), level.end());
        int count = 0;
        bool low = false;

        for (const double l : level)
        {
            const bool now = l < top - 15.0;
            count += now && ! low ? 1 : 0;
            low = now;
        }

        return std::pair { count, top };
    };

    const auto [looping, loopTop] = dips(1.0f);
    const auto [once, onceTop] = dips(0.0f);
    std::cout << "  stalk loop: " << looping << " pulses in 2 s (top " << loopTop << " dB); without: top " << onceTop << " dB\n";
    REQUIRE(looping >= 6);   // a cycle every 190 ms or so
    REQUIRE(looping <= 16);
    REQUIRE(loopTop > -40.0);
    REQUIRE(onceTop < -60.0); // the single swell has long died away
    juce::ignoreUnused(once);
}
