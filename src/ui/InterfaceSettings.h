#pragma once

#include "engine/SupportFolder.h"

#include <juce_core/juce_core.h>

namespace dsg::ui
{

/** The interface's own settings (theme, window scale), in Interface.json next to the presets. Message thread. */
struct InterfaceSettings
{
    juce::String theme { "Dark" };
    float scale = 1.0f; // 0.75 to 2.0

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
        }

        return s;
    }

    void save() const
    {
        auto object = std::make_unique<juce::DynamicObject>();
        object->setProperty("theme", theme);
        object->setProperty("scale", scale);
        file().getParentDirectory().createDirectory();
        file().replaceWithText(juce::JSON::toString(juce::var(object.release())));
    }
};

} // namespace dsg::ui
