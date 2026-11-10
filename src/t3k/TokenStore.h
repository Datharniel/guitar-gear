#pragma once

#include <juce_core/juce_core.h>

#include <mutex>

namespace dsg::t3k
{

/** Where the OAuth tokens are kept (as one JSON text). Thread-safe. */
class TokenStore
{
public:
    virtual ~TokenStore() = default;
    virtual juce::String load() = 0;
    virtual bool save(const juce::String& secret) = 0;
    virtual void remove() = 0;
};

/**
    The macOS login keychain (Security.framework SecItem, generic password).

    One item per app, as the player chose: inside REAPER the item belongs to
    REAPER, in the standalone to the standalone, so macOS never asks for
    permission. Each signs in once.
*/
class KeychainTokenStore final : public TokenStore
{
public:
    KeychainTokenStore(juce::String service, juce::String account);

    juce::String load() override;
    bool save(const juce::String& secret) override;
    void remove() override;

    /** "oauth-tokens.standalone" or "oauth-tokens.<host name>" for this process. */
    static juce::String accountForThisProcess();

private:
    juce::String service, account;
    std::mutex mutex;
};

/** For tests. */
class MemoryTokenStore final : public TokenStore
{
public:
    juce::String load() override
    {
        const std::lock_guard<std::mutex> lock(mutex);
        return secret;
    }

    bool save(const juce::String& s) override
    {
        const std::lock_guard<std::mutex> lock(mutex);
        secret = s;
        ++saves;
        return true;
    }

    void remove() override
    {
        const std::lock_guard<std::mutex> lock(mutex);
        secret.clear();
    }

    int saves = 0;

private:
    std::mutex mutex;
    juce::String secret;
};

} // namespace dsg::t3k
