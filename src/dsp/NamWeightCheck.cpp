#include "dsp/NamWeightCheck.h"

#include "NAM/lstm.h"
#include "NAM/version.h"
#include "NAM/wavenet/model.h"

#include <cstdint>
#include <initializer_list>
#include <limits>
#include <stdexcept>
#include <string>

// The counts below follow NeuralAmpModelerCore v0.6.0's set_weights_ code. A newer
// version may lay weights out differently: re-check them, then update this guard.
static_assert(NEURAL_AMP_MODELER_DSP_VERSION_MAJOR == 0 && NEURAL_AMP_MODELER_DSP_VERSION_MINOR == 6
                  && NEURAL_AMP_MODELER_DSP_VERSION_PATCH == 0,
              "NamWeightCheck mirrors NAM v0.6.0's weight layout: review it for the new version");

namespace dsg
{

namespace
{
// Far beyond any real capture (that many floats would be 256 GB), small enough that sums cannot overflow.
constexpr std::uint64_t maximumWeights = std::uint64_t(1) << 36;
constexpr int maximumNesting = 8;

[[noreturn]] void refuse(const std::string& where, const std::string& reason)
{
    throw std::runtime_error(where.empty() ? reason : where + ": " + reason);
}

std::uint64_t checkedAdd(std::uint64_t a, std::uint64_t b)
{
    if (a > maximumWeights || b > maximumWeights - a)
        throw std::runtime_error("the model's config describes an impossibly large network");
    return a + b;
}

std::uint64_t checkedMultiply(std::uint64_t a, std::uint64_t b)
{
    if (a != 0 && b > maximumWeights / a)
        throw std::runtime_error("the model's config describes an impossibly large network");
    return a * b;
}

/** Weights read by NAM's Conv1D (or Conv1x1, kernel 1): plain, grouped and depthwise layouts all read
    groups * (out / groups) * (in / groups) per tap, then one bias per output when it has one. */
std::uint64_t convWeights(int in, int out, int kernel, bool bias, int groups)
{
    if (in < 0 || out < 0 || kernel < 0)
        throw std::runtime_error("the model's config has a negative channel count or kernel size");
    if (groups < 1 || in % groups != 0 || out % groups != 0)
        throw std::runtime_error("the model's config has channel groups that do not divide its channels");

    const auto perTap = checkedMultiply(checkedMultiply((std::uint64_t) groups, (std::uint64_t) (out / groups)),
                                        (std::uint64_t) (in / groups));
    return checkedAdd(checkedMultiply(perTap, (std::uint64_t) kernel), bias ? (std::uint64_t) out : 0);
}

std::uint64_t twice(int channels)
{
    return checkedMultiply(2, (std::uint64_t) (channels < 0 ? 0 : channels));
}

int asInt(std::uint64_t value)
{
    if (value > (std::uint64_t) std::numeric_limits<int>::max())
        throw std::runtime_error("the model's config describes an impossibly large network");
    return (int) value;
}

void requireKeys(const nlohmann::json& object, std::initializer_list<const char*> keys, const std::string& where)
{
    // NAM reads these through const operator[], which is undefined behaviour for a missing key.
    for (const char* key : keys)
        if (! object.is_object() || ! object.contains(key))
            refuse(where, std::string("the model has no \"") + key + "\" field");
}

/** Mirrors WaveNet::set_weights_ (and LayerArray, Layer, FiLM, Head) in NAM v0.6.0.
    The A2 fast path and SlimmableWavenet read the same layout. */
std::uint64_t waveNetWeights(const nam::wavenet::WaveNetConfig& config)
{
    using nam::wavenet::GatingMode;
    std::uint64_t total = 0;

    for (const auto& array : config.layer_array_params)
    {
        const int channels = array.channels;
        const int bottleneck = array.bottleneck;
        const int condition = array.condition_size;
        const bool layer1x1 = array.layer1x1_params.active;
        const bool head1x1 = array.head1x1_params.active;
        const int head1x1Out = array.head1x1_params.out_channels;

        auto film = [&](const nam::wavenet::_FiLMParams& params, int dimension)
        {
            if (params.active)
                total = checkedAdd(total, convWeights(condition, asInt(params.shift ? twice(dimension) : (std::uint64_t) dimension),
                                                      1, true, params.groups));
        };

        total = checkedAdd(total, convWeights(array.input_size, channels, 1, false, 1)); // rechannel

        for (size_t i = 0; i < array.dilations.size(); ++i)
        {
            const int z = array.gating_modes.at(i) != GatingMode::NONE ? asInt(twice(bottleneck)) : bottleneck;

            total = checkedAdd(total, convWeights(channels, z, array.kernel_sizes.at(i), true, array.groups_input));
            total = checkedAdd(total, convWeights(condition, z, 1, false, array.groups_input_mixin));

            if (layer1x1)
                total = checkedAdd(total, convWeights(bottleneck, channels, 1, true, array.layer1x1_params.groups));
            if (head1x1)
                total = checkedAdd(total, convWeights(bottleneck, head1x1Out, 1, true, array.head1x1_params.groups));

            film(array.conv_pre_film_params, channels);
            film(array.conv_post_film_params, z);
            film(array.input_mixin_pre_film_params, condition);
            film(array.input_mixin_post_film_params, z);
            film(array.activation_pre_film_params, z);
            film(array.activation_post_film_params, bottleneck);
            if (layer1x1)
                film(array._layer1x1_post_film_params, channels);
            if (head1x1)
                film(array.head1x1_post_film_params, head1x1Out);
        }

        total = checkedAdd(total, convWeights(head1x1 ? head1x1Out : bottleneck, array.head_size, array.head_kernel_size,
                                              array.head_bias, 1));
    }

    if (config.with_head && config.head_params.has_value())
    {
        const auto& head = *config.head_params;
        int in = head.in_channels;

        for (size_t i = 0; i < head.kernel_sizes.size(); ++i)
        {
            const int out = i + 1 == head.kernel_sizes.size() ? head.out_channels : head.channels;
            total = checkedAdd(total, convWeights(in, out, head.kernel_sizes[i], true, 1));
            in = out;
        }
    }

    return checkedAdd(total, 1); // head_scale
}

/** Mirrors the LSTM and LSTMCell constructors in NAM v0.6.0. */
std::uint64_t lstmWeights(const nam::lstm::LSTMConfig& config)
{
    if (config.num_layers < 1 || config.hidden_size < 1 || config.input_size < 0 || config.out_channels < 0)
        throw std::runtime_error("the LSTM config has an invalid layer count or size");

    const auto hidden = (std::uint64_t) config.hidden_size;
    std::uint64_t total = 0;

    for (int layer = 0; layer < config.num_layers; ++layer)
    {
        const auto in = (std::uint64_t) (layer == 0 ? config.input_size : config.hidden_size);
        const auto gates = checkedMultiply(4, hidden);
        total = checkedAdd(total, checkedMultiply(gates, checkedAdd(in, hidden))); // W
        total = checkedAdd(total, gates);                                          // b
        total = checkedAdd(total, checkedMultiply(2, hidden));                     // initial hidden and cell state
    }

    const auto out = (std::uint64_t) config.out_channels;
    return checkedAdd(total, checkedAdd(checkedMultiply(out, hidden), out)); // head weight and bias
}

void checkModel(const nlohmann::json& model, const std::string& where, int depth)
{
    if (depth > maximumNesting)
        refuse(where, "the models are nested too deeply");

    requireKeys(model, { "version", "architecture", "config", "weights" }, where);

    const auto& architectureField = model["architecture"];
    const auto& config = model["config"];
    const auto& weights = model["weights"];

    if (! architectureField.is_string())
        refuse(where, "the model's architecture field is malformed");
    if (! weights.is_array())
        refuse(where, "the model's weights are not a list");
    if (! config.is_object())
        refuse(where, "the model's config is malformed");

    const auto architecture = architectureField.get<std::string>();
    const std::string prefix = where.empty() ? std::string() : where + ", ";
    std::uint64_t expected = 0;

    if (architecture == "WaveNet")
    {
        requireKeys(config, { "layers", "head_scale" }, where);

        // NAM builds the condition model while parsing the parent's config: check it first.
        auto parentConfig = config;
        if (config.contains("condition_dsp") && ! config["condition_dsp"].is_null())
        {
            checkModel(config["condition_dsp"], prefix + "condition model", depth + 1);
            parentConfig.erase("condition_dsp");
        }

        expected = waveNetWeights(nam::wavenet::parse_config_json(parentConfig, -1.0));
    }
    else if (architecture == "LSTM")
    {
        requireKeys(config, { "num_layers", "input_size", "hidden_size" }, where);
        expected = lstmWeights(nam::lstm::parse_config_json(config));
    }
    else if (architecture == "Sequential" || architecture == "SlimmableContainer")
    {
        const bool sequential = architecture == "Sequential";
        const auto& children = config.contains(sequential ? "models" : "submodels") ? config[sequential ? "models" : "submodels"]
                                                                                     : nlohmann::json();
        if (! children.is_array() || children.empty())
            refuse(where, architecture + " has no models inside");

        for (size_t i = 0; i < children.size(); ++i)
        {
            const auto label = prefix + (sequential ? "chained model " : "submodel ") + std::to_string(i + 1);

            if (sequential)
                checkModel(children[i], label, depth + 1);
            else if (children[i].is_object() && children[i].contains("model"))
                checkModel(children[i]["model"], label, depth + 1);
            else
                refuse(label, "the submodel entry is malformed");
        }

        expected = 0; // the weights belong to the models inside
    }
    else if (architecture == "ConvNet")
    {
        // Unsupported anyway (it allocates while playing), and NAM never checks its weight count.
        refuse(where, "ConvNet models are not supported");
    }
    else
    {
        // Linear checks its own count before reading; anything else NAM refuses by name.
        return;
    }

    const auto actual = (std::uint64_t) weights.size();

    if (actual != expected)
        refuse(where, "the file is damaged: its model needs " + std::to_string(expected) + " weights but it has "
                          + std::to_string(actual));
}

} // namespace

void checkNamWeightCounts(const nlohmann::json& model)
{
    checkModel(model, {}, 0);
}

} // namespace dsg
