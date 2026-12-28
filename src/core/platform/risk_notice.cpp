#include "core/platform/risk_notice.h"

#include "core/platform/app_settings.h"

namespace Zalos::Core::Platform {

namespace {
const QString kAcceptedKey = QStringLiteral("legal/riskNoticeAccepted");
}

RiskNotice::RiskNotice(QObject* parent) : QObject(parent) {
    s_instance = this;
}

RiskNotice* RiskNotice::instance() {
    if (!s_instance) new RiskNotice();
    return s_instance;
}

bool RiskNotice::accepted() const {
    return AppSettings::readBool(kAcceptedKey);
}

void RiskNotice::accept() {
    if (accepted()) return;
    AppSettings::writeBool(kAcceptedKey, true);
    emit acceptedChanged();
}

void RiskNotice::whenAccepted(QObject* context, std::function<void()> run) {
    if (accepted()) {
        run();
        return;
    }
    connect(this, &RiskNotice::acceptedChanged, context, std::move(run), Qt::SingleShotConnection);
}

}
