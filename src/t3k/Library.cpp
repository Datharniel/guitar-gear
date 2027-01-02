#include "t3k/Library.h"

namespace dsg::t3k
{

namespace
{
const char* metadataName = "tone.json";

juce::String extensionFor(const Tone& tone, const Model& model)
{
    // The download URL's own extension when it has a known one, otherwise by format.
    const auto path = model.url.upToFirstOccurrenceOf("?", false, false);
    const auto ext = path.fromLastOccurrenceOf(".", true, false).toLowerCase();

    for (const auto* known : { ".nam", ".wav", ".aif", ".aiff", ".flac" })
        if (ext == known)
            return ext;

    return tone.format == "ir" ? ".wav" : ".nam";
}

juce::var metadataFor(const Tone& tone, const juce::var& previous)
{
    auto object = std::make_unique<juce::DynamicObject>();
    object->setProperty("tone_id", tone.id);
    object->setProperty("title", tone.title);
    object->setProperty("creator", tone.creator.name());
    object->setProperty("creator_url", tone.creator.url);
    object->setProperty("license", tone.license);
    object->setProperty("url", tone.url);
    object->setProperty("gear", gearToWire(tone.gear));
    object->setProperty("format", tone.format);
    object->setProperty("image", tone.images.isEmpty() ? juce::String() : tone.images[0]);
    object->setProperty("models", previous.getProperty("models", juce::var(juce::Array<juce::var>())));
    return juce::var(object.release());
}
} // namespace

Library::Library(juce::File rootFolder)
    : root(std::move(rootFolder))
{
}

juce::String Library::sanitise(const juce::String& name)
{
    auto s = name.retainCharacters("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789-_ ().,+&").trim();

    while (s.contains("  "))
        s = s.replace("  ", " ");

    return s.substring(0, 60).trim();
}

juce::File Library::folderFor(int toneId) const
{
    // The folder name starts with the id; the title may change on TONE3000.
    const auto matches = root.findChildFiles(juce::File::findDirectories, false, juce::String(toneId) + " *");
    return matches.isEmpty() ? juce::File() : matches.getFirst();
}

juce::File Library::fileFor(const Tone& tone, const Model& model) const
{
    auto folder = folderFor(tone.id);

    if (folder == juce::File())
        folder = root.getChildFile(juce::String(tone.id) + " " + sanitise(tone.title));

    return folder.getChildFile(juce::String(model.id) + " " + sanitise(model.name.isNotEmpty() ? model.name : tone.title)
                               + extensionFor(tone, model));
}

std::optional<juce::File> Library::store(const Tone& tone, const Model& model, const juce::MemoryBlock& data, juce::String& error) const
{
    const auto file = fileFor(tone, model);

    if (! file.getParentDirectory().createDirectory())
    {
        error = "Could not create " + file.getParentDirectory().getFullPathName();
        return std::nullopt;
    }

    // Write to a temporary file first, so a failed download never leaves half a model behind.
    juce::TemporaryFile temporary(file);

    if (! temporary.getFile().replaceWithData(data.getData(), data.getSize()) || ! temporary.overwriteTargetFileWithTemporary())
    {
        error = "Could not write " + file.getFullPathName();
        return std::nullopt;
    }

    const auto metadataFile = file.getParentDirectory().getChildFile(metadataName);
    auto metadata = metadataFor(tone, juce::JSON::parse(metadataFile.loadFileAsString()));
    auto* models = metadata.getProperty("models", {}).getArray();

    if (models != nullptr)
    {
        models->removeIf([&](const juce::var& m) { return (int) m.getProperty("model_id", 0) == model.id; });
        auto entry = std::make_unique<juce::DynamicObject>();
        entry->setProperty("model_id", model.id);
        entry->setProperty("name", model.name);
        entry->setProperty("file", file.getFileName());
        entry->setProperty("architecture", model.architecture);
        entry->setProperty("size", model.size);
        models->add(juce::var(entry.release()));
    }

    metadataFile.replaceWithText(juce::JSON::toString(metadata));
    return file;
}

std::optional<Library::Entry> Library::find(const juce::File& file) const
{
    if (! file.isAChildOf(root))
        return std::nullopt;

    const auto metadata = juce::JSON::parse(file.getParentDirectory().getChildFile(metadataName).loadFileAsString());

    if (! metadata.isObject())
        return std::nullopt;

    Entry entry;
    entry.toneId = (int) metadata.getProperty("tone_id", 0);
    entry.toneTitle = metadata.getProperty("title", "").toString();
    entry.creator = metadata.getProperty("creator", "").toString();
    entry.license = metadata.getProperty("license", "").toString();
    entry.toneUrl = metadata.getProperty("url", "").toString();
    entry.format = metadata.getProperty("format", "").toString();
    entry.gear = gearFromWire(metadata.getProperty("gear", "").toString());
    entry.file = file;

    if (const auto* models = metadata.getProperty("models", {}).getArray())
    {
        for (const auto& m : *models)
        {
            if (m.getProperty("file", "").toString() == file.getFileName())
            {
                entry.modelId = (int) m.getProperty("model_id", 0);
                entry.modelName = m.getProperty("name", "").toString();
            }
        }
    }

    return entry.toneId > 0 ? std::optional<Entry>(entry) : std::nullopt;
}

std::optional<juce::File> Library::findModelWhere(int toneId, const std::function<bool(const juce::var&)>& matches) const
{
    const auto folder = folderFor(toneId);

    if (folder == juce::File())
        return std::nullopt;

    const auto metadata = juce::JSON::parse(folder.getChildFile(metadataName).loadFileAsString());

    if (const auto* models = metadata.getProperty("models", {}).getArray())
    {
        for (const auto& m : *models)
        {
            if (matches(m))
            {
                const auto file = folder.getChildFile(m.getProperty("file", "").toString());

                if (file.existsAsFile())
                    return file;
            }
        }
    }

    return std::nullopt;
}

std::optional<juce::File> Library::findModel(int toneId, int modelId) const
{
    return findModelWhere(toneId, [modelId](const juce::var& m) { return (int) m.getProperty("model_id", 0) == modelId; });
}

std::optional<juce::File> Library::findModel(int toneId, const juce::String& modelName) const
{
    return findModelWhere(toneId, [&modelName](const juce::var& m)
    {
        return m.getProperty("name", "").toString().trim() == modelName.trim() && m.getProperty("architecture", "").toString() != "1";
    });
}

} // namespace dsg::t3k
