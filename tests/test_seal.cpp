#include <QTest>
#ifdef __linux__
#include <QDBusArgument>
#include <QDBusConnection>
#include <QDBusConnectionInterface>
#include <QDBusMessage>
#include <QDBusMetaType>
#include <QDBusObjectPath>
#include <QDBusVariant>
#include <QDBusVirtualObject>
#endif
#include <QDir>
#include <QFile>
#include <QStandardPaths>
#include <QMutex>
#include <QTemporaryDir>
#include <QThread>
#include <QtEndian>

#include <sodium.h>
#include <zstd.h>

#include "test_permissions.h"

#include "core/backup/seal.h"
#include "core/network/session_vault.h"
#include "core/network/zalo_crypto.h"

using namespace Zalos::Core::Backup;
namespace SecretStore = Zalos::Core::Network::SecretStore;
namespace SessionVault = Zalos::Core::Network::SessionVault;

#ifdef __linux__
struct FakeSecret {
    QDBusObjectPath session;
    QByteArray parameters;
    QByteArray value;
    QString contentType;
};
Q_DECLARE_METATYPE(FakeSecret)

QDBusArgument& operator<<(QDBusArgument& arg, const FakeSecret& secret) {
    arg.beginStructure();
    arg << secret.session << secret.parameters << secret.value << secret.contentType;
    arg.endStructure();
    return arg;
}

const QDBusArgument& operator>>(const QDBusArgument& arg, FakeSecret& secret) {
    arg.beginStructure();
    arg >> secret.session >> secret.parameters >> secret.value >> secret.contentType;
    arg.endStructure();
    return arg;
}
#endif

namespace {

constexpr int kHeader = 31;
constexpr int kChunk = 64 * 1024;
constexpr int kSealedChunk = kChunk + crypto_secretstream_xchacha20poly1305_ABYTES;
constexpr PassphraseCost kCheap{1, 8192};

const QString kName = QStringLiteral("d/machine-a/0123456789abcdef");
#ifdef __linux__
const QString kServiceName = QStringLiteral("org.freedesktop.secrets");
const QString kServicePath = QStringLiteral("/org/freedesktop/secrets");

struct Item {
    QString path;
    QMap<QString, QString> attributes;
    QString label;
    QByteArray secret;
};

class FakeKeyring : public QDBusVirtualObject {
public:
    QString introspect(const QString&) const override { return {}; }

    bool handleMessage(const QDBusMessage& message, const QDBusConnection& connection) override {
        QMutexLocker lock(&m_mutex);
        const QString member = message.member();
        const auto root = QDBusObjectPath(QStringLiteral("/"));
        QVariantList reply;
        if (member == QLatin1String("OpenSession")) {
            reply << QVariant::fromValue(QDBusVariant(QString()))
                  << QVariant::fromValue(QDBusObjectPath(kServicePath + QStringLiteral("/session/1")));
        } else if (member == QLatin1String("SearchItems")) {
            const auto wanted = qdbus_cast<QMap<QString, QString>>(message.arguments().at(0));
            QList<QDBusObjectPath> found;
            for (const Item& item : std::as_const(m_items))
                if (item.attributes == wanted) found << QDBusObjectPath(item.path);
            reply << QVariant::fromValue(m_locked ? QList<QDBusObjectPath>() : found)
                  << QVariant::fromValue(m_locked ? found : QList<QDBusObjectPath>());
        } else if (member == QLatin1String("ReadAlias")) {
            reply << QVariant::fromValue(QDBusObjectPath(kServicePath + QStringLiteral("/collection/test")));
        } else if (member == QLatin1String("CreateItem")) {
            const auto properties = qdbus_cast<QVariantMap>(message.arguments().at(0));
            Item item;
            item.label = properties.value(QStringLiteral("org.freedesktop.Secret.Item.Label")).toString();
            item.attributes = qdbus_cast<QMap<QString, QString>>(
                properties.value(QStringLiteral("org.freedesktop.Secret.Item.Attributes")));
            item.secret = qdbus_cast<FakeSecret>(message.arguments().at(1)).value;
            item.path = QStringLiteral("%1/collection/test/%2").arg(kServicePath).arg(++m_serial);
            if (message.arguments().at(2).toBool())
                m_items.removeIf([&](const Item& old) { return old.attributes == item.attributes; });
            m_items << item;
            reply << QVariant::fromValue(QDBusObjectPath(item.path)) << QVariant::fromValue(root);
        } else if (member == QLatin1String("GetSecret")) {
            for (const Item& item : std::as_const(m_items))
                if (item.path == message.path())
                    reply << QVariant::fromValue(FakeSecret{root, {}, item.secret, QStringLiteral("x")});
        } else if (member == QLatin1String("Delete")) {
            m_items.removeIf([&](const Item& old) { return old.path == message.path(); });
            reply << QVariant::fromValue(root);
        }
        connection.send(message.createReply(reply));
        return true;
    }

    QList<Item> items() {
        QMutexLocker lock(&m_mutex);
        return m_items;
    }

    void setLocked(bool locked) {
        QMutexLocker lock(&m_mutex);
        m_locked = locked;
    }

private:
    QMutex m_mutex;
    QList<Item> m_items;
    int m_serial{0};
    bool m_locked{false};
};

#endif

QByteArray readAll(const QString& path) {
    QFile file(path);
    return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray();
}

bool writeAll(const QString& path, const QByteArray& data) {
    QFile file(path);
    return file.open(QIODevice::WriteOnly) && file.write(data) == data.size();
}

QByteArray noise(int size) {
    QByteArray data(size, Qt::Uninitialized);
    randombytes_buf(data.data(), static_cast<size_t>(size));
    return data;
}

const unsigned char* u(const QByteArray& data) {
    return reinterpret_cast<const unsigned char*>(data.constData());
}

unsigned char* u(QByteArray& data) {
    return reinterpret_cast<unsigned char*>(data.data());
}

QByteArray keyBytes(const SecretKey& key) {
    return QByteArray(reinterpret_cast<const char*>(key.data()), SecretKey::kSize);
}

QByteArray subkey(const SecretKey& master, const char* context) {
    QByteArray key(32, Qt::Uninitialized);
    crypto_kdf_derive_from_key(u(key), 32, 1, context, master.data());
    return key;
}

QByteArray additionalData(ObjectKind kind, const QString& name) {
    return QByteArray("TNSEAL\x01", 7) + static_cast<char>(kind) + name.toUtf8();
}

QByteArray sealByHand(const QByteArray& key, const QByteArray& ad, const QByteArray& payload, unsigned char tag) {
    crypto_secretstream_xchacha20poly1305_state state;
    QByteArray header(crypto_secretstream_xchacha20poly1305_HEADERBYTES, Qt::Uninitialized);
    crypto_secretstream_xchacha20poly1305_init_push(&state, u(header), u(key));
    QByteArray sealed(payload.size() + crypto_secretstream_xchacha20poly1305_ABYTES, Qt::Uninitialized);
    crypto_secretstream_xchacha20poly1305_push(&state, u(sealed), nullptr, u(payload), payload.size(), u(ad),
                                               ad.size(), tag);
    return QByteArray("TNSEAL\x01", 7) + header + sealed;
}

QByteArray compressed(const QByteArray& data) {
    QByteArray out(static_cast<int>(ZSTD_compressBound(data.size())), Qt::Uninitialized);
    out.resize(static_cast<int>(ZSTD_compress(out.data(), out.size(), data.constData(), data.size(), 3)));
    return out;
}

QByteArray flipped(QByteArray data, qsizetype at) {
    data[at] = static_cast<char>(data[at] ^ 0x01);
    return data;
}

QByteArray rechecked(QByteArray object) {
    object.chop(32);
    QByteArray hash(32, Qt::Uninitialized);
    crypto_generichash(u(hash), 32, u(object), object.size(), nullptr, 0);
    return object + hash;
}

}

class TestSeal : public QObject {
    Q_OBJECT

    QTemporaryDir m_dir;
    SecretKey m_master;
#ifdef __linux__
    QThread m_keyringThread;
    FakeKeyring* m_keyring{nullptr};
#endif

    QString path(const char* name) const { return m_dir.filePath(QString::fromLatin1(name)); }

    QByteArray seal(const QByteArray& plain, ObjectKind kind, const QString& name = kName) {
        if (!writeAll(path("in"), plain)) return {};
        if (sealFile(m_master, kind, name, path("in"), path("sealed")) != SealResult::Ok) return {};
        return readAll(path("sealed"));
    }

    SealResult open(const QByteArray& sealed, ObjectKind kind, const QString& name = kName,
                    qint64 cap = kMaxPlainSize) {
        QFile::remove(path("out"));
        if (!writeAll(path("cipher"), sealed)) return SealResult::Failed;
        return openFile(m_master, kind, name, path("cipher"), path("out"), cap);
    }

    bool rejected(const QByteArray& sealed, ObjectKind kind, SealResult expected = SealResult::Corrupted) {
        return open(sealed, kind) == expected && !QFile::exists(path("out"));
    }

private slots:
    void initTestCase() {
        QVERIFY(sodium_init() >= 0);
        QVERIFY(m_dir.isValid());
        m_master = SecretKey::generate();
        QVERIFY(m_master);
    }

#ifdef __linux__
    void cleanupTestCase() {
        if (!m_keyring) return;
        QDBusConnection::disconnectFromBus(QStringLiteral("fake-keyring"));
        m_keyringThread.quit();
        m_keyringThread.wait();
        delete m_keyring;
    }
#endif

    void roundTrip_data() {
        QTest::addColumn<int>("size");
        for (const int size : {0, 1, kChunk - 1, kChunk, kChunk + 1, 3 * 1024 * 1024 + 123})
            QTest::addRow("%d", size) << size;
    }

    void roundTrip() {
        QFETCH(int, size);
        const QByteArray plain = noise(size);
        for (const ObjectKind kind : {ObjectKind::Segment, ObjectKind::Media, ObjectKind::Manifest}) {
            const QByteArray sealed = seal(plain, kind);
            QVERIFY(!sealed.isEmpty());
            QCOMPARE(open(sealed, kind), SealResult::Ok);
            QCOMPARE(readAll(path("out")), plain);
            if (kind == ObjectKind::Media) {
                const int chunks = size == 0 ? 1 : (size + kChunk - 1) / kChunk;
                QCOMPARE(sealed.size(), kHeader + size + chunks * int(crypto_secretstream_xchacha20poly1305_ABYTES));
            }
        }
        QCOMPARE(QFile::permissions(path("out")) & (QFileDevice::ReadGroup | QFileDevice::ReadOther),
                 TestSupport::kReadableByOthers);
    }

    void compressesSegmentsOnly() {
        const QByteArray plain(1024 * 1024, 'a');
        QVERIFY(seal(plain, ObjectKind::Segment).size() < 4096);
        QVERIFY(seal(plain, ObjectKind::Media).size() > plain.size());
    }

    void modifiedByte() {
        const QByteArray sealed = seal(noise(2 * kChunk + 100), ObjectKind::Media);
        QVERIFY(!sealed.isEmpty());
        for (const int at : {0, 5, 7, 18, kHeader - 1, kHeader, kHeader + 1, kHeader + 100, kHeader + kSealedChunk - 1,
                             kHeader + kSealedChunk, kHeader + kSealedChunk + 500, kHeader + 2 * kSealedChunk - 1,
                             kHeader + 2 * kSealedChunk, int(sealed.size()) - 17, int(sealed.size()) - 1})
            QVERIFY2(rejected(flipped(sealed, at), ObjectKind::Media), qPrintable(QString::number(at)));
        QVERIFY(rejected(flipped(sealed, 6), ObjectKind::Media, SealResult::Unsupported));

        const QByteArray segment = seal(noise(1000), ObjectKind::Segment);
        for (int at = 7; at < segment.size(); at += 13)
            QVERIFY2(rejected(flipped(segment, at), ObjectKind::Segment), qPrintable(QString::number(at)));
    }

    void truncated() {
        const QByteArray sealed = seal(noise(2 * kChunk + 100), ObjectKind::Media);
        for (const int size : {0, 1, 6, 7, kHeader - 1, kHeader, kHeader + 16, kHeader + 17, kHeader + kSealedChunk - 1,
                               kHeader + kSealedChunk, kHeader + kSealedChunk + 1, kHeader + 2 * kSealedChunk,
                               kHeader + 2 * kSealedChunk + 50, int(sealed.size()) - 1})
            QVERIFY2(rejected(sealed.left(size), ObjectKind::Media), qPrintable(QString::number(size)));
    }

    void extendedOrReordered() {
        const QByteArray sealed = seal(noise(2 * kChunk + 100), ObjectKind::Media);
        const QByteArray header = sealed.left(kHeader);
        const QByteArray first = sealed.mid(kHeader, kSealedChunk);
        const QByteArray second = sealed.mid(kHeader + kSealedChunk, kSealedChunk);
        const QByteArray last = sealed.mid(kHeader + 2 * kSealedChunk);
        QVERIFY(rejected(sealed + 'x', ObjectKind::Media));
        QVERIFY(rejected(sealed + last, ObjectKind::Media));
        QVERIFY(rejected(header + second + first + last, ObjectKind::Media));
        QVERIFY(rejected(header + first + last, ObjectKind::Media));
        QVERIFY(rejected(header + first + first + second + last, ObjectKind::Media));

        const QByteArray full = seal(noise(kChunk), ObjectKind::Media);
        QVERIFY(rejected(full + 'x', ObjectKind::Media));
    }

    void wrongNameKindOrKey() {
        const QByteArray one = seal(noise(100), ObjectKind::Segment, kName);
        const QByteArray two = seal(noise(100), ObjectKind::Segment, QStringLiteral("d/machine-b/other"));
        QCOMPARE(open(two, ObjectKind::Segment, kName), SealResult::Corrupted);
        QCOMPARE(open(one, ObjectKind::Segment, QStringLiteral("d/machine-b/0123456789abcdef")),
                 SealResult::Corrupted);
        QCOMPARE(open(one, ObjectKind::Manifest), SealResult::Corrupted);
        QCOMPARE(open(one, ObjectKind::Media), SealResult::Corrupted);
        SecretKey other = SecretKey::generate();
        std::swap(m_master, other);
        const SealResult foreign = open(one, ObjectKind::Segment);
        std::swap(m_master, other);
        QCOMPARE(foreign, SealResult::Corrupted);
        QCOMPARE(open(one, ObjectKind::Segment), SealResult::Ok);
    }

    void failureKeepsExistingDestination() {
        const QByteArray sealed = seal(noise(2 * kChunk), ObjectKind::Media);
        QVERIFY(writeAll(path("cipher"), sealed.left(sealed.size() - 1)));
        QVERIFY(writeAll(path("out"), "previous"));
        QCOMPARE(openFile(m_master, ObjectKind::Media, kName, path("cipher"), path("out")), SealResult::Corrupted);
        QCOMPARE(readAll(path("out")), QByteArray("previous"));
        QCOMPARE(sealFile(m_master, ObjectKind::Media, kName, path("missing"), path("out")), SealResult::ReadFailed);
        QCOMPARE(readAll(path("out")), QByteArray("previous"));
        QCOMPARE(QDir(m_dir.path()).entryList({QStringLiteral("out*")}, QDir::Files).size(), 1);
    }

    void plainSizeIsCapped() {
        const QByteArray bomb = seal(QByteArray(4 * 1024 * 1024, '\0'), ObjectKind::Segment);
        QVERIFY(bomb.size() < 4096);
        QCOMPARE(open(bomb, ObjectKind::Segment, kName, 1024 * 1024), SealResult::TooLarge);
        QVERIFY(!QFile::exists(path("out")));
        QCOMPARE(open(bomb, ObjectKind::Segment, kName, 4 * 1024 * 1024), SealResult::Ok);
        const QByteArray media = seal(noise(100), ObjectKind::Media);
        QCOMPARE(open(media, ObjectKind::Media, kName, 99), SealResult::TooLarge);
        QFile huge(path("huge"));
        QVERIFY(huge.open(QIODevice::WriteOnly) && huge.resize(kMaxPlainSize + 1));
        huge.close();
        QCOMPARE(sealFile(m_master, ObjectKind::Media, kName, huge.fileName(), path("sealed")), SealResult::TooLarge);
        QVERIFY(huge.remove());
    }

    void matchesIndependentLibsodium() {
        const QByteArray plain = noise(500);
        const QByteArray sealed = seal(plain, ObjectKind::Media);
        const QByteArray key = subkey(m_master, "TNfile01");
        const QByteArray ad = additionalData(ObjectKind::Media, kName);
        QCOMPARE(sealed.left(7), QByteArray("TNSEAL\x01", 7));
        crypto_secretstream_xchacha20poly1305_state state;
        QCOMPARE(crypto_secretstream_xchacha20poly1305_init_pull(&state, u(sealed) + 7, u(key)), 0);
        QByteArray opened(plain.size(), Qt::Uninitialized);
        unsigned char tag = 0;
        QCOMPARE(crypto_secretstream_xchacha20poly1305_pull(&state, u(opened), nullptr, &tag, u(sealed) + kHeader,
                                                            sealed.size() - kHeader, u(ad), ad.size()),
                 0);
        QCOMPARE(tag, static_cast<unsigned char>(crypto_secretstream_xchacha20poly1305_TAG_FINAL));
        QCOMPARE(opened, plain);

        const QByteArray manifest = sealByHand(subkey(m_master, "TNmani01"),
                                               additionalData(ObjectKind::Manifest, kName), compressed(plain),
                                               crypto_secretstream_xchacha20poly1305_TAG_FINAL);
        QCOMPARE(open(manifest, ObjectKind::Manifest), SealResult::Ok);
        QCOMPARE(readAll(path("out")), plain);
    }

    void authenticButMalformedSegment() {
        const QByteArray key = subkey(m_master, "TNfile01");
        const QByteArray ad = additionalData(ObjectKind::Segment, kName);
        const QByteArray frame = compressed(noise(500));
        const auto last = crypto_secretstream_xchacha20poly1305_TAG_FINAL;
        QVERIFY(rejected(sealByHand(key, ad, frame + frame, last), ObjectKind::Segment));
        QVERIFY(rejected(sealByHand(key, ad, frame + 'x', last), ObjectKind::Segment));
        QVERIFY(rejected(sealByHand(key, ad, frame.chopped(1), last), ObjectKind::Segment));
        QVERIFY(rejected(sealByHand(key, ad, QByteArray("not compressed"), last), ObjectKind::Segment));
        QVERIFY(rejected(sealByHand(key, ad, QByteArray(), last), ObjectKind::Segment));
        QVERIFY(rejected(sealByHand(key, ad, frame, 0), ObjectKind::Segment));
        QVERIFY(rejected(sealByHand(key, ad, frame, crypto_secretstream_xchacha20poly1305_TAG_PUSH),
                         ObjectKind::Segment));
    }

    void objectNames() {
        const QString random = randomObjectName();
        QCOMPARE(random.size(), 32);
        QVERIFY(random != randomObjectName());

        const QByteArray key = subkey(m_master, "TNname01");
        const QByteArray urlHash("5d41402abc4b2a76b9719d911017c592");
        QByteArray hash(32, Qt::Uninitialized);
        crypto_generichash(u(hash), 32, u(urlHash), urlHash.size(), u(key), 32);
        const QString hex = QString::fromLatin1(hash.toHex());
        const QString name = mediaObjectName(m_master, QString::fromLatin1(urlHash));
        QCOMPARE(name, QStringLiteral("b/%1/%2").arg(hex.left(2), hex));
        QVERIFY(!name.contains(QString::fromLatin1(urlHash)));
        QVERIFY(name != mediaObjectName(SecretKey::generate(), QString::fromLatin1(urlHash)));
    }

    void keyObject() {
        const SecretKey recovery = SecretKey::generate();
        const QString decomposed = QString::fromUtf8("ma\xcc\xa3\x74 kha\xcc\x89u");
        const QString composed = decomposed.normalized(QString::NormalizationForm_C);
        QVERIFY(decomposed != composed);
        QByteArray object;
        QCOMPARE(createKeyObject(m_master, decomposed, recovery, &object, kCheap), SealResult::Ok);
        QCOMPARE(object.size(), 238);
        QVERIFY(!object.contains(keyBytes(m_master)));
        QVERIFY(!object.contains(keyBytes(recovery)));

        SecretKey opened;
        QCOMPARE(unlockWithPassphrase(object, composed, &opened), SealResult::Ok);
        QCOMPARE(keyBytes(opened), keyBytes(m_master));
        SecretKey recovered;
        QCOMPARE(unlockWithRecoveryKey(object, recovery, &recovered), SealResult::Ok);
        QCOMPARE(keyBytes(recovered), keyBytes(m_master));

        SecretKey none;
        QCOMPARE(unlockWithPassphrase(object, QStringLiteral("wrong"), &none), SealResult::WrongKey);
        QCOMPARE(unlockWithRecoveryKey(object, SecretKey::generate(), &none), SealResult::WrongKey);
        QVERIFY(!none);

        const QByteArray composedUtf8 = composed.toUtf8();
        QByteArray derived(32, Qt::Uninitialized);
        QCOMPARE(crypto_pwhash(u(derived), 32, composedUtf8.constData(), composedUtf8.size(), u(object) + 14, 1, 8192,
                               crypto_pwhash_ALG_ARGON2ID13),
                 0);
        const QByteArray ad = object.left(30);
        QByteArray unwrapped(32, Qt::Uninitialized);
        QCOMPARE(crypto_aead_xchacha20poly1305_ietf_decrypt(u(unwrapped), nullptr, nullptr, u(object) + 54, 48, u(ad),
                                                            ad.size(), u(object) + 30, u(derived)),
                 0);
        QCOMPARE(unwrapped, keyBytes(m_master));
    }

    void damagedKeyObject() {
        const SecretKey recovery = SecretKey::generate();
        const QString passphrase = QStringLiteral("synthetic passphrase");
        QByteArray object;
        QCOMPARE(createKeyObject(m_master, passphrase, recovery, &object, kCheap), SealResult::Ok);
        SecretKey none;
        for (int at = 0; at < object.size(); ++at)
            QCOMPARE(unlockWithPassphrase(flipped(object, at), passphrase, &none), SealResult::Corrupted);
        for (const int size : {0, 5, 37, 102, int(object.size()) - 1})
            QCOMPARE(unlockWithPassphrase(object.left(size), passphrase, &none), SealResult::Corrupted);
        QCOMPARE(unlockWithPassphrase(object + 'x', passphrase, &none), SealResult::Corrupted);
        QCOMPARE(unlockWithPassphrase(rechecked(flipped(object, 5)), passphrase, &none), SealResult::Unsupported);
        QCOMPARE(unlockWithRecoveryKey(rechecked(flipped(object, 5)), recovery, &none), SealResult::Unsupported);

        for (const int at : {14, 30, 54, 101})
            QCOMPARE(unlockWithPassphrase(rechecked(flipped(object, at)), passphrase, &none), SealResult::WrongKey);
        for (const int at : {102, 126, 173})
            QCOMPARE(unlockWithPassphrase(rechecked(flipped(object, at)), passphrase, &none), SealResult::Corrupted);
        QCOMPARE(unlockWithPassphrase(rechecked(flipped(object, 174)), passphrase, &none), SealResult::Corrupted);

        const auto withCost = [&](quint32 ops, quint32 mem) {
            QByteArray changed = object;
            qToLittleEndian<quint32>(ops, changed.data() + 6);
            qToLittleEndian<quint32>(mem, changed.data() + 10);
            return rechecked(changed);
        };
        for (const QByteArray& absurd : {withCost(0, 8192), withCost(17, 8192), withCost(0xffffffffu, 8192),
                                         withCost(1, 8191), withCost(1, 1024u * 1024u * 1024u + 1),
                                         withCost(1, 0xffffffffu)})
            QCOMPARE(unlockWithPassphrase(absurd, passphrase, &none), SealResult::Corrupted);
        QCOMPARE(unlockWithPassphrase(withCost(2, 8192), passphrase, &none), SealResult::WrongKey);
        QVERIFY(!none);
    }

    void passphraseChangeKeepsMasterKey() {
        const SecretKey recovery = SecretKey::generate();
        QByteArray object;
        QCOMPARE(createKeyObject(m_master, QStringLiteral("first"), recovery, &object, kCheap), SealResult::Ok);
        QByteArray changed;
        QCOMPARE(changePassphrase(object, SecretKey::generate(), QStringLiteral("second"), &changed, kCheap),
                 SealResult::WrongKey);
        QVERIFY(changed.isEmpty());
        QCOMPARE(changePassphrase(object, m_master, QStringLiteral("second"), &changed, kCheap), SealResult::Ok);
        SecretKey opened;
        QCOMPARE(unlockWithPassphrase(changed, QStringLiteral("first"), &opened), SealResult::WrongKey);
        QCOMPARE(unlockWithPassphrase(changed, QStringLiteral("second"), &opened), SealResult::Ok);
        QCOMPARE(keyBytes(opened), keyBytes(m_master));
        QCOMPARE(unlockWithRecoveryKey(changed, recovery, &opened), SealResult::Ok);
        QCOMPARE(keyBytes(opened), keyBytes(m_master));

        QCOMPARE(createKeyObject(m_master, QString(), recovery, &changed, kCheap), SealResult::InvalidInput);
        QCOMPARE(changePassphrase(object, m_master, QString(), &changed, kCheap), SealResult::InvalidInput);
        QCOMPARE(createKeyObject(m_master, QStringLiteral("x"), recovery, &changed, PassphraseCost{0, 8192}),
                 SealResult::InvalidInput);
    }

    void recoveryKeyText() {
        const SecretKey recovery = SecretKey::generate();
        const QString text = formatRecoveryKey(recovery);
        QCOMPARE(text.size(), 56 + 13);
        QCOMPARE(text.split(QLatin1Char('-')).size(), 14);

        SecretKey parsed;
        QString typed = text.toLower().replace(QLatin1Char('-'), QLatin1Char(' '));
        typed.replace(QLatin1Char('0'), QLatin1Char('o')).replace(QLatin1Char('1'), QLatin1Char('l'));
        QCOMPARE(parseRecoveryKey(typed, &parsed), SealResult::Ok);
        QCOMPARE(keyBytes(parsed), keyBytes(recovery));

        SecretKey none;
        for (int at = 0; at < text.size(); ++at) {
            if (text.at(at) == QLatin1Char('-')) continue;
            QString typo = text;
            typo[at] = text.at(at) == QLatin1Char('7') ? QLatin1Char('8') : QLatin1Char('7');
            QCOMPARE(parseRecoveryKey(typo, &none), SealResult::InvalidInput);
        }
        QCOMPARE(parseRecoveryKey(text.chopped(1), &none), SealResult::InvalidInput);
        QCOMPARE(parseRecoveryKey(text + QLatin1Char('0'), &none), SealResult::InvalidInput);
        QCOMPARE(parseRecoveryKey(QStringLiteral("u") + text.mid(1), &none), SealResult::InvalidInput);
        QCOMPARE(parseRecoveryKey(QString::fromUtf8("\xc4\x91") + text.mid(1), &none), SealResult::InvalidInput);
        QCOMPARE(parseRecoveryKey(QString(), &none), SealResult::InvalidInput);
        QVERIFY(!none);
    }

#ifdef Q_OS_LINUX
    void noKeyring() {
        if (QDBusConnection::sessionBus().interface()->isServiceRegistered(kServiceName).value())
            QSKIP("a real keyring is running; run this through ctest");
        const QString account = QStringLiteral("account-a");
        SecretKey none;
        QCOMPARE(saveDeviceKey(account, m_master), SecretStore::Status::Unavailable);
        QCOMPARE(loadDeviceKey(account, &none), SecretStore::Status::Unavailable);
        QCOMPARE(removeDeviceKey(account), SecretStore::Status::Unavailable);
        QVERIFY(!none);
        QVERIFY(SessionVault::writeFile(path("session"), "plain session"));
        QCOMPARE(readAll(path("session")), QByteArray("plain session"));
    }

    void keyringKeepsSessionFormat() {
        if (QDBusConnection::sessionBus().interface()->isServiceRegistered(kServiceName).value())
            QSKIP("a real keyring is running; run this through ctest");
        qDBusRegisterMetaType<FakeSecret>();
        qDBusRegisterMetaType<QMap<QString, QString>>();
        m_keyring = new FakeKeyring;
        m_keyring->moveToThread(&m_keyringThread);
        m_keyringThread.start();
        QDBusConnection bus = QDBusConnection::connectToBus(QDBusConnection::SessionBus,
                                                            QStringLiteral("fake-keyring"));
        QVERIFY(bus.registerVirtualObject(kServicePath, m_keyring, QDBusConnection::SubPath));
        QVERIFY(bus.registerService(kServiceName));

        QVERIFY(SessionVault::writeFile(path("session"), "sealed session"));
        const QList<Item> items = m_keyring->items();
        QCOMPARE(items.size(), 1);
        QCOMPARE(items[0].attributes, (QMap<QString, QString>{{QStringLiteral("application"), QStringLiteral("nola")},
                                                              {QStringLiteral("purpose"), QStringLiteral("session-key")}}));
        QCOMPARE(items[0].label, QString::fromUtf8("Nola session key"));
        const QByteArray raw = readAll(path("session"));
        QVERIFY(raw.startsWith("ZLSESS01"));
        bool decrypted = false;
        QCOMPARE(Zalos::Core::Network::ZaloCrypto::aesGcmDecrypt(items[0].secret, raw.mid(8, 12), "ZLSESS01",
                                                                 raw.mid(20), &decrypted),
                 QByteArray("sealed session"));
        QVERIFY(decrypted);
        bool ok = false;
        QCOMPARE(SessionVault::readFile(path("session"), &ok), QByteArray("sealed session"));
        QVERIFY(ok);
    }

    void deviceKey() {
        if (!m_keyring) QSKIP("needs the private keyring from the previous test");
        const QString account = QStringLiteral("account-a");
        const qsizetype others = m_keyring->items().size();
        SecretKey loaded;
        QCOMPARE(loadDeviceKey(account, &loaded), SecretStore::Status::Missing);
        QCOMPARE(removeDeviceKey(account), SecretStore::Status::Missing);
        QCOMPARE(saveDeviceKey(account, SecretKey::generate()), SecretStore::Status::Ok);
        QCOMPARE(saveDeviceKey(account, m_master), SecretStore::Status::Ok);
        QCOMPARE(m_keyring->items().size(), others + 1);
        QCOMPARE(loadDeviceKey(account, &loaded), SecretStore::Status::Ok);
        QCOMPARE(keyBytes(loaded), keyBytes(m_master));
        QCOMPARE(loadDeviceKey(QStringLiteral("account-b"), &loaded), SecretStore::Status::Missing);

        m_keyring->setLocked(true);
        QCOMPARE(loadDeviceKey(account, &loaded), SecretStore::Status::Unavailable);
        QCOMPARE(removeDeviceKey(account), SecretStore::Status::Unavailable);
        m_keyring->setLocked(false);

        QCOMPARE(removeDeviceKey(account), SecretStore::Status::Ok);
        QCOMPARE(loadDeviceKey(account, &loaded), SecretStore::Status::Missing);
        QCOMPARE(m_keyring->items().size(), others);
    }
#endif

#ifdef Q_OS_WIN
    void protectedDeviceKeyAndSession() {
        const QString account = QStringLiteral("account-a");
        SecretKey loaded;
        QCOMPARE(loadDeviceKey(account, &loaded), SecretStore::Status::Missing);
        QCOMPARE(removeDeviceKey(account), SecretStore::Status::Missing);
        QCOMPARE(saveDeviceKey(account, SecretKey::generate()), SecretStore::Status::Ok);
        QCOMPARE(saveDeviceKey(account, m_master), SecretStore::Status::Ok);
        QCOMPARE(loadDeviceKey(account, &loaded), SecretStore::Status::Ok);
        QCOMPARE(keyBytes(loaded), keyBytes(m_master));
        QCOMPARE(loadDeviceKey(QStringLiteral("account-b"), &loaded), SecretStore::Status::Missing);

        const QDir store(QStandardPaths::writableLocation(QStandardPaths::AppDataLocation) + QStringLiteral("/secrets"));
        const QStringList files = store.entryList(QDir::Files);
        QCOMPARE(files.size(), 1);
        QByteArray blob = readAll(store.filePath(files.first()));
        QVERIFY(!blob.contains(keyBytes(m_master)));
        QVERIFY(writeAll(store.filePath(files.first()), flipped(blob, blob.size() - 1)));
        QCOMPARE(loadDeviceKey(account, &loaded), SecretStore::Status::Unavailable);

        QCOMPARE(removeDeviceKey(account), SecretStore::Status::Ok);
        QCOMPARE(loadDeviceKey(account, &loaded), SecretStore::Status::Missing);

        QVERIFY(SessionVault::writeFile(path("session"), "sealed session"));
        const QByteArray raw = readAll(path("session"));
        QVERIFY(raw.startsWith("ZLSESS01"));
        QVERIFY(!raw.contains("sealed session"));
        bool ok = false;
        QCOMPARE(SessionVault::readFile(path("session"), &ok), QByteArray("sealed session"));
        QVERIFY(ok);
    }
#endif
};

QTEST_GUILESS_MAIN(TestSeal)
#include "test_seal.moc"
