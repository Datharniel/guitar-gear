#include "dsp/NamModel.h"

#include "dsp/NamResamplerShim.h"
#include "dsp/NamWeightCheck.h"

#include "NAM/dsp.h"
#include "NAM/get_dsp.h"
#include "NAM/model_config.h"
#include "NAM/slimmable.h"
#include "json.hpp"

#include <juce_dsp/juce_dsp.h>

#include <algorithm>
#include <cmath>
#include <fstream>
#include <functional>
#include <mutex>

namespace dsg
{

namespace
{
// AudioDSPTools initialises its filter tables through a non-atomic static flag.
// Serialise every construction (loader thread and message thread can both build one).
std::mutex& resamplerSetupMutex()
{
    static std::mutex mutex;
    return mutex;
}

constexpr double minimumMemorySeconds = 0.1;
constexpr double maximumMemorySeconds = 0.5;

/** Whether oversampling works on a capture and does anything: not for an LSTM (anywhere in it) or a linear one. */
bool canOversample(const nlohmann::json& model)
{
    const std::function<bool(const nlohmann::json&)> hasLstm = [&hasLstm](const nlohmann::json& node)
    {
        if (node.is_object())
        {
            if (const auto it = node.find("architecture"); it != node.end() && it->is_string() && it->get<std::string>() == "LSTM")
                return true;

            for (const auto& [key, child] : node.items())
                if (key != "weights" && hasLstm(child))
                    return true;
        }
        else if (node.is_array() && ! node.empty() && ! node.front().is_number())
        {
            for (const auto& child : node)
                if (hasLstm(child))
                    return true;
        }

        return false;
    };

    return model["architecture"].get<std::string>() != "Linear" && ! hasLstm(model);
}
} // namespace

//==============================================================================
/** The captures taking turns at N times the rate (see the class comment), between JUCE's half-band filters. */
class NamModel::Oversampler
{
public:
    /** `others`: the N - 1 copies of the capture besides the first. */
    explicit Oversampler(std::vector<std::unique_ptr<nam::DSP>> others)
        : copies(std::move(others)),
          filters(1, copies.size() == 1 ? 1 : 2, juce::dsp::Oversampling<double>::filterHalfBandPolyphaseIIR, true, false)
    {
    }

    int factor() const noexcept { return (int) copies.size() + 1; }

    void prepare(double rate, int maximumFrames)
    {
        for (auto& copy : copies)
            copy->Reset(rate, maximumFrames);

        filters.reset();
        filters.initProcessing((size_t) maximumFrames);
        in.assign((size_t) maximumFrames, 0.0);
        out.assign((size_t) maximumFrames, 0.0);
    }

    /** In samples at the capture's rate. */
    double latency() const { return filters.getLatencyInSamples(); }

    void process(nam::DSP& first, const double* input, double* output, int numFrames)
    {
        const double* const inputs[] { input };
        const auto raised = filters.processSamplesUp(juce::dsp::AudioBlock<const double>(inputs, 1, (size_t) numFrames));
        double* samples = raised.getChannelPointer(0);
        const int n = factor();

        for (int turn = 0; turn < n; ++turn)
        {
            for (int i = 0; i < numFrames; ++i)
                in[(size_t) i] = samples[i * n + turn];

            double* modelIn = in.data();
            double* modelOut = out.data();
            (turn == 0 ? first : *copies[(size_t) turn - 1]).process(&modelIn, &modelOut, numFrames);

            for (int i = 0; i < numFrames; ++i)
                samples[i * n + turn] = out[(size_t) i];
        }

        double* const outputs[] { output };
        juce::dsp::AudioBlock<double> lowered(outputs, 1, (size_t) numFrames);
        filters.processSamplesDown(lowered);
    }

private:
    std::vector<std::unique_ptr<nam::DSP>> copies;
    juce::dsp::Oversampling<double> filters;
    std::vector<double> in, out;
};

//==============================================================================
class NamModel::Resampler
{
public:
    Resampler(NamModel& owner, double modelRate, double hostRate, int maxHostBlock)
        : container(modelRate),
          model(owner)
    {
        // Stored once: a lambda capturing only `this` fits std::function's small buffer,
        // so the copies made by ProcessBlock never allocate.
        processModel = [this](double** in, double** out, int numFrames) { model.runModel(in, out, numFrames); };

        const std::lock_guard<std::mutex> lock(resamplerSetupMutex());
        container.Reset(hostRate, maxHostBlock);
    }

    void process(double** input, double** output, int numFrames)
    {
        container.ProcessBlock(input, output, numFrames, processModel);
    }

    int getLatency() const { return container.GetLatency(); }

private:
    ::dsp::ResamplingContainer<double, 1, 12> container;
    NamModel& model;
    std::function<void(double**, double**, int)> processModel;
};

//==============================================================================
NamModel::NamModel() = default;
NamModel::~NamModel() = default;

NamModel::LoadResult NamModel::load(const juce::File& fileToLoad, double hostRate, int maxHostBlock, int oversampling)
{
    LoadResult result;

    if (! fileToLoad.existsAsFile())
    {
        result.error = "File not found: " + fileToLoad.getFullPathName();
        return result;
    }

    if (! fileToLoad.hasFileExtension(".nam"))
    {
        result.error = "Not a NAM capture (.nam): " + fileToLoad.getFileName();
        return result;
    }

    try
    {
        nlohmann::json json;
        {
            std::ifstream stream(fileToLoad.getFullPathName().toStdString());
            json = nlohmann::json::parse(stream);
        }

        // NAM indexes these keys without checking; a missing one would abort instead of throwing.
        for (const char* key : { "version", "architecture", "config", "weights" })
            if (! json.is_object() || ! json.contains(key))
                throw std::runtime_error(std::string("the file has no \"") + key + "\" field");

        if (! json["architecture"].is_string() || ! json["version"].is_string())
            throw std::runtime_error("the file's architecture or version field is malformed");

        const auto architecture = json["architecture"].get<std::string>();

        if (architecture == "ConvNet")
        {
            result.error = "ConvNet captures are not supported: they allocate memory while playing, "
                           "which can cause audio dropouts. Please choose another capture of this amp.";
            return result;
        }

        // NAM reads weights past the end of a short list (heap over-read): count them first.
        checkNamWeightCounts(json);

        nam::dspData data;
        auto dspModel = nam::get_dsp(json, data);

        if (dspModel == nullptr)
            throw std::runtime_error("NAM returned no model");

        if (dspModel->NumInputChannels() != 1 || dspModel->NumOutputChannels() != 1)
        {
            result.error = "Only mono captures are supported (this one has "
                           + juce::String(dspModel->NumInputChannels()) + " inputs and "
                           + juce::String(dspModel->NumOutputChannels()) + " outputs).";
            return result;
        }

        std::unique_ptr<NamModel> loaded(new NamModel());
        loaded->file = fileToLoad;
        loaded->info.architecture = architecture;

        const double expectedRate = dspModel->GetExpectedSampleRate();
        loaded->info.sampleRateKnown = expectedRate > 0.0;
        loaded->info.modelSampleRate = loaded->info.sampleRateKnown ? expectedRate : defaultModelSampleRate;

        if (dspModel->HasLoudness())
            loaded->info.loudnessDb = dspModel->GetLoudness();

        if (dspModel->HasInputLevel())
            loaded->info.inputLevelDbu = dspModel->GetInputLevel();

        if (dspModel->HasOutputLevel())
            loaded->info.outputLevelDbu = dspModel->GetOutputLevel();

        loaded->info.slimmable = dynamic_cast<nam::SlimmableModel*>(dspModel.get()) != nullptr;
        loaded->model = std::move(dspModel);

        if (const int factor = oversampling >= 4 ? 4 : oversampling >= 2 ? 2 : 1; factor > 1 && canOversample(json))
        {
            std::vector<std::unique_ptr<nam::DSP>> copies;

            for (int i = 1; i < factor; ++i)
                copies.push_back(nam::get_dsp(json, data));

            loaded->oversampler = std::make_unique<Oversampler>(std::move(copies));
            loaded->info.oversampling = factor;
        }

        loaded->prepare(hostRate, maxHostBlock);

        result.model = std::move(loaded);
    }
    catch (const std::exception& e)
    {
        result.error = "Could not load " + fileToLoad.getFileName() + ": " + juce::String(e.what());
    }

    return result;
}

void NamModel::prepare(double hostRate, int maxHostBlock)
{
    jassert(hostRate > 0.0);

    hostSampleRate = hostRate;
    chunkSize = juce::jlimit(16, maxChunkSize, maxHostBlock);

    const double modelRate = info.modelSampleRate;
    const bool needsResampling = ! model->SupportsArbitrarySampleRate() && std::abs(hostRate - modelRate) > 0.5;

    resampler.reset();

    if (needsResampling)
    {
        // The resampler hands the model at most ceil(chunk * modelRate / hostRate) samples; add a margin.
        const int innerMaximum = (int) std::ceil((double) chunkSize * modelRate / hostRate) + 2;
        model->Reset(modelRate, innerMaximum);

        if (oversampler != nullptr)
            oversampler->prepare(modelRate, innerMaximum);

        resampler = std::make_unique<Resampler>(*this, modelRate, hostRate, chunkSize);
        latencySamples = resampler->getLatency();
    }
    else
    {
        model->Reset(hostRate, chunkSize);
        latencySamples = 0;

        if (oversampler != nullptr)
            oversampler->prepare(hostRate, chunkSize);
    }

    if (oversampler != nullptr)
        latencySamples += (int) std::lround(oversampler->latency() * (needsResampling ? hostRate / modelRate : 1.0));

    const double memorySeconds = juce::jlimit(minimumMemorySeconds, maximumMemorySeconds,
                                              (double) model->GetPrewarmSamples() / modelRate);
    memorySamples = (int) std::ceil(memorySeconds * hostRate) + latencySamples;

    inputChunk.assign((size_t) chunkSize, 0.0);
    outputChunk.assign((size_t) chunkSize, 0.0);
}

void NamModel::runModel(double** input, double** output, int numFrames)
{
    if (oversampler != nullptr)
        oversampler->process(*model, input[0], output[0], numFrames);
    else
        model->process(input, output, numFrames);
}

bool NamModel::process(const float* input, float* output, int numSamples) noexcept
{
    bool finite = true;

    try
    {
        for (int offset = 0; offset < numSamples; offset += chunkSize)
        {
            const int count = std::min(chunkSize, numSamples - offset);

            for (int i = 0; i < count; ++i)
                inputChunk[(size_t) i] = (double) input[offset + i];

            double* in = inputChunk.data();
            double* out = outputChunk.data();

            if (resampler != nullptr)
                resampler->process(&in, &out, count);
            else
                runModel(&in, &out, count);

            for (int i = 0; i < count; ++i)
            {
                const double value = outputChunk[(size_t) i];
                finite = finite && std::isfinite(value);
                output[offset + i] = (float) value;
            }
        }
    }
    catch (...)
    {
        // Neither NAM nor the resampler should throw here; if one does, fail safe.
        finite = false;
    }

    if (! finite)
        std::fill(output, output + numSamples, 0.0f);

    return finite;
}

void NamModel::processSilence(int numSamples) noexcept
{
    try
    {
        std::fill(inputChunk.begin(), inputChunk.end(), 0.0);

        for (int offset = 0; offset < numSamples; offset += chunkSize)
        {
            const int count = std::min(chunkSize, numSamples - offset);
            double* in = inputChunk.data();
            double* out = outputChunk.data();

            if (resampler != nullptr)
                resampler->process(&in, &out, count);
            else
                runModel(&in, &out, count);
        }
    }
    catch (...)
    {
    }
}

//==============================================================================
bool namArchitecturesRegistered(juce::StringArray* missing)
{
    bool allPresent = true;

    for (const char* name : { "WaveNet", "LSTM", "ConvNet", "Linear", "Sequential", "SlimmableContainer" })
    {
        if (! nam::ConfigParserRegistry::instance().has(name))
        {
            allPresent = false;

            if (missing != nullptr)
                missing->add(name);
        }
    }

    return allPresent;
}

} // namespace dsg
