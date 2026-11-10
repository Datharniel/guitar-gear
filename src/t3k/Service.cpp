#include "t3k/Service.h"

#include "DsgIdentity.h"
#include "engine/SupportFolder.h"

namespace dsg::t3k
{

namespace
{
juce::File settingsFile(const Library& library)
{
    return library.getRoot().getChildFile("settings.json");
}
} // namespace

Service::Service()
    : library(supportFolder().getChildFile("TONE3000"))
{
    client = std::make_unique<Client>(identity::t3kApiOrigin, identity::t3kClientId, std::make_shared<UrlTransport>(),
                                      std::make_shared<KeychainTokenStore>(juce::String(identity::bundleId) + ".tone3000",
                                                                           KeychainTokenStore::accountForThisProcess()));

    std::weak_ptr<bool> alive(aliveToken);
    client->onSessionChanged = [this, alive]
    {
        // Any thread: tell the message thread.
        juce::MessageManager::callAsync([this, alive]
        {
            if (alive.lock() != nullptr)
                sessionChanged();
        });
    };

    flow = std::make_unique<AuthFlow>(
        *client,
        [](std::function<void()> f) { juce::MessageManager::callAsync(std::move(f)); },
        [this](std::function<void()> f) { pool.addJob(std::move(f)); },
        [](const juce::String& url) { return juce::URL(url).launchInDefaultBrowser(); });

    if (client->isConnected())
        refreshUser();
}

Service::~Service()
{
    aliveToken.reset();
    pool.removeAllJobs(true, 10000);
    flow.reset();
}

void Service::sessionChanged()
{
    if (client->isConnected())
        refreshUser();
    else
        user = {};

    sendChangeMessage();
}

void Service::refreshUser()
{
    run<Result<Creator>>([this] { return client->getUser(); }, [this](Result<Creator> result)
    {
        if (result.ok())
            user = *result.value;

        writeDeprecationNotes();
        sendChangeMessage();
    });
}

void Service::disconnect()
{
    flow->cancel();
    client->disconnect(); // the session callback clears the user
}

void Service::writeDeprecationNotes()
{
    for (const auto& note : client->takeDeprecationNotes())
        juce::Logger::writeToLog(note);
}

bool Service::hasSeenIntroduction() const
{
    return (bool) juce::JSON::parse(settingsFile(library).loadFileAsString()).getProperty("introductionSeen", false);
}

void Service::markIntroductionSeen()
{
    auto object = std::make_unique<juce::DynamicObject>();
    object->setProperty("introductionSeen", true);
    const auto file = settingsFile(library);
    file.getParentDirectory().createDirectory();
    file.replaceWithText(juce::JSON::toString(juce::var(object.release())));
}

} // namespace dsg::t3k
