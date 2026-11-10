#include "t3k/Http.h"

namespace dsg::t3k
{

HttpResponse UrlTransport::send(const HttpRequest& request)
{
    HttpResponse response;

    juce::String headerBlock;

    for (const auto& key : request.headers.getAllKeys())
        headerBlock << key << ": " << request.headers[key] << "\r\n";

    auto url = juce::URL(request.url);

    if (request.method == "POST" || request.method == "PUT")
        url = url.withPOSTData(request.body);

    juce::StringPairArray responseHeaders;
    int status = 0;

    const auto options = juce::URL::InputStreamOptions(juce::URL::ParameterHandling::inAddress)
                             .withHttpRequestCmd(request.method)
                             .withExtraHeaders(headerBlock)
                             .withConnectionTimeoutMs(request.timeoutMs)
                             .withNumRedirectsToFollow(5)
                             .withStatusCode(&status)
                             .withResponseHeaders(&responseHeaders);

    if (auto stream = url.createInputStream(options))
    {
        stream->readIntoMemoryBlock(response.body);
        response.status = status;

        for (const auto& key : responseHeaders.getAllKeys())
            response.headers.set(key.toLowerCase(), responseHeaders[key]);
    }
    else
    {
        response.status = status; // JUCE may still report a status with no stream

        if (status == 0)
            response.error = "Could not reach " + url.getDomain() + ". Check the internet connection.";
    }

    return response;
}

juce::String formEncode(std::initializer_list<std::pair<juce::String, juce::String>> fields)
{
    juce::StringArray parts;

    for (const auto& [key, value] : fields)
        parts.add(juce::URL::addEscapeChars(key, true) + "=" + juce::URL::addEscapeChars(value, true));

    return parts.joinIntoString("&");
}

} // namespace dsg::t3k
