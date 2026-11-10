#pragma once

#include <juce_core/juce_core.h>

namespace dsg::t3k
{

struct HttpRequest
{
    juce::String method { "GET" };
    juce::String url;            // full URL with its query
    juce::StringPairArray headers;
    juce::String body;           // sent as-is for POST and PUT
    int timeoutMs = 30000;
};

struct HttpResponse
{
    int status = 0;              // 0 = no HTTP response (network error)
    juce::MemoryBlock body;
    juce::StringPairArray headers; // keys lower-cased
    juce::String error;          // transport error, when status is 0

    bool ok() const { return status >= 200 && status < 300; }
    juce::String text() const { return body.toString(); }
    juce::var json() const { return juce::JSON::parse(text()); }
    juce::String header(const juce::String& name) const { return headers[name.toLowerCase()]; }
};

/** Sends one request, blocking. Never called on the message or audio thread. Tests replace it. */
class Transport
{
public:
    virtual ~Transport() = default;
    virtual HttpResponse send(const HttpRequest& request) = 0;
};

/** The real transport, on juce::URL (as in the official TONE3000 JUCE example). */
class UrlTransport final : public Transport
{
public:
    HttpResponse send(const HttpRequest& request) override;
};

/** application/x-www-form-urlencoded body. */
juce::String formEncode(std::initializer_list<std::pair<juce::String, juce::String>> fields);

} // namespace dsg::t3k
