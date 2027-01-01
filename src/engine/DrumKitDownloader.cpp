#include "engine/DrumKitDownloader.h"

#include <juce_cryptography/juce_cryptography.h>

namespace dsg
{

namespace
{
constexpr juce::int64 spareBytes = 300 * 1024 * 1024; // room left on the disk after everything
constexpr int chunkBytes = 1 << 20;

juce::String sizeText(juce::int64 bytes)
{
    return juce::String((double) bytes / 1.0e9, 1) + " GB";
}
} // namespace

const std::vector<DownloadableDrumKit>& downloadableDrumKits()
{
    // From the official kit pages (checked 12 Nov 2026): sizes and MD5s in notes/research/drumgizmo-kits.md.
    static const std::vector<DownloadableDrumKit> kits {
        { "CrocellKit", "CrocellKit 1.1", "Metal and rock kit, recorded by the Danish band Crocell",
          "https://drumgizmo.org/kits/CrocellKit/CrocellKit1_1.zip", 5646502341LL, 9200000000LL, "fa2be0f847bcd8ddef3830c1523690d3" },
        { "MuldjordKit3", "MuldjordKit 3", "Metal and rock kit, a Tama Superstar recorded by Lars Muldjord",
          "https://drumgizmo.org/kits/MuldjordKit/MuldjordKit3.zip", 2536576789LL, 4000000000LL, "8a66a3e90bbf15687b2d34fd355024f2" },
    };

    return kits;
}

bool isDrumKitInstalled(const DownloadableDrumKit& kit, const juce::File& kitsFolder)
{
    for (const auto& entry : scanDrumKits(kitsFolder))
        if (entry.folderName == kit.folderName)
            return true;

    return false;
}

//==============================================================================
DrumKitDownloader::DrumKitDownloader()
    : juce::Thread("Drum kit download")
{
}

DrumKitDownloader::~DrumKitDownloader()
{
    stopThread(10000); // a running unpack is killed in run()
}

bool DrumKitDownloader::start(const DownloadableDrumKit& kit, const juce::File& folder)
{
    if (isThreadRunning())
        return false;

    job = kit;
    kitsFolder = folder;

    {
        const std::lock_guard<std::mutex> guard(statusLock);
        const int finished = status.finishedCount;
        status = {};
        status.state = Status::State::downloading;
        status.folderName = kit.folderName;
        status.title = kit.title;
        status.total = kit.downloadBytes;
        status.finishedCount = finished;
    }

    startThread(juce::Thread::Priority::low);
    return true;
}

void DrumKitDownloader::cancel()
{
    signalThreadShouldExit();
}

DrumKitDownloader::Status DrumKitDownloader::getStatus() const
{
    const std::lock_guard<std::mutex> guard(statusLock);
    return status;
}

void DrumKitDownloader::setState(Status::State state)
{
    const std::lock_guard<std::mutex> guard(statusLock);
    status.state = state;
}

void DrumKitDownloader::fail(const juce::String& message)
{
    const std::lock_guard<std::mutex> guard(statusLock);
    status.state = threadShouldExit() ? Status::State::cancelled : Status::State::failed;
    status.error = threadShouldExit() ? juce::String() : message;
}

void DrumKitDownloader::run()
{
    const auto work = kitsFolder.getChildFile(".downloading"); // hidden: scanDrumKits skips it
    const auto zip = work.getChildFile(juce::String(job.folderName) + ".zip");
    const auto target = kitsFolder.getChildFile(job.folderName);

    if (isDrumKitInstalled(job, kitsFolder) || target.exists())
        return fail(juce::String(job.title) + " is already in the DrumKits folder.");

    if (! work.createDirectory().wasOk())
        return fail("Could not create " + work.getFullPathName() + ".");

    // Enough room for the rest of the zip and the unpacked kit (the zip is deleted at the end).
    const auto have = zip.existsAsFile() ? zip.getSize() : 0;
    const auto need = (job.downloadBytes - have) + job.unpackedBytes + spareBytes;

    if (kitsFolder.getBytesFreeOnVolume() < need)
        return fail("Not enough free disk space: " + juce::String(job.title) + " needs about " + sizeText(need) + ", and "
                    + sizeText(kitsFolder.getBytesFreeOnVolume()) + " is free.");

    if (! zip.existsAsFile() || zip.getSize() != job.downloadBytes)
        if (! download(zip))
            return; // download() said why

    setState(Status::State::checking);

    if (juce::String(job.md5).isNotEmpty() && juce::MD5(zip).toHexString() != job.md5)
    {
        zip.deleteFile(); // a broken file: start again next time
        return fail("The download was damaged (its checksum does not match). Try again.");
    }

    if (threadShouldExit())
        return fail({});

    setState(Status::State::unpacking);
    const auto unpacked = work.getChildFile(juce::String(job.folderName) + " (unpacking)");
    unpacked.deleteRecursively();

    if (! unpack(zip, unpacked))
    {
        unpacked.deleteRecursively();
        return; // unpack() said why
    }

    // The kit's own folder inside the zip (or the zip's top level when it has none) becomes DrumKits/<folderName>.
    const auto found = scanDrumKits(unpacked);
    auto source = found.empty() ? juce::File() : unpacked.getChildFile(found.front().folderName);

    if (found.empty() && ! scanDrumKits(work).empty())
        source = unpacked;

    if (source == juce::File() || ! source.moveFileTo(target))
    {
        unpacked.deleteRecursively();
        return fail("The zip does not hold a DrumGizmo kit that could be installed.");
    }

    unpacked.deleteRecursively();
    zip.deleteFile();
    work.deleteFile(); // only when empty

    const std::lock_guard<std::mutex> guard(statusLock);
    status.state = Status::State::finished;
    status.done = status.total;
    ++status.finishedCount;
}

bool DrumKitDownloader::download(const juce::File& zip)
{
    // Resume a partial download when the server takes a range (drumgizmo.org does).
    juce::int64 have = zip.existsAsFile() ? zip.getSize() : 0;

    if (have > job.downloadBytes)
    {
        zip.deleteFile();
        have = 0;
    }

    int statusCode = 0;
    const auto options = juce::URL::InputStreamOptions(juce::URL::ParameterHandling::inAddress)
                             .withConnectionTimeoutMs(30000)
                             .withStatusCode(&statusCode)
                             .withExtraHeaders(have > 0 ? "Range: bytes=" + juce::String(have) + "-" : juce::String());

    const juce::URL url(job.url);
    auto in = url.createInputStream(options);

    if (in == nullptr)
    {
        fail("Could not reach " + url.getDomain() + ". Check the internet connection and try again.");
        return false;
    }

    const bool resumed = have > 0 && statusCode == 206;

    if (! url.isLocalFile() && statusCode != 200 && statusCode != 206)
    {
        fail("The server answered " + juce::String(statusCode) + " for " + url.getFileName() + ".");
        return false;
    }

    if (! resumed)
    {
        zip.deleteFile();
        have = 0;
    }

    juce::FileOutputStream out(zip); // appends to an existing file

    if (! out.openedOk())
    {
        fail("Could not write " + zip.getFullPathName() + ".");
        return false;
    }

    juce::HeapBlock<char> buffer((size_t) chunkBytes);
    juce::int64 done = have;

    while (! threadShouldExit())
    {
        const int got = in->read(buffer.get(), chunkBytes);

        if (got <= 0)
            break;

        if (! out.write(buffer.get(), (size_t) got))
        {
            fail("Could not write the download (is the disk full?).");
            return false;
        }

        done += got;
        const std::lock_guard<std::mutex> guard(statusLock);
        status.done = done;
    }

    out.flush();

    if (threadShouldExit())
    {
        fail({});
        return false;
    }

    if (done != job.downloadBytes)
    {
        fail("The download stopped early (" + sizeText(done) + " of " + sizeText(job.downloadBytes) + "). Try again: it goes on from there.");
        return false;
    }

    return true;
}

bool DrumKitDownloader::unpack(const juce::File& zip, const juce::File& into)
{
    if (! into.createDirectory().wasOk())
    {
        fail("Could not create " + into.getFullPathName() + ".");
        return false;
    }

#if JUCE_IOS || JUCE_ANDROID
    // No unzip program to start here, so JUCE's ZipFile it is: zips under 4 GB only (no Zip64).
    if (zip.getSize() >= (juce::int64) 0xffffffff)
    {
        fail("This kit is too large to unpack on a phone or tablet (over 4 GB).");
        return false;
    }

    juce::ZipFile archive(zip);

    if (archive.getNumEntries() == 0)
    {
        fail("Unpacking the kit failed (the download is not a readable zip).");
        return false;
    }

    for (int i = 0; i < archive.getNumEntries(); ++i)
    {
        if (threadShouldExit())
        {
            fail({});
            return false;
        }

        if (const auto result = archive.uncompressEntry(i, into, true); result.failed())
        {
            fail("Unpacking the kit failed (" + result.getErrorMessage() + ").");
            return false;
        }
    }

    return true;
#else
    // The system's own unzip: JUCE's ZipFile cannot read zips over 4 GB (no Zip64).
   #if JUCE_WINDOWS
    const juce::StringArray command { juce::File::getSpecialLocation(juce::File::windowsSystemDirectory).getChildFile("tar.exe").getFullPathName(),
                                      "-xf", zip.getFullPathName(), "-C", into.getFullPathName() };
   #elif JUCE_MAC
    const juce::StringArray command { "/usr/bin/ditto", "-x", "-k", zip.getFullPathName(), into.getFullPathName() };
   #else
    const juce::StringArray command { "unzip", "-q", "-o", zip.getFullPathName(), "-d", into.getFullPathName() };
   #endif

    juce::ChildProcess process;

    if (! process.start(command, 0))
    {
        fail("Could not start " + command[0] + " to unpack the kit.");
        return false;
    }

    while (process.isRunning())
    {
        if (threadShouldExit())
        {
            process.kill();
            fail({});
            return false;
        }

        process.waitForProcessToFinish(200);
    }

    if (process.getExitCode() != 0)
    {
        fail("Unpacking the kit failed (" + command[0].fromLastOccurrenceOf("/", false, false).fromLastOccurrenceOf("\\", false, false)
             + " exit code " + juce::String(process.getExitCode()) + ").");
        return false;
    }

    return true;
#endif
}

} // namespace dsg
