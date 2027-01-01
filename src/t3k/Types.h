#pragma once

#include <juce_core/juce_core.h>

#include <optional>

/**
    TONE3000 API version 1 data types (https://www.tone3000.com/api, read 10 Nov 2026).
    Field names and wire strings follow notes/research/tone3000.md, section 7.
*/
namespace dsg::t3k
{

/** Capture type (the API's `gear`). */
enum class Gear
{
    amp,
    ampCab,
    pedal,
    outboard,
    cab,
    space,
    experimental,
    unknown
};

Gear gearFromWire(const juce::String& text);
juce::String gearToWire(Gear gear); // empty for unknown
juce::String gearLabel(Gear gear);  // "Amp", "Amp + Cab", "Cabinet", ...

/** "CC BY-NC" etc. for a `license` wire value. */
juce::String licenseLabel(const juce::String& license);

/** "NAM", "IR", ... for a `format` wire value. */
juce::String formatLabel(const juce::String& format);

struct Creator
{
    int id = 0;
    juce::String username, displayName, avatarUrl, url;
    bool verified = false;

    /** Display name for verified creators, otherwise the username. */
    juce::String name() const { return displayName.isNotEmpty() ? displayName : username; }

    static Creator fromVar(const juce::var& v);
};

struct Tone
{
    int id = 0;
    juce::String title, description;
    Gear gear = Gear::unknown;
    juce::String format;  // "nam", "ir", ...
    juce::String license; // "t3k", "cc-by", ...
    juce::StringArray images;
    Creator creator;
    juce::String url;     // the tone page on tone3000.com
    int modelsCount = 0, a1ModelsCount = 0, a2ModelsCount = 0, irsCount = 0;
    bool isPublic = true;

    /** Only NAM captures and IRs can be loaded by the engine. */
    bool isLoadable() const { return format == "nam" || format == "ir"; }

    static Tone fromVar(const juce::var& v);
};

struct Model
{
    int id = 0;
    int toneId = 0;
    juce::String name, url, size, architecture, contentHash;

    static Model fromVar(const juce::var& v);
};

/** Which model of a tone a preset means: by id, or by name (A2 before A1, as Client::listModels gives them); -1 if gone. */
int indexOfModel(const juce::Array<Model>& models, int modelId, const juce::String& modelName);

struct Page
{
    juce::Array<Tone> tones;
    int page = 1, pageSize = 0, total = 0, totalPages = 0;
};

/** A failed request: HTTP status (0 = no response) and a message for the user. */
struct Error
{
    int status = 0;
    juce::String message;
};

template <typename T>
struct Result
{
    std::optional<T> value;
    Error error;

    bool ok() const { return value.has_value(); }
    static Result success(T v) { return { std::move(v), {} }; }
    static Result failure(Error e) { return { std::nullopt, std::move(e) }; }
};

} // namespace dsg::t3k
