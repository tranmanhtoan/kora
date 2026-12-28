#include "vulkan_probe.h"

namespace Zalos::Core::Platform::VulkanProbe {

Result probe(const QString&) { return {false, Issue::NotBuilt, {}}; }
int runCli(const char*) { return exitCodeFor(Issue::NotBuilt); }
int exitCodeFor(Issue issue) { return static_cast<int>(issue); }
Issue issueFromExitCode(int) { return Issue::NotBuilt; }
bool runSubprocess(const QString&, int) { return false; }
QString cacheKey(const QString&) { return {}; }
int cachedVerdict(const QString&) { return -1; }
void storeVerdict(const QString&, bool) {}
void clearVerdict() {}
bool checkCached(const QString&, int) { return false; }

}
