#pragma once

#include "ui/Theme.h"

#include <juce_graphics/juce_graphics.h>

/**
    Hardware parts as small solids (a knob, a footswitch, a push button, a
    toggle switch), seen like the pedals: from the front and a little from
    above, so a part's height shows as a side wall below its top, and lit from
    the top left, so it casts a long soft shadow down and to the right.

    Each part is traced pixel by pixel once per size, at the screen's real pixel
    density (sharp on Retina and at 200%), and kept in a cache: painting it again
    is one image draw. Message thread only.
*/
namespace dsg::ui
{

/** Device pixels per unit of the context (1 on a plain screen, 2 on Retina, times the window's scale). */
float pixelScale(juce::Graphics& g);

/**
    Where the knob's top is on screen, in skirt radii: the knob stands on
    `centre` and its top is drawn higher up the screen by these amounts.
*/
struct KnobShape
{
    float topRise;     // the plastic top
    float capRise;     // the metal cap's face
    float capFace;     // radius of the cap's flat face
    float ringInner;   // the plastic top, between the cap...
    float ringOuter;   // ...and the shoulder
};

KnobShape knobShape();

/**
    The body of the chosen knob, without its pointer or scale: a fluted skirt
    on a thin base lip, tapering up to a flat top with a spun aluminium cap,
    and its shadow on the panel. `skirtRadius` is the radius of its base. The
    flutes turn with `pointerAngle` (radians, 0 = up, clockwise).
*/
void drawKnobBody(juce::Graphics& g, juce::Point<float> centre, float skirtRadius, float pointerAngle, const Theme& theme);

/** A chrome footswitch: washer, hex nut with chamfered corners, knurled collar and a tall domed plunger. */
void drawRenderedFootswitch(juce::Graphics& g, juce::Point<float> centre, float radius, bool pressed);

/** A black rubber push button standing in a polished bezel. */
void drawRenderedPushButton(juce::Graphics& g, juce::Point<float> centre, float radius, bool pressed);

/**
    A miniature toggle switch: lock washer, hex nut, threaded bushing and a
    chrome bat lever leaning up the panel (`lean` -1), straight at us (0) or
    down (1). `size` is the nut's radius.
*/
void drawRenderedToggle(juce::Graphics& g, juce::Point<float> centre, float size, int lean);

} // namespace dsg::ui
