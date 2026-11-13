#include "engine/ImportedFiles.h"

#include "engine/SupportFolder.h"

namespace dsg
{

namespace
{
constexpr const char* portablePrefix = "support:";

const char* subfolderFor(SlotKind kind)
{
    switch (kind)
    {
        case SlotKind::amp: return "Amps";
        case SlotKind::cab: return "Cabs";
        case SlotKind::pedal: return "Captures";
        case SlotKind::space: return "Spaces";
    }

    return "Other";
}

bool sameContent(const juce::File& a, const juce::File& b)
{
    if (a.getSize() != b.getSize())
        return false;

    juce::MemoryBlock left, right;
    return a.loadFileAsData(left) && b.loadFileAsData(right) && left == right;
}
} // namespace

juce::File importedFilesFolder()
{
    return supportFolder().getChildFile("Imported");
}

juce::File importIntoSupportFolder(const juce::File& file, SlotKind kind)
{
    if (file == juce::File() || ! file.existsAsFile() || file.isAChildOf(supportFolder()))
        return file;

    const auto folder = importedFilesFolder().getChildFile(subfolderFor(kind));

    if (! folder.createDirectory().wasOk())
        return file;

    // The same name: the same file again, or another one that needs its own name.
    auto target = folder.getChildFile(file.getFileName());

    for (int n = 2; target.existsAsFile(); ++n)
    {
        if (sameContent(file, target))
            return target;

        target = folder.getChildFile(file.getFileNameWithoutExtension() + " (" + juce::String(n) + ")" + file.getFileExtension());
    }

    return file.copyFileTo(target) ? target : file;
}

juce::String portablePath(const juce::String& absolutePath)
{
    if (absolutePath.isEmpty() || ! juce::File::isAbsolutePath(absolutePath))
        return absolutePath;

    const juce::File file(absolutePath);
    const auto support = supportFolder();

    if (! file.isAChildOf(support))
        return absolutePath;

    return portablePrefix + file.getRelativePathFrom(support).replaceCharacter('\\', '/');
}

juce::String resolvePortablePath(const juce::String& stored)
{
    if (! stored.startsWith(portablePrefix))
    {
        // An absolute path into the support folder of the old name (before the rename): now in the new one.
        const auto legacy = legacySupportFolder().getFullPathName() + juce::File::getSeparatorString();

        if (stored.startsWith(legacy) && ! juce::File(stored).exists())
            return supportFolder().getChildFile(stored.substring(legacy.length())).getFullPathName();

        return stored;
    }

    return supportFolder().getChildFile(stored.substring((int) std::strlen(portablePrefix))).getFullPathName();
}

bool importPresetFiles(Preset& preset)
{
    bool changed = false;

    const auto gather = [&changed](SlotFile& slot, SlotKind kind)
    {
        if (slot.path.isEmpty() || ! juce::File::isAbsolutePath(slot.path))
            return;

        const juce::File original(slot.path);
        const auto imported = importIntoSupportFolder(original, kind);

        if (imported != original)
        {
            slot.path = imported.getFullPathName();
            changed = true;
        }
    };

    for (auto& slot : preset.amps)
        gather(slot, SlotKind::amp);

    for (auto& slot : preset.cabs)
        gather(slot, SlotKind::cab);

    for (auto& slot : preset.capture)
        gather(slot, SlotKind::pedal);

    for (auto& slot : preset.space)
        gather(slot, SlotKind::space);

    return changed;
}

} // namespace dsg
