#pragma once

#include "engine/SupportFolder.h"

#include <juce_core/juce_core.h>

namespace dsg::ui
{

/** The interface's own settings (theme, window scale, bars folded away), in Interface.json next to the presets. Message thread. */
struct InterfaceSettings
{
    juce::String theme { "Dark" };
    float scale = 1.0f; // 0.75 to 2.0

    // Bars folded down to a thin strip, so the page below gets their room.
    bool pagesFolded = false;  // the page keys and the preset bar
    bool scenesFolded = false; // the scene bar
    bool chainFolded = false;  // the Rig page's chain strip

    static constexpr float minimumScale = 0.75f, maximumScale = 2.0f;

    static juce::File file() { return supportFolder().getChildFile("Interface.json"); }

    static InterfaceSettings load()
    {
        InterfaceSettings s;
        const auto v = juce::JSON::parse(file().loadFileAsString());

        if (v.isObject())
        {
            s.theme = v.getProperty("theme", "Dark").toString() == "Light" ? "Light" : "Dark";
            s.scale = juce::jlimit(minimumScale, maximumScale, (float) (double) v.getProperty("scale", 1.0));
            const auto folded = v.getProperty("folded", {});
            s.pagesFolded = folded.getProperty("pages", false);
            s.scenesFolded = folded.getProperty("scenes", false);
            s.chainFolded = folded.getProperty("chain", false);
        }

        return s;
    }

    void save() const
    {
        auto object = std::make_unique<juce::DynamicObject>();
        object->setProperty("theme", theme);
        object->setProperty("scale", scale);
        auto folded = std::make_unique<juce::DynamicObject>();
        folded->setProperty("pages", pagesFolded);
        folded->setProperty("scenes", scenesFolded);
        folded->setProperty("chain", chainFolded);
        object->setProperty("folded", juce::var(folded.release()));
        file().getParentDirectory().createDirectory();
        file().replaceWithText(juce::JSON::toString(juce::var(object.release())));
    }
};

} // namespace dsg::ui
