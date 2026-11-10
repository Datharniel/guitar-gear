#include "engine/MidiMonitor.h"

namespace dsg
{

MidiEvent MidiEvent::fromMessage(const juce::MidiMessage& message, std::int64_t sampleTime) noexcept
{
    MidiEvent event;
    event.sampleTime = sampleTime;

    const auto channel = message.getChannel();
    event.channel = (std::uint8_t) juce::jlimit(0, 16, channel);

    if (message.isNoteOn())
    {
        event.type = Type::noteOn;
        event.number = (std::uint8_t) message.getNoteNumber();
        event.value = (std::uint16_t) message.getVelocity();
    }
    else if (message.isNoteOff())
    {
        // Includes "note on with velocity 0", which JUCE reports as note off.
        event.type = Type::noteOff;
        event.number = (std::uint8_t) message.getNoteNumber();
        event.value = (std::uint16_t) message.getVelocity();
    }
    else if (message.isController())
    {
        event.type = Type::controlChange;
        event.number = (std::uint8_t) message.getControllerNumber();
        event.value = (std::uint16_t) message.getControllerValue();
    }
    else if (message.isProgramChange())
    {
        event.type = Type::programChange;
        event.number = (std::uint8_t) message.getProgramChangeNumber();
    }
    else if (message.isPitchWheel())
    {
        event.type = Type::pitchBend;
        event.value = (std::uint16_t) message.getPitchWheelValue();
    }
    else if (message.isChannelPressure())
    {
        event.type = Type::channelPressure;
        event.value = (std::uint16_t) message.getChannelPressureValue();
    }
    else if (message.isAftertouch())
    {
        event.type = Type::polyPressure;
        event.number = (std::uint8_t) message.getNoteNumber();
        event.value = (std::uint16_t) message.getAfterTouchValue();
    }
    else
    {
        event.type = Type::other;
        event.channel = 0;
        event.number = message.getRawDataSize() > 0 ? message.getRawData()[0] : 0;
    }

    return event;
}

juce::String MidiEvent::describe(bool programNumbersStartAtOne) const
{
    const juce::String channelText = channel > 0 ? "  ch " + juce::String(channel) : juce::String();

    switch (type)
    {
        case Type::noteOn:
            return "Note On   " + juce::MidiMessage::getMidiNoteName(number, true, true, 3)
                   + " (" + juce::String(number) + ")  vel " + juce::String(value) + channelText;

        case Type::noteOff:
            return "Note Off  " + juce::MidiMessage::getMidiNoteName(number, true, true, 3)
                   + " (" + juce::String(number) + ")  vel " + juce::String(value) + channelText;

        case Type::controlChange:
            return "CC        " + juce::String(number) + " = " + juce::String(value) + channelText;

        case Type::programChange:
            return "Program   " + juce::String(number + (programNumbersStartAtOne ? 1 : 0)) + channelText;

        case Type::pitchBend:
            return "Pitch     " + juce::String(value) + channelText;

        case Type::channelPressure:
            return "Pressure  " + juce::String(value) + channelText;

        case Type::polyPressure:
            return "Poly Pres " + juce::String(number) + " = " + juce::String(value) + channelText;

        case Type::other:
            break;
    }

    return "Other     status 0x" + juce::String::toHexString((int) number).toUpperCase();
}

} // namespace dsg
