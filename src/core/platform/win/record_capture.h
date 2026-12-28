#pragma once

#include "record_helper.h"

#include <memory>

namespace Zalos::Core::Platform::Record {

std::unique_ptr<Screen> openScreen(const QCborMap& request);

}
