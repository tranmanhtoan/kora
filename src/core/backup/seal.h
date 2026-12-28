#pragma once

#include "secret_store.h"

#include <QByteArray>
#include <QString>

#include <memory>

namespace Zalos::Core::Backup {

enum class SealResult { Ok, ReadFailed, WriteFailed, Corrupted, Unsupported, WrongKey, TooLarge, InvalidInput, Failed };

enum class ObjectKind : quint8 { Segment = 1, Media = 2, Manifest = 3 };

class SecretKey {
public:
    static constexpr int kSize = 32;

    static SecretKey allocate();
    static SecretKey generate();

    explicit operator bool() const { return m_bytes != nullptr; }
    unsigned char* data() { return m_bytes.get(); }
    const unsigned char* data() const { return m_bytes.get(); }

private:
    struct Free {
        void operator()(unsigned char* bytes) const;
    };
    std::unique_ptr<unsigned char, Free> m_bytes;
};

struct PassphraseCost {
    quint32 opsLimit{3};
    quint32 memLimit{256u * 1024u * 1024u};
};

inline constexpr qint64 kMaxPlainSize = qint64(1) << 30;

SealResult sealFile(const SecretKey& master, ObjectKind kind, const QString& name, const QString& sourcePath,
                    const QString& destPath);
SealResult openFile(const SecretKey& master, ObjectKind kind, const QString& name, const QString& sourcePath,
                    const QString& destPath, qint64 maxPlainSize = kMaxPlainSize);

QString randomObjectName();
QString mediaObjectName(const SecretKey& master, const QString& urlHash);

SealResult createKeyObject(const SecretKey& master, const QString& passphrase, const SecretKey& recovery,
                           QByteArray* object, PassphraseCost cost = {});
SealResult unlockWithPassphrase(const QByteArray& object, const QString& passphrase, SecretKey* master);
SealResult unlockWithRecoveryKey(const QByteArray& object, const SecretKey& recovery, SecretKey* master);
SealResult checkKeyMaster(const QByteArray& object, const SecretKey& master);
SealResult changePassphrase(const QByteArray& object, const SecretKey& master, const QString& passphrase,
                            QByteArray* changed, PassphraseCost cost = {});

QString formatRecoveryKey(const SecretKey& recovery);
SealResult parseRecoveryKey(const QString& text, SecretKey* recovery);

Network::SecretStore::Status saveDeviceKey(const QString& account, const SecretKey& master);
Network::SecretStore::Status loadDeviceKey(const QString& account, SecretKey* master);
Network::SecretStore::Status removeDeviceKey(const QString& account);

}
