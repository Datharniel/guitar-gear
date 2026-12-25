#pragma once

#include "dsp/FretMapPlayer.h"
#include "engine/FretTheory.h"
#include "engine/GuitarSampleLibrary.h"
#include "engine/SpscQueue.h"

#include <atomic>
#include <optional>

namespace dsg
{

/**
    The hand-over between the FretMap page (message thread) and its player (audio thread): notes to
    play, the practice walk and its settings, and the level. Everything crosses through lock-free
    queues and atomics; the audio thread never waits.
*/
class FretMapAudio
{
public:
    //==========================================================================
    // Message thread

    /** A note now or `delayMs` later; `string` (-1: none) stops what that string was playing. */
    void pluck(int midi, int string, float delayMs, float velocity = 0.7f)
    {
        Command c;
        c.type = Command::Type::pluck;
        c.midi = midi;
        c.string = string;
        c.delayMs = delayMs;
        c.velocity = velocity;
        commands.push(c);
    }

    /** Silence, and forget the notes still to come. */
    void stop()
    {
        Command c;
        c.type = Command::Type::stop;
        commands.push(c);
    }

    /** The practice walk (empty: none). Returns its ID, which getWalkId() reports once the audio thread has it. */
    int setWalk(const std::vector<fret::WalkNote>& notes)
    {
        FretMapPlayer::Walk walk;
        walk.id = ++lastWalkId;

        for (const auto& n : notes)
        {
            if (walk.length >= FretMapPlayer::maxWalk)
                break;

            walk.midi[(size_t) walk.length] = (std::uint8_t) juce::jlimit(0, 127, n.midi);
            walk.string[(size_t) walk.length] = (std::int8_t) n.string;
            ++walk.length;
        }

        waitingWalk = walk; // only the newest matters; it waits here while the queue is full
        pushWaiting();
        return walk.id;
    }

    void setPractice(bool active, bool play, int notesPerBeat)
    {
        Command c;
        c.type = Command::Type::practice;
        c.practice = { active, play, notesPerBeat };
        commands.push(c);
    }

    void restartWalk()
    {
        Command c;
        c.type = Command::Type::restart;
        commands.push(c);
    }

    void setLevelDb(float db) { gain.store(juce::Decibels::decibelsToGain(db, -60.0f), std::memory_order_relaxed); }

    /** Message thread, often (the processor's timer): sends a walk that waited for room in the queue. */
    void pushWaiting()
    {
        if (waitingWalk && walks.push(*waitingWalk))
            waitingWalk.reset();
    }

    //==========================================================================
    // Any thread

    int getWalkPosition() const noexcept { return player.getWalkPosition(); }
    int getWalkId() const noexcept { return player.getWalkId(); }
    int getWalkSteps() const noexcept { return player.getWalkSteps(); }

    //==========================================================================
    // Audio thread

    void prepare(double newSampleRate)
    {
        sampleRate = newSampleRate;
        player.prepare(newSampleRate);
    }

    /** Adds the notes to the output. `beatOffset`: a beat of the metronome or drums in this block (-1: none). */
    void process(float* left, float* right, int numSamples, int beatOffset, double bpm) noexcept
    {
        player.setSamples(guitar->get()); // the recordings, once they are decoded

        while (auto walk = walks.pop())
            player.setWalk(*walk);

        while (auto c = commands.pop())
        {
            switch (c->type)
            {
                case Command::Type::pluck: player.pluck(c->midi, c->velocity, c->string, (int) (c->delayMs * 0.001 * sampleRate)); break;
                case Command::Type::stop: player.stopAll(); break;
                case Command::Type::practice: player.setPractice(c->practice); break;
                case Command::Type::restart: player.restartWalk(); break;
            }
        }

        player.process(left, right, numSamples, beatOffset, sampleRate * 60.0 / juce::jmax(1.0, bpm), gain.load(std::memory_order_relaxed));
    }

    /** For tests. */
    const FretMapPlayer& getPlayer() const noexcept { return player; }

private:
    struct Command
    {
        enum class Type : std::uint8_t
        {
            pluck,
            stop,
            practice,
            restart
        };

        Type type = Type::pluck;
        int midi = 60, string = -1;
        float delayMs = 0.0f, velocity = 0.7f;
        FretMapPlayer::Practice practice;
    };

    juce::SharedResourcePointer<GuitarSampleLibrary> guitar; // before the player, which reads from it
    FretMapPlayer player;
    double sampleRate = 48000.0;
    SpscQueue<Command, 256> commands;
    SpscQueue<FretMapPlayer::Walk, 4> walks;
    std::optional<FretMapPlayer::Walk> waitingWalk; // message thread
    int lastWalkId = 0;                              // message thread
    std::atomic<float> gain { 0.5f };
};

} // namespace dsg
