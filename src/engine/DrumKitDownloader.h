#pragma once

#include "engine/DrumKitLibrary.h"

#include <juce_core/juce_core.h>

#include <mutex>
#include <vector>

namespace dsg
{

/**
    A recorded kit that can be downloaded from its official page (DrumGizmo kits, CC BY 4.0: see
    notes/research/drumgizmo-kits.md). The zips are large (2.5 to 5.6 GB), so they are never bundled with
    the installers: the Drums page offers them, and they land in DrumKits in the support folder.
*/
struct DownloadableDrumKit
{
    const char* folderName;     // the folder it becomes inside DrumKits (what presets remember)
    const char* title;          // "CrocellKit 1.1"
    const char* description;    // one line for the menu
    const char* url;
    juce::int64 downloadBytes;  // the zip's size
    juce::int64 unpackedBytes;  // what it takes once unpacked (a little more than measured)
    const char* md5;            // of the zip, from the kit's page
};

const std::vector<DownloadableDrumKit>& downloadableDrumKits();

/** True when a kit with that folder name is already in `kitsFolder`. */
bool isDrumKitInstalled(const DownloadableDrumKit& kit, const juce::File& kitsFolder);

/**
    Downloads one kit at a time on its own thread: the zip (resuming a partial download when the server
    allows it), its MD5 checked, then unpacked with the system's own tool (`ditto` on macOS, `tar` on
    Windows: JUCE's ZipFile cannot read zips over 4 GB) and moved into DrumKits. Process-wide
    (juce::SharedResourcePointer), so a download goes on when the editor closes. Start, cancel and
    status: message thread (the status is safe from any thread).
*/
class DrumKitDownloader final : private juce::Thread
{
public:
    DrumKitDownloader();
    ~DrumKitDownloader() override;

    struct Status
    {
        enum class State
        {
            idle,
            downloading,
            checking,  // the MD5
            unpacking,
            finished,
            failed,
            cancelled
        };

        State state = State::idle;
        juce::String folderName, title;
        juce::int64 done = 0, total = 0; // bytes downloaded
        juce::String error;              // when failed: what went wrong, in plain words
        int finishedCount = 0;           // goes up after each kit installed (for the page to rescan)

        bool busy() const noexcept { return state == State::downloading || state == State::checking || state == State::unpacking; }
    };

    /** Starts a download into `kitsFolder`; false when one is already running. */
    bool start(const DownloadableDrumKit& kit, const juce::File& kitsFolder = drumKitsFolder());

    /** Stops the download (the partial file is kept, so the next start resumes it). */
    void cancel();

    Status getStatus() const;

private:
    void run() override;
    bool download(const juce::File& zip);
    bool unpack(const juce::File& zip, const juce::File& into);
    void fail(const juce::String& message);
    void setState(Status::State state);

    mutable std::mutex statusLock;
    Status status;
    DownloadableDrumKit job {};
    juce::File kitsFolder;
};

} // namespace dsg
