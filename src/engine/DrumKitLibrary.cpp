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
/**
    Older kits (CrocellKit, MuldjordKit) have no metadata block: the credits come from the drumkit's
    description attribute and the README next to it ("Sampled by: ...", the licence sentence).
*/
void fillCredits(SampledDrumKit& kit, const juce::XmlElement& kitXml, const juce::File& folder)
{
    if (kit.description.isEmpty())
        kit.description = kitXml.getStringAttribute("description");

    juce::String readme;

    for (const auto& file : folder.findChildFiles(juce::File::findFiles, false))
    {
        const auto name = file.getFileName().toLowerCase();

        if ((name.startsWith("readme") || name.startsWith("license") || name.startsWith("licence")) && file.getSize() < 200000)
            readme << file.loadFileAsString() << "\n";
    }

    if (kit.licence.isEmpty())
    {
        const auto text = (readme + " " + kit.description).toLowerCase();

        if (text.contains("attribution 4.0") && ! text.contains("sharealike 4.0"))
            kit.licence = "CC BY 4.0";
        else if (text.contains("attribution-sharealike 4.0") || text.contains("sharealike 4.0"))
            kit.licence = "CC BY-SA 4.0";
        else if (text.contains("attribution-sharealike 3.0"))
            kit.licence = "CC BY-SA 3.0";
    }

    if (kit.author.isEmpty())
    {
        for (const auto* key : { "sampled by:", "author:", "created by" })
        {
            for (const auto& line : juce::StringArray::fromLines(readme + "\n" + kit.description))
            {
                const auto at = line.toLowerCase().indexOf(key);

                if (at >= 0)
                {
                    auto who = line.substring(at + (int) std::strlen(key)).trim();
                    who = who.upToFirstOccurrenceOf(" for ", false, true).upToFirstOccurrenceOf(".", false, false).trim();

                    if (who.isNotEmpty() && who.length() < 60)
                    {
                        kit.author = who;
                        break;
                    }
                }
            }

            if (kit.author.isNotEmpty())
                break;
        }
    }

    if (kit.website.isEmpty() && (readme + kit.description).containsIgnoreCase("drumgizmo"))
        kit.website = "DrumGizmo.org";
}

constexpr float referenceRms = 0.12f; // the hardest snare hit's energy over its first 150 ms, in every kit
} // namespace

juce::File drumKitsFolder()
{
    return supportFolder().getChildFile("DrumKits");
}

MicMix micMixFor(const juce::String& channelName, juce::StringRef)
{
    const auto name = channelName.toLowerCase().retainCharacters("abcdefghijklmnopqrstuvwxyz0123456789");
    const bool centre = name.contains("center") || name.contains("centre") || name.endsWith("mid") || name.endsWith("c");
    const bool leftSide = ! centre && (name.endsWith("l") || name.endsWith("left"));
    const bool rightSide = ! centre && (name.endsWith("r") || name.endsWith("right"));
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

    const auto closeMic = [](float level) { return MicMix { level, level, true }; };

    if (name.contains("hihat") || name.startsWith("hh") || name.contains("hat"))
        return closeMic(0.45f);

    if (name.contains("ride"))
        return closeMic(0.45f);

    if (name.contains("snare") || name.startsWith("sn"))
        return closeMic(name.contains("bot") ? 0.3f : 0.7f);

    if (name.contains("kick") || name.contains("kdrum") || name.startsWith("bd") || name.startsWith("kd"))
        return closeMic(0.6f);

    if (name.contains("tom"))
        return closeMic(0.55f);

    return closeMic(0.4f);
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
        juce::Array<juce::File> kitFiles, mapFiles;

        // The drumkit and MIDI map XMLs sit in the kit's folder or one level down (as the zips unpack).
        for (const auto& xmlFile : kitFolder.findChildFiles(juce::File::findFiles, true, "*.xml"))
        {
            if (xmlFile.getParentDirectory() != kitFolder && xmlFile.getParentDirectory().getParentDirectory() != kitFolder)
                continue; // deeper: instrument files

            // Only the root tag is needed: read the start of the file.
            juce::FileInputStream in(xmlFile);
            juce::MemoryBlock start;

            if (in.openedOk())
                in.readIntoMemoryBlock(start, 400);

            const auto head = start.toString();

            if (head.contains("<drumkit"))
                kitFiles.add(xmlFile);
            else if (head.contains("<midimap"))
                mapFiles.add(xmlFile);
        }

        // Several versions of one kit (CrocellKit: tiny, small, default, full): the fullest one.
        const auto rank = [](const juce::File& f)
        {
            const auto name = f.getFileNameWithoutExtension().toLowerCase();
            return name.endsWith("full") ? 0 : name.endsWith("default") ? 1 : name.endsWith("small") || name.endsWith("tiny") ? 3 : 2;
        };

        std::sort(kitFiles.begin(), kitFiles.end(), [&](const auto& a, const auto& b) { return rank(a) < rank(b); });

        if (! kitFiles.isEmpty())
        {
            entry.kitFile = kitFiles.getFirst();
            const auto suffix = entry.kitFile.getFileNameWithoutExtension().fromLastOccurrenceOf("_", false, false).toLowerCase();

            for (const auto& map : mapFiles)
                if (entry.midimapFile == juce::File() || map.getFileNameWithoutExtension().toLowerCase().endsWith("_" + suffix))
                    entry.midimapFile = map;

            if (const auto xml = readXml(entry.kitFile))
                entry.title = metadata(*xml, "title").isNotEmpty() ? metadata(*xml, "title") : xml->getStringAttribute("name");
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
    fillCredits(*kit, *kitXml, entry.kitFile.getParentDirectory());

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

    // An instrument's hits (sorted soft to hard), each with the microphones that make it.
    const auto collect = [&](const juce::String& instrumentName)
    {
        std::vector<HitSource> hits;
        const juce::XmlElement* instrument = nullptr;

        for (const auto* candidate : instruments->getChildWithTagNameIterator("instrument"))
            if (candidate->getStringAttribute("name") == instrumentName)
                instrument = candidate;

        if (instrument == nullptr)
            return hits;

        // Instrument channel -> kit channel (its name says where the microphone is).
        std::map<juce::String, juce::String> channelMap;

        for (const auto* map : instrument->getChildWithTagNameIterator("channelmap"))
            channelMap[map->getStringAttribute("in")] = map->getStringAttribute("out");

        const auto instrumentFile = entry.kitFile.getParentDirectory().getChildFile(instrument->getStringAttribute("file"));
        const auto instrumentXml = readXml(instrumentFile);

        if (instrumentXml == nullptr)
            return hits;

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
                    hits.push_back(std::move(hit));
            }
        }

        std::sort(hits.begin(), hits.end(), [](const auto& a, const auto& b) { return a.power < b.power; });
        return hits;
    };

    // Which instrument plays each of our drums. A second kick (a double pedal: notes 35 and 36 on
    // two drums) is kept too, for fast kicks.
    std::array<std::array<std::vector<HitSource>, 2>, numDrumVoices> sources;
    int totalHits = 0;

    for (int v = 0; v < numDrumVoices; ++v)
    {
        juce::StringArray names;

        for (const int note : notesFor()[(size_t) v])
            if (const auto found = noteToInstrument.find(note); found != noteToInstrument.end())
                names.addIfNotAlreadyThere(found->second);

        if (names.isEmpty())
            continue; // the kit has no such drum: the synthesized one plays it

        kit->pieces[(size_t) v].instrument = names[0];
        sources[(size_t) v][0] = collect(names[0]);

        if ((DrumVoice) v == DrumVoice::kick && names.size() > 1)
            sources[(size_t) v][1] = collect(names[1]);

        totalHits += (int) (sources[(size_t) v][0].size() + sources[(size_t) v][1].size());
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

    for (int n = 0; n < numDrumVoices * 2; ++n)
    {
        const int v = n / 2, side = n % 2; // each drum, then its second kick if any
        auto& piece = kit->pieces[(size_t) v];

        for (const auto& source : sources[(size_t) v][(size_t) side])
        {
            if (progress && ! progress((float) done++ / (float) totalHits))
            {
                error = "Cancelled";
                return nullptr;
            }

            juce::AudioBuffer<float> stereo;
            std::map<juce::String, juce::AudioBuffer<float>> files; // each file read once per hit

            // Two passes: overheads and room first (they say where the drum is), then the close mics there.
            for (const bool closePass : { false, true })
            {
                float pan = 0.0f; // -1 left .. +1 right

                // Kick and snare stay in the middle, as in any mix; the rest sit where the kit has them.
                const bool centred = (DrumVoice) v == DrumVoice::kick || (DrumVoice) v == DrumVoice::snare;

                if (closePass && ! centred && stereo.getNumSamples() > 0)
                {
                    const float l = stereo.getRMSLevel(0, 0, stereo.getNumSamples());
                    const float r = stereo.getRMSLevel(1, 0, stereo.getNumSamples());
                    pan = l + r > 0.0f ? (r - l) / (r + l) : 0.0f;
                }

                const double angle = (pan + 1.0) * juce::MathConstants<double>::pi * 0.25;
                const float closeLeft = (float) (std::cos(angle) * juce::MathConstants<double>::sqrt2);
                const float closeRight = (float) (std::sin(angle) * juce::MathConstants<double>::sqrt2);

                for (const auto& channel : source.channels)
                {
                    if (channel.mix.close != closePass)
                        continue;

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

                    const float gainLeft = closePass ? channel.mix.left * closeLeft : channel.mix.left;
                    const float gainRight = closePass ? channel.mix.right * closeRight : channel.mix.right;
                    stereo.addFrom(0, 0, audio, channel.fileChannel, 0, audio.getNumSamples(), gainLeft);
                    stereo.addFrom(1, 0, audio, channel.fileChannel, 0, audio.getNumSamples(), gainRight);
                }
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

            (side == 0 ? piece.hits : piece.otherHits).push_back(std::move(hit));
        }
    }

    // One level for every kit, by ear rather than by peak: the hardest snare hit (or kick, without a
    // snare) has the same energy over its first 150 ms in every kit.
    const auto attackRms = [&kit](const SampledDrumKit::Hit& hit)
    {
        const int frames = std::min(hit.length, (int) (0.15 * kit->sampleRate));
        double sum = 0.0;

        for (int i = 0; i < frames; ++i)
            sum += 0.5 * ((double) hit.left(i) * hit.left(i) + (double) hit.right(i) * hit.right(i));

        return frames > 0 ? (float) std::sqrt(sum / frames) : 0.0f;
    };

    float reference = 0.0f;

    for (const auto voice : { DrumVoice::snare, DrumVoice::kick })
    {
        if (reference > 0.0f || ! kit->pieces[(size_t) voice].present())
            continue;

        for (const auto& hit : kit->pieces[(size_t) voice].hits)
            reference = std::max(reference, attackRms(hit));
    }

    if (reference <= 0.0f)
        for (const auto& piece : kit->pieces)
            for (const auto& hit : piece.hits)
                reference = std::max(reference, attackRms(hit));

    const float scale = reference > 0.0f ? referenceRms / reference : 1.0f;

    for (auto& piece : kit->pieces)
    {
        for (auto& hit : piece.hits)
            hit.gain *= scale;

        for (auto& hit : piece.otherHits)
            hit.gain *= scale;
    }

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
