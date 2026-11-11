#include "t3k/AuthFlow.h"

namespace dsg::t3k
{

AuthFlow::AuthFlow(Client& clientToUse, Post messageThread, Post background, std::function<bool(const juce::String&)> browser)
    : client(clientToUse),
      toMessageThread(std::move(messageThread)),
      toBackground(std::move(background)),
      openBrowser(std::move(browser))
{
}

AuthFlow::~AuthFlow()
{
    stopTimer();
    ++*generation;
    server.stop();
}

juce::StringPairArray AuthFlow::parametersFor(const Request& request)
{
    juce::StringPairArray extra;

    if (request.kind == Request::Kind::selectTone)
        extra.set("prompt", "select_tone");
    else if (request.kind == Request::Kind::loadTone)
        extra.set("prompt", "load_tone");

    if (request.kind == Request::Kind::loadTone)
        extra.set("tone_id", juce::String(request.toneId));

    if (request.kind != Request::Kind::connect)
    {
        if (request.gears.isNotEmpty())
            extra.set("gears", request.gears);

        if (request.format.isNotEmpty())
            extra.set("format", request.format);

        // Without it the catalogue hides A2 captures. IRs have no architecture.
        if (request.format != "ir")
            extra.set("architecture", "2");

        extra.set("menubar", "true"); // gives a close button that reports canceled=true

        if (request.kind == Request::Kind::selectTone)
            extra.set("preview", "true");
    }

    return extra;
}

bool AuthFlow::begin(const Request& request, std::function<void(Outcome)> done)
{
    if (active || ! client.hasClientId())
        return false;

    server.onCallback = [this, post = toMessageThread, token = std::weak_ptr<int>(generation), expected = *generation](const juce::String& query)
    {
        // Which keys came back (never their values).
        juce::StringArray keys;

        for (const auto& pair : juce::StringArray::fromTokens(query, "&", {}))
            keys.add(pair.upToFirstOccurrenceOf("=", false, false));

        log("Browser reached the plugin with: " + keys.joinIntoString(", "));

        post([this, token, expected, query]
        {
            if (const auto alive = token.lock(); alive != nullptr && *alive == expected)
                handleQuery(query);
        });
    };

    if (! server.start())
    {
        log("Could not start the loopback receiver");
        return false;
    }

    pkce = oauth::Pkce::generate();
    redirectUri = server.redirectUri();
    authorizeUrl = oauth::authorizeUrl(client.getOrigin(), client.getClientId(), redirectUri, pkce, parametersFor(request));
    onDone = std::move(done);
    active = true;
    exchanging = false;
    startTimer(timeoutMinutes * 60 * 1000);

    juce::StringArray described;
    const auto parameters = parametersFor(request); // a local: looping over a temporary's keys would read freed memory

    for (const auto& key : parameters.getAllKeys())
        described.add(key + "=" + parameters[key]);

    log("Started (" + described.joinIntoString(" ") + "), waiting on " + redirectUri);

    if (! openBrowser(authorizeUrl))
        finish({ Outcome::Status::failed, 0, "Could not open the web browser." });

    return true;
}

void AuthFlow::cancel()
{
    if (active)
        finish({ Outcome::Status::canceled, 0, {} });
}

void AuthFlow::handleQuery(const juce::String& query)
{
    if (! active || exchanging)
        return;

    const auto callback = oauth::Callback::parse(query);

    if (callback.state != pkce.state)
    {
        log("State did not match");
        finish({ Outcome::Status::failed, 0, "The TONE3000 answer did not match this request. Try again." });
        return;
    }

    if (callback.error.isNotEmpty())
    {
        finish({ Outcome::Status::failed, 0,
                 callback.error == "access_denied" ? juce::String("Access was not granted on TONE3000.")
                                                   : "TONE3000 reported an error: " + callback.error });
        return;
    }

    if (callback.code.isEmpty())
    {
        finish({ callback.canceled ? Outcome::Status::canceled : Outcome::Status::failed, 0,
                 callback.canceled ? juce::String() : juce::String("TONE3000 did not send a sign-in code.") });
        return;
    }

    // Exchange the code in the background; the outcome comes back here.
    log("Exchanging the code" + juce::String(callback.toneId.isNotEmpty() ? " (a tone was picked)" : ""));
    exchanging = true;
    server.stop();
    const auto code = callback.code;
    const auto verifier = pkce.codeVerifier;
    const auto uri = redirectUri;
    const bool canceled = callback.canceled;
    const int toneId = callback.toneId.getIntValue();
    auto post = toMessageThread;
    std::weak_ptr<int> token(generation);
    const int expected = *generation;

    toBackground([this, code, verifier, uri, canceled, toneId, post, token, expected]
    {
        auto exchange = client.redeemCode(code, verifier, uri);

        post([this, redeemed = std::move(exchange), canceled, toneId, token, expected]
        {
            const auto alive = token.lock();

            if (alive == nullptr || *alive != expected)
                return;

            if (! redeemed.ok())
                finish({ Outcome::Status::failed, 0, redeemed.error.message });
            else if (canceled)
                finish({ Outcome::Status::canceled, 0, {} }); // signed in, but nothing picked: keep the tokens
            else if (toneId > 0)
                finish({ Outcome::Status::picked, toneId, {} });
            else
                finish({ Outcome::Status::connected, 0, {} });
        });
    });
}

void AuthFlow::finish(Outcome outcome)
{
    const char* names[] { "connected", "picked", "canceled", "failed" };
    log(juce::String("Finished: ") + names[(int) outcome.status] + (outcome.error.isNotEmpty() ? " (" + outcome.error + ")" : juce::String()));
    stopTimer();
    ++*generation;
    server.stop();
    active = false;
    exchanging = false;

    if (auto done = std::move(onDone))
    {
        onDone = nullptr;
        done(std::move(outcome));
    }
}

} // namespace dsg::t3k
