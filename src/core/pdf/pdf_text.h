#pragma once

#include "models/text_fold.h"

#include <QChar>
#include <QList>
#include <QString>

namespace Zalos::Core::Pdf {

struct Match {
    int first{0};
    int last{0};
};

inline QList<Match> findMatches(const QList<char32_t>& codes, const QString& query) {
    QList<Match> matches;
    const QString needle = Models::foldForSearch(query).simplified();
    if (needle.isEmpty()) return matches;
    QString haystack;
    QList<int> owners;
    for (int i = 0; i < codes.size(); ++i) {
        const char32_t code = codes.at(i);
        const bool space = QChar::isSpace(code);
        if (space && haystack.endsWith(u' ')) continue;
        const QString piece = space ? QStringLiteral(" ") : Models::foldForSearch(QString::fromUcs4(&code, 1));
        haystack += piece;
        owners.insert(owners.size(), piece.size(), i);
    }
    for (qsizetype at = haystack.indexOf(needle); at >= 0; at = haystack.indexOf(needle, at + needle.size()))
        matches.append({owners.at(at), owners.at(at + needle.size() - 1)});
    return matches;
}

}
