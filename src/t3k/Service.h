#pragma once

#include "t3k/AuthFlow.h"
#include "t3k/Client.h"
#include "t3k/Library.h"

#include <juce_events/juce_events.h>

#include <memory>

namespace dsg::t3k
{

/**
    Everything TONE3000 in one process: the client (tokens), the library on
    disk and the browser flow. Held through juce::SharedResourcePointer, so
    every plugin instance in REAPER shares one sign-in, one refresh and one
    flow at a time, independent of any editor.

    Message thread API. Network work runs on the service's pool; results come
    back on the message thread. Never touched by the audio thread.
*/
class Service final : public juce::ChangeBroadcaster
{
public:
    Service();
    ~Service() override;

    Client& getClient() noexcept { return *client; }
    Library& getLibrary() noexcept { return library; }
    AuthFlow& getFlow() noexcept { return *flow; }

    bool hasApiKey() const noexcept { return client->hasClientId(); }
    bool isConnected() const { return client->isConnected(); }

    /** The signed-in user (after connecting); empty name until known. */
    const Creator& getUser() const noexcept { return user; }

    /** Fetches the signed-in user's name again. */
    void refreshUser();

    void disconnect();

    /** A model on disk, with the tone and model it came from. */
    struct Fetched
    {
        Tone tone;
        Model model;
        juce::File file;
    };

    /** Downloads a model into the library (or reuses the copy already there). */
    void download(const Tone& tone, const Model& model, std::function<void(Result<Fetched>)> done);

    /**
        A preset's model that is no longer on disk: asks TONE3000 for the tone and
        the model again and downloads it. A 403/404 error means the tone became
        private or was deleted (offer Load Tone for a replacement).
    */
    void recover(int toneId, int modelId, const juce::String& modelName, std::function<void(Result<Fetched>)> done);

    /** The "uses TONE3000" notice was shown once (saved in the library folder). */
    bool hasSeenIntroduction() const;
    void markIntroductionSeen();

    /** Runs `job` in the background and `done` with its result on the message thread (if the service still exists). */
    template <typename T>
    void run(std::function<T()> job, std::function<void(T)> done)
    {
        runOn(pool, std::move(job), std::move(done));
    }

    /** The same, on a separate pool for tone images, so they never hold up API requests. */
    template <typename T>
    void runImage(std::function<T()> job, std::function<void(T)> done)
    {
        runOn(imagePool, std::move(job), std::move(done));
    }

    /** Appends a line to TONE3000/sign-in.log (no tokens or codes are ever written). */
    void log(const juce::String& line);

private:
    template <typename T>
    void runOn(juce::ThreadPool& target, std::function<T()> job, std::function<void(T)> done)
    {
        std::weak_ptr<bool> token(aliveToken);
        target.addJob([work = std::move(job), onDone = std::move(done), token]() mutable
        {
            auto output = std::make_shared<T>(work());
            juce::MessageManager::callAsync([finished = std::move(onDone), output, token]
            {
                if (token.lock() != nullptr)
                    finished(std::move(*output));
            });
        });
    }

    Result<Fetched> downloadNow(const Tone& tone, const Model& model);
    void sessionChanged();
    void writeDeprecationNotes();

    std::unique_ptr<Client> client;
    Library library;
    Creator user;
    std::shared_ptr<bool> aliveToken = std::make_shared<bool>(true);
    std::unique_ptr<AuthFlow> flow;
    std::mutex logMutex;
    juce::ThreadPool imagePool { 4 };
    juce::ThreadPool flowPool { 1 }; // the sign-in code exchange: never queued behind downloads
    juce::ThreadPool pool { 3 };     // last: destroyed (and drained) first

    JUCE_DECLARE_NON_COPYABLE(Service)
};

} // namespace dsg::t3k
