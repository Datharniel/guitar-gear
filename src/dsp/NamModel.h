#pragma once

#include <juce_core/juce_core.h>

#include <memory>
#include <optional>
#include <vector>

namespace nam
{
class DSP;
} // namespace nam

namespace dsg
{

/**
    One NAM capture (amp or pedal), ready to run in real time.

    - Loading, preparing and destroying allocate: background or message thread only.
    - process() is real-time safe. It splits host blocks into chunks no larger
      than the model was prepared for (NAM writes out of bounds or allocates
      otherwise), converts float to NAM's double samples, and resamples around
      the model when the session rate differs from the training rate.
    - Oversampled 2 or 4 times (optional), the harmonics of a high-gain amp no longer fold back as false notes. A
      capture only sounds right at its own rate, so N copies of it take turns, each on every Nth sample: the same
      as one capture with its memory stretched N times. N times the CPU. LSTM captures can't be split like that
      (they remember the sample before): they play as usual.
    - A model that outputs NaN or infinity is silenced and reported.
*/
class NamModel
{
public:
    /** NAM's own convention for models that do not state their training rate. */
    static constexpr double defaultModelSampleRate = 48000.0;

    /** Largest chunk passed to the model in one call, at the session rate. */
    static constexpr int maxChunkSize = 2048;

    struct Info
    {
        juce::String architecture;          // as written in the file: WaveNet, LSTM, SlimmableContainer...
        double modelSampleRate = defaultModelSampleRate;
        bool sampleRateKnown = false;
        std::optional<double> loudnessDb;    // for volume normalisation
        std::optional<double> inputLevelDbu; // for input calibration
        std::optional<double> outputLevelDbu;
        bool slimmable = false;
        int oversampling = 1; // in use: 1, 2 or 4
    };

    struct LoadResult
    {
        std::unique_ptr<NamModel> model; // null on failure
        juce::String error;              // user-facing, English
    };

    /** Reads, validates, builds and prepares a .nam file. Never throws. Background thread. */
    static LoadResult load(const juce::File& file, double hostSampleRate, int maxHostBlockSize, int oversampling = 1);

    ~NamModel();

    NamModel(const NamModel&) = delete;
    NamModel& operator=(const NamModel&) = delete;

    /** Prepares for a session rate and block size (resets and pre-warms the model). Never on the audio thread. */
    void prepare(double hostSampleRate, int maxHostBlockSize);

    /**
        Audio thread. Any number of samples. input and output must not overlap.
        Returns false if the model produced NaN or infinity: the whole block is
        then silent and the model should be replaced or re-prepared off the audio thread.
    */
    bool process(const float* input, float* output, int numSamples) noexcept;

    /** Feeds silence to the model and discards the output, to clear its memory. Audio thread. */
    void processSilence(int numSamples) noexcept;

    /** Latency added by resampling and oversampling, in session samples. 0 when the rates match and there is no oversampling. */
    int getLatencySamples() const noexcept { return latencySamples; }

    /** How many session samples of silence clear the model's memory of past input. */
    int getMemorySamples() const noexcept { return memorySamples; }

    bool isResampling() const noexcept { return resampler != nullptr; }
    double getHostSampleRate() const noexcept { return hostSampleRate; }
    const Info& getInfo() const noexcept { return info; }
    const juce::File& getFile() const noexcept { return file; }

private:
    class Resampler;
    class Oversampler;

    NamModel();

    /** At the capture's own rate: straight through it, or oversampled. */
    void runModel(double** input, double** output, int numFrames);

    std::unique_ptr<nam::DSP> model;
    std::unique_ptr<Oversampler> oversampler; // null at 1x
    std::unique_ptr<Resampler> resampler;
    Info info;
    juce::File file;

    double hostSampleRate = 0.0;
    int chunkSize = 0;
    int latencySamples = 0;
    int memorySamples = 0;
    std::vector<double> inputChunk, outputChunk;
};

/** Checks that every NAM architecture survived linking. False means a build problem. */
bool namArchitecturesRegistered(juce::StringArray* missing = nullptr);

} // namespace dsg
