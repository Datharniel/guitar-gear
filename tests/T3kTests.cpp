#include "t3k/AuthFlow.h"
#include "t3k/Client.h"
#include "t3k/Library.h"
#include "t3k/LoopbackServer.h"
#include "t3k/OAuth.h"

#include <catch2/catch_test_macros.hpp>

#include <atomic>
#include <thread>

#if ! JUCE_WINDOWS
 #include <sys/stat.h>
#endif

namespace
{

using namespace dsg::t3k;

/** Answers requests with scripted handlers and records them. */
class FakeTransport final : public Transport
{
public:
    using Handler = std::function<HttpResponse(const HttpRequest&)>;

    HttpResponse send(const HttpRequest& request) override
    {
        const std::lock_guard<std::mutex> lock(mutex);
        requests.push_back(request);
        return handler ? handler(request) : HttpResponse {};
    }

    std::vector<HttpRequest> sent()
    {
        const std::lock_guard<std::mutex> lock(mutex);
        return requests;
    }

    Handler handler;

private:
    std::mutex mutex;
    std::vector<HttpRequest> requests;
};

HttpResponse json(int status, const juce::String& body, juce::StringPairArray headers = {})
{
    HttpResponse r;
    r.status = status;
    r.body.append(body.toRawUTF8(), body.getNumBytesAsUTF8());
    r.headers = headers;
    return r;
}

juce::String tokenJson(const juce::String& access, const juce::String& refresh, int expiresIn = 3600)
{
    return "{\"access_token\":\"" + access + "\",\"refresh_token\":\"" + refresh + "\",\"expires_in\":" + juce::String(expiresIn)
         + ",\"token_type\":\"bearer\"}";
}

/** A client with a fake transport, an in-memory token store and a controllable clock. */
struct Fixture
{
    std::shared_ptr<FakeTransport> transport = std::make_shared<FakeTransport>();
    std::shared_ptr<MemoryTokenStore> store = std::make_shared<MemoryTokenStore>();
    std::shared_ptr<std::atomic<juce::int64>> time = std::make_shared<std::atomic<juce::int64>>(1'000'000);
    std::unique_ptr<Client> client;
    int sessionChanges = 0;

    explicit Fixture(bool signedIn = false, juce::int64 expiresInMs = 3'600'000)
    {
        if (signedIn)
        {
            Tokens t;
            t.accessToken = "access-1";
            t.refreshToken = "refresh-1";
            t.expiresAtMs = time->load() + expiresInMs;
            store->save(t.toJson());
        }

        client = std::make_unique<Client>("https://www.tone3000.com", "t3k_pub_test", transport, store,
                                          [t = time] { return t->load(); });
        client->onSessionChanged = [this] { ++sessionChanges; };
    }
};

juce::String toneJson(int id, const juce::String& gear, const juce::String& format, int a1 = 0)
{
    return "{\"id\":" + juce::String(id) + ",\"title\":\"Plexi Crunch\",\"gear\":\"" + gear + "\",\"format\":\"" + format
         + "\",\"license\":\"cc-by\",\"url\":\"https://www.tone3000.com/tones/plexi-" + juce::String(id) + "\","
           "\"user\":{\"id\":7,\"username\":\"capturer\",\"display_name\":null,\"is_verified\":false},"
           "\"models_count\":3,\"a1_models_count\":" + juce::String(a1) + ",\"a2_models_count\":2,\"images\":[\"https://img/x.png\"]}";
}

} // namespace

//==============================================================================
TEST_CASE("PKCE matches RFC 7636 and fresh values are random and URL-safe", "[t3k]")
{
    // RFC 7636, appendix B.
    const auto known = oauth::Pkce::fromVerifier("dBjftJeZ4CVP-mB92K27uhbUJU1p1r_wW1gFWFOEjXk", "s");
    REQUIRE(known.codeChallenge == "E9Melhoa2OwvFrEMTJguCHaoeK1t8URWbuGJSstw-cM");

    const auto a = oauth::Pkce::generate();
    const auto b = oauth::Pkce::generate();
    REQUIRE(a.codeVerifier.length() == 43);
    REQUIRE(a.codeVerifier != b.codeVerifier);
    REQUIRE(a.state != b.state);
    REQUIRE(a.codeVerifier.containsOnly("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789-_"));
}

TEST_CASE("The authorize URL and the callback", "[t3k]")
{
    AuthFlow::Request select;
    select.kind = AuthFlow::Request::Kind::selectTone;
    select.gears = "amp_amp-cab";
    select.format = "nam";
    const auto params = AuthFlow::parametersFor(select);
    REQUIRE(params["prompt"] == "select_tone");
    REQUIRE(params["architecture"] == "2"); // never omitted for NAM, or A2 captures are hidden
    REQUIRE(params["menubar"] == "true");

    AuthFlow::Request cab;
    cab.kind = AuthFlow::Request::Kind::selectTone;
    cab.gears = "cab";
    cab.format = "ir";
    REQUIRE(AuthFlow::parametersFor(cab)["architecture"].isEmpty());

    const auto pkce = oauth::Pkce::fromVerifier("verifier-verifier-verifier-verifier-verif", "the-state");
    const auto url = oauth::authorizeUrl("https://www.tone3000.com", "t3k_pub_x", "http://127.0.0.1:5000/callback", pkce, params);
    REQUIRE(url.startsWith("https://www.tone3000.com/api/v1/oauth/authorize?"));

    for (const auto* part : { "client_id=t3k_pub_x", "response_type=code", "code_challenge_method=S256", "state=the-state",
                              "prompt=select_tone", "gears=amp_amp-cab", "format=nam", "architecture=2" })
        REQUIRE(url.contains(part));

    REQUIRE(url.contains("redirect_uri=http%3A%2F%2F127.0.0.1%3A5000%2Fcallback"));

    const auto callback = oauth::Callback::parse("/callback?code=abc%2Bd&state=s1&tone_id=42");
    REQUIRE(callback.code == "abc+d");
    REQUIRE(callback.state == "s1");
    REQUIRE(callback.toneId == "42");
    REQUIRE(oauth::Callback::parse("canceled=true&state=s").canceled);
}

TEST_CASE("Signing in exchanges the code for tokens and stores them", "[t3k]")
{
    Fixture f;
    f.transport->handler = [](const HttpRequest&) { return json(200, tokenJson("access-A", "refresh-A")); };

    const auto result = f.client->redeemCode("the-code", "the-verifier", "http://127.0.0.1:5000/callback");
    REQUIRE(result.ok());
    REQUIRE(f.client->isConnected());
    REQUIRE(f.sessionChanges == 1);

    const auto request = f.transport->sent().at(0);
    REQUIRE(request.method == "POST");
    REQUIRE(request.url == "https://www.tone3000.com/api/v1/oauth/token");

    for (const auto* field : { "grant_type=authorization_code", "code=the-code", "code_verifier=the-verifier", "client_id=t3k_pub_test" })
        REQUIRE(request.body.contains(field));

    REQUIRE(Tokens::fromJson(f.store->load()).accessToken == "access-A");
}

TEST_CASE("Tokens are refreshed a minute before they expire", "[t3k]")
{
    Fixture f(true, 30'000); // expires in 30 s: inside the 60 s lead

    f.transport->handler = [](const HttpRequest& r)
    {
        if (r.url.endsWith("/oauth/token"))
            return json(200, tokenJson("access-2", "refresh-2"));

        return json(200, "{\"id\":7,\"username\":\"player\"}");
    };

    const auto user = f.client->getUser();
    REQUIRE(user.ok());
    REQUIRE(user.value->username == "player");

    const auto sent = f.transport->sent();
    REQUIRE(sent.size() == 2);
    REQUIRE(sent[0].body.contains("grant_type=refresh_token"));
    REQUIRE(sent[0].body.contains("refresh_token=refresh-1"));
    REQUIRE(sent[1].headers["Authorization"] == "Bearer access-2");
    REQUIRE(Tokens::fromJson(f.store->load()).refreshToken == "refresh-2");
}

TEST_CASE("A 401 refreshes once and retries once", "[t3k]")
{
    Fixture f(true);
    int calls = 0;

    f.transport->handler = [&calls](const HttpRequest& r)
    {
        if (r.url.endsWith("/oauth/token"))
            return json(200, tokenJson("access-2", "refresh-2"));

        return ++calls == 1 ? json(401, "{}") : json(200, "{\"id\":7,\"username\":\"player\"}");
    };

    REQUIRE(f.client->getUser().ok());
    const auto sent = f.transport->sent();
    REQUIRE(sent.size() == 3); // request, refresh, retry
    REQUIRE(sent[2].headers["Authorization"] == "Bearer access-2");

    // Still 401 after the retry: no endless loop.
    f.transport->handler = [](const HttpRequest& r)
    { return r.url.endsWith("/oauth/token") ? json(200, tokenJson("access-3", "refresh-3")) : json(401, "{}"); };
    const auto failed = f.client->getUser();
    REQUIRE_FALSE(failed.ok());
    REQUIRE(failed.error.status == 401);
}

TEST_CASE("A rejected refresh ends the session; a network failure keeps it", "[t3k]")
{
    {
        Fixture f(true, 10'000);
        f.transport->handler = [](const HttpRequest&) { return json(0, ""); }; // offline
        REQUIRE_FALSE(f.client->getUser().ok());
        REQUIRE(f.client->isConnected());
        REQUIRE(f.sessionChanges == 0);
    }

    Fixture f(true, 10'000);
    f.transport->handler = [](const HttpRequest&) { return json(400, "{\"error\":\"invalid_grant\"}"); };
    const auto result = f.client->getUser();
    REQUIRE_FALSE(result.ok());
    REQUIRE_FALSE(f.client->isConnected());
    REQUIRE(f.store->load().isEmpty());
    REQUIRE(f.sessionChanges == 1);
}

TEST_CASE("Models: A2 always, A1 too when the tone has some, no architecture for IRs", "[t3k]")
{
    Fixture f(true);
    f.transport->handler = [](const HttpRequest& r)
    {
        if (r.url.contains("architecture=2"))
            return json(200, "{\"data\":[{\"id\":1,\"name\":\"A2 standard\",\"model_url\":\"https://www.tone3000.com/m/1\",\"architecture_version\":\"2\"}]}");

        if (r.url.contains("architecture=1"))
            return json(200, "{\"data\":[{\"id\":1,\"name\":\"dup\"},{\"id\":2,\"name\":\"A1 standard\",\"architecture_version\":\"1\"}]}");

        return json(200, "{\"data\":[{\"id\":9,\"name\":\"SM57\"}]}");
    };

    auto nam = Tone::fromVar(juce::JSON::parse(toneJson(5, "amp", "nam", 1)));
    const auto models = f.client->listModels(nam);
    REQUIRE(models.ok());
    REQUIRE(models.value->size() == 2); // the duplicate id 1 appears once
    REQUIRE((*models.value)[0].architecture == "2");

    auto ir = Tone::fromVar(juce::JSON::parse(toneJson(6, "cab", "ir")));
    REQUIRE(f.client->listModels(ir).value->size() == 1);
    REQUIRE_FALSE(f.transport->sent().back().url.contains("architecture"));
}

TEST_CASE("Lists use the free-tier endpoints with a single gear filter", "[t3k]")
{
    Fixture f(true);
    juce::StringPairArray deprecation;
    deprecation.set("x-tone3000-deprecations", "legacy_platform_key");
    f.transport->handler = [&deprecation](const HttpRequest&)
    { return json(200, "{\"data\":[" + toneJson(1, "amp", "nam") + "],\"page\":1,\"page_size\":10,\"total\":1,\"total_pages\":1}", deprecation); };

    const auto page = f.client->listTones(Client::List::favorited, 2, 20, Gear::amp);
    REQUIRE(page.ok());
    REQUIRE(page.value->tones.size() == 1);
    REQUIRE(page.value->tones[0].creator.name() == "capturer");
    REQUIRE(page.value->tones[0].gear == Gear::amp);
    REQUIRE(licenseLabel(page.value->tones[0].license) == "CC BY");

    const auto url = f.transport->sent().back().url;
    REQUIRE(url.startsWith("https://www.tone3000.com/api/v1/tones/favorited?"));
    REQUIRE(url.contains("page=2"));
    REQUIRE(url.contains("page_size=20"));
    REQUIRE(url.contains("gear=amp"));
    REQUIRE_FALSE(url.contains("gears="));

    // The title search goes to TONE3000 for the user's own lists...
    f.client->listTones(Client::List::created, 1, 25, Gear::cab, "mesa 4x12");
    REQUIRE(f.transport->sent().back().url.contains("query=mesa%204x12"));

    // ...and never to trending or latest, which do not take it.
    f.client->listTones(Client::List::trending, 1, 10, Gear::cab, "mesa");
    REQUIRE_FALSE(f.transport->sent().back().url.contains("query="));

    f.client->listTones(Client::List::latest, 1, 10, Gear::amp);
    REQUIRE(f.transport->sent().back().url == "https://www.tone3000.com/api/v1/tones/latest");

    REQUIRE(f.client->takeDeprecationNotes().size() == 4);
    REQUIRE(f.client->takeDeprecationNotes().isEmpty());
}

TEST_CASE("Model downloads send the token to TONE3000 only", "[t3k]")
{
    Fixture f(true);
    f.transport->handler = [](const HttpRequest&) { return json(200, "model-bytes"); };

    Model ours;
    ours.url = "https://files.tone3000.com/models/1.nam";
    REQUIRE(f.client->downloadModel(ours).ok());
    REQUIRE(f.transport->sent().back().headers["Authorization"] == "Bearer access-1");

    Model elsewhere;
    elsewhere.url = "https://example.com/tone3000.com/1.nam";
    REQUIRE(f.client->downloadModel(elsewhere).ok());
    REQUIRE(f.transport->sent().back().headers["Authorization"].isEmpty());
}

TEST_CASE("No more than 100 requests a minute", "[t3k]")
{
    Fixture f(true);
    f.transport->handler = [](const HttpRequest&) { return json(200, "{\"data\":[]}"); };

    for (int i = 0; i < Client::requestsPerMinute; ++i)
        f.client->listTones(Client::List::trending, 1, 10, Gear::unknown);

    std::atomic<bool> done { false };
    std::thread extra([&] { f.client->listTones(Client::List::trending, 1, 10, Gear::unknown); done = true; });
    std::this_thread::sleep_for(std::chrono::milliseconds(150));
    REQUIRE_FALSE(done.load()); // the 101st waits...

    *f.time += 60'001; // ...until a minute has passed
    extra.join();
    REQUIRE(done.load());
}

TEST_CASE("Library: models are stored with their credits and found again", "[t3k]")
{
    const juce::TemporaryFile folder;
    const Library library(folder.getFile());
    auto tone = Tone::fromVar(juce::JSON::parse(toneJson(321, "amp", "nam")));
    tone.title = "Plexi / Crunch: \"live\"";
    Model model;
    model.id = 77;
    model.toneId = 321;
    model.name = "Crunch A2";
    model.url = "https://www.tone3000.com/api/v1/models/77/download.nam?x=1";

    juce::MemoryBlock data("bytes", 5);
    juce::String error;
    const auto file = library.store(tone, model, data, error);
    REQUIRE(file.has_value());
    REQUIRE(file->existsAsFile());
    REQUIRE(file->getFileExtension() == ".nam");
    REQUIRE(file->getParentDirectory().getFileName().startsWith("321 "));

    const auto entry = library.find(*file);
    REQUIRE(entry.has_value());
    REQUIRE(entry->toneId == 321);
    REQUIRE(entry->modelId == 77);
    REQUIRE(entry->creator == "capturer");
    REQUIRE(entry->license == "cc-by");
    REQUIRE(library.findModel(321, 77) == file);
    REQUIRE_FALSE(library.findModel(321, 78).has_value());
    REQUIRE_FALSE(library.find(juce::File("/tmp/elsewhere.nam")).has_value());
}

TEST_CASE("Sign-in flow: state check, picked tone, cancel with and without a code", "[t3k]")
{
    juce::ScopedJuceInitialiser_GUI juceInit;
    Fixture f;
    f.transport->handler = [](const HttpRequest&) { return json(200, tokenJson("access-A", "refresh-A")); };

    juce::String opened;
    const auto inlinePost = [](std::function<void()> fn) { fn(); };
    AuthFlow flow(*f.client, inlinePost, inlinePost, [&opened](const juce::String& url) { opened = url; return true; });

    std::optional<AuthFlow::Outcome> outcome;
    const auto stateIn = [&opened] { return juce::URL::removeEscapeChars(opened.fromFirstOccurrenceOf("state=", false, false).upToFirstOccurrenceOf("&", false, false)); };

    AuthFlow::Request request;
    request.kind = AuthFlow::Request::Kind::selectTone;
    request.gears = "amp";
    request.format = "nam";

    // A wrong state never exchanges the code.
    REQUIRE(flow.begin(request, [&](AuthFlow::Outcome o) { outcome = o; }));
    REQUIRE(opened.contains("redirect_uri=http%3A%2F%2F127.0.0.1%3A"));
    REQUIRE_FALSE(flow.begin(request, [](AuthFlow::Outcome) {})); // one flow at a time
    flow.handleQuery("code=c&state=forged");
    REQUIRE(outcome->status == AuthFlow::Outcome::Status::failed);
    REQUIRE(f.transport->sent().empty());

    // Success with a tone.
    outcome.reset();
    REQUIRE(flow.begin(request, [&](AuthFlow::Outcome o) { outcome = o; }));
    flow.handleQuery("code=c&state=" + stateIn() + "&tone_id=42");
    REQUIRE(outcome->status == AuthFlow::Outcome::Status::picked);
    REQUIRE(outcome->toneId == 42);
    REQUIRE(f.client->isConnected());

    // Closed after signing in: canceled, but the tokens are kept.
    f.client->disconnect();
    outcome.reset();
    REQUIRE(flow.begin(request, [&](AuthFlow::Outcome o) { outcome = o; }));
    flow.handleQuery("canceled=true&code=c2&state=" + stateIn());
    REQUIRE(outcome->status == AuthFlow::Outcome::Status::canceled);
    REQUIRE(f.client->isConnected());

    // Closed before signing in; and the Cancel button.
    outcome.reset();
    REQUIRE(flow.begin(request, [&](AuthFlow::Outcome o) { outcome = o; }));
    flow.handleQuery("canceled=true&state=" + stateIn());
    REQUIRE(outcome->status == AuthFlow::Outcome::Status::canceled);

    outcome.reset();
    REQUIRE(flow.begin(request, [&](AuthFlow::Outcome o) { outcome = o; }));
    flow.cancel();
    REQUIRE(outcome->status == AuthFlow::Outcome::Status::canceled);
    REQUIRE_FALSE(flow.isActive());

    // access_denied
    outcome.reset();
    REQUIRE(flow.begin(request, [&](AuthFlow::Outcome o) { outcome = o; }));
    flow.handleQuery("error=access_denied&state=" + stateIn());
    REQUIRE(outcome->status == AuthFlow::Outcome::Status::failed);
}

TEST_CASE("The loopback server answers the browser and passes only OAuth results on", "[t3k]")
{
    LoopbackServer server;
    std::mutex mutex;
    juce::StringArray received;
    server.onCallback = [&](const juce::String& q) { const std::lock_guard<std::mutex> lock(mutex); received.add(q); };
    REQUIRE(server.start());
    const auto uri = server.redirectUri();
    REQUIRE(uri.startsWith("http://127.0.0.1:"));
    const int port = uri.fromLastOccurrenceOf(":", false, false).upToFirstOccurrenceOf("/", false, false).getIntValue();

    const auto get = [port](const juce::String& target)
    {
        juce::StreamingSocket socket;
        REQUIRE(socket.connect("127.0.0.1", port, 2000));
        const auto request = "GET " + target + " HTTP/1.1\r\nHost: 127.0.0.1\r\n\r\n";
        socket.write(request.toRawUTF8(), (int) request.getNumBytesAsUTF8());
        juce::MemoryOutputStream response;
        char buffer[1024];

        while (socket.waitUntilReady(true, 2000) == 1)
        {
            const int n = socket.read(buffer, sizeof(buffer), false);

            if (n <= 0)
                break;

            response.write(buffer, (size_t) n);
        }

        return response.toString();
    };

    REQUIRE(get("/favicon.ico").startsWith("HTTP/1.1 404"));
    REQUIRE(get("/callback").startsWith("HTTP/1.1 200")); // a reload without a result: page, no callback
    REQUIRE(get("/callback?code=abc&state=xyz").contains("close this tab"));
    server.stop();

    const std::lock_guard<std::mutex> lock(mutex);
    REQUIRE(received.size() == 1);
    REQUIRE(received[0] == "code=abc&state=xyz");
}

TEST_CASE("The loopback server works again after a flow ended (second Browse)", "[t3k]")
{
    LoopbackServer server;
    std::atomic<int> received { 0 };
    server.onCallback = [&](const juce::String&) { ++received; };

    for (int round = 0; round < 3; ++round)
    {
        INFO("round " << round);
        REQUIRE(server.start());
        const auto uri = server.redirectUri();
        const int port = uri.fromLastOccurrenceOf(":", false, false).upToFirstOccurrenceOf("/", false, false).getIntValue();

        juce::StreamingSocket socket;
        REQUIRE(socket.connect("127.0.0.1", port, 2000));
        const juce::String request = "GET /callback?code=c&state=s HTTP/1.1\r\n\r\n";
        socket.write(request.toRawUTF8(), (int) request.getNumBytesAsUTF8());
        char buffer[512];
        socket.waitUntilReady(true, 2000);
        REQUIRE(socket.read(buffer, sizeof(buffer), false) > 0);

        const auto started = juce::Time::getMillisecondCounterHiRes();
        server.stop();
        REQUIRE(juce::Time::getMillisecondCounterHiRes() - started < 1000.0); // stops at once, no forced kill
    }

    REQUIRE(received == 3);
}

TEST_CASE("Tone images do not count towards the API's rate limit", "[t3k]")
{
    Fixture f(true);
    f.transport->handler = [](const HttpRequest&) { return json(200, "{\"data\":[]}"); };

    for (int i = 0; i < Client::requestsPerMinute; ++i)
        f.client->listTones(Client::List::trending, 1, 10, Gear::unknown);

    // The API budget is used up, but an image on the CDN still comes at once.
    const auto started = juce::Time::getMillisecondCounterHiRes();
    REQUIRE(f.client->fetchPublic("https://images.tone3000.com/a.png").ok());
    REQUIRE(juce::Time::getMillisecondCounterHiRes() - started < 100.0);
}

TEST_CASE("The login file is private to the user and round-trips", "[t3k]")
{
    const juce::TemporaryFile folder;
    FileTokenStore store(folder.getFile().getChildFile("login-test.json"));
    REQUIRE(store.load().isEmpty());

    REQUIRE(store.save("{\"access_token\":\"a\"}"));
    REQUIRE(store.load() == "{\"access_token\":\"a\"}");

#if ! JUCE_WINDOWS // Windows: the user's AppData is private already (no POSIX permissions)
    struct stat info {};
    REQUIRE(::stat(store.getFile().getFullPathName().toRawUTF8(), &info) == 0);
    REQUIRE((info.st_mode & 0777) == 0600); // only the user can read or write it
#endif

    REQUIRE(store.save("second"));
    REQUIRE(store.load() == "second");

#if ! JUCE_WINDOWS
    REQUIRE(::stat(store.getFile().getFullPathName().toRawUTF8(), &info) == 0);
    REQUIRE((info.st_mode & 0777) == 0600);
#endif

    store.remove();
    REQUIRE_FALSE(store.getFile().exists());
    folder.getFile().deleteRecursively();
}
