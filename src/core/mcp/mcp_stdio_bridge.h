#pragma once

namespace Zalos::Core::Mcp {

// Runs the CLI stdio JSON-RPC bridge (`noza --mcp`), forwarding stdin lines
// to Noza's local MCP server on 127.0.0.1 with the Keychain Bearer Token.
int runStdioBridge(int argc, char* argv[]);

} // namespace Zalos::Core::Mcp
