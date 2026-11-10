#include <Security/Security.h> // before JUCE: MacTypes' Point would clash otherwise

#include "t3k/TokenStore.h"

#include <juce_audio_processors/juce_audio_processors.h>

#include <memory>
#include <type_traits>

namespace dsg::t3k
{

namespace
{
struct CFReleaser
{
    void operator()(CFTypeRef ref) const noexcept
    {
        if (ref != nullptr)
            CFRelease(ref);
    }
};

template <typename T>
using CFPtr = std::unique_ptr<std::remove_pointer_t<T>, CFReleaser>;

CFPtr<CFStringRef> cfString(const juce::String& s)
{
    return CFPtr<CFStringRef>(CFStringCreateWithCString(nullptr, s.toRawUTF8(), kCFStringEncodingUTF8));
}

CFPtr<CFMutableDictionaryRef> baseQuery(const juce::String& service, const juce::String& account)
{
    CFPtr<CFMutableDictionaryRef> query(
        CFDictionaryCreateMutable(nullptr, 0, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks));
    const auto serviceString = cfString(service);
    const auto accountString = cfString(account);
    CFDictionarySetValue(query.get(), kSecClass, kSecClassGenericPassword);
    CFDictionarySetValue(query.get(), kSecAttrService, serviceString.get());
    CFDictionarySetValue(query.get(), kSecAttrAccount, accountString.get());
    return query;
}
} // namespace

KeychainTokenStore::KeychainTokenStore(juce::String serviceName, juce::String accountName)
    : service(std::move(serviceName)), account(std::move(accountName))
{
}

juce::String KeychainTokenStore::accountForThisProcess()
{
    if (juce::JUCEApplicationBase::isStandaloneApp())
        return "oauth-tokens.standalone";

    const auto host = juce::PluginHostType().getHostDescription();
    return "oauth-tokens." + juce::String(host).retainCharacters("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789-_ ");
}

bool KeychainTokenStore::save(const juce::String& secret)
{
    const std::lock_guard<std::mutex> lock(mutex);
    const auto* utf8 = secret.toRawUTF8();
    const CFPtr<CFDataRef> data(CFDataCreate(nullptr, reinterpret_cast<const UInt8*>(utf8), (CFIndex) secret.getNumBytesAsUTF8()));

    auto query = baseQuery(service, account);
    CFPtr<CFMutableDictionaryRef> update(
        CFDictionaryCreateMutable(nullptr, 0, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks));
    CFDictionarySetValue(update.get(), kSecValueData, data.get());

    auto status = SecItemUpdate(query.get(), update.get());

    if (status == errSecItemNotFound)
    {
        CFDictionarySetValue(query.get(), kSecValueData, data.get());
        status = SecItemAdd(query.get(), nullptr);
    }

    return status == errSecSuccess;
}

juce::String KeychainTokenStore::load()
{
    const std::lock_guard<std::mutex> lock(mutex);
    auto query = baseQuery(service, account);
    CFDictionarySetValue(query.get(), kSecReturnData, kCFBooleanTrue);
    CFDictionarySetValue(query.get(), kSecMatchLimit, kSecMatchLimitOne);

    CFTypeRef result = nullptr;

    if (SecItemCopyMatching(query.get(), &result) != errSecSuccess || result == nullptr)
        return {};

    const CFPtr<CFDataRef> data(static_cast<CFDataRef>(result));
    return juce::String::fromUTF8(reinterpret_cast<const char*>(CFDataGetBytePtr(data.get())), (int) CFDataGetLength(data.get()));
}

void KeychainTokenStore::remove()
{
    const std::lock_guard<std::mutex> lock(mutex);
    const auto query = baseQuery(service, account);
    SecItemDelete(query.get());
}

} // namespace dsg::t3k
