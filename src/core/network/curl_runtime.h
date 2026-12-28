#pragma once

#include <QByteArray>
#include <QList>
#include <QString>

#include <functional>

namespace Zalos::Core::Network::Curl {

struct Transfer {
    QByteArray url;
    QByteArray proxy;
    bool headOnly{false};
    bool decodeContent{true};
    QList<QByteArray> headers;
    int connectTimeoutMs{60000};
    int stallTimeoutMs{0};
    QByteArray method;
    qint64 uploadSize{-1};
    QByteArray userPassword;
    QByteArray awsSigV4;
    bool direct{false};
};

struct Callbacks {
    std::function<void(const QByteArray& line)> headerLine;
    std::function<bool(const char* data, qsizetype size)> data;
    std::function<bool()> cancelled;
    std::function<qint64(char* data, qint64 capacity)> read;
    std::function<bool(qint64 offset)> seek;
    std::function<void(qint64 sent, qint64 total)> uploadProgress;
};

struct Result {
    int code{0};
    int httpStatus{0};
    QString message;
};

enum Code : int {
    Ok = 0,
    UnsupportedProtocol = 1,
    UrlMalformat = 3,
    NotBuiltIn = 4,
    CouldntResolveProxy = 5,
    CouldntResolveHost = 6,
    CouldntConnect = 7,
    Http2 = 16,
    PartialFile = 18,
    WriteError = 23,
    OperationTimedOut = 28,
    SslConnectError = 35,
    AbortedByCallback = 42,
    TooManyRedirects = 47,
    UnknownOption = 48,
    GotNothing = 52,
    SslEngineNotFound = 53,
    SendError = 55,
    RecvError = 56,
    SslCertProblem = 58,
    SslCipher = 59,
    PeerFailedVerification = 60,
    BadContentEncoding = 61,
    SslCacertBadFile = 77,
    SslShutdownFailed = 80,
    SslCrlBadFile = 82,
    SslIssuerError = 83,
    SslPinnedPubKeyNotMatch = 90,
    SslInvalidCertStatus = 91,
    Http2Stream = 92,
};

bool available();
QString version();
QString unavailableReason();
bool supportsSigning(const QString& versionText);
Result perform(const Transfer& transfer, const Callbacks& callbacks);
void setDisabledForTesting(bool disabled);

}
