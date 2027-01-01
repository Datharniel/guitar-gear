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
                                      std::make_shared<FileTokenStore>(library.getRoot().getChildFile(FileTokenStore::fileNameForThisProcess())));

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
        [this](std::function<void()> f) { flowPool.addJob(std::move(f)); },
        [this](const juce::String& url)
        {
            const bool opened = juce::URL(url).launchInDefaultBrowser();
            log(juce::String("Opened the browser: ") + (opened ? "yes" : "no"));
            return opened;
        });
    flow->onLog = [this](const juce::String& line) { log(line); };

    if (client->isConnected())
        refreshUser();
}

Service::~Service()
{
    aliveToken.reset();
    pool.removeAllJobs(true, 10000);
    flowPool.removeAllJobs(true, 10000);
    imagePool.removeAllJobs(true, 10000);
    flow.reset();
}

void Service::log(const juce::String& line)
{
    const std::lock_guard<std::mutex> lock(logMutex);
    const auto file = library.getRoot().getChildFile("sign-in.log");
    file.getParentDirectory().createDirectory();

    // Keep it small: start again past 200 kB.
    if (file.getSize() > 200 * 1024)
        file.deleteFile();

    file.appendText(juce::Time::getCurrentTime().toString(true, true, true, true) + "  "
                    + (juce::JUCEApplicationBase::isStandaloneApp() ? "standalone" : "plugin") + "  " + line + "\n");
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

void Service::recover(int toneId, int modelId, const juce::String& modelName, std::function<void(Result<Fetched>)> done)
{
    run<Result<Fetched>>([this, toneId, modelId, modelName]() -> Result<Fetched>
    {
        if (const auto existing = modelId > 0 ? library.findModel(toneId, modelId) : library.findModel(toneId, modelName))
        {
            if (auto entry = library.find(*existing))
            {
                Tone tone;
                tone.id = toneId;
                tone.title = entry->toneTitle;
                Model model;
                model.id = entry->modelId;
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

        if (const int index = indexOfModel(*models.value, modelId, modelName); index >= 0)
            return downloadNow(*tone.value, models.value->getReference(index));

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
