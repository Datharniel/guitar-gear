#include "t3k/Types.h"

namespace dsg::t3k
{

namespace
{
juce::String text(const juce::var& v, const char* key)
{
    const auto p = v.getProperty(key, {});
    return p.isVoid() || p.isUndefined() ? juce::String() : p.toString();
}

int number(const juce::var& v, const char* key)
{
    return (int) v.getProperty(key, 0);
}

struct GearName
{
    Gear gear;
    const char* wire;
    const char* label;
};

constexpr GearName gears[] {
    { Gear::amp, "amp", "Amp" },
    { Gear::ampCab, "amp-cab", "Amp + Cab" },
    { Gear::pedal, "pedal", "Pedal" },
    { Gear::outboard, "outboard", "Outboard" },
    { Gear::cab, "cab", "Cabinet" },
    { Gear::space, "space", "Space" },
    { Gear::experimental, "experimental", "Experimental" },
};
} // namespace

Gear gearFromWire(const juce::String& wire)
{
    if (wire == "full-rig") // deprecated alias
        return Gear::ampCab;

    for (const auto& g : gears)
        if (wire == g.wire)
            return g.gear;

    return Gear::unknown;
}

juce::String gearToWire(Gear gear)
{
    for (const auto& g : gears)
        if (g.gear == gear)
            return g.wire;

    return {};
}

juce::String gearLabel(Gear gear)
{
    for (const auto& g : gears)
        if (g.gear == gear)
            return g.label;

    return "Unknown";
}

juce::String licenseLabel(const juce::String& license)
{
    static const std::map<juce::String, juce::String> labels {
        { "t3k", "TONE3000" }, { "cc-by", "CC BY" }, { "cc-by-sa", "CC BY-SA" }, { "cc-by-nc", "CC BY-NC" },
        { "cc-by-nc-sa", "CC BY-NC-SA" }, { "cc-by-nd", "CC BY-ND" }, { "cc-by-nc-nd", "CC BY-NC-ND" }, { "cco", "CC0" },
    };
    const auto it = labels.find(license);
    return it != labels.end() ? it->second : license;
}

juce::String formatLabel(const juce::String& format)
{
    if (format == "nam") return "NAM";
    if (format == "ir") return "IR";
    if (format == "aida-x") return "AIDA-X";
    if (format == "aa-snapshot") return "AA Snapshot";
    if (format == "proteus") return "Proteus";
    return format;
}

Creator Creator::fromVar(const juce::var& v)
{
    Creator c;
    c.id = number(v, "id");
    c.username = text(v, "username");
    c.displayName = text(v, "display_name");
    c.avatarUrl = text(v, "avatar_url");
    c.url = text(v, "url");
    c.verified = (bool) v.getProperty("is_verified", false);
    return c;
}

Tone Tone::fromVar(const juce::var& v)
{
    Tone t;
    t.id = number(v, "id");
    t.title = text(v, "title");
    t.description = text(v, "description");
    t.gear = gearFromWire(text(v, "gear"));
    t.format = text(v, "format");
    t.license = text(v, "license");
    t.creator = Creator::fromVar(v.getProperty("user", {}));
    t.url = text(v, "url");
    t.modelsCount = number(v, "models_count");
    t.a1ModelsCount = number(v, "a1_models_count");
    t.a2ModelsCount = number(v, "a2_models_count");
    t.irsCount = number(v, "irs_count");
    t.isPublic = (bool) v.getProperty("is_public", true);

    if (const auto* images = v.getProperty("images", {}).getArray())
        for (const auto& image : *images)
            t.images.add(image.toString());

    // Older payloads only had `platform` for the format.
    if (t.format.isEmpty())
        t.format = text(v, "platform");

    return t;
}

Model Model::fromVar(const juce::var& v)
{
    Model m;
    m.id = number(v, "id");
    m.toneId = number(v, "tone_id");
    m.name = text(v, "name");
    m.url = text(v, "model_url");
    m.size = text(v, "size");
    m.architecture = text(v, "architecture_version");
    m.contentHash = text(v, "content_hash");
    return m;
}

int indexOfModel(const juce::Array<Model>& models, int modelId, const juce::String& modelName)
{
    for (int i = 0; i < models.size(); ++i)
        if (modelId > 0 ? models.getReference(i).id == modelId : models.getReference(i).name.trim() == modelName.trim())
            return i;

    return -1;
}

} // namespace dsg::t3k
