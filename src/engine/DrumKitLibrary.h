#pragma once

#include "dsp/drums/SampledDrumKit.h"

#include <juce_core/juce_core.h>

#include <atomic>
#include <deque>
#include <functional>
#include <map>
#include <memory>
#include <mutex>
#include <vector>

namespace dsg
{

/** Where recorded drum kits live: DrumKits in the support folder (one folder per kit). */
juce::File drumKitsFolder();

/** A kit found on disk: a DrumGizmo kit (drumkit XML, instrument XMLs, multichannel WAVs, a MIDI map). */
struct DrumKitEntry
{
    juce::String folderName; // the kit's folder inside DrumKits: what presets and projects remember
    juce::File kitFile;      // the drumkit XML
    juce::File midimapFile;  // the MIDI map XML (which instrument is the kick, the snare...)
    juce::String title;
};

/** The DrumGizmo kits inside `folder` (each in its own subfolder, the XML files up to two levels down). */
std::vector<DrumKitEntry> scanDrumKits(const juce::File& folder);

/**
    Reads a DrumGizmo kit (notes/research/drumgizmo-kits.md): every hit of the drums the drum machine
    plays, each mixed from the kit's microphones to stereo (close mics in the middle or where the
    drum sits, overheads and room spread left and right, trigger channels left out), its silent end
    trimmed. `progress` gets 0..1 and can return false to stop. Background thread; takes seconds.
*/
std::shared_ptr<const SampledDrumKit> loadDrumGizmoKit(const DrumKitEntry& entry, const std::function<bool(float)>& progress, juce::String& error);

/**
    How a microphone channel goes into the stereo mix, from its name (for tests and the research notes).
    Overheads and room mics keep their side; a close mic (`close`) is placed, for each hit, where the
    overheads and room hear that drum, so the image is the kit's own whichever way it was recorded.
*/
struct MicMix
{
    float left = 0.0f, right = 0.0f; // for a close mic: its level, the same on both sides until placed
    bool close = false;
};
MicMix micMixFor(const juce::String& channelName, juce::StringRef instrumentGroupHint = {});

//==============================================================================
/**
    Loads kits on a background thread, one at a time, and shares them: two plugin instances that use
    the same kit hold one copy in memory. Process-wide (juce::SharedResourcePointer).
    Message thread only, except the loading itself.
*/
class DrumKitLibrary final : private juce::Thread
{
public:
    DrumKitLibrary();
    ~DrumKitLibrary() override;

    /** A load asked for: done once the kit is ready or failed (then `kit` or `error` is set). */
    struct Ticket
    {
        juce::String folderName;
        std::atomic<bool> done { false };
        std::shared_ptr<const SampledDrumKit> kit; // read only after `done`
        juce::String error;
        std::atomic<bool> cancelled { false };     // the asker no longer wants it
    };

    /** Message thread: the kit in `folderName` (inside drumKitsFolder()); done at once if it is already in memory. */
    std::shared_ptr<Ticket> request(const juce::String& folderName);

    /** How far the kit being read is (0..1), or -1 when nothing loads. Any thread. */
    float getProgress() const noexcept { return progress.load(std::memory_order_relaxed); }

private:
    void run() override;

    std::mutex lock;
    std::deque<std::shared_ptr<Ticket>> jobs;
    std::map<juce::String, std::weak_ptr<const SampledDrumKit>> loaded;
    std::atomic<float> progress { -1.0f };
};

} // namespace dsg
