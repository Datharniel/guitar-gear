#pragma once

#include <juce_core/juce_core.h>

#include <atomic>
#include <functional>

namespace dsg::t3k
{

/**
    Receives the OAuth redirect in the system browser flow (RFC 8252 section 7.3).

    Listens on 127.0.0.1 only, on a free port, and answers the browser with a
    short "you can close this tab" page. Requests to /callback that carry an
    OAuth result (state, code, error or canceled) go to `onCallback`, on the
    server's own thread; anything else (favicon, prefetch) is ignored.

    Adapted from the official TONE3000 JUCE example (MIT).
*/
class LoopbackServer final : private juce::Thread
{
public:
    LoopbackServer();
    ~LoopbackServer() override;

    /** Starts listening. False when no port could be bound. */
    bool start();
    void stop();
    bool isRunning() const noexcept { return port.load() != 0; }

    /** "http://127.0.0.1:<port>/callback", or empty when stopped. */
    juce::String redirectUri() const;

    /** Called on the server thread with the raw query string. Set before start(). */
    std::function<void(const juce::String& query)> onCallback;

private:
    void run() override;
    void handle(juce::StreamingSocket& connection);

    juce::StreamingSocket listener;
    std::atomic<int> port { 0 };
};

} // namespace dsg::t3k
