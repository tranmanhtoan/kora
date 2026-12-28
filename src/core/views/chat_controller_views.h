#pragma once

#include "network/message_scheduler.h"
#include "network/send_delay.h"

#include <QObject>
#include <QString>
#include <QStringList>
#include <QVariantList>
#include <QVariantMap>

namespace Zalos::Core::Network { class ZaloClient; }

namespace Zalos::Core::Views {

class ChatController : public QObject {
    Q_OBJECT
    Q_PROPERTY(Zalos::Core::Network::SendDelay* delay READ delay CONSTANT FINAL)
    Q_PROPERTY(Zalos::Core::Network::MessageScheduler* scheduler READ scheduler CONSTANT FINAL)

public:
    ChatController(Network::ZaloClient* client, Network::MessageScheduler* scheduler);

    Network::SendDelay* delay() const { return m_delay; }
    Network::MessageScheduler* scheduler() const { return m_scheduler; }

    Q_INVOKABLE bool submitComposer(const QString& text, const QVariantList& mentions, const QStringList& attachmentUrls);
    Q_INVOKABLE QVariantMap menuInfoFor(const QString& msgId) const;
    Q_INVOKABLE QVariantMap switchConversation(const QString& previousConvId, const QString& previousDraft);

private:
    Network::ZaloClient* m_client{nullptr};
    Network::SendDelay* m_delay{nullptr};
    Network::MessageScheduler* m_scheduler{nullptr};
};

}
