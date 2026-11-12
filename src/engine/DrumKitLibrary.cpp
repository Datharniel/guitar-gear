#include "engine/DrumKitLibrary.h"

#include "engine/SupportFolder.h"

#include <juce_audio_formats/juce_audio_formats.h>

#include <algorithm>
#include <cmath>

namespace dsg
{

namespace
{
/** General MIDI drum notes for each drum the machine plays, in order of preference. */
const std::array<std::vector<int>, numDrumVoices>& notesFor()
{
    static const std::array<std::vector<int>, numDrumVoices> notes { {
        { 36, 35 },     // kick
        { 38, 40 },     // snare
        { 42, 44 },     // closed hi-hat (or the pedal)
        { 46 },         // open hi-hat
        { 51, 59, 53 }, // ride
        { 49, 57, 55 }, // crash
        { 52 },         // china
        { 50, 48 },     // high tom
        { 47, 45 },     // mid tom
        { 43, 41 },     // floor tom
    } };
    return notes;
}

std::unique_ptr<juce::XmlElement> readXml(const juce::File& file)
{
    return file.existsAsFile() ? juce::XmlDocument::parse(file) : nullptr;
}

juce::String metadata(const juce::XmlElement& kit, const char* name)
{
    if (const auto* meta = kit.getChildByName("metadata"))
        if (const auto* item = meta->getChildByName(name))
            return item->getAllSubText().trim();

    return {};
}

/** An instrument's hits: for each, the audio files and channels that make it, and its power. */
struct HitSource
{
    float power = 0.0f;
    struct Channel
    {
        juce::File file;
        int fileChannel = 0; // 0-based
        MicMix mix;
    };
    std::vector<Channel> channels;
};

constexpr float silenceDb = -80.0f; // the end of a hit is trimmed where it stays below this (relative to its peak)
constexpr float loudestHitPeak = 0.8f; // the kit is scaled so its loudest kick or snare peaks here
} // namespace

juce::File drumKitsFolder()
{
    return supportFolder().getChildFile("DrumKits");
}

MicMix micMixFor(const juce::String& channelName, juce::StringRef)
{
    const auto name = channelName.toLowerCase().retainCharacters("abcdefghijklmnopqrstuvwxyz0123456789");
    const bool leftSide = name.endsWith("l") || name.endsWith("left");
    const bool rightSide = name.endsWith("r") || name.endsWith("right");
    const auto pair = [leftSide, rightSide](float gain) -> MicMix
    {
        if (leftSide)
            return { gain, 0.0f };

        if (rightSide)
            return { 0.0f, gain };

        return { gain * 0.7f, gain * 0.7f };
    };

    if (name.contains("trig"))
        return {}; // a trigger signal, not a sound

    if (name.startsWith("amb") || name.contains("room"))
        return pair(0.55f);

    if (name.startsWith("oh") || name.contains("overhead"))
        return pair(0.8f);

    if (name.contains("hihat") || name.startsWith("hh") || name.contains("hat"))
        return { 0.55f, 0.3f };

    if (name.contains("ride"))
        return { 0.25f, 0.6f };

    if (name.contains("snare") || name.startsWith("sn"))
        return name.contains("bot") ? MicMix { 0.3f, 0.3f } : MicMix { 0.7f, 0.7f };

    if (name.contains("kick") || name.contains("kdrum") || name.startsWith("bd") || name.startsWith("kd"))
        return { 0.6f, 0.6f };

    if (name.contains("tom"))
    {
        if (name.contains("1"))
            return { 0.65f, 0.4f };

        if (name.contains("2"))
            return { 0.5f, 0.55f };

        return { 0.35f, 0.7f }; // tom 3, 4, floor
    }

    return { 0.4f, 0.4f };
}

std::vector<DrumKitEntry> scanDrumKits(const juce::File& folder)
{
    std::vector<DrumKitEntry> kits;

    for (const auto& kitFolder : folder.findChildFiles(juce::File::findDirectories, false))
    {
        if (kitFolder.getFileName().startsWithChar('.') || kitFolder.getFileName() == "downloads")
            continue;

        DrumKitEntry entry;
        entry.folderName = kitFolder.getFileName();

        // The drumkit and MIDI map XMLs sit in the kit's folder or one level down (as the zips unpack).
        for (const auto& xmlFile : kitFolder.findChildFiles(juce::File::findFiles, true, "*.xml"))
        {
            if (xmlFile.getRelativePathFrom(kitFolder).containsChar(juce::File::getSeparatorChar())
                && xmlFile.getParentDirectory().getParentDirectory() != kitFolder)
                continue; // deeper than one level: instrument files

            // Only the root tag is needed: read the start of the file.
            const auto head = xmlFile.loadFileAsString().substring(0, 400);

            if (head.contains("<drumkit") && entry.kitFile == juce::File())
            {
                entry.kitFile = xmlFile;

                if (const auto xml = readXml(xmlFile))
                    entry.title = metadata(*xml, "title").isNotEmpty() ? metadata(*xml, "title") : xml->getStringAttribute("name");
            }
            else if (head.contains("<midimap") && entry.midimapFile == juce::File())
            {
                entry.midimapFile = xmlFile;
            }
        }

        if (entry.kitFile != juce::File() && entry.midimapFile != juce::File())
        {
            if (entry.title.isEmpty())
                entry.title = entry.folderName;

            kits.push_back(entry);
        }
    }

    std::sort(kits.begin(), kits.end(), [](const auto& a, const auto& b) { return a.title.compareIgnoreCase(b.title) < 0; });
    return kits;
}

std::shared_ptr<const SampledDrumKit> loadDrumGizmoKit(const DrumKitEntry& entry, const std::function<bool(float)>& progress, juce::String& error)
{
    const auto kitXml = readXml(entry.kitFile);
    const auto mapXml = readXml(entry.midimapFile);

    if (kitXml == nullptr || ! kitXml->hasTagName("drumkit") || mapXml == nullptr || ! mapXml->hasTagName("midimap"))
    {
        error = "Not a DrumGizmo kit (its drumkit or MIDI map file could not be read)";
        return nullptr;
    }

    auto kit = std::make_shared<SampledDrumKit>();
    kit->folderName = entry.folderName;
    kit->name = metadata(*kitXml, "title").isNotEmpty() ? metadata(*kitXml, "title") : entry.title;
    kit->author = metadata(*kitXml, "author");
    kit->licence = metadata(*kitXml, "license");
    kit->website = metadata(*kitXml, "website");
    kit->description = metadata(*kitXml, "description");

    // Note -> instrument name, then instrument name -> its XML and channel map.
    std::map<int, juce::String> noteToInstrument;

    for (const auto* map : mapXml->getChildWithTagNameIterator("map"))
        noteToInstrument[map->getIntAttribute("note")] = map->getStringAttribute("instr");

    const auto* instruments = kitXml->getChildByName("instruments");

    if (instruments == nullptr)
    {
        error = "The kit lists no instruments";
        return nullptr;
    }

    // Which instrument plays each of our drums, and its hits.
    std::array<std::vector<HitSource>, numDrumVoices> sources;
    int totalHits = 0;

    for (int v = 0; v < numDrumVoices; ++v)
    {
        juce::String instrumentName;

        for (const int note : notesFor()[(size_t) v])
        {
            if (const auto found = noteToInstrument.find(note); found != noteToInstrument.end())
            {
                instrumentName = found->second;
                break;
            }
        }

        if (instrumentName.isEmpty())
            continue; // the kit has no such drum: the synthesized one plays it

        const juce::XmlElement* instrument = nullptr;

        for (const auto* candidate : instruments->getChildWithTagNameIterator("instrument"))
            if (candidate->getStringAttribute("name") == instrumentName)
                instrument = candidate;

        if (instrument == nullptr)
            continue;

        // Instrument channel -> kit channel (its name says where the microphone is).
        std::map<juce::String, juce::String> channelMap;

        for (const auto* map : instrument->getChildWithTagNameIterator("channelmap"))
            channelMap[map->getStringAttribute("in")] = map->getStringAttribute("out");

        const auto instrumentFile = entry.kitFile.getParentDirectory().getChildFile(instrument->getStringAttribute("file"));
        const auto instrumentXml = readXml(instrumentFile);

        if (instrumentXml == nullptr)
            continue;

        kit->pieces[(size_t) v].instrument = instrumentName;

        if (const auto* samples = instrumentXml->getChildByName("samples"))
        {
            for (const auto* sample : samples->getChildWithTagNameIterator("sample"))
            {
                HitSource hit;
                hit.power = (float) sample->getDoubleAttribute("power", 0.0);

                for (const auto* audio : sample->getChildWithTagNameIterator("audiofile"))
                {
                    const auto inChannel = audio->getStringAttribute("channel");
                    const auto out = channelMap.count(inChannel) > 0 ? channelMap[inChannel] : inChannel;
                    const auto mix = micMixFor(out);

                    if (mix.left <= 0.0f && mix.right <= 0.0f)
                        continue;

                    hit.channels.push_back({ instrumentFile.getParentDirectory().getChildFile(audio->getStringAttribute("file")),
                                             juce::jmax(0, audio->getIntAttribute("filechannel", 1) - 1), mix });
                }

                if (! hit.channels.empty())
                    sources[(size_t) v].push_back(std::move(hit));
            }
        }

        std::sort(sources[(size_t) v].begin(), sources[(size_t) v].end(), [](const auto& a, const auto& b) { return a.power < b.power; });
        totalHits += (int) sources[(size_t) v].size();
    }

    if (totalHits == 0)
    {
        error = "The kit has no hits for any drum the drum machine plays";
        return nullptr;
    }

    // Read and mix every hit.
    juce::AudioFormatManager formats;
    formats.registerBasicFormats();
    int done = 0;
    bool rateKnown = false;

    for (int v = 0; v < numDrumVoices; ++v)
    {
        auto& piece = kit->pieces[(size_t) v];

        for (const auto& source : sources[(size_t) v])
        {
            if (progress && ! progress((float) done++ / (float) totalHits))
            {
                error = "Cancelled";
                return nullptr;
            }

            juce::AudioBuffer<float> stereo;
            std::map<juce::String, juce::AudioBuffer<float>> files; // each file read once per hit

            for (const auto& channel : source.channels)
            {
                const auto key = channel.file.getFullPathName();

                if (files.count(key) == 0)
                {
                    std::unique_ptr<juce::AudioFormatReader> reader(formats.createReaderFor(channel.file));

                    if (reader == nullptr || reader->lengthInSamples <= 0 || reader->lengthInSamples > (juce::int64) (reader->sampleRate * 60.0))
                    {
                        error = "Could not read " + channel.file.getFileName();
                        return nullptr;
                    }

                    if (! rateKnown)
                    {
                        kit->sampleRate = reader->sampleRate;
                        rateKnown = true;
                    }

                    juce::AudioBuffer<float> audio((int) reader->numChannels, (int) reader->lengthInSamples);
                    reader->read(&audio, 0, audio.getNumSamples(), 0, true, true);
                    files[key] = std::move(audio);
                }

                const auto& audio = files[key];

                if (channel.fileChannel >= audio.getNumChannels())
                    continue;

                if (stereo.getNumSamples() < audio.getNumSamples())
                {
                    juce::AudioBuffer<float> longer(2, audio.getNumSamples());
                    longer.clear();

                    for (int c = 0; c < stereo.getNumChannels(); ++c)
                        longer.copyFrom(c, 0, stereo, c, 0, stereo.getNumSamples());

                    stereo = std::move(longer);
                }

                stereo.addFrom(0, 0, audio, channel.fileChannel, 0, audio.getNumSamples(), channel.mix.left);
                stereo.addFrom(1, 0, audio, channel.fileChannel, 0, audio.getNumSamples(), channel.mix.right);
            }

            const float peak = stereo.getMagnitude(0, stereo.getNumSamples());

            if (peak <= 0.0f)
                continue;

            // Trim the silent end, and fade the last 5 ms so the cut is never heard.
            const float floor = peak * juce::Decibels::decibelsToGain(silenceDb);
            int length = stereo.getNumSamples();

            while (length > 1 && std::abs(stereo.getSample(0, length - 1)) < floor && std::abs(stereo.getSample(1, length - 1)) < floor)
                --length;

            const int fade = juce::jmin(length, (int) (0.005 * kit->sampleRate));
            stereo.applyGainRamp(0, length - fade, fade, 1.0f, 0.0f);
            stereo.applyGainRamp(1, length - fade, fade, 1.0f, 0.0f);

            SampledDrumKit::Hit hit;
            hit.power = source.power;
            hit.length = length;
            hit.gain = peak / 32767.0f;
            hit.frames.assign((size_t) (2 * (length + 4)), 0);
            const float toInt = 32767.0f / peak;

            for (int i = 0; i < length; ++i)
            {
                hit.frames[(size_t) (2 * i)] = (std::int16_t) std::lround(stereo.getSample(0, i) * toInt);
                hit.frames[(size_t) (2 * i + 1)] = (std::int16_t) std::lround(stereo.getSample(1, i) * toInt);
            }

            piece.hits.push_back(std::move(hit));
        }
    }

    // One level for every kit: the loudest kick or snare hit peaks at `loudestHitPeak`.
    float loudest = 0.0f;

    for (const auto voice : { DrumVoice::kick, DrumVoice::snare })
        for (const auto& hit : kit->pieces[(size_t) voice].hits)
            loudest = std::max(loudest, hit.gain * 32767.0f);

    if (loudest <= 0.0f)
        for (const auto& piece : kit->pieces)
            for (const auto& hit : piece.hits)
                loudest = std::max(loudest, hit.gain * 32767.0f);

    const float scale = loudest > 0.0f ? loudestHitPeak / loudest : 1.0f;

    for (auto& piece : kit->pieces)
        for (auto& hit : piece.hits)
            hit.gain *= scale;

    if (progress)
        progress(1.0f);

    return kit;
}

//==============================================================================
DrumKitLibrary::DrumKitLibrary() : juce::Thread("Drum kit loader")
{
    startThread(juce::Thread::Priority::low);
}

DrumKitLibrary::~DrumKitLibrary()
{
    signalThreadShouldExit();
    notify();
    stopThread(10000);
}

std::shared_ptr<DrumKitLibrary::Ticket> DrumKitLibrary::request(const juce::String& folderName)
{
    auto ticket = std::make_shared<Ticket>();
    ticket->folderName = folderName;

    {
        std::lock_guard<std::mutex> guard(lock);

        if (const auto found = loaded.find(folderName); found != loaded.end())
        {
            if (auto kit = found->second.lock())
            {
                ticket->kit = kit;
                ticket->done.store(true, std::memory_order_release);
                return ticket;
            }
        }

        jobs.push_back(ticket);
    }

    notify();
    return ticket;
}

void DrumKitLibrary::run()
{
    while (! threadShouldExit())
    {
        std::shared_ptr<Ticket> job;

        {
            std::lock_guard<std::mutex> guard(lock);

            if (! jobs.empty())
            {
                job = jobs.front();
                jobs.pop_front();
            }
        }

        if (job == nullptr)
        {
            wait(-1);
            continue;
        }

        if (job->cancelled.load())
            continue;

        // Already loaded by an earlier job?
        std::shared_ptr<const SampledDrumKit> kit;
        {
            std::lock_guard<std::mutex> guard(lock);

            if (const auto found = loaded.find(job->folderName); found != loaded.end())
                kit = found->second.lock();
        }

        juce::String error;

        if (kit == nullptr)
        {
            const auto kits = scanDrumKits(drumKitsFolder());
            const auto entry = std::find_if(kits.begin(), kits.end(), [&](const auto& k) { return k.folderName == job->folderName; });

            if (entry == kits.end())
            {
                error = "not found in the DrumKits folder";
            }
            else
            {
                progress.store(0.0f, std::memory_order_relaxed);
                kit = loadDrumGizmoKit(*entry, [this, &job](float p)
                {
                    progress.store(p, std::memory_order_relaxed);
                    return ! threadShouldExit() && ! job->cancelled.load();
                }, error);
                progress.store(-1.0f, std::memory_order_relaxed);

                if (kit != nullptr)
                {
                    std::lock_guard<std::mutex> guard(lock);
                    loaded[job->folderName] = kit;
                }
            }
        }

        job->kit = kit;
        job->error = error;
        job->done.store(true, std::memory_order_release);
    }
}

} // namespace dsg
