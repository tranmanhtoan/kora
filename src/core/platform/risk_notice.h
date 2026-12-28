#pragma once

#include <QObject>

#include <functional>

namespace Zalos::Core::Platform {

class RiskNotice : public QObject {
    Q_OBJECT
    Q_PROPERTY(bool accepted READ accepted NOTIFY acceptedChanged FINAL)

public:
    explicit RiskNotice(QObject* parent = nullptr);
    static inline RiskNotice* s_instance = nullptr;
    static RiskNotice* instance();

    bool accepted() const;
    Q_INVOKABLE void accept();
    void whenAccepted(QObject* context, std::function<void()> run);

signals:
    void acceptedChanged();
};

}
