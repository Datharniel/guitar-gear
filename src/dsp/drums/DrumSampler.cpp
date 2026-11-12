#include "dsp/drums/DrumSampler.h"

#include <algorithm>
#include <cmath>

namespace dsg
{

void DrumSampler::prepare(double newSampleRate) noexcept
{
    sampleRate = newSampleRate;

    for (auto& voice : voices)
        voice.active = false;

    activeVoices = 0; // a kit that was fading out is now unused: takeRetiredKit() returns it
    lastHit.fill(-1);
}

bool DrumSampler::setKit(const SampledDrumKit* newKit) noexcept
{
    if (newKit == kit)
        return true;

    if (kit != nullptr)
    {
        const auto slot = std::find(retiring.begin(), retiring.end(), nullptr);

        if (slot == retiring.end())
            return false; // several kits still fading out: try again on the next block

        // The old kit's hits fade out; it is handed back once they are over.
        for (auto& voice : voices)
            if (voice.active && voice.kit == kit)
                fadeOut(voice, 0.01f);

        *slot = kit;
    }

    kit = newKit;
    lastHit.fill(-1);
    lastOtherKick = -1;
    return true;
}

const SampledDrumKit* DrumSampler::takeRetiredKit() noexcept
{
    for (auto& old : retiring)
    {
        if (old == nullptr)
            continue;

        const bool used = std::any_of(voices.begin(), voices.end(), [old](const Voice& v) { return v.active && v.kit == old; });

        if (! used)
        {
            const auto* done = old;
            old = nullptr;
            return done;
        }
    }

    return nullptr;
}

float DrumSampler::nextRandom() noexcept
{
    random = random * 1664525u + 1013904223u;
    return (float) (random >> 8) / 16777216.0f;
}

int DrumSampler::chooseHit(int count, float velocity, float randomValue, int last) noexcept
{
    if (count <= 1)
        return 0;

    // By rank, softest to hardest: a recorded kit spreads its hits over the whole range of playing.
    const float position = std::clamp(velocity, 0.0f, 1.0f) * (float) (count - 1);
    const int spread = std::max(1, count / 16); // a few neighbours to choose from
    const int low = std::max(0, (int) std::lround(position) - spread);
    const int high = std::min(count - 1, (int) std::lround(position) + spread);
    const int choices = high - low + 1;
    int pick = low + std::min(choices - 1, (int) (randomValue * (float) choices));

    if (pick == last && choices > 1)
        pick = pick == high ? low + (pick - low + choices - 1) % choices : pick + 1;

    return pick;
}

void DrumSampler::fadeOut(Voice& voice, float seconds) noexcept
{
    if (voice.fading && voice.fadeStep < 1.0f / std::max(1.0f, seconds * (float) sampleRate))
        return; // already fading faster

    voice.fading = true;
    voice.fadeStep = 1.0f / std::max(1.0f, seconds * (float) sampleRate);
}

void DrumSampler::trigger(DrumVoice which, float velocity, std::int64_t now) noexcept
{
    if (! hasPiece(which))
        return;

    const auto& piece = kit->pieces[(size_t) which];
    const auto* hits = &piece.hits;
    int* last = &lastHit[(size_t) which];

    if (which == DrumVoice::kick && ! piece.otherHits.empty())
    {
        const bool fast = now - lastKickTime < (std::int64_t) (0.25 * sampleRate);
        kickSide = fast ? 1 - kickSide : 0;
        lastKickTime = now;

        if (kickSide == 1)
        {
            hits = &piece.otherHits;
            last = &lastOtherKick;
        }
    }

    const int index = chooseHit((int) hits->size(), velocity, nextRandom(), *last);
    *last = index;

    if (which == DrumVoice::closedHat)
        for (auto& voice : voices)
            if (voice.active && voice.piece == DrumVoice::openHat)
                fadeOut(voice, 0.04f);

    // At most `perPiece` hits of one drum at a time: the oldest makes room.
    int sameDrum = 0;
    Voice* oldestSame = nullptr;
    Voice* free = nullptr;
    Voice* oldest = nullptr;

    for (auto& voice : voices)
    {
        if (! voice.active)
        {
            if (free == nullptr)
                free = &voice;

            continue;
        }

        if (oldest == nullptr || voice.started < oldest->started)
            oldest = &voice;

        if (voice.piece == which && ! voice.fading)
        {
            ++sameDrum;

            if (oldestSame == nullptr || voice.started < oldestSame->started)
                oldestSame = &voice;
        }
    }

    if (sameDrum >= perPiece && oldestSame != nullptr)
        fadeOut(*oldestSame, 0.005f);

    Voice* target = free != nullptr ? free : oldest;

    if (target == nullptr)
        return;

    target->kit = kit;
    target->hit = &(*hits)[(size_t) index];
    target->piece = which;
    target->position = 0.0;
    // The recording already carries how hard it was hit; a slight gain keeps the steps between velocities smooth.
    target->gain = 0.7f + 0.3f * std::clamp(velocity, 0.0f, 1.0f);
    target->fade = 1.0f;
    target->fading = false;
    target->active = true;
    target->started = ++counter;
    ++activeVoices; // not silent any more (renderSample() counts them again)
}

void DrumSampler::renderSample(float& left, float& right) noexcept
{
    int active = 0;

    for (auto& voice : voices)
    {
        if (! voice.active)
            continue;

        const auto& hit = *voice.hit;
        const int i = (int) voice.position;

        if (i >= hit.length)
        {
            voice.active = false;
            continue;
        }

        // Cubic (Hermite) between frames i-1 .. i+2 (the hit has silent frames after its end).
        const float t = (float) (voice.position - (double) i);
        const auto at = [&hit](int frame, bool rightSide) { return frame < 0 ? 0.0f : rightSide ? hit.right(frame) : hit.left(frame); };
        const auto cubic = [t](float xm1, float x0, float x1, float x2)
        {
            const float c1 = 0.5f * (x1 - xm1);
            const float c2 = xm1 - 2.5f * x0 + 2.0f * x1 - 0.5f * x2;
            const float c3 = 0.5f * (x2 - xm1) + 1.5f * (x0 - x1);
            return ((c3 * t + c2) * t + c1) * t + x0;
        };

        const float g = voice.gain * voice.fade;
        left += g * cubic(at(i - 1, false), at(i, false), at(i + 1, false), at(i + 2, false));
        right += g * cubic(at(i - 1, true), at(i, true), at(i + 1, true), at(i + 2, true));

        voice.position += voice.kit->sampleRate / sampleRate;

        if (voice.fading)
        {
            voice.fade -= voice.fadeStep;

            if (voice.fade <= 0.0f)
                voice.active = false;
        }

        if (voice.active)
            ++active;
    }

    activeVoices = active;
}

} // namespace dsg
