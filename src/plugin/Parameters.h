#pragma once

#include <juce_audio_processors/juce_audio_processors.h>

namespace dsg::params
{

/**
    Parameter IDs are saved in REAPER projects and presets: never rename one.
    IDs stay at or under 31 characters (JUCE asserts on longer ones).
*/
namespace id
{
inline constexpr const char* inputChannel = "input_channel";
} // namespace id

/**
    Version hint for parameters added in plugin version 1. Parameters added
    later use a higher number, so AU hosts keep a stable parameter order.
*/
inline constexpr int firstVersion = 1;

/** Which interface input carries the guitar. */
enum class InputChannel
{
    first = 0, // input 1 (left)
    second,    // input 2 (right)
    both       // average of inputs 1 and 2
};

juce::AudioProcessorValueTreeState::ParameterLayout createLayout();

} // namespace dsg::params
