#pragma once

#include "t3k/Types.h"

#include <juce_core/juce_core.h>

#include <optional>

namespace dsg::t3k
{

/**
    The models the player chose, on disk:
        <root>/<tone id> <title>/<model id> <name>.nam|.wav
        <root>/<tone id> <title>/tone.json   (title, creator, licence, link, models)

    Only models the user picked are kept, plus the metadata needed to credit
    their creators. Lists and searches are never cached: the TONE3000 terms
    forbid caching the catalogue.

    Message thread or background thread; not the audio thread.
*/
class Library
{
public:
    explicit Library(juce::File root);

    const juce::File& getRoot() const noexcept { return root; }

    struct Entry
    {
        int toneId = 0, modelId = 0;
        juce::String toneTitle, modelName, creator, license, toneUrl, format;
        Gear gear = Gear::unknown;
        juce::File file;
    };

    /** Where a model goes. */
    juce::File fileFor(const Tone& tone, const Model& model) const;

    /** Writes the model file (replacing it safely) and the tone's metadata. Returns the file. */
    std::optional<juce::File> store(const Tone& tone, const Model& model, const juce::MemoryBlock& data, juce::String& error) const;

    /** The entry for a file in the library, or nothing (a file from elsewhere). */
    std::optional<Entry> find(const juce::File& file) const;

    /** The downloaded file of a model, if it is still on disk. */
    std::optional<juce::File> findModel(int toneId, int modelId) const;

    static juce::String sanitise(const juce::String& name);

private:
    juce::File folderFor(int toneId) const;

    juce::File root;
};

} // namespace dsg::t3k
