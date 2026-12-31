#include "ui/LongPress.h"

namespace dsg::ui
{

void LongPress::mouseDown(const juce::MouseEvent& e)
{
    const bool ignoring = std::exchange(ignored, false); // the control's own mouseDown ran before this one

    if (pressing || ! e.source.isTouch())
        return;

    stopTimer();
    pressed = nullptr;

    // A second finger, or a press the control wants to keep: no menu.
    if (ignoring || e.mods.isPopupMenu() || juce::Desktop::getInstance().getNumDraggingMouseSources() > 1)
        return;

    pressed = e.originalComponent;
    screenPosition = e.source.getScreenPosition();
    sourceIndex = e.source.getIndex();
    startTimer(holdMs);
}

void LongPress::mouseDrag(const juce::MouseEvent& e)
{
    if (isTimerRunning() && e.source.isTouch() && e.source.getScreenPosition().getDistanceFrom(screenPosition) > maxMovement)
        stopTimer();
}

void LongPress::mouseUp(const juce::MouseEvent& e)
{
    if (e.source.isTouch())
        stopTimer();
}

void LongPress::timerCallback()
{
    stopTimer();

    auto* component = pressed.getComponent();
    auto* peer = component != nullptr ? component->getPeer() : nullptr;

    // Gone, or the press itself already opened a menu (a list, a screen).
    if (peer == nullptr || component->isCurrentlyBlockedByAnotherModalComponent())
        return;

    const juce::ScopedValueSetter<bool> guard(pressing, true);
    const auto send = [this, peer](juce::Point<float> position, juce::ModifierKeys buttons)
    {
        peer->handleMouseEvent(juce::MouseInputSource::InputSourceType::touch, position, buttons, juce::MouseInputSource::defaultPressure,
                               juce::MouseInputSource::defaultOrientation, juce::Time::currentTimeMillis(), {}, sourceIndex);
    };

    // A button clicks when the finger lifts, wherever that is, unless it is up by then.
    for (auto* c = component; c != nullptr; c = c->getParentComponent())
        if (auto* button = dynamic_cast<juce::Button*>(c))
            button->setState(juce::Button::buttonNormal);

    const auto position = peer->globalToLocal(screenPosition);
    send(juce::MouseInputSource::offscreenMousePos, {});

    if (juce::ComponentPeer::isValidPeer(peer))
        send(position, juce::ModifierKeys(juce::ModifierKeys::rightButtonModifier));
}

} // namespace dsg::ui
