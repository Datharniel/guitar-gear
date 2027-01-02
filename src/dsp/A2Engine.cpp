// A2 captures on TONE3000's engine (external/nam-a2-engine, MIT): the same model, two to five times faster than
// NeuralAmpModelerCore's own A2 code on the machines its authors measured.
//
// NAM Core 0.6.0 has no hook for this, so cmake/NamCore.cmake compiles NAM/wavenet/model.cpp with
// create_a2_fast_config renamed to create_a2_engine_config: when a WaveNet has exactly the A2 shape, NAM asks for the
// function below instead of its own. (From NAM Core 0.7.0 on, nam_a2_engine::install() does this, and this file and
// that definition can go.)

#include "NAM/model_config.h"
#include "NAM/wavenet/a2_fast.h"
#include "a2_engine_dsp.h"

namespace nam::wavenet::a2_fast
{

namespace
{
struct A2EngineConfig final : ModelConfig
{
    int channels = 0; // 3: A2-Lite, 8: A2-Full

    std::unique_ptr<DSP> create(std::vector<float> weights, double sampleRate) override
    {
        return nam_a2_engine::create_dsp(channels, weights, sampleRate);
    }
};
} // namespace

std::unique_ptr<ModelConfig> create_a2_engine_config(const nlohmann::json& config, double)
{
    auto result = std::make_unique<A2EngineConfig>();

    if (! is_a2_shape(config, &result->channels))
        throw std::runtime_error("not an A2 model");

    return result;
}

} // namespace nam::wavenet::a2_fast
