#include "seal.h"
#include "app_identity.h"

#include <QFile>
#include <QFileDevice>
#include <QSaveFile>
#include <QtEndian>

#include <sodium.h>
#include <zstd.h>

#include <cstring>

namespace Zalos::Core::Backup {

namespace {

namespace SecretStore = Network::SecretStore;

constexpr int kChunkSize = 64 * 1024;
constexpr int kSealedChunkSize = kChunkSize + crypto_secretstream_xchacha20poly1305_ABYTES;
constexpr int kStreamHeaderSize = crypto_secretstream_xchacha20poly1305_HEADERBYTES;
constexpr int kZstdLevel = 3;
constexpr int kZstdWindowLog = 23;
constexpr char kFormatVersion = 1;

constexpr int kSaltSize = crypto_pwhash_SALTBYTES;
constexpr int kNonceSize = crypto_aead_xchacha20poly1305_ietf_NPUBBYTES;
constexpr int kWrappedSize = SecretKey::kSize + crypto_aead_xchacha20poly1305_ietf_ABYTES;
constexpr int kHashSize = crypto_generichash_BYTES;
constexpr int kKeyHeaderSize = 6;
constexpr int kPassphraseSlotSize = 8 + kSaltSize + kNonceSize + kWrappedSize;
constexpr int kRecoverySlotSize = kNonceSize + kWrappedSize;
constexpr int kKeyBodySize = kKeyHeaderSize + kPassphraseSlotSize + kRecoverySlotSize;
constexpr int kKeyObjectSize = kKeyBodySize + 2 * kHashSize;
constexpr quint32 kMaxOpsLimit = 16;
constexpr quint32 kMaxMemLimit = 1024u * 1024u * 1024u;

constexpr int kRecoveryCheckSize = 3;
constexpr int kRecoveryRawSize = SecretKey::kSize + kRecoveryCheckSize;
constexpr int kRecoveryChars = kRecoveryRawSize * 8 / 5;
constexpr char kBase32[] = "0123456789ABCDEFGHJKMNPQRSTVWXYZ";

static_assert(SecretKey::kSize == crypto_secretstream_xchacha20poly1305_KEYBYTES);
static_assert(SecretKey::kSize == crypto_kdf_KEYBYTES);
static_assert(SecretKey::kSize == crypto_aead_xchacha20poly1305_ietf_KEYBYTES);
static_assert(PassphraseCost{}.opsLimit == crypto_pwhash_OPSLIMIT_MODERATE);
static_assert(PassphraseCost{}.memLimit == crypto_pwhash_MEMLIMIT_MODERATE);

bool sodiumReady() {
    static const bool ready = sodium_init() >= 0;
    return ready;
}

unsigned char* bytes(char* data) {
    return reinterpret_cast<unsigned char*>(data);
}

const unsigned char* bytes(const char* data) {
    return reinterpret_cast<const unsigned char*>(data);
}

void wipe(const QByteArray& secret) {
    sodium_memzero(const_cast<char*>(secret.constData()), static_cast<size_t>(secret.size()));
}

QByteArray randomBytes(int size) {
    QByteArray out(size, Qt::Uninitialized);
    randombytes_buf(out.data(), static_cast<size_t>(size));
    return out;
}

SecretKey deriveKey(const SecretKey& parent, const char* context) {
    SecretKey key = SecretKey::allocate();
    if (key) crypto_kdf_derive_from_key(key.data(), SecretKey::kSize, 1, context, parent.data());
    return key;
}

SecretKey contentKey(const SecretKey& master, ObjectKind kind) {
    return deriveKey(master, kind == ObjectKind::Manifest ? "TNmani01" : "TNfile01");
}

QByteArray fileMagic() {
    return QByteArrayLiteral("TNSEAL");
}

QByteArray additionalData(ObjectKind kind, const QString& name) {
    return fileMagic() + kFormatVersion + static_cast<char>(kind) + name.toUtf8();
}

QByteArray hashOf(const QByteArray& data, const unsigned char* key = nullptr) {
    QByteArray out(kHashSize, Qt::Uninitialized);
    crypto_generichash(bytes(out.data()), kHashSize, bytes(data.constData()), static_cast<size_t>(data.size()),
                       key, key ? SecretKey::kSize : 0);
    return out;
}

class Sealer {
public:
    Sealer(QIODevice& out, const QByteArray& ad)
        : m_out(out), m_ad(ad), m_plain(kChunkSize, Qt::Uninitialized), m_sealed(kSealedChunkSize, Qt::Uninitialized) {}

    ~Sealer() { sodium_memzero(&m_state, sizeof m_state); }

    Sealer(const Sealer&) = delete;
    Sealer& operator=(const Sealer&) = delete;

    bool begin(const SecretKey& key) {
        QByteArray header(kStreamHeaderSize, Qt::Uninitialized);
        crypto_secretstream_xchacha20poly1305_init_push(&m_state, bytes(header.data()), key.data());
        const QByteArray full = fileMagic() + kFormatVersion + header;
        return m_out.write(full) == full.size();
    }

    bool write(const char* data, qsizetype size) {
        while (size > 0) {
            if (m_used == kChunkSize && !push(crypto_secretstream_xchacha20poly1305_TAG_MESSAGE)) return false;
            const qsizetype take = qMin<qsizetype>(size, kChunkSize - m_used);
            std::memcpy(m_plain.data() + m_used, data, static_cast<size_t>(take));
            m_used += take;
            data += take;
            size -= take;
        }
        return true;
    }

    bool finish() { return push(crypto_secretstream_xchacha20poly1305_TAG_FINAL); }

private:
    bool push(unsigned char tag) {
        unsigned long long sealedSize = 0;
        crypto_secretstream_xchacha20poly1305_push(&m_state, bytes(m_sealed.data()), &sealedSize,
                                                   bytes(m_plain.constData()), static_cast<size_t>(m_used),
                                                   bytes(m_ad.constData()), static_cast<size_t>(m_ad.size()), tag);
        m_used = 0;
        return m_out.write(m_sealed.constData(), static_cast<qint64>(sealedSize)) == static_cast<qint64>(sealedSize);
    }

    QIODevice& m_out;
    QByteArray m_ad;
    QByteArray m_plain;
    QByteArray m_sealed;
    qsizetype m_used{0};
    crypto_secretstream_xchacha20poly1305_state m_state{};
};

SealResult sealPlain(QFile& in, Sealer& sealer) {
    QByteArray buffer(kChunkSize, Qt::Uninitialized);
    for (;;) {
        const qint64 got = in.read(buffer.data(), buffer.size());
        if (got < 0) return SealResult::ReadFailed;
        if (got == 0) return SealResult::Ok;
        if (!sealer.write(buffer.constData(), got)) return SealResult::WriteFailed;
    }
}

SealResult sealCompressed(QFile& in, Sealer& sealer) {
    const std::unique_ptr<ZSTD_CCtx, decltype(&ZSTD_freeCCtx)> zstd(ZSTD_createCCtx(), &ZSTD_freeCCtx);
    if (!zstd || ZSTD_isError(ZSTD_CCtx_setParameter(zstd.get(), ZSTD_c_compressionLevel, kZstdLevel)))
        return SealResult::Failed;
    QByteArray input(kChunkSize, Qt::Uninitialized);
    QByteArray output(kChunkSize, Qt::Uninitialized);
    for (;;) {
        const qint64 got = in.read(input.data(), input.size());
        if (got < 0) return SealResult::ReadFailed;
        const ZSTD_EndDirective mode = got == 0 ? ZSTD_e_end : ZSTD_e_continue;
        ZSTD_inBuffer source{input.constData(), static_cast<size_t>(got), 0};
        size_t remaining = 0;
        do {
            ZSTD_outBuffer target{output.data(), static_cast<size_t>(output.size()), 0};
            remaining = ZSTD_compressStream2(zstd.get(), &target, &source, mode);
            if (ZSTD_isError(remaining)) return SealResult::Failed;
            if (!sealer.write(output.constData(), static_cast<qsizetype>(target.pos))) return SealResult::WriteFailed;
        } while (mode == ZSTD_e_end ? remaining != 0 : source.pos < source.size);
        if (mode == ZSTD_e_end) return SealResult::Ok;
    }
}

class PlainWriter {
public:
    PlainWriter(QIODevice& out, bool compressed, qint64 maxSize)
        : m_out(out), m_maxSize(maxSize), m_zstd(compressed ? ZSTD_createDCtx() : nullptr, &ZSTD_freeDCtx) {
        if (!compressed) return;
        m_ready = m_zstd && !ZSTD_isError(ZSTD_DCtx_setParameter(m_zstd.get(), ZSTD_d_windowLogMax, kZstdWindowLog));
        m_buffer.resize(kChunkSize);
    }

    bool ready() const { return m_ready; }
    bool complete() const { return !m_zstd || m_frameDone; }

    SealResult write(const char* data, qsizetype size) {
        if (!m_zstd) return emitPlain(data, size);
        ZSTD_inBuffer source{data, static_cast<size_t>(size), 0};
        bool pending = false;
        while (source.pos < source.size || pending) {
            if (m_frameDone) return SealResult::Corrupted;
            ZSTD_outBuffer target{m_buffer.data(), static_cast<size_t>(m_buffer.size()), 0};
            const size_t hint = ZSTD_decompressStream(m_zstd.get(), &target, &source);
            if (ZSTD_isError(hint)) return SealResult::Corrupted;
            const SealResult written = emitPlain(m_buffer.constData(), static_cast<qsizetype>(target.pos));
            if (written != SealResult::Ok) return written;
            m_frameDone = hint == 0;
            pending = !m_frameDone && target.pos == target.size;
        }
        return SealResult::Ok;
    }

private:
    SealResult emitPlain(const char* data, qsizetype size) {
        m_total += size;
        if (m_total > m_maxSize) return SealResult::TooLarge;
        return m_out.write(data, size) == size ? SealResult::Ok : SealResult::WriteFailed;
    }

    QIODevice& m_out;
    qint64 m_maxSize;
    qint64 m_total{0};
    std::unique_ptr<ZSTD_DCtx, decltype(&ZSTD_freeDCtx)> m_zstd;
    QByteArray m_buffer;
    bool m_ready{true};
    bool m_frameDone{false};
};

SealResult openStream(QFile& in, crypto_secretstream_xchacha20poly1305_state& state, const QByteArray& ad,
                      PlainWriter& writer) {
    QByteArray sealed(kSealedChunkSize, Qt::Uninitialized);
    QByteArray plain(kChunkSize, Qt::Uninitialized);
    for (;;) {
        const qint64 got = in.read(sealed.data(), sealed.size());
        if (got < 0) return SealResult::ReadFailed;
        unsigned long long plainSize = 0;
        unsigned char tag = 0;
        if (got < static_cast<qint64>(crypto_secretstream_xchacha20poly1305_ABYTES)
            || crypto_secretstream_xchacha20poly1305_pull(&state, bytes(plain.data()), &plainSize, &tag,
                                                          bytes(sealed.constData()),
                                                          static_cast<unsigned long long>(got), bytes(ad.constData()),
                                                          static_cast<unsigned long long>(ad.size()))
                != 0)
            return SealResult::Corrupted;
        const bool last = tag == crypto_secretstream_xchacha20poly1305_TAG_FINAL;
        if (last ? !in.atEnd() : tag != crypto_secretstream_xchacha20poly1305_TAG_MESSAGE)
            return SealResult::Corrupted;
        const SealResult written = writer.write(plain.constData(), static_cast<qsizetype>(plainSize));
        if (written != SealResult::Ok) return written;
        if (last) return writer.complete() ? SealResult::Ok : SealResult::Corrupted;
    }
}

bool validCost(PassphraseCost cost) {
    return cost.opsLimit >= crypto_pwhash_argon2id_OPSLIMIT_MIN && cost.opsLimit <= kMaxOpsLimit
           && cost.memLimit >= crypto_pwhash_argon2id_MEMLIMIT_MIN && cost.memLimit <= kMaxMemLimit;
}

SealResult passphraseKey(const QString& passphrase, const char* salt, PassphraseCost cost, SecretKey* key) {
    const QString composed = passphrase.normalized(QString::NormalizationForm_C);
    const QByteArray utf8 = composed.toUtf8();
    *key = SecretKey::allocate();
    const bool derived = *key
                         && crypto_pwhash(key->data(), SecretKey::kSize, utf8.constData(),
                                          static_cast<unsigned long long>(utf8.size()), bytes(salt), cost.opsLimit,
                                          cost.memLimit, crypto_pwhash_ALG_ARGON2ID13)
                                == 0;
    wipe(utf8);
    return derived ? SealResult::Ok : SealResult::Failed;
}

QByteArray keyHeader() {
    return QByteArrayLiteral("TNKEY") + kFormatVersion;
}

QByteArray wrapKey(const SecretKey& master, const SecretKey& wrapping, const QByteArray& ad) {
    const QByteArray nonce = randomBytes(kNonceSize);
    QByteArray wrapped(kWrappedSize, Qt::Uninitialized);
    crypto_aead_xchacha20poly1305_ietf_encrypt(bytes(wrapped.data()), nullptr, master.data(), SecretKey::kSize,
                                               bytes(ad.constData()), static_cast<unsigned long long>(ad.size()),
                                               nullptr, bytes(nonce.constData()), wrapping.data());
    return nonce + wrapped;
}

QByteArray passphraseSlot(const SecretKey& master, const QString& passphrase, PassphraseCost cost, SealResult* result) {
    QByteArray params(8, Qt::Uninitialized);
    qToLittleEndian<quint32>(cost.opsLimit, params.data());
    qToLittleEndian<quint32>(cost.memLimit, params.data() + 4);
    params += randomBytes(kSaltSize);
    SecretKey wrapping;
    *result = passphraseKey(passphrase, params.constData() + 8, cost, &wrapping);
    if (*result != SealResult::Ok) return {};
    return params + wrapKey(master, wrapping, keyHeader() + params);
}

QByteArray keyMac(const SecretKey& master, const QByteArray& body) {
    const SecretKey key = deriveKey(master, "TNkeym01");
    return key ? hashOf(body, key.data()) : QByteArray();
}

bool macMatches(const SecretKey& master, const QByteArray& object) {
    const QByteArray mac = keyMac(master, object.left(kKeyBodySize));
    return !mac.isEmpty() && sodium_memcmp(mac.constData(), object.constData() + kKeyBodySize, kHashSize) == 0;
}

QByteArray assembleKeyObject(const SecretKey& master, const QByteArray& passphrasePart,
                             const QByteArray& recoveryPart) {
    QByteArray object = keyHeader() + passphrasePart + recoveryPart;
    object += keyMac(master, object);
    object += hashOf(object);
    return object;
}

SealResult checkKeyObject(const QByteArray& object) {
    if (object.size() < kKeyHeaderSize + kHashSize || !object.startsWith("TNKEY")
        || hashOf(object.chopped(kHashSize)) != object.last(kHashSize))
        return SealResult::Corrupted;
    if (object.at(kKeyHeaderSize - 1) != kFormatVersion) return SealResult::Unsupported;
    return object.size() == kKeyObjectSize ? SealResult::Ok : SealResult::Corrupted;
}

SealResult unwrapKey(const QByteArray& object, int slotOffset, const SecretKey& wrapping, const QByteArray& ad,
                     SecretKey* master) {
    SecretKey opened = SecretKey::allocate();
    if (!opened) return SealResult::Failed;
    const char* slot = object.constData() + slotOffset;
    if (crypto_aead_xchacha20poly1305_ietf_decrypt(opened.data(), nullptr, nullptr, bytes(slot + kNonceSize),
                                                   kWrappedSize, bytes(ad.constData()),
                                                   static_cast<unsigned long long>(ad.size()), bytes(slot),
                                                   wrapping.data())
        != 0)
        return SealResult::WrongKey;
    if (!macMatches(opened, object)) return SealResult::Corrupted;
    *master = std::move(opened);
    return SealResult::Ok;
}

QByteArray recoveryCheck(const unsigned char* key) {
    QByteArray hash(kHashSize, Qt::Uninitialized);
    crypto_generichash(bytes(hash.data()), kHashSize, key, SecretKey::kSize, nullptr, 0);
    return hash.left(kRecoveryCheckSize);
}

QString deviceKeyName(const QString& account) {
    return QStringLiteral("backup-key/") + account;
}

}

void SecretKey::Free::operator()(unsigned char* bytes) const {
    sodium_free(bytes);
}

SecretKey SecretKey::allocate() {
    SecretKey key;
    if (sodiumReady()) key.m_bytes.reset(static_cast<unsigned char*>(sodium_malloc(kSize)));
    return key;
}

SecretKey SecretKey::generate() {
    SecretKey key = allocate();
    if (key) randombytes_buf(key.data(), kSize);
    return key;
}

SealResult sealFile(const SecretKey& master, ObjectKind kind, const QString& name, const QString& sourcePath,
                    const QString& destPath) {
    if (!master || name.isEmpty()) return SealResult::InvalidInput;
    QFile in(sourcePath);
    if (!in.open(QIODevice::ReadOnly)) return SealResult::ReadFailed;
    if (in.size() > kMaxPlainSize) return SealResult::TooLarge;
    QSaveFile out(destPath);
    if (!out.open(QIODevice::WriteOnly)) return SealResult::WriteFailed;
    out.setPermissions(QFileDevice::ReadOwner | QFileDevice::WriteOwner);
    const SecretKey key = contentKey(master, kind);
    if (!key) return SealResult::Failed;
    Sealer sealer(out, additionalData(kind, name));
    if (!sealer.begin(key)) return SealResult::WriteFailed;
    const SealResult result = kind == ObjectKind::Media ? sealPlain(in, sealer) : sealCompressed(in, sealer);
    if (result != SealResult::Ok) return result;
    return sealer.finish() && out.commit() ? SealResult::Ok : SealResult::WriteFailed;
}

SealResult openFile(const SecretKey& master, ObjectKind kind, const QString& name, const QString& sourcePath,
                    const QString& destPath, qint64 maxPlainSize) {
    if (!master || name.isEmpty()) return SealResult::InvalidInput;
    QFile in(sourcePath);
    if (!in.open(QIODevice::ReadOnly)) return SealResult::ReadFailed;
    const QByteArray prefix = fileMagic() + kFormatVersion;
    const QByteArray header = in.read(prefix.size() + kStreamHeaderSize);
    if (header.size() != prefix.size() + kStreamHeaderSize || !header.startsWith(fileMagic()))
        return SealResult::Corrupted;
    if (!header.startsWith(prefix)) return SealResult::Unsupported;
    const SecretKey key = contentKey(master, kind);
    if (!key) return SealResult::Failed;
    QSaveFile out(destPath);
    if (!out.open(QIODevice::WriteOnly)) return SealResult::WriteFailed;
    out.setPermissions(QFileDevice::ReadOwner | QFileDevice::WriteOwner);
    PlainWriter writer(out, kind != ObjectKind::Media, maxPlainSize);
    if (!writer.ready()) return SealResult::Failed;
    crypto_secretstream_xchacha20poly1305_state state;
    if (crypto_secretstream_xchacha20poly1305_init_pull(&state, bytes(header.constData() + prefix.size()), key.data())
        != 0)
        return SealResult::Corrupted;
    const SealResult result = openStream(in, state, additionalData(kind, name), writer);
    sodium_memzero(&state, sizeof state);
    if (result != SealResult::Ok) return result;
    return out.commit() ? SealResult::Ok : SealResult::WriteFailed;
}

QString randomObjectName() {
    if (!sodiumReady()) return {};
    return QString::fromLatin1(randomBytes(16).toHex());
}

QString mediaObjectName(const SecretKey& master, const QString& urlHash) {
    if (!master || urlHash.isEmpty()) return {};
    const SecretKey key = deriveKey(master, "TNname01");
    if (!key) return {};
    const QString hex = QString::fromLatin1(hashOf(urlHash.toUtf8(), key.data()).toHex());
    return QStringLiteral("b/%1/%2").arg(hex.left(2), hex);
}

SealResult createKeyObject(const SecretKey& master, const QString& passphrase, const SecretKey& recovery,
                           QByteArray* object, PassphraseCost cost) {
    if (!master || !recovery || passphrase.isEmpty() || !validCost(cost)) return SealResult::InvalidInput;
    SealResult result = SealResult::Ok;
    const QByteArray passphrasePart = passphraseSlot(master, passphrase, cost, &result);
    if (result != SealResult::Ok) return result;
    const SecretKey wrapping = deriveKey(recovery, "TNrecv01");
    if (!wrapping) return SealResult::Failed;
    const QByteArray assembled = assembleKeyObject(master, passphrasePart, wrapKey(master, wrapping, keyHeader()));
    if (assembled.size() != kKeyObjectSize) return SealResult::Failed;
    *object = assembled;
    return SealResult::Ok;
}

SealResult unlockWithPassphrase(const QByteArray& object, const QString& passphrase, SecretKey* master) {
    if (!sodiumReady()) return SealResult::Failed;
    const SealResult checked = checkKeyObject(object);
    if (checked != SealResult::Ok) return checked;
    const char* params = object.constData() + kKeyHeaderSize;
    const PassphraseCost cost{qFromLittleEndian<quint32>(params), qFromLittleEndian<quint32>(params + 4)};
    if (!validCost(cost)) return SealResult::Corrupted;
    SecretKey wrapping;
    const SealResult derived = passphraseKey(passphrase, params + 8, cost, &wrapping);
    if (derived != SealResult::Ok) return derived;
    return unwrapKey(object, kKeyHeaderSize + 8 + kSaltSize, wrapping,
                     keyHeader() + object.mid(kKeyHeaderSize, 8 + kSaltSize), master);
}

SealResult unlockWithRecoveryKey(const QByteArray& object, const SecretKey& recovery, SecretKey* master) {
    if (!recovery) return SealResult::InvalidInput;
    const SealResult checked = checkKeyObject(object);
    if (checked != SealResult::Ok) return checked;
    const SecretKey wrapping = deriveKey(recovery, "TNrecv01");
    if (!wrapping) return SealResult::Failed;
    return unwrapKey(object, kKeyHeaderSize + kPassphraseSlotSize, wrapping, keyHeader(), master);
}

SealResult checkKeyMaster(const QByteArray& object, const SecretKey& master) {
    if (!master) return SealResult::InvalidInput;
    const SealResult checked = checkKeyObject(object);
    if (checked != SealResult::Ok) return checked;
    return macMatches(master, object) ? SealResult::Ok : SealResult::WrongKey;
}

SealResult changePassphrase(const QByteArray& object, const SecretKey& master, const QString& passphrase,
                            QByteArray* changed, PassphraseCost cost) {
    if (!master || passphrase.isEmpty() || !validCost(cost)) return SealResult::InvalidInput;
    const SealResult checked = checkKeyObject(object);
    if (checked != SealResult::Ok) return checked;
    if (!macMatches(master, object)) return SealResult::WrongKey;
    SealResult result = SealResult::Ok;
    const QByteArray passphrasePart = passphraseSlot(master, passphrase, cost, &result);
    if (result != SealResult::Ok) return result;
    const QByteArray assembled = assembleKeyObject(
        master, passphrasePart, object.mid(kKeyHeaderSize + kPassphraseSlotSize, kRecoverySlotSize));
    if (assembled.size() != kKeyObjectSize) return SealResult::Failed;
    *changed = assembled;
    return SealResult::Ok;
}

QString formatRecoveryKey(const SecretKey& recovery) {
    if (!recovery) return {};
    QByteArray raw(reinterpret_cast<const char*>(recovery.data()), SecretKey::kSize);
    raw.reserve(kRecoveryRawSize);
    raw += recoveryCheck(recovery.data());
    QString text;
    quint32 bits = 0;
    int count = 0;
    int emitted = 0;
    for (const char byte : std::as_const(raw)) {
        bits = (bits << 8) | static_cast<unsigned char>(byte);
        count += 8;
        while (count >= 5) {
            count -= 5;
            if (emitted && emitted % 4 == 0) text += QLatin1Char('-');
            text += QLatin1Char(kBase32[(bits >> count) & 31]);
            ++emitted;
        }
    }
    wipe(raw);
    return text;
}

SealResult parseRecoveryKey(const QString& text, SecretKey* recovery) {
    QByteArray raw;
    raw.reserve(kRecoveryRawSize);
    quint32 bits = 0;
    int count = 0;
    int read = 0;
    for (const QChar entered : text) {
        if (entered.isSpace() || entered == QLatin1Char('-')) continue;
        char symbol = entered.toUpper().toLatin1();
        if (symbol == 'O') symbol = '0';
        if (symbol == 'I' || symbol == 'L') symbol = '1';
        const char* found = symbol ? std::strchr(kBase32, symbol) : nullptr;
        if (!found || ++read > kRecoveryChars) {
            wipe(raw);
            return SealResult::InvalidInput;
        }
        bits = (bits << 5) | static_cast<quint32>(found - kBase32);
        count += 5;
        if (count >= 8) {
            count -= 8;
            raw += static_cast<char>((bits >> count) & 0xff);
        }
    }
    SecretKey parsed = SecretKey::allocate();
    const bool valid = parsed && raw.size() == kRecoveryRawSize
                       && recoveryCheck(bytes(raw.constData())) == raw.last(kRecoveryCheckSize);
    if (valid) {
        std::memcpy(parsed.data(), raw.constData(), SecretKey::kSize);
        *recovery = std::move(parsed);
    }
    wipe(raw);
    return valid ? SealResult::Ok : SealResult::InvalidInput;
}

SecretStore::Status saveDeviceKey(const QString& account, const SecretKey& master) {
    if (!master) return SecretStore::Status::Unavailable;
    const QByteArray secret(reinterpret_cast<const char*>(master.data()), SecretKey::kSize);
    const SecretStore::Status status = SecretStore::store(
        deviceKeyName(account), QStringLiteral(ZALOS_APP_NAME " backup key"), secret, true);
    wipe(secret);
    return status;
}

SecretStore::Status loadDeviceKey(const QString& account, SecretKey* master) {
    QByteArray secret;
    const SecretStore::Status status = SecretStore::load(deviceKeyName(account), SecretKey::kSize, &secret);
    if (status != SecretStore::Status::Ok) return status;
    SecretKey loaded = SecretKey::allocate();
    if (loaded) std::memcpy(loaded.data(), secret.constData(), SecretKey::kSize);
    wipe(secret);
    if (!loaded) return SecretStore::Status::Unavailable;
    *master = std::move(loaded);
    return SecretStore::Status::Ok;
}

SecretStore::Status removeDeviceKey(const QString& account) {
    return SecretStore::remove(deviceKeyName(account));
}

}
