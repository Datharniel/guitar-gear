#pragma once

#include "engine/Preset.h"
#include "engine/SlotLoader.h"

#include <juce_core/juce_core.h>

namespace dsg
{

/**
    Everything the player uses lives in the support folder, so moving to a new computer is copying one folder
    (README, "Moving to a new computer"):
    - amp captures, IRs and pedal files loaded by hand from elsewhere (Downloads...) are copied into
      Imported/Amps, Imported/Cabs, Imported/Captures or Imported/Spaces, and used from there; the
      original stays where it was;
    - presets and projects store paths inside the support folder as "support:Imported/Amps/x.nam",
      so they still work when the folder moves or the user name changes.
*/
juce::File importedFilesFolder();

/**
    A copy of `file` inside the support folder (the file itself if it is already there). Two different
    files with the same name get "name (2).ext"; the same file again reuses its copy. If the copy fails,
    the original is returned (it still loads; it just is not gathered). Message thread.
*/
juce::File importIntoSupportFolder(const juce::File& file, SlotKind kind);

/** "support:<relative path>" for a path inside the support folder; any other path unchanged. */
juce::String portablePath(const juce::String& absolutePath);

/** The absolute path for a stored one ("support:..." or already absolute). */
juce::String resolvePortablePath(const juce::String& stored);

/** Imports every slot file of a preset that is outside the support folder and still exists. True if any path changed. */
bool importPresetFiles(Preset& preset);

} // namespace dsg
