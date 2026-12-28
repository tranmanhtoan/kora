#include "helper_main.h"

#include "ocr/ocr_helper.h"
#include "pdf/pdf_helper.h"
#include "platform/helper_process.h"

#ifdef Q_OS_WIN
#include "platform/win/record_helper.h"
#endif

#include <cstdlib>
#include <string_view>

namespace Zalos::Core {

namespace {

struct Helper {
    std::string_view kind;
    int (*run)(int argc, char* argv[], Platform::HelperChannel& channel);
};

int echo(int, char*[], Platform::HelperChannel& channel) {
    while (const auto message = channel.read()) {
        if (!channel.write(*message)) return EXIT_FAILURE;
    }
    return EXIT_SUCCESS;
}

constexpr Helper kHelpers[] = {
    {"echo", echo},
    {"pdf", Pdf::runHelper},
    {"ocr", Ocr::runHelper},
#ifdef Q_OS_WIN
    {"record", Platform::Record::recordHelper},
#endif
};

}

bool isHelperRun(int argc, char* argv[]) {
    return argc >= 3 && std::string_view(argv[1]) == "--helper";
}

int helperMain(int argc, char* argv[]) {
    for (const Helper& helper : kHelpers) {
        if (helper.kind != argv[2]) continue;
        Platform::HelperChannel channel;
        return helper.run(argc, argv, channel);
    }
    return EXIT_FAILURE;
}

}
