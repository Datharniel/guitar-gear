// dsg_t3k: fetch a TONE3000 tone by its ID into the plugin's library, from the command line.
//
//   dsg_t3k tone <toneId>               the tone's title, creator, licence and its models
//   dsg_t3k fetch <toneId> <modelId>    downloads one model into the library (or reuses the copy there)
//
// Uses the standalone app's sign-in (TONE3000/login-standalone.json): sign in from the app first,
// and close the app while this runs (both would refresh the same tokens). Only for tones the user
// chose; no search and no catalogue browsing (the API terms allow neither on the free tier).

#include "DsgIdentity.h"
#include "engine/SupportFolder.h"
#include "t3k/Client.h"
#include "t3k/Http.h"
#include "t3k/Library.h"
#include "t3k/TokenStore.h"

#include <juce_events/juce_events.h>

#include <iostream>

namespace
{
juce::String gearName(dsg::t3k::Gear gear)
{
    using G = dsg::t3k::Gear;

    switch (gear)
    {
        case G::amp: return "amp";
        case G::ampCab: return "amp + cab";
        case G::pedal: return "pedal";
        case G::outboard: return "outboard";
        case G::cab: return "cab";
        case G::space: return "space";
        case G::experimental: return "experimental";
        case G::unknown: break;
    }

    return "other";
}

int fail(const dsg::t3k::Error& error)
{
    std::cerr << "TONE3000: " << error.message << " (HTTP " << error.status << ")" << std::endl;
    return 1;
}
} // namespace

int main(int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI juceInit;
    const juce::StringArray args(argv + 1, argc - 1);

    if (args.size() < 2 || ! (args[0] == "tone" || (args[0] == "fetch" && args.size() >= 3)))
    {
        std::cerr << "Usage: dsg_t3k tone <toneId> | fetch <toneId> <modelId>" << std::endl;
        return 2;
    }

    dsg::t3k::Library library(dsg::supportFolder().getChildFile("TONE3000"));
    dsg::t3k::Client client(dsg::identity::t3kApiOrigin, dsg::identity::t3kClientId, std::make_shared<dsg::t3k::UrlTransport>(),
                            std::make_shared<dsg::t3k::FileTokenStore>(library.getRoot().getChildFile("login-standalone.json")));

    if (! client.isConnected())
    {
        std::cerr << "Not signed in: sign in to TONE3000 from the standalone app first." << std::endl;
        return 1;
    }

    const auto tone = client.getTone(args[1].getIntValue());

    if (! tone.ok())
        return fail(tone.error);

    const auto models = client.listModels(*tone.value);

    if (! models.ok())
        return fail(models.error);

    if (args[0] == "tone")
    {
        const auto& t = *tone.value;
        std::cout << t.id << "  " << t.title << "\n  by " << t.creator.name() << ", " << gearName(t.gear) << ", " << t.format << ", licence "
                  << t.license << "\n  " << t.url << std::endl;

        for (const auto& m : *models.value)
            std::cout << "  model " << m.id << "  " << m.name << "  [" << m.size << (m.architecture.isNotEmpty() ? ", A" + m.architecture : juce::String())
                      << "]" << std::endl;

        return 0;
    }

    const int modelId = args[2].getIntValue();

    for (const auto& m : *models.value)
    {
        if (m.id != modelId)
            continue;

        if (const auto existing = library.findModel(tone.value->id, m.id))
        {
            std::cout << existing->getFullPathName() << std::endl;
            return 0;
        }

        const auto bytes = client.downloadModel(m);

        if (! bytes.ok())
            return fail(bytes.error);

        juce::String error;
        const auto file = library.store(*tone.value, m, *bytes.value, error);

        if (! file)
        {
            std::cerr << error << std::endl;
            return 1;
        }

        std::cout << file->getFullPathName() << std::endl;
        return 0;
    }

    std::cerr << "Model " << modelId << " is not in tone " << tone.value->id << std::endl;
    return 1;
}
