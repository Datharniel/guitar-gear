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
    A file only the player's user account can read (permissions 600), one per app:
    login-standalone.json, login-<host>.json in the TONE3000 folder.

    the player chose this over the Keychain (10 Nov 2026): the locally signed
    standalone is a new app to macOS after every build, so the Keychain asked
    for his password again each time. The token only reaches his TONE3000
    library and can be revoked on tone3000.com.
*/
class FileTokenStore final : public TokenStore
{
public:
    explicit FileTokenStore(juce::File file);

    juce::String load() override;
    bool save(const juce::String& secret) override;
    void remove() override;

    const juce::File& getFile() const noexcept { return file; }

    /** "login-standalone.json" or "login-<host name>.json" for this process. */
    static juce::String fileNameForThisProcess();

private:
    juce::File file;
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
