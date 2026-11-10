#pragma once

#include "t3k/Http.h"
#include "t3k/TokenStore.h"
#include "t3k/Types.h"

#include <deque>
#include <functional>
#include <memory>
#include <mutex>

namespace dsg::t3k
{

struct Tokens
{
    juce::String accessToken, refreshToken;
    juce::int64 expiresAtMs = 0;

    bool isValid() const { return accessToken.isNotEmpty() && refreshToken.isNotEmpty(); }
    juce::String toJson() const;
    static Tokens fromJson(const juce::String& json);
    static Tokens fromTokenResponse(const juce::var& body, juce::int64 nowMs);
};

/**
    The authenticated TONE3000 API client.

    Every request method blocks and must run on a background thread (never the
    message or audio thread); Service runs them on its pool.

    - Tokens live in the TokenStore (a private file per app); refreshed 60 s before expiry, one refresh
      at a time; one retry after a 401.
    - A 400/401 from the token endpoint ends the session (tokens cleared);
      network errors and 5xx keep the tokens.
    - At most 100 requests per minute (the API's default limit).
    - Deprecation headers are collected for the log.
    - NAM requests always send `architecture` (2, plus 1 when a tone has A1
      models), or the API would hide A2 models.

    Follows the official TONE3000 JUCE example (MIT), see notes/research/tone3000.md.
*/
class Client
{
public:
    using Clock = std::function<juce::int64()>; // milliseconds; tests replace it

    static constexpr juce::int64 refreshLeadMs = 60 * 1000;
    static constexpr int requestsPerMinute = 100;

    Client(juce::String apiOrigin, juce::String clientId, std::shared_ptr<Transport> transport,
           std::shared_ptr<TokenStore> store, Clock clock = {});

    const juce::String& getOrigin() const noexcept { return origin; }
    const juce::String& getClientId() const noexcept { return clientId; }
    bool hasClientId() const noexcept { return clientId.isNotEmpty(); }

    bool isConnected() const;
    void disconnect();

    /** Called (on whatever thread noticed it) when the session starts or ends. */
    std::function<void()> onSessionChanged;

    //==========================================================================
    // Blocking requests (background thread only)

    Result<bool> redeemCode(const juce::String& code, const juce::String& codeVerifier, const juce::String& redirectUri);
    Result<Creator> getUser();
    Result<Tone> getTone(int toneId);

    /** Every model of a tone the engine can load: A2 and A1 for NAM, all for IRs. */
    Result<juce::Array<Model>> listModels(const Tone& tone);

    enum class List
    {
        favorited,
        created,
        downloaded,
        trending, // at most 10, not paginated
        latest    // the 10 newest, no filter
    };

    /**
        One of the lists the free tier allows. `gear` unknown = all. `query` filters
        favorited, created and downloaded by title on TONE3000's side (the API's
        own parameter); trending and latest do not take it.
    */
    Result<Page> listTones(List list, int page, int pageSize, Gear gear, const juce::String& query = {});

    /** The model file's bytes (Bearer token sent only to the TONE3000 origin). */
    Result<juce::MemoryBlock> downloadModel(const Model& model);

    /** A public file without the token (tone images). Not counted in the API's rate limit. */
    Result<juce::MemoryBlock> fetchPublic(const juce::String& url);

    /** Deprecation notes since the last call, for the log. */
    juce::StringArray takeDeprecationNotes();

private:
    struct Response
    {
        HttpResponse http;
        Error error;
        bool failed() const { return error.status != 0 || error.message.isNotEmpty(); }
    };

    Response authorised(const juce::String& method, const juce::String& url, const juce::String& body = {});
    HttpResponse send(const HttpRequest& request, bool countsTowardsLimit = true);
    juce::String accessToken(bool forceRefresh, const juce::String& rejected);
    bool refresh(bool force, const juce::String& rejected);
    Tokens current() const;
    void store(const Tokens& tokens, bool notify);
    void waitForRateLimit();
    juce::int64 now() const;
    static Error errorFor(const HttpResponse& response);

    juce::String origin, clientId;
    std::shared_ptr<Transport> transport;
    std::shared_ptr<TokenStore> tokenStore;
    Clock clock;

    mutable std::mutex tokenMutex;
    Tokens tokens;
    std::mutex refreshMutex; // one refresh at a time

    std::mutex rateMutex;
    std::deque<juce::int64> recentRequests;

    std::mutex notesMutex;
    juce::StringArray deprecationNotes;
};

} // namespace dsg::t3k
