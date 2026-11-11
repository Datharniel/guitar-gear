#if defined(__APPLE__)
 #include <Security/Security.h> // before JUCE: MacTypes' Point would clash otherwise
#else
 #include <random>
#endif

#include "t3k/OAuth.h"

#include <juce_cryptography/juce_cryptography.h>

namespace dsg::t3k::oauth
{

namespace
{
juce::String randomUrlSafeString(size_t numBytes)
{
    juce::MemoryBlock bytes(numBytes);

#if defined(__APPLE__)
    if (SecRandomCopyBytes(kSecRandomDefault, numBytes, bytes.getData()) != errSecSuccess)
        arc4random_buf(bytes.getData(), numBytes); // also cryptographic on macOS
#else
    // Windows: MSVC's random_device uses rand_s, a cryptographically secure generator.
    std::random_device device;
    auto* data = static_cast<unsigned char*>(bytes.getData());

    for (size_t i = 0; i < numBytes; ++i)
        data[i] = static_cast<unsigned char>(device() & 0xff);
#endif

    return base64Url(bytes.getData(), bytes.getSize());
}

juce::String challengeFor(const juce::String& verifier)
{
    const juce::SHA256 hash(verifier.toRawUTF8(), verifier.getNumBytesAsUTF8());
    const auto raw = hash.getRawData();
    return base64Url(raw.getData(), raw.getSize());
}
} // namespace

juce::String base64Url(const void* data, size_t size)
{
    return juce::Base64::toBase64(data, size).replaceCharacter('+', '-').replaceCharacter('/', '_').removeCharacters("=");
}

Pkce Pkce::generate()
{
    return fromVerifier(randomUrlSafeString(32), randomUrlSafeString(16));
}

Pkce Pkce::fromVerifier(const juce::String& verifier, const juce::String& state)
{
    return { verifier, challengeFor(verifier), state };
}

juce::String authorizeUrl(const juce::String& apiOrigin, const juce::String& clientId, const juce::String& redirectUri,
                          const Pkce& pkce, const juce::StringPairArray& extra)
{
    auto url = juce::URL(apiOrigin + "/api/v1/oauth/authorize")
                   .withParameter("client_id", clientId)
                   .withParameter("redirect_uri", redirectUri)
                   .withParameter("response_type", "code")
                   .withParameter("code_challenge", pkce.codeChallenge)
                   .withParameter("code_challenge_method", "S256")
                   .withParameter("state", pkce.state);

    for (const auto& key : extra.getAllKeys())
        url = url.withParameter(key, extra[key]);

    return url.toString(true);
}

Callback Callback::parse(const juce::String& queryOrUrl)
{
    auto query = queryOrUrl.contains("?") ? queryOrUrl.fromFirstOccurrenceOf("?", false, false) : queryOrUrl;
    query = query.upToFirstOccurrenceOf("#", false, false);

    Callback callback;

    for (const auto& pair : juce::StringArray::fromTokens(query, "&", {}))
    {
        const auto key = juce::URL::removeEscapeChars(pair.upToFirstOccurrenceOf("=", false, false));
        const auto value = juce::URL::removeEscapeChars(pair.fromFirstOccurrenceOf("=", false, false).replaceCharacter('+', ' '));

        if (key == "code") callback.code = value;
        else if (key == "state") callback.state = value;
        else if (key == "error") callback.error = value;
        else if (key == "tone_id") callback.toneId = value;
        else if (key == "canceled") callback.canceled = value == "true";
    }

    return callback;
}

} // namespace dsg::t3k::oauth
