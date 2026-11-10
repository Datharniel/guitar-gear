#include "plugin/Parameters.h"

namespace dsg::params
{

juce::AudioProcessorValueTreeState::ParameterLayout createLayout()
{
    juce::AudioProcessorValueTreeState::ParameterLayout layout;

    layout.add(std::make_unique<juce::AudioParameterChoice>(
        juce::ParameterID { id::inputChannel, firstVersion },
        "Input Channel",
        juce::StringArray { "Input 1", "Input 2", "Inputs 1+2" },
        (int) InputChannel::first));

    return layout;
}

} // namespace dsg::params
