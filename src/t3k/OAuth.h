#pragma once

#include <juce_core/juce_core.h>

/** OAuth 2.0 authorization code with PKCE (S256), as the TONE3000 API requires. */
namespace dsg::t3k::oauth
{

struct Pkce
{
    juce::String codeVerifier;  // 43 characters from 32 random bytes
    juce::String codeChallenge; // base64url(SHA-256(codeVerifier))
    juce::String state;         // echoed back on the callback

    /** Uses the system's cryptographic random generator (not juce::Random, see RFC 7636 section 7.1). */
    static Pkce generate();

    /** For tests: a fixed verifier and state. */
    static Pkce fromVerifier(const juce::String& verifier, const juce::String& state);
};

juce::String base64Url(const void* data, size_t size);

/**
    The authorize URL. `extra` holds the TONE3000 parameters: prompt, tone_id,
    gears, format, architecture, menubar, preview.
*/
juce::String authorizeUrl(const juce::String& apiOrigin, const juce::String& clientId, const juce::String& redirectUri,
                          const Pkce& pkce, const juce::StringPairArray& extra);

/** The redirect's query: code, state, error, tone_id, canceled. */
struct Callback
{
    juce::String code, state, error, toneId;
    bool canceled = false;

    static Callback parse(const juce::String& queryOrUrl);
};

} // namespace dsg::t3k::oauth
