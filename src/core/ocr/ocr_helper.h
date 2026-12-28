#pragma once

namespace Zalos::Core::Platform {
class HelperChannel;
}

namespace Zalos::Core::Ocr {

int runHelper(int argc, char* argv[], Platform::HelperChannel& channel);

}
