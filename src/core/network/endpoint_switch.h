#pragma once

#include <QSet>
#include <QString>
#include <QStringList>

namespace Zalos::Core::Network {

inline constexpr int kEndpointDisabledCode = -1001;

class EndpointSwitch {
public:
    void setDisabled(const QStringList& patterns);
    bool isDisabled(const QString& path) const;

private:
    QSet<QString> m_paths;
    QStringList m_prefixes;
};

}
