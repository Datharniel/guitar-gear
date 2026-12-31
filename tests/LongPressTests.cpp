// Touch and hold (ui::LongPress), with the events a touch screen sends. It needs a real window: skipped without a display.

#include "ui/LongPress.h"

#include <catch2/catch_test_macros.hpp>

namespace
{
/** Records what it receives. */
class Probe final : public juce::Component
{
public:
    void mouseDown(const juce::MouseEvent& e) override
    {
        log << (e.mods.isPopupMenu() ? "R" : "L") << (dsg::ui::LongPress::isPressing() ? "*" : "");

        if (keepsThePress)
            dsg::ui::LongPress::ignoreThisPress();
    }

    void mouseUp(const juce::MouseEvent& e) override { log << (e.mods.isPopupMenu() ? "r" : "l"); }

    juce::String log;
    bool keepsThePress = false;
};

struct Screen
{
    Screen()
    {
        window.setBounds(100, 100, 300, 200);
        window.addAndMakeVisible(probe);
        window.addAndMakeVisible(button);
        probe.setBounds(0, 0, 150, 200);
        button.setBounds(150, 0, 150, 200);
        button.onClick = [this] { ++clicks; };
        window.addMouseListener(&longPress, true);
        window.addToDesktop(0);
        window.setVisible(true);
        wait(50);
    }

    ~Screen() { window.removeMouseListener(&longPress); }

    void touch(float x, float y, bool down)
    {
        const juce::ModifierKeys buttons(down ? (int) juce::ModifierKeys::leftButtonModifier : 0);
        window.getPeer()->handleMouseEvent(juce::MouseInputSource::InputSourceType::touch, { x, y }, buttons, juce::MouseInputSource::defaultPressure,
                                           juce::MouseInputSource::defaultOrientation, juce::Time::currentTimeMillis(), {}, 0);
    }

    void press(float x, float y)
    {
        touch(x, y, false); // as the iPad does: first moved there, then down
        touch(x, y, true);
    }

    void release(float x, float y)
    {
        touch(x, y, false);
        touch(juce::MouseInputSource::offscreenMousePos.x, juce::MouseInputSource::offscreenMousePos.y, false);
    }

    /** Lets the time pass and the timers run, without a message loop. */
    static void wait(int ms)
    {
        juce::Thread::sleep(ms);
        juce::Timer::callPendingTimersSynchronously();
    }

    static void hold() { wait(dsg::ui::LongPress::holdMs + 150); }

    juce::Component window;
    Probe probe;
    juce::TextButton button;
    dsg::ui::LongPress longPress;
    int clicks = 0;
};
} // namespace

TEST_CASE("Touch and hold is a right-click", "[touch]")
{
    if (juce::Desktop::getInstance().getDisplays().displays.isEmpty())
        SKIP("no display");

    Screen s;

    SECTION("a tap stays a tap")
    {
        s.press(50, 50);
        s.release(50, 50);
        Screen::hold();
        CHECK(s.probe.log == "Ll");
    }

    SECTION("held still: the press is let go, then the right button until the finger lifts")
    {
        s.press(50, 50);
        Screen::hold();
        CHECK(s.probe.log == "LlR*");
        s.touch(52, 51, true); // the finger trembles
        CHECK(s.probe.log == "LlR*");
        s.release(52, 51);
        CHECK(s.probe.log == "LlR*r");
    }

    SECTION("moving is dragging")
    {
        s.press(50, 50);
        s.touch(50, 80, true);
        Screen::hold();
        CHECK(s.probe.log == "L");
        s.release(50, 80);
        CHECK(s.probe.log == "Ll");
    }

    SECTION("a control can keep the press")
    {
        s.probe.keepsThePress = true;
        s.press(50, 50);
        Screen::hold();
        CHECK(s.probe.log == "L");
        s.release(50, 50);
    }

    SECTION("a button clicks once, tapped or held, and only when the finger lifts")
    {
        s.press(200, 50);
        s.release(200, 50);
        Screen::wait(50);
        CHECK(s.clicks == 1);

        s.press(200, 120);
        Screen::hold();
        CHECK(s.clicks == 1); // taking the press back is not a click
        s.release(200, 120);
        Screen::wait(50);
        CHECK(s.clicks == 2);
    }
}
