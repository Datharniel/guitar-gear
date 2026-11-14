#include "engine/Pedalboard.h"

namespace dsg
{

namespace
{
constexpr double bypassFadeSeconds = 0.01;
constexpr double layoutFadeSeconds = 0.005;
} // namespace

//==============================================================================
BoardLayout BoardLayout::defaultLayout()
{
    return {};
}

BoardLayout BoardLayout::allPedals()
{
    BoardLayout layout;

    for (auto type : { PedalType::wah, PedalType::envelopeFilter, PedalType::optoFilter, PedalType::attackDecay, PedalType::capture, PedalType::pitchShifter, PedalType::octaver, PedalType::compressor, PedalType::fuzz, PedalType::distortion,
                       PedalType::overdrive, PedalType::transparentDrive, PedalType::boost, PedalType::gate })
        layout.place(type, PedalZone::pre, numPedalUnits);

    for (auto type : { PedalType::volume, PedalType::graphicEq, PedalType::chorus, PedalType::phaser,
                       PedalType::flanger, PedalType::vibrato, PedalType::tremolo, PedalType::tapeDelay, PedalType::analogDelay,
                       PedalType::digitalDelay, PedalType::reverb, PedalType::space, PedalType::looper })
        layout.place(type, PedalZone::post, numPedalUnits);

    return layout;
}

bool BoardLayout::contains(PedalUnit unit) const noexcept
{
    return zoneOf(unit).has_value();
}

std::optional<PedalZone> BoardLayout::zoneOf(PedalUnit unit) const noexcept
{
    const auto u = (std::int8_t) unit.index();

    for (int i = 0; i < numPre; ++i)
        if (pre[(size_t) i] == u)
            return PedalZone::pre;

    for (int i = 0; i < numPost; ++i)
        if (post[(size_t) i] == u)
            return PedalZone::post;

    return std::nullopt;
}

std::optional<PedalUnit> BoardLayout::freeCopy(PedalType type) const noexcept
{
    for (int copy = 0; copy < describe(type).maxCopies; ++copy)
        if (! contains({ type, copy }))
            return PedalUnit { type, copy };

    return std::nullopt;
}

int BoardLayout::countOf(PedalType type) const noexcept
{
    int count = 0;

    for (int copy = 0; copy < maxPedalCopies; ++copy)
        if (contains({ type, copy }))
            ++count;

    return count;
}

void BoardLayout::remove(PedalUnit unit) noexcept
{
    const auto u = (std::int8_t) unit.index();
    const auto erase = [u](std::array<std::int8_t, numPedalUnits>& list, int& count)
    {
        for (int i = 0; i < count; ++i)
        {
            if (list[(size_t) i] == u)
            {
                for (int j = i; j < count - 1; ++j)
                    list[(size_t) j] = list[(size_t) j + 1];

                --count;
                return;
            }
        }
    };

    erase(pre, numPre);
    erase(post, numPost);
}

void BoardLayout::place(PedalUnit unit, PedalZone zone, int position) noexcept
{
    if (! unitExists(unit))
        return;

    remove(unit);
    auto& list = zone == PedalZone::pre ? pre : post;
    auto& count = zone == PedalZone::pre ? numPre : numPost;
    position = std::clamp(position, 0, count);

    for (int j = count; j > position; --j)
        list[(size_t) j] = list[(size_t) j - 1];

    list[(size_t) position] = (std::int8_t) unit.index();
    ++count;
}

juce::var BoardLayout::toVar() const
{
    const auto names = [](std::span<const std::int8_t> list)
    {
        juce::Array<juce::var> result;

        for (auto u : list)
            result.add(unitInfo(PedalUnit::fromIndex(u)).key);

        return juce::var(result);
    };

    auto object = std::make_unique<juce::DynamicObject>();
    object->setProperty("pre", names(zone(PedalZone::pre)));
    object->setProperty("post", names(zone(PedalZone::post)));
    return juce::var(object.release());
}

BoardLayout BoardLayout::fromVar(const juce::var& value)
{
    if (value.getDynamicObject() == nullptr) // also catches arrays (older presets stored [])
        return defaultLayout();

    BoardLayout layout;

    for (auto zone : { PedalZone::pre, PedalZone::post })
    {
        const auto* list = value.getProperty(zone == PedalZone::pre ? "pre" : "post", {}).getArray();

        if (list == nullptr)
            continue;

        for (const auto& item : *list)
            if (const auto unit = pedalUnitFromKey(item.toString()); unit && ! layout.contains(*unit))
                layout.place(*unit, zone, numPedalUnits);
    }

    return layout;
}

bool BoardLayout::operator==(const BoardLayout& other) const noexcept
{
    const auto same = [](std::span<const std::int8_t> a, std::span<const std::int8_t> b)
    { return std::equal(a.begin(), a.end(), b.begin(), b.end()); };

    return same(zone(PedalZone::pre), other.zone(PedalZone::pre)) && same(zone(PedalZone::post), other.zone(PedalZone::post));
}

//==============================================================================
Pedalboard::Settings Pedalboard::Settings::defaults()
{
    Settings settings;

    for (int u = 0; u < numPedalUnits; ++u)
    {
        const auto& pedal = describe(PedalUnit::fromIndex(u).type);

        for (size_t k = 0; k < pedal.parameters.size(); ++k)
            settings.values[(size_t) u][k] = pedal.parameters[k].defaultValue;
    }

    settings.on[(size_t) PedalType::looper] = true; // the looper is on whenever it is on the board

    return settings;
}

bool Pedalboard::Settings::set(const juce::String& parameterId, float plainValue)
{
    const auto ref = findPedalParameter(parameterId);

    if (! ref)
        return false;

    const auto u = (size_t) ref->unit.index();

    if (ref->control < 0)
        on[u] = plainValue > 0.5f;
    else
        values[u][(size_t) ref->control] = plainValue;

    return true;
}

//==============================================================================
Pedalboard::Pedalboard()
{
    for (int u = 0; u < numPedalUnits; ++u)
        if (unitExists(PedalUnit::fromIndex(u)))
            pedals[(size_t) u] = createPedal(PedalUnit::fromIndex(u).type);

    requestedLayout = active.layout = BoardLayout::allPedals();
}

Pedalboard::~Pedalboard() = default;

void Pedalboard::prepare(double newSampleRate, int maxBlockSize)
{
    sampleRate = newSampleRate;
    maxBlock = maxBlockSize;

    for (int u = 0; u < numPedalUnits; ++u)
    {
        if (pedals[(size_t) u] == nullptr)
            continue;

        auto& p = *pedals[(size_t) u];
        p.prepare(sampleRate, maxBlock);

        auto& slot = slots[(size_t) u];
        slot.mix.prepare(sampleRate, bypassFadeSeconds);
        slot.running = false;

        for (auto& line : slot.dryDelay)
            line.prepare(std::max(1, p.getLatencySamples()) + 4);
    }

    for (auto& buffer : dry)
        buffer.assign((size_t) maxBlock, 0.0f);

    // Audio is stopped: take the latest layout directly.
    while (states.pop())
    {
    }

    pending.reset();
    active = { requestedLayout, requestedMask };
    preGain.prepare(sampleRate, layoutFadeSeconds);
    postGain.prepare(sampleRate, layoutFadeSeconds);
    preGain.setCurrentAndTarget(1.0f);
    postGain.setCurrentAndTarget(1.0f);
}

void Pedalboard::setLayout(const BoardLayout& layout)
{
    requestedLayout = layout;
    states.push({ requestedLayout, requestedMask }); // if full (audio stopped for long), prepare() picks it up
}

void Pedalboard::setLatencyCompensated(const PedalMask& pedalMask)
{
    if (pedalMask == requestedMask)
        return;

    requestedMask = pedalMask;
    states.push({ requestedLayout, requestedMask });
}

int Pedalboard::getLatencySamples() const noexcept
{
    int total = 0;

    for (auto zone : { PedalZone::pre, PedalZone::post })
        for (auto u : requestedLayout.zone(zone))
            if (requestedMask[(size_t) u])
                total += pedals[(size_t) u]->getLatencySamples();

    return total;
}

double Pedalboard::getTailSeconds() const noexcept
{
    double tail = 0.0;

    for (auto zone : { PedalZone::pre, PedalZone::post })
        for (auto u : requestedLayout.zone(zone))
            tail = std::max(tail, pedals[(size_t) u]->getTailSeconds());

    return tail;
}

void Pedalboard::reset() noexcept
{
    for (int u = 0; u < numPedalUnits; ++u)
    {
        if (pedals[(size_t) u] != nullptr)
            pedals[(size_t) u]->reset();

        slots[(size_t) u].running = false;
    }
}

//==============================================================================
void Pedalboard::beginBlock() noexcept
{
    while (auto state = states.pop())
        pending = *state;

    if (! pending)
        return;

    preGain.setTarget(0.0f);
    postGain.setTarget(0.0f);

    // Both ends are silent: switch now, then fade back in.
    if (! preGain.isMoving() && ! postGain.isMoving() && preGain.get() <= 0.0f && postGain.get() <= 0.0f)
    {
        applyState(*pending);
        pending.reset();
        preGain.setTarget(1.0f);
        postGain.setTarget(1.0f);
    }
}

void Pedalboard::applyState(const State& state) noexcept
{
    // Pedals that join the board, change zone or change compensation start from a clean state.
    for (int u = 0; u < numPedalUnits; ++u)
    {
        const auto unit = PedalUnit::fromIndex(u);
        const bool moved = state.layout.zoneOf(unit) != active.layout.zoneOf(unit);
        const bool compensationChanged = state.compensated[(size_t) u] != active.compensated[(size_t) u];

        if ((moved || compensationChanged) && state.layout.contains(unit) && pedals[(size_t) u] != nullptr)
        {
            pedals[(size_t) u]->reset();
            slots[(size_t) u].running = false;

            for (auto& line : slots[(size_t) u].dryDelay)
                line.clear();
        }
    }

    active = state;
}

void Pedalboard::processPre(float* samples, int numSamples, const Settings& settings, const PedalContext& context) noexcept
{
    float* channels[] = { samples };
    runZone(PedalZone::pre, channels, 1, numSamples, settings, context);

    if (preGain.isMoving() || preGain.get() < 1.0f)
        for (int i = 0; i < numSamples; ++i)
            samples[i] *= preGain.next();
}

void Pedalboard::processPost(float* const* channels, int numChannels, int numSamples, const Settings& settings,
                             const PedalContext& context) noexcept
{
    runZone(PedalZone::post, channels, numChannels, numSamples, settings, context);

    if (postGain.isMoving() || postGain.get() < 1.0f)
    {
        for (int i = 0; i < numSamples; ++i)
        {
            const float g = postGain.next();

            for (int c = 0; c < numChannels; ++c)
                channels[c][i] *= g;
        }
    }
}

void Pedalboard::runZone(PedalZone zone, float* const* channels, int numChannels, int numSamples,
                         const Settings& settings, const PedalContext& context) noexcept
{
    numChannels = std::min(numChannels, Pedal::maxChannels);

    for (auto u : active.layout.zone(zone))
        runPedal(u, channels, numChannels, numSamples, settings, context);
}

void Pedalboard::runPedal(int unit, float* const* channels, int numChannels, int numSamples,
                          const Settings& settings, const PedalContext& context) noexcept
{
    auto& p = *pedals[(size_t) unit];
    auto& slot = slots[(size_t) unit];
    const bool on = settings.on[(size_t) unit];
    p.setParameters(settings.values[(size_t) unit].data());

    // Delays and reverb bypass themselves, so their tails ring on.
    if (p.hasTrails())
    {
        p.setActive(on);

        if (! p.isFinished())
            p.process(channels, numChannels, numSamples, context);

        return;
    }

    slot.mix.setTarget(on ? 1.0f : 0.0f);
    // An uncompensated pedal (not used by the preset, just switched on) plays without the dry delay
    // until the message thread compensates it, a few milliseconds later.
    const int latency = isCompensated(unit) ? p.getLatencySamples() : 0;

    if (! slot.mix.isMoving() && slot.mix.get() <= 0.0f)
    {
        // Fully bypassed: not processed, only delayed by the pedal's latency (constant latency).
        if (latency > 0)
        {
            for (int c = 0; c < numChannels; ++c)
            {
                auto& line = slot.dryDelay[c];

                for (int i = 0; i < numSamples; ++i)
                {
                    const float delayed = line.readInteger(latency);
                    line.push(channels[c][i]);
                    channels[c][i] = delayed;
                }
            }
        }

        slot.running = false;
        return;
    }

    if (! slot.running)
    {
        p.reset();
        slot.running = true;
    }

    const bool blending = slot.mix.isMoving() || slot.mix.get() < 1.0f;

    if (blending || latency > 0)
    {
        for (int c = 0; c < numChannels; ++c)
        {
            float* d = dry[(size_t) c].data();
            auto& line = slot.dryDelay[c];

            for (int i = 0; i < numSamples; ++i)
            {
                if (latency > 0)
                {
                    d[i] = line.readInteger(latency);
                    line.push(channels[c][i]);
                }
                else
                {
                    d[i] = channels[c][i];
                }
            }
        }
    }

    p.process(channels, numChannels, numSamples, context);

    if (blending)
    {
        for (int i = 0; i < numSamples; ++i)
        {
            const float m = slot.mix.next();

            for (int c = 0; c < numChannels; ++c)
                channels[c][i] = dry[(size_t) c][(size_t) i] * (1.0f - m) + channels[c][i] * m;
        }
    }
}

} // namespace dsg
