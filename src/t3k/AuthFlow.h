#pragma once

#include "t3k/Client.h"
#include "t3k/LoopbackServer.h"
#include "t3k/OAuth.h"

#include <juce_events/juce_events.h>

#include <functional>

namespace dsg::t3k
{

/**
    One interactive TONE3000 flow in the system browser: sign in only, Select
    (pick a tone) or Load Tone (re-open a tone, or a replacement for one that
    became private or was deleted).

    1. Starts the loopback server and opens the authorize URL in the browser.
    2. The redirect brings code, state and tone_id (or error, or canceled).
    3. Checks the state, exchanges the code for tokens in the background,
       then reports the outcome on the message thread.

    canceled=true with a code still signs in (the tokens are kept). Closing the
    browser tab sends nothing, so the flow has a Cancel and a 10-minute timeout.
    Only one flow runs at a time. Message thread only.
*/
class AuthFlow final : private juce::Timer
{
public:
    using Post = std::function<void(std::function<void()>)>;

    struct Request
    {
        enum class Kind
        {
            connect,
            selectTone,
            loadTone
        };

        Kind kind = Kind::connect;
        juce::String gears;  // "_"-separated wire values, e.g. "amp_amp-cab" (Select and Load Tone)
        juce::String format; // "nam" or "ir"
        int toneId = 0;      // Load Tone
    };

    struct Outcome
    {
        enum class Status
        {
            connected, // signed in, no tone picked
            picked,    // signed in and a tone picked (toneId)
            canceled,
            failed
        };

        Status status = Status::failed;
        int toneId = 0;
        juce::String error;
    };

    static constexpr int timeoutMinutes = 10;

    /**
        `toMessageThread` and `toBackground` run work on those threads (tests run
        it inline); `openBrowser` opens a URL and returns false if it could not.
    */
    AuthFlow(Client& client, Post toMessageThread, Post toBackground, std::function<bool(const juce::String&)> openBrowser);
    ~AuthFlow() override;

    /** False (and `done` is not called) when a flow is already running or no port is free. */
    bool begin(const Request& request, std::function<void(Outcome)> done);

    /** Ends the running flow as canceled. */
    void cancel();

    bool isActive() const noexcept { return active; }

    /** The browser came back and the code is being exchanged. */
    bool isExchanging() const noexcept { return active && exchanging; }

    /** The URL opened in the browser (for a "copy link" fallback). */
    const juce::String& getAuthorizeUrl() const noexcept { return authorizeUrl; }

    /** As if the browser reached /callback with this query (the server does this; tests call it). */
    void handleQuery(const juce::String& query);

    /** Diagnostic lines (never tokens or codes). Optional. */
    std::function<void(const juce::String&)> onLog;

    /** The authorize parameters for a request (for tests and the log). */
    static juce::StringPairArray parametersFor(const Request& request);

private:
    void timerCallback() override { cancel(); }
    void finish(Outcome outcome);
    void log(const juce::String& line) const
    {
        if (onLog)
            onLog(line);
    }

    Client& client;
    Post toMessageThread, toBackground;
    std::function<bool(const juce::String&)> openBrowser;
    LoopbackServer server;
    oauth::Pkce pkce;
    juce::String redirectUri, authorizeUrl;
    std::function<void(Outcome)> onDone;
    bool active = false;
    bool exchanging = false;
    std::shared_ptr<int> generation = std::make_shared<int>(0); // invalidates late callbacks of an ended flow
};

} // namespace dsg::t3k
