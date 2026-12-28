#include "secret_store.h"
#include "app_identity.h"

#include <QDBusArgument>
#include <QDBusConnection>
#include <QDBusConnectionInterface>
#include <QDBusInterface>
#include <QDBusMetaType>
#include <QDBusObjectPath>
#include <QDBusReply>
#include <QDBusVariant>
#include <QList>
#include <QVariant>
#include <QVariantMap>

namespace Zalos::Core::Network::SecretStore {

namespace Detail {

struct SecretValue {
    QDBusObjectPath session;
    QByteArray parameters;
    QByteArray value;
    QString contentType;
};

QDBusArgument& operator<<(QDBusArgument& arg, const SecretValue& secret) {
    arg.beginStructure();
    arg << secret.session << secret.parameters << secret.value << secret.contentType;
    arg.endStructure();
    return arg;
}

const QDBusArgument& operator>>(const QDBusArgument& arg, SecretValue& secret) {
    arg.beginStructure();
    arg >> secret.session >> secret.parameters >> secret.value >> secret.contentType;
    arg.endStructure();
    return arg;
}

}

}

Q_DECLARE_METATYPE(Zalos::Core::Network::SecretStore::Detail::SecretValue)

namespace Zalos::Core::Network::SecretStore {

namespace {

using Detail::SecretValue;

constexpr int kDbusTimeoutMs = 1500;

const QString kServiceName = QStringLiteral("org.freedesktop.secrets");
const QString kServicePath = QStringLiteral("/org/freedesktop/secrets");
const QString kServiceIface = QStringLiteral("org.freedesktop.Secret.Service");
const QString kCollectionIface = QStringLiteral("org.freedesktop.Secret.Collection");
const QString kItemIface = QStringLiteral("org.freedesktop.Secret.Item");
const QString kSessionIface = QStringLiteral("org.freedesktop.Secret.Session");
const QString kLabelProperty = QStringLiteral("org.freedesktop.Secret.Item.Label");
const QString kAttributesProperty = QStringLiteral("org.freedesktop.Secret.Item.Attributes");
const QString kRootPath = QStringLiteral("/");

QDBusConnection secretBus() {
    qDBusRegisterMetaType<QMap<QString, QString>>();
    qDBusRegisterMetaType<SecretValue>();
    return QDBusConnection::sessionBus();
}

bool serviceRegistered(const QDBusConnection& bus) {
    return bus.isConnected() && bus.interface() && bus.interface()->isServiceRegistered(kServiceName).value();
}

class SecretSession {
public:
    explicit SecretSession(const QDBusConnection& bus)
        : m_bus(bus) {
        QDBusInterface service(kServiceName, kServicePath, kServiceIface, m_bus);
        service.setTimeout(kDbusTimeoutMs);
        const QDBusMessage opened = service.call(QStringLiteral("OpenSession"), QStringLiteral("plain"),
                                                 QVariant::fromValue(QDBusVariant(QString())));
        if (opened.type() != QDBusMessage::ReplyMessage || opened.arguments().size() < 2) return;
        m_path = qdbus_cast<QDBusObjectPath>(opened.arguments().at(1));
        m_valid = !m_path.path().isEmpty() && m_path.path() != kRootPath;
    }

    ~SecretSession() {
        if (!m_valid) return;
        QDBusInterface(kServiceName, m_path.path(), kSessionIface, m_bus).call(QDBus::NoBlock, QStringLiteral("Close"));
    }

    SecretSession(const SecretSession&) = delete;
    SecretSession& operator=(const SecretSession&) = delete;

    bool isValid() const { return m_valid; }
    const QDBusObjectPath& path() const { return m_path; }

private:
    QDBusConnection m_bus;
    QDBusObjectPath m_path;
    bool m_valid{false};
};

bool searchItems(const QDBusConnection& bus, const QString& name, QList<QDBusObjectPath>* unlocked,
                 QList<QDBusObjectPath>* locked) {
    QDBusInterface service(kServiceName, kServicePath, kServiceIface, bus);
    service.setTimeout(kDbusTimeoutMs);
    const QDBusMessage found = service.call(QStringLiteral("SearchItems"), QVariant::fromValue(attributes(name)));
    if (found.type() != QDBusMessage::ReplyMessage || found.arguments().size() < 2) return false;
    *unlocked = qdbus_cast<QList<QDBusObjectPath>>(found.arguments().at(0));
    *locked = qdbus_cast<QList<QDBusObjectPath>>(found.arguments().at(1));
    return true;
}

QByteArray readSecret(const QDBusConnection& bus, const QDBusObjectPath& item, const QDBusObjectPath& session) {
    QDBusInterface entry(kServiceName, item.path(), kItemIface, bus);
    entry.setTimeout(kDbusTimeoutMs);
    const QDBusMessage reply = entry.call(QStringLiteral("GetSecret"), QVariant::fromValue(session));
    if (reply.type() != QDBusMessage::ReplyMessage || reply.arguments().isEmpty()) return {};
    return qdbus_cast<SecretValue>(reply.arguments().at(0)).value;
}

}

QMap<QString, QString> attributes(const QString& name) {
    const QString profile = profileId();
    const QString application = profile.isEmpty() ? QStringLiteral(ZALOS_APP_SLUG) : QStringLiteral(ZALOS_APP_SLUG "-") + profile;
    return {{QStringLiteral("application"), application}, {QStringLiteral("purpose"), name}};
}

Status load(const QString& name, int size, QByteArray* secret) {
    const QDBusConnection bus = secretBus();
    if (!serviceRegistered(bus)) return Status::Unavailable;
    const SecretSession session(bus);
    if (!session.isValid()) return Status::Unavailable;
    QList<QDBusObjectPath> unlocked;
    QList<QDBusObjectPath> locked;
    if (!searchItems(bus, name, &unlocked, &locked)) return Status::Unavailable;
    if (unlocked.isEmpty()) return locked.isEmpty() ? Status::Missing : Status::Unavailable;
    for (const QDBusObjectPath& item : std::as_const(unlocked)) {
        const QByteArray value = readSecret(bus, item, session.path());
        if (value.size() == size) {
            *secret = value;
            return Status::Ok;
        }
    }
    return Status::Unavailable;
}

Status store(const QString& name, const QString& label, const QByteArray& secret, bool replace) {
    const QDBusConnection bus = secretBus();
    if (!serviceRegistered(bus)) return Status::Unavailable;
    const SecretSession session(bus);
    if (!session.isValid()) return Status::Unavailable;
    QDBusInterface service(kServiceName, kServicePath, kServiceIface, bus);
    service.setTimeout(kDbusTimeoutMs);
    const QDBusMessage alias = service.call(QStringLiteral("ReadAlias"), QStringLiteral("default"));
    if (alias.type() != QDBusMessage::ReplyMessage || alias.arguments().isEmpty()) return Status::Unavailable;
    const QDBusObjectPath collection = qdbus_cast<QDBusObjectPath>(alias.arguments().at(0));
    if (collection.path().isEmpty() || collection.path() == kRootPath) return Status::Unavailable;
    QDBusInterface target(kServiceName, collection.path(), kCollectionIface, bus);
    target.setTimeout(kDbusTimeoutMs);
    const QVariantMap properties{{kLabelProperty, label},
                                 {kAttributesProperty, QVariant::fromValue(attributes(name))}};
    const SecretValue value{session.path(), QByteArray(), secret, QStringLiteral("application/octet-stream")};
    const QDBusMessage created = target.call(QStringLiteral("CreateItem"), QVariant::fromValue(properties),
                                             QVariant::fromValue(value), replace);
    if (created.type() != QDBusMessage::ReplyMessage || created.arguments().size() < 2) return Status::Unavailable;
    const QDBusObjectPath item = qdbus_cast<QDBusObjectPath>(created.arguments().at(0));
    const QDBusObjectPath prompt = qdbus_cast<QDBusObjectPath>(created.arguments().at(1));
    return item.path() != kRootPath && prompt.path() == kRootPath ? Status::Ok : Status::Unavailable;
}

Status remove(const QString& name) {
    const QDBusConnection bus = secretBus();
    if (!serviceRegistered(bus)) return Status::Unavailable;
    QList<QDBusObjectPath> unlocked;
    QList<QDBusObjectPath> locked;
    if (!searchItems(bus, name, &unlocked, &locked) || !locked.isEmpty()) return Status::Unavailable;
    if (unlocked.isEmpty()) return Status::Missing;
    for (const QDBusObjectPath& item : std::as_const(unlocked)) {
        QDBusInterface entry(kServiceName, item.path(), kItemIface, bus);
        entry.setTimeout(kDbusTimeoutMs);
        const QDBusMessage deleted = entry.call(QStringLiteral("Delete"));
        if (deleted.type() != QDBusMessage::ReplyMessage || deleted.arguments().isEmpty()
            || qdbus_cast<QDBusObjectPath>(deleted.arguments().at(0)).path() != kRootPath)
            return Status::Unavailable;
    }
    return Status::Ok;
}

}
