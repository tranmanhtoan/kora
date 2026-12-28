#include "browser_session_reader.h"

namespace Zalos::Core::Platform {

BrowserSessionResult BrowserSessionReader::readSession() {
    BrowserSessionResult result;
    result.reason = QStringLiteral("no_browser_session");
    return result;
}

}
