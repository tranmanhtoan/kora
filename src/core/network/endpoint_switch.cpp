#include "endpoint_switch.h"

#include <algorithm>

namespace Zalos::Core::Network {

void EndpointSwitch::setDisabled(const QStringList& patterns) {
    m_paths.clear();
    m_prefixes.clear();
    for (const QString& entry : patterns) {
        const QString pattern = entry.trimmed();
        if (pattern.endsWith(QLatin1Char('*'))) m_prefixes.append(pattern.chopped(1));
        else if (!pattern.isEmpty()) m_paths.insert(pattern);
    }
}

bool EndpointSwitch::isDisabled(const QString& path) const {
    const QString endpoint = path.section(QLatin1Char('?'), 0, 0);
    if (endpoint.startsWith(QLatin1String("/api/login/")) || endpoint.startsWith(QLatin1String("/api/v2/login/"))) return false;
    return m_paths.contains(endpoint)
        || std::any_of(m_prefixes.cbegin(), m_prefixes.cend(),
                       [&endpoint](const QString& prefix) { return endpoint.startsWith(prefix); });
}

}
