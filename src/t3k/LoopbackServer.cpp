#include "t3k/LoopbackServer.h"

namespace dsg::t3k
{

namespace
{
juce::String landingPage()
{
    return "<!doctype html><html><head><meta charset=\"utf-8\"><title>D's Guitar Gear</title>"
           "<meta name=\"viewport\" content=\"width=device-width, initial-scale=1\">"
           "<style>body{margin:0;min-height:100vh;display:flex;align-items:center;justify-content:center;"
           "background:#0b0b0d;color:#fff;font:16px/1.5 -apple-system,Helvetica,Arial,sans-serif}"
           "main{text-align:center;padding:32px}h1{font-size:22px;margin:0 0 8px;color:#ff2e93}p{margin:0;opacity:.75}</style>"
           "</head><body><main><h1>Back to D's Guitar Gear</h1>"
           "<p>You can close this tab and return to the plugin.</p></main></body></html>";
}

bool carriesOAuthResult(const juce::String& query)
{
    for (const auto* key : { "state=", "code=", "error=", "canceled=" })
        if (query.startsWith(key) || query.contains(juce::String("&") + key))
            return true;

    return false;
}
} // namespace

LoopbackServer::LoopbackServer()
    : juce::Thread("TONE3000 sign-in")
{
}

LoopbackServer::~LoopbackServer()
{
    stop();
}

bool LoopbackServer::start()
{
    if (isRunning())
        return true;

    // Port 0: any free port. Loopback only: nothing on the network can reach it.
    if (! listener.createListener(0, "127.0.0.1"))
        return false;

    port = listener.getBoundPort();

    if (port.load() <= 0)
    {
        listener.close();
        port = 0;
        return false;
    }

    startThread();
    return true;
}

void LoopbackServer::stop()
{
    if (! isRunning() && ! isThreadRunning())
        return;

    signalThreadShouldExit();
    listener.close(); // unblocks waitForNextConnection()
    stopThread(3000);
    port = 0;
}

juce::String LoopbackServer::redirectUri() const
{
    return isRunning() ? "http://127.0.0.1:" + juce::String(port.load()) + "/callback" : juce::String();
}

void LoopbackServer::run()
{
    while (! threadShouldExit())
    {
        std::unique_ptr<juce::StreamingSocket> connection(listener.waitForNextConnection());

        if (connection == nullptr || threadShouldExit())
            continue;

        handle(*connection);
    }
}

void LoopbackServer::handle(juce::StreamingSocket& connection)
{
    // Read the request head; only the request line matters.
    juce::MemoryOutputStream head;
    char buffer[1024];

    while (! head.toString().contains("\r\n\r\n") && head.getDataSize() < 16 * 1024)
    {
        if (connection.waitUntilReady(true, 2000) != 1)
            break;

        const int n = connection.read(buffer, (int) sizeof(buffer), false);

        if (n <= 0)
            break;

        head.write(buffer, (size_t) n);
    }

    const auto requestLine = head.toString().upToFirstOccurrenceOf("\r\n", false, false);
    const auto target = requestLine.fromFirstOccurrenceOf(" ", false, false).upToFirstOccurrenceOf(" ", false, false);
    const auto path = target.upToFirstOccurrenceOf("?", false, false);
    const auto query = target.fromFirstOccurrenceOf("?", false, false);

    juce::String response;

    if (requestLine.startsWith("GET ") && path == "/callback")
    {
        const auto html = landingPage();
        response << "HTTP/1.1 200 OK\r\nContent-Type: text/html; charset=utf-8\r\nContent-Length: "
                 << (int) html.getNumBytesAsUTF8() << "\r\nCache-Control: no-store\r\nConnection: close\r\n\r\n" << html;

        if (carriesOAuthResult(query) && onCallback != nullptr)
            onCallback(query);
    }
    else
    {
        response << "HTTP/1.1 404 Not Found\r\nContent-Length: 0\r\nConnection: close\r\n\r\n";
    }

    connection.write(response.toRawUTF8(), (int) response.getNumBytesAsUTF8());
    connection.close();
}

} // namespace dsg::t3k
