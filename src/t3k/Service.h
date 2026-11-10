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

    /** The "uses TONE3000" notice was shown once (saved in the library folder). */
    bool hasSeenIntroduction() const;
    void markIntroductionSeen();

    /** Runs `job` in the background and `done` with its result on the message thread (if the service still exists). */
    template <typename T>
    void run(std::function<T()> job, std::function<void(T)> done)
    {
        std::weak_ptr<bool> token(aliveToken);
        pool.addJob([work = std::move(job), onDone = std::move(done), token]() mutable
        {
            auto output = std::make_shared<T>(work());
            juce::MessageManager::callAsync([finished = std::move(onDone), output, token]
            {
                if (token.lock() != nullptr)
                    finished(std::move(*output));
            });
        });
    }

private:
    void sessionChanged();
    void writeDeprecationNotes();

    std::unique_ptr<Client> client;
    Library library;
    Creator user;
    std::shared_ptr<bool> aliveToken = std::make_shared<bool>(true);
    std::unique_ptr<AuthFlow> flow;
    juce::ThreadPool pool { 2 }; // last: destroyed (and drained) first

    JUCE_DECLARE_NON_COPYABLE(Service)
};

} // namespace dsg::t3k
