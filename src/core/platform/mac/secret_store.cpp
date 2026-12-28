#include "secret_store.h"
#include "app_identity.h"

#include <CoreFoundation/CoreFoundation.h>
#include <Security/Security.h>

namespace Zalos::Core::Network::SecretStore {

namespace {

CFStringRef cfString(const QString& text) {
    const QByteArray utf8 = text.toUtf8();
    return CFStringCreateWithBytes(kCFAllocatorDefault, reinterpret_cast<const UInt8*>(utf8.constData()), utf8.size(),
                                   kCFStringEncodingUTF8, false);
}

CFMutableDictionaryRef baseQuery(const QString& name) {
    CFMutableDictionaryRef query = CFDictionaryCreateMutable(kCFAllocatorDefault, 0, &kCFTypeDictionaryKeyCallBacks,
                                                             &kCFTypeDictionaryValueCallBacks);
    CFStringRef service = cfString(QStringLiteral(ZALOS_APP_ID));
    CFStringRef account = cfString(name);
    CFDictionarySetValue(query, kSecClass, kSecClassGenericPassword);
    CFDictionarySetValue(query, kSecAttrService, service);
    CFDictionarySetValue(query, kSecAttrAccount, account);
    CFRelease(service);
    CFRelease(account);
    return query;
}

}

QMap<QString, QString> attributes(const QString& name) {
    return {{QStringLiteral("application"), QStringLiteral(ZALOS_APP_SLUG)}, {QStringLiteral("purpose"), name}};
}

Status load(const QString& name, int size, QByteArray* secret) {
    CFMutableDictionaryRef query = baseQuery(name);
    CFDictionarySetValue(query, kSecReturnData, kCFBooleanTrue);
    CFDictionarySetValue(query, kSecMatchLimit, kSecMatchLimitOne);

    CFTypeRef result = nullptr;
    const OSStatus status = SecItemCopyMatching(query, &result);
    CFRelease(query);

    if (status == errSecItemNotFound) return Status::Missing;
    if (status != errSecSuccess || !result || CFGetTypeID(result) != CFDataGetTypeID()) {
        if (result) CFRelease(result);
        return Status::Unavailable;
    }

    const auto data = static_cast<CFDataRef>(result);
    const QByteArray value(reinterpret_cast<const char*>(CFDataGetBytePtr(data)), qsizetype(CFDataGetLength(data)));
    CFRelease(result);

    if (value.size() != size) return Status::Unavailable;
    *secret = value;
    return Status::Ok;
}

Status store(const QString& name, const QString& label, const QByteArray& secret, bool replace) {
    CFMutableDictionaryRef query = baseQuery(name);
    CFDataRef data = CFDataCreate(kCFAllocatorDefault, reinterpret_cast<const UInt8*>(secret.constData()), secret.size());
    CFStringRef cfLabel = cfString(label.isEmpty() ? name : label);

    CFDictionarySetValue(query, kSecValueData, data);
    CFDictionarySetValue(query, kSecAttrLabel, cfLabel);
    CFDictionarySetValue(query, kSecAttrAccessible, kSecAttrAccessibleAfterFirstUnlock);

    OSStatus status = SecItemAdd(query, nullptr);
    if (status == errSecDuplicateItem && replace) {
        CFMutableDictionaryRef match = baseQuery(name);
        CFMutableDictionaryRef update = CFDictionaryCreateMutable(kCFAllocatorDefault, 0, &kCFTypeDictionaryKeyCallBacks,
                                                                  &kCFTypeDictionaryValueCallBacks);
        CFDictionarySetValue(update, kSecValueData, data);
        CFDictionarySetValue(update, kSecAttrLabel, cfLabel);
        status = SecItemUpdate(match, update);
        CFRelease(update);
        CFRelease(match);
    }

    CFRelease(cfLabel);
    CFRelease(data);
    CFRelease(query);
    return status == errSecSuccess ? Status::Ok : Status::Unavailable;
}

Status remove(const QString& name) {
    CFMutableDictionaryRef query = baseQuery(name);
    const OSStatus status = SecItemDelete(query);
    CFRelease(query);
    if (status == errSecItemNotFound) return Status::Missing;
    return status == errSecSuccess ? Status::Ok : Status::Unavailable;
}

}
