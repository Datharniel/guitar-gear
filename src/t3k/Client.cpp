#include "t3k/Client.h"

#include <thread>

namespace dsg::t3k
{

namespace
{
constexpr const char* tokenPath = "/api/v1/oauth/token";
constexpr int modelsPageSize = 300; // the API's maximum for /models

juce::String errorText(const HttpResponse& response)
{
    const auto body = response.json();

    for (const auto* key : { "error_description", "message", "error" })
    {
        const auto value = body.getProperty(key, {});

        if (! value.isVoid() && ! value.isUndefined() && value.toString().isNotEmpty())
            return value.toString();
    }

    return {};
}

juce::Array<Tone> tonesIn(const juce::var& body)
{
    juce::Array<Tone> tones;

    if (const auto* list = body.getProperty("data", {}).getArray())
        for (const auto& item : *list)
            tones.add(Tone::fromVar(item));

    return tones;
}
} // namespace

//==============================================================================
juce::String Tokens::toJson() const
{
    auto object = std::make_unique<juce::DynamicObject>();
    object->setProperty("access_token", accessToken);
    object->setProperty("refresh_token", refreshToken);
    object->setProperty("expires_at", expiresAtMs);
    return juce::JSON::toString(juce::var(object.release()), true);
}

Tokens Tokens::fromJson(const juce::String& json)
{
    const auto v = juce::JSON::parse(json);
    Tokens t;
    t.accessToken = v.getProperty("access_token", "").toString();
    t.refreshToken = v.getProperty("refresh_token", "").toString();
    t.expiresAtMs = (juce::int64) v.getProperty("expires_at", 0);
    return t;
}

Tokens Tokens::fromTokenResponse(const juce::var& body, juce::int64 nowMs)
{
    Tokens t;
    t.accessToken = body.getProperty("access_token", "").toString();
    t.refreshToken = body.getProperty("refresh_token", "").toString();
    const double expiresIn = body.getProperty("expires_in", 3600); // undocumented lifetime: the example assumes an hour
    t.expiresAtMs = nowMs + (juce::int64) (expiresIn * 1000.0);
    return t;
}

//==============================================================================
Client::Client(juce::String apiOrigin, juce::String id, std::shared_ptr<Transport> transportToUse,
               std::shared_ptr<TokenStore> storeToUse, Clock clockToUse)
    : origin(apiOrigin.trimCharactersAtEnd("/")),
      clientId(std::move(id)),
      transport(std::move(transportToUse)),
      tokenStore(std::move(storeToUse)),
      clock(std::move(clockToUse))
{
    tokens = Tokens::fromJson(tokenStore->load());
}

juce::int64 Client::now() const
{
    return clock ? clock() : juce::Time::currentTimeMillis();
}

Tokens Client::current() const
{
    const std::lock_guard<std::mutex> lock(tokenMutex);
    return tokens;
}

bool Client::isConnected() const
{
    return current().isValid();
}

void Client::store(const Tokens& t, bool notify)
{
    {
        const std::lock_guard<std::mutex> lock(tokenMutex);
        tokens = t;
    }

    if (t.isValid())
        tokenStore->save(t.toJson());
    else
        tokenStore->remove();

    if (notify && onSessionChanged)
        onSessionChanged();
}

void Client::disconnect()
{
    store({}, true);
}

juce::StringArray Client::takeDeprecationNotes()
{
    const std::lock_guard<std::mutex> lock(notesMutex);
    auto notes = deprecationNotes;
    deprecationNotes.clear();
    return notes;
}

//==============================================================================
void Client::waitForRateLimit()
{
    std::unique_lock<std::mutex> lock(rateMutex);

    while (true)
    {
        const auto t = now();

        while (! recentRequests.empty() && recentRequests.front() <= t - 60000)
            recentRequests.pop_front();

        if ((int) recentRequests.size() < requestsPerMinute)
        {
            recentRequests.push_back(t);
            return;
        }

        const auto waitMs = recentRequests.front() + 60000 - t;
        lock.unlock();
        std::this_thread::sleep_for(std::chrono::milliseconds(std::clamp<juce::int64>(waitMs, 10, 1000)));
        lock.lock();
    }
}

HttpResponse Client::send(const HttpRequest& request, bool countsTowardsLimit)
{
    // The limit is the API's: images and files on other hosts do not count.
    if (countsTowardsLimit)
        waitForRateLimit();
    auto response = transport->send(request);

    if (const auto notes = response.header("x-tone3000-deprecations"); notes.isNotEmpty())
    {
        const std::lock_guard<std::mutex> lock(notesMutex);
        deprecationNotes.add("TONE3000: deprecated API use on " + request.url.upToFirstOccurrenceOf("?", false, false) + ": " + notes);
    }

    return response;
}

Error Client::errorFor(const HttpResponse& response)
{
    const auto detail = errorText(response);

    switch (response.status)
    {
        case 0: return { 0, response.error.isNotEmpty() ? response.error : juce::String("Could not reach TONE3000.") };
        case 401: return { 401, "Signed out of TONE3000. Connect again." };
        case 403: return { 403, "This tone is private or not available to you." };
        case 404: return { 404, "This tone or model no longer exists on TONE3000." };
        case 429: return { 429, "Too many requests to TONE3000. Wait a moment and try again." };
        default: break;
    }

    return { response.status, "TONE3000 error " + juce::String(response.status) + (detail.isNotEmpty() ? ": " + detail : juce::String()) };
}

bool Client::refresh(bool force, const juce::String& rejected)
{
    const std::lock_guard<std::mutex> single(refreshMutex);
    const auto t = current();

    if (! t.isValid())
        return false;

    // Another thread may have refreshed while this one waited for the lock.
    if (! force && now() < t.expiresAtMs - refreshLeadMs)
        return true;

    if (force && t.accessToken != rejected)
        return true;

    HttpRequest request;
    request.method = "POST";
    request.url = origin + tokenPath;
    request.headers.set("Content-Type", "application/x-www-form-urlencoded");
    request.headers.set("Accept", "application/json");
    request.body = formEncode({ { "grant_type", "refresh_token" }, { "refresh_token", t.refreshToken }, { "client_id", clientId } });

    const auto response = send(request);

    if (response.ok())
    {
        auto fresh = Tokens::fromTokenResponse(response.json(), now());

        if (fresh.refreshToken.isEmpty()) // keep the old one if the server did not send a new one
            fresh.refreshToken = t.refreshToken;

        store(fresh, false);
        return fresh.isValid();
    }

    if (response.status == 400 || response.status == 401)
    {
        store({}, true); // invalid_grant: the session is over
        return false;
    }

    return true; // network or server trouble: keep the tokens; this request fails on its own
}

juce::String Client::accessToken(bool forceRefresh, const juce::String& rejected)
{
    const auto t = current();

    if (! t.isValid())
        return {};

    if (forceRefresh || now() > t.expiresAtMs - refreshLeadMs)
        if (! refresh(forceRefresh, rejected))
            return {};

    return current().accessToken;
}

Client::Response Client::authorised(const juce::String& method, const juce::String& url, const juce::String& body)
{
    Response result;

    if (! hasClientId())
    {
        result.error = { 0, "No TONE3000 API key in this build. Add it to the .env file and rebuild." };
        return result;
    }

    juce::String used;

    for (int attempt = 0; attempt < 2; ++attempt)
    {
        const auto token = accessToken(attempt > 0, used);

        if (token.isEmpty())
        {
            result.error = { 401, "Not connected to TONE3000." };
            return result;
        }

        used = token;
        HttpRequest request;
        request.method = method;
        request.url = url;
        request.body = body;
        request.headers.set("Authorization", "Bearer " + token);
        request.headers.set("Accept", "application/json");

        if (body.isNotEmpty())
            request.headers.set("Content-Type", "application/json");

        result.http = send(request);

        if (result.http.status != 401)
            break; // a 401 may be an expiry race: refresh once and retry
    }

    if (! result.http.ok())
        result.error = errorFor(result.http);

    return result;
}

//==============================================================================
Result<bool> Client::redeemCode(const juce::String& code, const juce::String& codeVerifier, const juce::String& redirectUri)
{
    HttpRequest request;
    request.method = "POST";
    request.url = origin + tokenPath;
    request.headers.set("Content-Type", "application/x-www-form-urlencoded");
    request.headers.set("Accept", "application/json");
    request.body = formEncode({ { "grant_type", "authorization_code" }, { "code", code }, { "code_verifier", codeVerifier },
                                { "redirect_uri", redirectUri }, { "client_id", clientId } });

    const auto response = send(request);

    if (! response.ok())
    {
        const auto detail = errorText(response);
        return Result<bool>::failure({ response.status, response.status == 0 ? errorFor(response).message
                                                                             : "Could not sign in to TONE3000" + (detail.isNotEmpty() ? ": " + detail : juce::String(".")) });
    }

    const auto fresh = Tokens::fromTokenResponse(response.json(), now());

    if (! fresh.isValid())
        return Result<bool>::failure({ response.status, "TONE3000 sent an incomplete sign-in answer." });

    store(fresh, true);
    return Result<bool>::success(true);
}

Result<Creator> Client::getUser()
{
    const auto r = authorised("GET", origin + "/api/v1/user");

    if (r.failed())
        return Result<Creator>::failure(r.error);

    return Result<Creator>::success(Creator::fromVar(r.http.json()));
}

Result<Tone> Client::getTone(int toneId)
{
    const auto r = authorised("GET", origin + "/api/v1/tones/" + juce::String(toneId) + "?architecture=2");

    if (r.failed())
        return Result<Tone>::failure(r.error);

    return Result<Tone>::success(Tone::fromVar(r.http.json()));
}

Result<juce::Array<Model>> Client::listModels(const Tone& tone)
{
    juce::Array<Model> models;
    const auto base = origin + "/api/v1/models?tone_id=" + juce::String(tone.id) + "&page_size=" + juce::String(modelsPageSize);

    juce::StringArray queries;

    if (tone.format == "nam")
    {
        // Without `architecture` the API hides A2 models; there is no "all", so ask for each.
        queries.add(base + "&architecture=2");

        if (tone.a1ModelsCount > 0)
            queries.add(base + "&architecture=1");
    }
    else
    {
        queries.add(base);
    }

    for (const auto& url : queries)
    {
        const auto r = authorised("GET", url);

        if (r.failed())
            return Result<juce::Array<Model>>::failure(r.error);

        const auto body = r.http.json(); // keep the parsed tree alive while reading it

        if (const auto* list = body.getProperty("data", {}).getArray())
        {
            for (const auto& item : *list)
            {
                auto model = Model::fromVar(item);
                const bool seen = std::any_of(models.begin(), models.end(), [&](const Model& m) { return m.id == model.id; });

                if (! seen)
                    models.add(std::move(model));
            }
        }
    }

    return Result<juce::Array<Model>>::success(models);
}

Result<Page> Client::listTones(List list, int page, int pageSize, Gear gear, const juce::String& titleQuery)
{
    const char* name = list == List::favorited ? "favorited"
                     : list == List::created   ? "created"
                     : list == List::downloaded ? "downloaded"
                     : list == List::trending  ? "trending"
                                               : "latest";

    auto url = origin + "/api/v1/tones/" + name;
    juce::StringArray query;

    if (list == List::favorited || list == List::created || list == List::downloaded)
    {
        query.add("page=" + juce::String(std::max(1, page)));
        query.add("page_size=" + juce::String(std::clamp(pageSize, 1, 100)));

        if (titleQuery.trim().isNotEmpty())
            query.add("query=" + juce::URL::addEscapeChars(titleQuery.trim(), true));
    }

    // The bounded lists take a single `gear` (not `gears`); latest takes nothing.
    if (list != List::latest && gear != Gear::unknown)
        query.add("gear=" + gearToWire(gear));

    if (! query.isEmpty())
        url << "?" << query.joinIntoString("&");

    const auto r = authorised("GET", url);

    if (r.failed())
        return Result<Page>::failure(r.error);

    const auto body = r.http.json();
    Page result;
    result.tones = tonesIn(body);
    result.page = (int) body.getProperty("page", 1);
    result.pageSize = (int) body.getProperty("page_size", result.tones.size());
    result.total = (int) body.getProperty("total", result.tones.size());
    result.totalPages = (int) body.getProperty("total_pages", 1);
    return Result<Page>::success(result);
}

Result<juce::MemoryBlock> Client::downloadModel(const Model& model)
{
    if (model.url.isEmpty())
        return Result<juce::MemoryBlock>::failure({ 0, "This model has no download link." });

    // The token goes only to TONE3000 itself (https, tone3000.com or a subdomain), never to another host.
    const auto url = model.url.startsWith("/") ? origin + model.url : model.url;
    const auto domain = juce::URL(url).getDomain().toLowerCase();
    const auto originDomain = juce::URL(origin).getDomain().toLowerCase();
    const bool ours = url.startsWithIgnoreCase(origin.upToFirstOccurrenceOf("://", true, false))
                   && (domain == originDomain || domain == "tone3000.com" || domain.endsWith(".tone3000.com"));

    if (! ours)
        return fetchPublic(url);

    const auto r = authorised("GET", url);

    if (r.failed())
        return Result<juce::MemoryBlock>::failure(r.error);

    if (r.http.body.getSize() == 0)
        return Result<juce::MemoryBlock>::failure({ r.http.status, "TONE3000 sent an empty file." });

    return Result<juce::MemoryBlock>::success(r.http.body);
}

Result<juce::MemoryBlock> Client::fetchPublic(const juce::String& url)
{
    HttpRequest request;
    request.url = url;
    request.timeoutMs = 10000;
    const bool api = url.startsWith(origin + "/api/");
    const auto response = send(request, api);

    if (! response.ok())
        return Result<juce::MemoryBlock>::failure(errorFor(response));

    return Result<juce::MemoryBlock>::success(response.body);
}

} // namespace dsg::t3k
