# Security Policy

## Supported versions

Only the newest release and the newest code on `main` are supported.

## Reporting a vulnerability

Please do not describe a vulnerability in a public issue. Contact a maintainer privately, through GitHub Private
Vulnerability Reporting on the repository's *Security* tab where it is enabled.

Include a description, steps to reproduce if you have them, and your assessment of the impact.

## Scope

Noza handles personal messages and local data. Issues in scope include memory-safety problems, mishandling of
local credentials or message data, MCP server authorization bypasses, and anything that could expose a user's data
to another party. Noza has no servers of its own. Your sessions and local message database stay on your machine.
The app connects only to the messaging platforms and optional services you actively configure (see
[PRIVACY.md](PRIVACY.md)).

## Code Signing

Official Windows release builds follow our [Code Signing Policy](docs/CODE_SIGNING_POLICY.md). Windows installers are
currently unsigned and built transparently via GitHub Actions with published `SHA256SUMS.txt` while Noza builds
community visibility for [SignPath Foundation](https://signpath.org/) code signing.
