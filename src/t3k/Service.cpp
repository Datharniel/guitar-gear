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

Result<Service::Fetched> Service::downloadNow(const Tone& tone, const Model& model)
{
    if (const auto existing = library.findModel(tone.id, model.id))
        return Result<Fetched>::success({ tone, model, *existing });

    const auto bytes = client->downloadModel(model);

    if (! bytes.ok())
        return Result<Fetched>::failure(bytes.error);

    juce::String error;
    const auto file = library.store(tone, model, *bytes.value, error);

    if (! file)
        return Result<Fetched>::failure({ 0, error });

    return Result<Fetched>::success({ tone, model, *file });
}

void Service::download(const Tone& tone, const Model& model, std::function<void(Result<Fetched>)> done)
{
    run<Result<Fetched>>([this, tone, model] { return downloadNow(tone, model); }, [this, callback = std::move(done)](Result<Fetched> r)
    {
        writeDeprecationNotes();
        callback(std::move(r));
    });
}

void Service::recover(int toneId, int modelId, std::function<void(Result<Fetched>)> done)
{
    run<Result<Fetched>>([this, toneId, modelId]() -> Result<Fetched>
    {
        if (const auto existing = library.findModel(toneId, modelId))
        {
            if (auto entry = library.find(*existing))
            {
                Tone tone;
                tone.id = toneId;
                tone.title = entry->toneTitle;
                Model model;
                model.id = modelId;
                model.name = entry->modelName;
                return Result<Fetched>::success({ tone, model, *existing });
            }
        }

        if (! client->isConnected())
            return Result<Fetched>::failure({ 401, "Connect to TONE3000 to download it again." });

        const auto tone = client->getTone(toneId);

        if (! tone.ok())
            return Result<Fetched>::failure(tone.error);

        const auto models = client->listModels(*tone.value);

        if (! models.ok())
            return Result<Fetched>::failure(models.error);

        for (const auto& model : *models.value)
            if (model.id == modelId)
                return downloadNow(*tone.value, model);

        return Result<Fetched>::failure({ 404, "The model is no longer in \"" + tone.value->title + "\"." });
    },
    [this, callback = std::move(done)](Result<Fetched> r)
    {
        writeDeprecationNotes();
        callback(std::move(r));
    });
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
